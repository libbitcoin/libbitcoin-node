/**
 * Copyright (c) 2011-2027 libbitcoin developers
 *
 * This file is part of libbitcoin.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Affero General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Affero General Public License for more details.
 *
 * You should have received a copy of the GNU Affero General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */
#include "../test.hpp"
#include "../functional/p2p_setup_fixture.hpp"
#include <future>

using namespace system;

static constexpr uint64_t parent_value = 100'000;

// The coinbase of block 1, which funds the parent.
static const chain::transaction& funding() NOEXCEPT
{
    const chain::input null{ chain::point{}, chain::script{}, max_uint32 };
    static const chain::transaction instance
    {
        1u,
        chain::inputs{ null },
        chain::outputs{ { parent_value, chain::script{} } },
        1u
    };

    return instance;
}

// A tx with an anyone-can-spend output.
static const chain::transaction& parent() NOEXCEPT
{
    const chain::point point{ funding().hash(false), 0u };
    const chain::operations ops{ { chain::opcode::push_positive_1 } };
    const chain::script spendable{ ops };
    static const chain::transaction instance
    {
        1u,
        chain::inputs{ { point, chain::script{}, max_uint32 } },
        chain::outputs{ { parent_value, spendable } },
        0u
    };

    return instance;
}

static chain::transaction::cptr spend(const hash_digest& hash,
    uint64_t value) NOEXCEPT
{
    const chain::point point{ hash, 0u };
    const chain::operations ops{ { chain::opcode::push_positive_1 } };
    const chain::script spendable{ ops };
    return std::make_shared<const chain::transaction>(chain::transaction
    {
        1u,
        chain::inputs{ { point, chain::script{}, max_uint32 } },
        chain::outputs{ { value, spendable } },
        0u
    });
}

static chain::transaction::cptr spend(uint64_t value) NOEXCEPT
{
    return spend(parent().hash(false), value);
}

static chain::transactions_cptr package(
    const chain::transaction_cptrs& txs) NOEXCEPT
{
    return std::make_shared<const chain::transaction_cptrs>(txs);
}

// Block 1 of the funding coinbase and the parent.
static const chain::block& parent_block() NOEXCEPT
{
    const system::settings bitcoin{ chain::selection::mainnet };
    const auto& genesis = bitcoin.genesis_block.header();
    const auto timestamp = add1(genesis.timestamp());
    const chain::header header
    {
        1u, genesis.hash(), null_hash, timestamp, genesis.bits(), 1u
    };

    static const chain::block instance{ header, { funding(), parent() } };
    return instance;
}

// The parent confirmed in block 1.
static bool stored_parent(node::query& query) NOEXCEPT
{
    const auto& block = parent_block();
    return query.set(block, database::context{ 0, 1, 0 }, {}, false, true) &&
        query.push_confirmed(query.to_header(block.hash()), true);
}

BC_PUSH_WARNING(NO_THROW_IN_NOEXCEPT)

struct chaser_template_setup_fixture
  : p2p_setup_fixture
{
    using built = std::tuple<code, size_t, database::tx_links>;
    using registered = std::tuple<code, database::rig_id,
        database::worker_id>;
    using joined = std::pair<code, database::worker_id>;
    using worker_ids = std::vector<database::worker_id>;
    using tallies = std::pair<code, node::mining_pool::tally>;
    using pool_event = std::pair<uint8_t, uint64_t>;
    using pool_events = std::vector<pool_event>;

    // The link an event names: its share, otherwise its rig.
    static uint64_t to_link(const network::logger::event_value& value)
    {
        using namespace network;
        const auto& inner = std::get<logger::object>(value)->value();
        if (std::holds_alternative<rpc::string_t>(inner))
            return std::stoull(std::get<rpc::string_t>(inner));

        const auto& object = std::get<rpc::object_t>(inner);
        if (const auto share = object.find("share"); share != object.end())
            return std::get<uint64_t>(share->second.value());

        const auto id = object.find("id");
        const auto rig = id == object.end() ? object.find("rig") : id;
        return std::stoull(std::get<rpc::string_t>(rig->second.value()));
    }

    inline chaser_template_setup_fixture(uint64_t increase=zero,
        const initializer& setup=stored_parent, uint32_t shares=max_uint32,
        uint16_t blocks=1, uint32_t coinbase=2'000)
      : p2p_setup_fixture(setup, [=](configuration& config)
        {
            using deployment = chain::chain_state::deployment;
            config.network.enable_relay = true;
            config.node.currency_window_minutes = 0;
            config.node.mine.template_fee_increase = increase;
            config.node.mine.maximum_shares = shares;
            config.node.mine.compactor_blocks = blocks;
            config.node.mine.coinbase_weight = coinbase;
            constexpr auto always = deployment::always_active;
            config.bitcoin.bip9_bit0_deployment.start = always;
        })
    {
        subscribe();
    }

    code submit(const chain::transactions_cptr& txs)
    {
        std::promise<code> promise{};
        node_.submit(txs, false, [&](const code& ec, size_t) NOEXCEPT
        {
            promise.set_value(ec);
        });

        return promise.get_future().get();
    }

    // The template held upon request, null if none.
    node::block_template::cptr held(bool detailed=false)
    {
        std::promise<node::block_template::cptr> promise{};
        node_.get_template(detailed, [&](const code&,
            const node::block_template::cptr& held) NOEXCEPT
        {
            promise.set_value(held);
        });

        return promise.get_future().get();
    }

    // The successor at height of the template of sequence, null if none.
    node::pool_template_cptr successor(uint64_t sequence, size_t height)
    {
        std::promise<node::pool_template_cptr> promise{};
        node_.get_successor(sequence, height, [&](const code&,
            const node::pool_template_cptr& block) NOEXCEPT
        {
            promise.set_value(block);
        });

        return promise.get_future().get();
    }

    built get_template()
    {
        std::promise<built> promise{};
        node_.get_template(false, [&](const code& ec,
            const node::block_template::cptr& held) NOEXCEPT
        {
            if (held)
                promise.set_value({ ec, held->context.height, held->links });
            else
                promise.set_value({ ec, zero, {} });
        });

        return promise.get_future().get();
    }

    // The links of the template held upon request.
    database::tx_links requested()
    {
        return std::get<2>(get_template());
    }

    // The height of the template event of a request (bounded).
    size_t announced()
    {
        get_template();
        node::chases::template_ event{};
        return await(event) ? event.height : max_size_t;
    }

    database::tx_link link(const chain::transaction::cptr& tx)
    {
        return query_.to_tx(tx->hash(false));
    }

    // A rig of the client, with shares rejected before its registration.
    static node::mining_pool::registration to_rig(
        const std::string& client="client", uint32_t rejected=zero)
    {
        using pool = node::mining_pool;
        return
        {
            pool::service_t::stratum_v2, pool::transport_t::noise,
            network::config::address{ "1.2.3.4:5" }, client,
            data_chunk{ 1, 2, 3, 4 }, 42, rejected
        };
    }

    // A worker of the name, with the payout script hash.
    static node::mining_pool::worker to_worker(
        const std::string& name="worker", const hash_digest& hash=null_hash)
    {
        return { name, hash };
    }

    // Register the rig and its worker with the worker's accepted share.
    registered enroll(const node::mining_pool::work& share={},
        const node::mining_pool::registration& rig=to_rig(),
        const node::mining_pool::worker& worker=to_worker())
    {
        std::promise<registered> promise{};
        node_.register_rig(rig, worker, share,
            [&](const code& ec, database::rig_id link,
                database::worker_id first) NOEXCEPT
            {
                promise.set_value({ ec, link, first });
            });

        return promise.get_future().get();
    }

    // Register a worker of the rig with its accepted share.
    joined join(database::rig_id rig,
        const node::mining_pool::worker& worker,
        const node::mining_pool::work& share={})
    {
        std::promise<joined> promise{};
        node_.register_worker(rig, worker, share,
            [&](const code& ec, database::worker_id link) NOEXCEPT
            {
                promise.set_value({ ec, link });
            });

        return promise.get_future().get();
    }

    // Deregister the rigs, returning once the pool has done so.
    void drop(const database::rig_ids& rigs)
    {
        node_.deregister_rigs(rigs, network::error::channel_stopped);
        held();
    }

    // Credit a share to the worker, returning once the pool has done so.
    void credit(database::worker_id worker,
        const node::mining_pool::work& share={})
    {
        node_.credit_share(worker, share);
        held();
    }

    // Count a rejected share of the worker, returning once the pool has.
    void reject(database::rig_id rig, database::worker_id worker)
    {
        node_.reject_share(rig, worker, node::mining_pool::rejection::stale);
        held();
    }

    // Count a rejected share of an unregistered worker, returning once the
    // pool has.
    void reject(database::rig_id rig)
    {
        node_.reject_share(rig);
        held();
    }

    // Credit a share to the worker, with the code of its submission.
    code submitted(database::worker_id worker,
        const node::mining_pool::work& share)
    {
        std::promise<code> promise{};
        node_.credit_share(worker, share, [&](const code& ec) NOEXCEPT
        {
            promise.set_value(ec);
        });

        return promise.get_future().get();
    }

    // Credit a share of a block to the worker, with its link once found.
    uint64_t find(database::worker_id worker,
        const node::mining_pool::work& share)
    {
        constexpr auto mask = bit_right<uint64_t>(events::block_found);
        const auto interest = emplace_shared<network::logger::interest>(
            log_, mask, network::logger::topic::events);

        // The handler holds the interest, released with the subscription.
        const auto found = std::make_shared<std::promise<uint64_t>>();
        log_.subscribe_events(interest, [keep = interest, found](
            const code& ec, uint8_t, const auto& value, const auto&) NOEXCEPT
        {
            found->set_value(ec ? max_uint64 : to_link(value));
            return false;
        });

        node_.credit_share(worker, share);
        return found->get_future().get();
    }

    // Mainnet block 1.
    static const chain::block& block1()
    {
        return p2p_compact_setup_fixture::block1();
    }

    // A share of the block under the header, as the miner's block.
    static node::mining_pool::work mined(const chain::header& header)
    {
        using pool = node::mining_pool;
        return
        {
            header.bits(), 0, true, false,
            std::make_shared<const pool::solution>(pool::solution
            {
                std::make_shared<const chain::header>(header),
                std::make_shared<const chain::view::block>(
                    block1().to_data(true), true),
                {}, {}
            })
        };
    }

    // A share of block 1, as the miner's block.
    static node::mining_pool::work mined()
    {
        return mined(block1().header());
    }

    // A share of block 1, as its coinbase on a template of no other txs.
    static node::mining_pool::work pooled()
    {
        using pool = node::mining_pool;
        const auto& coinbase = *block1().transactions_ptr()->front();
        return
        {
            block1().header().bits(), 0, false, false,
            std::make_shared<const pool::solution>(pool::solution
            {
                std::make_shared<const chain::header>(block1().header()),
                {}, std::make_shared<const node::block_template>(),
                coinbase.to_data(true)
            })
        };
    }

    // The link of block 1, terminal if it is not archived.
    database::header_link::integer archived()
    {
        return query_.to_header(block1().hash()).value;
    }

    // The totals of the pool.
    tallies tallied()
    {
        std::promise<tallies> promise{};
        node_.get_tally([&](const code& ec,
            const node::mining_pool::tally& value) NOEXCEPT
        {
            promise.set_value({ ec, value });
        });

        return promise.get_future().get();
    }

    // Record the pool events fired until heard.
    void listen()
    {
        constexpr auto mask =
            bit_right<uint64_t>(events::rig_registered) |
            bit_right<uint64_t>(events::rig_deregistered) |
            bit_right<uint64_t>(events::share_accepted) |
            bit_right<uint64_t>(events::share_rejected) |
            bit_right<uint64_t>(events::block_found) |
            bit_right<uint64_t>(events::unknown);

        const auto interest = emplace_shared<network::logger::interest>(
            log_, mask, network::logger::topic::events);

        // The handler holds the interest, released with the subscription.
        log_.subscribe_events(interest, [keep = interest, state = heard_](
            const code& ec, uint8_t event_, const auto& value,
            const auto&) NOEXCEPT
        {
            if (ec || event_ == events::unknown)
            {
                state->done.set_value(!ec);
                return false;
            }

            state->events.emplace_back(event_, to_link(value));
            return true;
        });
    }

    // Notify of a settled block, returning once rigs are compacted.
    void compact()
    {
        constexpr auto mask = bit_right<uint64_t>(events::rig_compaction_usecs);
        const auto interest = emplace_shared<network::logger::interest>(
            log_, mask, network::logger::topic::events);

        const auto done = emplace_shared<std::promise<bool>>();
        log_.subscribe_events(interest, [keep = interest, done](
            const code& ec, uint8_t, const auto&, const auto&) NOEXCEPT
        {
            done->set_value(!ec);
            return false;
        });

        node_.notify(node::error::success,
            node::chases::block_settled{ node::header_t{ 0 } });
        done->get_future().get();
    }

    // Notify of a settled block, returning once the pool has handled it.
    void settle()
    {
        node_.notify(node::error::success,
            node::chases::block_settled{ node::header_t{ 0 } });

        // The node has notified the pool once its next subscription is made.
        subscribe();
        tallied();
    }

    // The pool events fired since listening, once the pool has settled.
    pool_events heard()
    {
        held();
        log_.fire(events::unknown);
        return heard_->done.get_future().get() ? heard_->events :
            pool_events{};
    }

    database::table::share::record share(const database::share_link& link)
    {
        database::table::share::record out{};
        query_.rig.get_share(out, link);
        return out;
    }

    database::table::rig::record rig(database::rig_id rid)
    {
        database::table::rig::record out{};
        query_.rig.get_rig(out, query_.rig.to_rig(rid));
        return out;
    }

    database::table::worker::record worker(database::worker_id wid)
    {
        database::table::worker::record out{};
        query_.rig.get_worker(out, query_.rig.to_worker(wid));
        return out;
    }

    // The row of the rig, terminal if none.
    database::rig_link at(database::rig_id rid)
    {
        return query_.rig.to_rig(rid);
    }

    // The shares of the worker, newest first.
    database::share_links shares(database::worker_id wid)
    {
        database::share_links out{};
        auto link = system::possible_narrow_cast<
            database::share_link::integer>(query_.share_records());

        while (is_nonzero(link--))
            if (share(link).wid == wid)
                out.push_back(link);

        return out;
    }

    // The newest share of the worker, terminal if none.
    database::share_link newest(database::worker_id wid)
    {
        const auto links = shares(wid);
        return links.empty() ? database::share_link{} :
            database::share_link{ links.front() };
    }

    // The workers of the rig, newest first.
    worker_ids workers(database::rig_id rid)
    {
        worker_ids out{};
        auto link = system::possible_narrow_cast<
            database::worker_link::integer>(query_.worker_records());

        while (is_nonzero(link--))
        {
            database::table::worker::record row{};
            if (query_.rig.get_worker(row, link) && row.rid == rid)
                out.push_back(query_.rig.get_worker_id(link));
        }

        return out;
    }

    // The name of the worker, without padding.
    std::string name(database::worker_id link)
    {
        const auto row = worker(link);
        const auto end = std::find(row.name.begin(), row.name.end(), '\0');
        return { row.name.begin(), end };
    }

private:
    struct recorder
    {
        std::promise<bool> done{};
        pool_events events{};
    };

    std::shared_ptr<recorder> heard_{ std::make_shared<recorder>() };
};

// A store of the genesis block alone, so mainnet block 1 is its next block.
struct chaser_template_genesis_setup_fixture
  : chaser_template_setup_fixture
{
    inline chaser_template_genesis_setup_fixture()
      : chaser_template_setup_fixture(zero, {})
    {
    }
};

// Rig tables keep the newest two shares.
struct chaser_template_trim_setup_fixture
  : chaser_template_setup_fixture
{
    inline chaser_template_trim_setup_fixture()
      : chaser_template_setup_fixture(zero, stored_parent, 2)
    {
    }
};

// Rig tables are compacted every second block.
struct chaser_template_interval_setup_fixture
  : chaser_template_setup_fixture
{
    inline chaser_template_interval_setup_fixture()
      : chaser_template_setup_fixture(zero, stored_parent, max_uint32, 2)
    {
    }
};

// Rig tables are never compacted.
struct chaser_template_uncompacted_setup_fixture
  : chaser_template_setup_fixture
{
    inline chaser_template_uncompacted_setup_fixture()
      : chaser_template_setup_fixture(zero, stored_parent, max_uint32, 0)
    {
    }
};

// A template is replaced only by fees of more than a thousand over its own.
struct chaser_template_increase_setup_fixture
  : chaser_template_setup_fixture
{
    inline chaser_template_increase_setup_fixture()
      : chaser_template_setup_fixture(1'000)
    {
    }
};

// A block holds one tx of a single input and output (weight 244).
struct chaser_template_drain_setup_fixture
  : chaser_template_setup_fixture
{
    inline chaser_template_drain_setup_fixture()
      : chaser_template_setup_fixture(zero, stored_parent, max_uint32, 1,
          3'999'368)
    {
    }
};

BC_FIXTURE_TEST_SUITE(chaser_template_tests, chaser_template_setup_fixture)

BC_AUTO_TEST_CASE(chaser_template__get_template__started__empty)
{
    const auto [ec, height, links] = get_template();
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE(links.empty());
}

BC_AUTO_TEST_CASE(chaser_template__get_template__request__template_event_at_next_height)
{
    BC_REQUIRE_EQUAL(announced(), 2u);
}

BC_AUTO_TEST_CASE(chaser_template__get_template__single__templated_at_next_height)
{
    const auto tx = spend(parent_value);
    const auto ec = submit(package({ tx }));
    const auto [built, height, links] = get_template();
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE_EQUAL(built, node::error::success);
    BC_REQUIRE_EQUAL(height, 2u);
    BC_REQUIRE(links == database::tx_links{ link(tx) });
}

BC_AUTO_TEST_CASE(chaser_template__get_template__parent_and_child__parent_first)
{
    const auto first = spend(parent_value);
    const auto second = spend(first->hash(false), parent_value);
    const auto ec = submit(package({ first, second }));
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE(requested() == database::tx_links({ link(first), link(second) }));
}

BC_AUTO_TEST_CASE(chaser_template__get_template__separate_packages__both_templated)
{
    const auto first = spend(parent_value);
    const auto second = spend(first->hash(false), parent_value);
    const auto first_ec = submit(package({ first }));
    const auto second_ec = submit(package({ second }));
    BC_REQUIRE_EQUAL(first_ec, node::error::success);
    BC_REQUIRE_EQUAL(second_ec, node::error::success);
    BC_REQUIRE(requested() == database::tx_links({ link(first), link(second) }));
}

BC_AUTO_TEST_CASE(chaser_template__get_template__conflict__higher_fee_only)
{
    const auto first = spend(parent_value);
    const auto second = spend(sub1(parent_value));
    const auto first_ec = submit(package({ first }));
    const auto second_ec = submit(package({ second }));
    BC_REQUIRE_EQUAL(first_ec, node::error::success);
    BC_REQUIRE_EQUAL(second_ec, node::error::success);
    BC_REQUIRE(requested() == database::tx_links{ link(second) });
}

BC_AUTO_TEST_CASE(chaser_template__get_template__child_of_losing_rival__rival_only)
{
    const auto first = spend(parent_value);
    const auto child = spend(first->hash(false), parent_value);
    const auto second = spend(sub1(parent_value));
    const auto first_ec = submit(package({ first, child }));
    const auto second_ec = submit(package({ second }));
    BC_REQUIRE_EQUAL(first_ec, node::error::success);
    BC_REQUIRE_EQUAL(second_ec, node::error::success);
    BC_REQUIRE(requested() == database::tx_links{ link(second) });
}

BC_AUTO_TEST_CASE(chaser_template__get_template__first__sequence_one)
{
    BC_REQUIRE_EQUAL(node_.template_generation(), 0u);
    BC_REQUIRE_EQUAL(held()->sequence, 1u);
    BC_REQUIRE_EQUAL(node_.template_generation(), 1u);
}

BC_AUTO_TEST_CASE(chaser_template__get_template__first__time_held_set)
{
    const auto first = held();
    BC_REQUIRE(first);
    BC_REQUIRE(!is_zero(first->time_held));
}

BC_AUTO_TEST_CASE(chaser_template__get_template__pool_unchanged__same_template)
{
    const auto first = held();
    BC_REQUIRE(held() == first);
}

BC_AUTO_TEST_CASE(chaser_template__get_template__fee_pooled__replaced_with_fees)
{
    const auto first = held();
    const auto ec = submit(package({ spend(parent_value - 500u) }));
    const auto second = held();
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE_EQUAL(first->fees, 0u);
    BC_REQUIRE_EQUAL(second->sequence, 2u);
    BC_REQUIRE_EQUAL(second->fees, 500u);
}

BC_AUTO_TEST_CASE(chaser_template__get_template__empty__null_commitment_no_branch)
{
    const auto empty = held();
    BC_REQUIRE(empty->branch.empty());
    BC_REQUIRE_EQUAL(empty->commitment, sha256::double_hash(null_hash, null_hash));
}

BC_AUTO_TEST_CASE(chaser_template__get_template__single__branch_of_txid)
{
    const auto tx = spend(parent_value);
    const auto ec = submit(package({ tx }));
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE(held()->branch == hashes{ tx->hash(false) });
}

BC_AUTO_TEST_CASE(chaser_template__get_template__reduced__links_and_fees_without_details)
{
    const auto first = spend(parent_value - 300u);
    const auto second = spend(first->hash(false), parent_value - 800u);
    const auto ec = submit(package({ first, second }));
    const auto reduced = held();
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE_EQUAL(reduced->links.size(), 2u);
    BC_REQUIRE_EQUAL(reduced->fees, 800u);
    BC_REQUIRE(!reduced->detailed);
    BC_REQUIRE(reduced->txs.empty());
}

BC_AUTO_TEST_CASE(chaser_template__get_template__detailed__child_depends_on_parent)
{
    const auto first = spend(parent_value - 300u);
    const auto second = spend(first->hash(false), parent_value - 800u);
    const auto ec = submit(package({ first, second }));
    const auto detailed = held(true);
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE(detailed->detailed);
    BC_REQUIRE_EQUAL(detailed->txs.size(), 2u);
    BC_REQUIRE_EQUAL(detailed->txs.front().fee, 300u);
    BC_REQUIRE(detailed->txs.back().parents == std::vector<size_t>{ 0u });
}

BC_AUTO_TEST_CASE(chaser_template__get_template__reduced_after_detailed__same_template)
{
    const auto detailed = held(true);
    BC_REQUIRE(detailed->detailed);
    BC_REQUIRE(held() == detailed);
}

BC_AUTO_TEST_CASE(chaser_template__get_template__detailed_after_reduced__replaced_with_details)
{
    const auto reduced = held();
    const auto detailed = held(true);
    BC_REQUIRE(!reduced->detailed);
    BC_REQUIRE(detailed->detailed);
    BC_REQUIRE_EQUAL(detailed->sequence, 2u);
}

BC_FIXTURE_TEST_CASE(chaser_template__get_template__fees_at_increase__not_replaced, chaser_template_increase_setup_fixture)
{
    const auto first = held();
    const auto ec = submit(package({ spend(parent_value - 1'000u) }));
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE(held() == first);
}

BC_FIXTURE_TEST_CASE(chaser_template__get_template__fees_over_increase__replaced, chaser_template_increase_setup_fixture)
{
    const auto first = held();
    const auto ec = submit(package({ spend(parent_value - 1'001u) }));
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE_EQUAL(held()->sequence, 2u);
}

// get_successor

BC_AUTO_TEST_CASE(chaser_template__get_successor__empty_pool__null)
{
    const auto current = held();
    BC_REQUIRE(!successor(current->sequence, 3));
}

BC_AUTO_TEST_CASE(chaser_template__get_successor__template_height__null)
{
    const auto current = held();
    BC_REQUIRE(!successor(current->sequence, 2));
}

BC_AUTO_TEST_CASE(chaser_template__get_successor__other_sequence__null)
{
    const auto tx = spend(parent_value);
    const auto ec = submit(package({ tx }));
    const auto current = held();
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE(!successor(add1(current->sequence), 3));
}

BC_AUTO_TEST_CASE(chaser_template__get_successor__one_block__null)
{
    const auto first = spend(parent_value);
    const auto second = spend(first->hash(false), parent_value);
    const auto ec = submit(package({ first, second }));
    const auto current = held();
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE_EQUAL(current->links.size(), 2u);
    BC_REQUIRE(!successor(current->sequence, 3));
}

BC_FIXTURE_TEST_CASE(chaser_template__get_successor__chain_over_blocks__drained_in_order, chaser_template_drain_setup_fixture)
{
    const auto first = spend(parent_value - 300u);
    const auto second = spend(first->hash(false), parent_value - 800u);
    const auto first_ec = submit(package({ first }));
    const auto second_ec = submit(package({ second }));
    const auto current = held();
    const auto next = successor(current->sequence, 3);
    const auto last = successor(current->sequence, 4);
    BC_REQUIRE_EQUAL(first_ec, node::error::success);
    BC_REQUIRE_EQUAL(second_ec, node::error::success);
    BC_REQUIRE(current->links == database::tx_links{ link(first) });
    BC_REQUIRE(next->links == database::tx_links{ link(second) });
    BC_REQUIRE_EQUAL(next->fees, 500u);
    BC_REQUIRE(!last);
}

BC_FIXTURE_TEST_CASE(chaser_template__get_successor__beyond_next__drained_to_height, chaser_template_drain_setup_fixture)
{
    const auto first = spend(parent_value - 300u);
    const auto second = spend(first->hash(false), parent_value - 800u);
    const auto third = spend(second->hash(false), parent_value - 1'000u);
    const auto first_ec = submit(package({ first }));
    const auto second_ec = submit(package({ second }));
    const auto third_ec = submit(package({ third }));
    const auto current = held();
    const auto last = successor(current->sequence, 4);
    const auto next = successor(current->sequence, 3);
    BC_REQUIRE_EQUAL(first_ec, node::error::success);
    BC_REQUIRE_EQUAL(second_ec, node::error::success);
    BC_REQUIRE_EQUAL(third_ec, node::error::success);
    BC_REQUIRE(next->links == database::tx_links{ link(second) });
    BC_REQUIRE(last->links == database::tx_links{ link(third) });
}

// mining pool

BC_AUTO_TEST_CASE(chaser_template__register_rig__first__rig_row_written)
{
    const auto [ec, link, first] = enroll();
    const auto row = rig(link);
    BC_REQUIRE(!ec);
    BC_REQUIRE_EQUAL(link, 0u);
    BC_REQUIRE_EQUAL(first, 0u);
    BC_REQUIRE_EQUAL(query_.rig_records(), 1u);
    BC_REQUIRE(query_.rig.is_written_rig(at(link)));
    BC_REQUIRE(query_.rig.is_active_rig(at(link)));
    BC_REQUIRE(row.service_ == database::table::rig::service::stratum_v2);
    BC_REQUIRE(row.transport_ == database::table::rig::transport::noise);
    BC_REQUIRE_EQUAL(row.extranonce_size, 4u);
    BC_REQUIRE_EQUAL(row.extranonce.at(0), 1u);
    BC_REQUIRE_EQUAL(row.extranonce.at(3), 4u);
    BC_REQUIRE_EQUAL(std::string(row.client.begin(), std::next(row.client.begin(), 6)), "client");
    BC_REQUIRE_EQUAL(row.port, 5u);
    BC_REQUIRE_EQUAL(row.connected, 42u);
    BC_REQUIRE_EQUAL(row.rejected, 0u);
}

BC_AUTO_TEST_CASE(chaser_template__register_rig__first__worker_row_of_rig)
{
    const auto [ec, link, first] = enroll({}, to_rig(), to_worker("name", one_hash));
    const auto row = worker(first);
    BC_REQUIRE(!ec);
    BC_REQUIRE_EQUAL(query_.rig.to_worker(first), 0u);
    BC_REQUIRE_EQUAL(row.rid, link);
    BC_REQUIRE_EQUAL(row.payout, one_hash);
    BC_REQUIRE_EQUAL(name(first), "name");
}

BC_AUTO_TEST_CASE(chaser_template__register_rig__first__share_row_of_worker)
{
    const auto first = std::get<2>(enroll({ 0x1d00ffff, 3, false, true }));
    const auto head = newest(first);
    const auto row = share(head);
    BC_REQUIRE(!head.is_terminal());
    BC_REQUIRE_EQUAL(query_.share_records(), 1u);
    BC_REQUIRE_EQUAL(row.wid, first);
    BC_REQUIRE_EQUAL(row.target, 0x1d00ffffu);
    BC_REQUIRE_EQUAL(row.header_fk, 3u);
    BC_REQUIRE_EQUAL(row.outcome_, database::table::share::pool_paid);
    BC_REQUIRE_NE(row.time, 0u);
}

BC_AUTO_TEST_CASE(chaser_template__register_rig__two__sequential_ids)
{
    const auto first = std::get<1>(enroll());
    const auto second = std::get<1>(enroll());
    BC_REQUIRE_EQUAL(first, 0u);
    BC_REQUIRE_EQUAL(second, 1u);
    BC_REQUIRE_EQUAL(query_.worker_records(), 2u);
}

BC_AUTO_TEST_CASE(chaser_template__register_rig__long_client__truncated_to_row)
{
    const auto link = std::get<1>(enroll({}, to_rig(std::string(200, 'x'))));
    const auto row = rig(link);
    BC_REQUIRE_EQUAL(std::string(row.client.begin(), row.client.end()), std::string(row.client.size(), 'x'));
}

BC_AUTO_TEST_CASE(chaser_template__register_rig__rejected_before__seeds_rig_rejected)
{
    const auto link = std::get<1>(enroll({}, to_rig("client", 3)));
    BC_REQUIRE_EQUAL(query_.rig.get_rejected(at(link)), 3u);
}

BC_AUTO_TEST_CASE(chaser_template__register_rig__stopped__service_stopped)
{
    node_.close();
    const auto [ec, link, first] = enroll();
    BC_REQUIRE_EQUAL(ec, network::error::service_stopped);
    BC_REQUIRE_EQUAL(link, 0u);
    BC_REQUIRE_EQUAL(first, 0u);
    BC_REQUIRE_EQUAL(query_.rig_records(), 0u);
}

BC_AUTO_TEST_CASE(chaser_template__register_worker__second__both_workers_of_rig)
{
    const auto link = std::get<1>(enroll({}, to_rig(), to_worker("first")));
    const auto [ec, second] = join(link, to_worker("second", one_hash), { 7, 0, false, false });
    const auto ids = workers(link);
    BC_REQUIRE(!ec);
    BC_REQUIRE_EQUAL(second, 1u);
    BC_REQUIRE((ids == worker_ids{ second, 0 }));
    BC_REQUIRE_EQUAL(name(ids.front()), "second");
    BC_REQUIRE_EQUAL(name(ids.back()), "first");
    BC_REQUIRE_EQUAL(worker(second).payout, one_hash);
    BC_REQUIRE_EQUAL(share(newest(second)).target, 7u);
    BC_REQUIRE_EQUAL(query_.rig_records(), 1u);
}

BC_AUTO_TEST_CASE(chaser_template__register_worker__stopped__service_stopped)
{
    const auto link = std::get<1>(enroll());
    node_.close();
    const auto [ec, second] = join(link, to_worker("second"));
    BC_REQUIRE_EQUAL(ec, network::error::service_stopped);
    BC_REQUIRE_EQUAL(second, 0u);
    BC_REQUIRE_EQUAL(query_.worker_records(), 1u);
}

BC_AUTO_TEST_CASE(chaser_template__get_template__held__parent_is_link_of_previous)
{
    const auto first = held();
    BC_REQUIRE(!first->parent.is_terminal());
    BC_REQUIRE_EQUAL(first->parent.value, query_.to_header(first->previous).value);
}

BC_AUTO_TEST_CASE(chaser_template__credit_share__accepted__share_row_of_worker)
{
    const auto [ec, link, first] = enroll();
    credit(first, { 0x1d00ffff, 3, false, true });
    const auto head = newest(first);
    const auto row = share(head);
    BC_REQUIRE_EQUAL(query_.share_records(), 2u);
    BC_REQUIRE_EQUAL(row.wid, first);
    BC_REQUIRE_EQUAL(row.target, 0x1d00ffffu);
    BC_REQUIRE_EQUAL(row.header_fk, 3u);
    BC_REQUIRE_EQUAL(row.outcome_, database::table::share::pool_paid);
    BC_REQUIRE_NE(row.time, 0u);
    BC_REQUIRE_EQUAL(query_.rig.get_rejected(at(link)), 0u);
}

BC_AUTO_TEST_CASE(chaser_template__credit_share__miner_built__outcome_bit)
{
    const auto first = std::get<2>(enroll());
    credit(first, { 1, 0, true, false });
    BC_REQUIRE_EQUAL(share(newest(first)).outcome_, database::table::share::miner_built);
}

BC_AUTO_TEST_CASE(chaser_template__credit_share__two__three_of_worker)
{
    const auto first = std::get<2>(enroll({ 1, 0, false, false }));
    credit(first, { 2, 0, false, false });
    credit(first, { 3, 0, false, false });
    const auto links = shares(first);
    BC_REQUIRE_EQUAL(links.size(), 3u);
    BC_REQUIRE_EQUAL(share(links.front()).target, 3u);
    BC_REQUIRE_EQUAL(share(links.back()).target, 1u);
}

BC_AUTO_TEST_CASE(chaser_template__credit_share__stopped__no_row)
{
    const auto first = std::get<2>(enroll());
    node_.close();
    node_.credit_share(first, {});
    BC_REQUIRE_EQUAL(query_.share_records(), 1u);
}

BC_AUTO_TEST_CASE(chaser_template__reject_share__worker_and_unregistered__counted_against_rig_without_row)
{
    const auto [ec, link, first] = enroll({}, to_rig("client", 1));
    reject(link, first);
    reject(link);
    BC_REQUIRE_EQUAL(query_.rig.get_rejected(at(link)), 3u);
    BC_REQUIRE_EQUAL(query_.share_records(), 1u);
}

BC_AUTO_TEST_CASE(chaser_template__deregister_rigs__registered__inactive)
{
    const auto link = std::get<1>(enroll());
    drop({ link });
    BC_REQUIRE(query_.rig.is_written_rig(at(link)));
    BC_REQUIRE(!query_.rig.is_active_rig(at(link)));
}

BC_AUTO_TEST_CASE(chaser_template__compact__no_rig_active__rows_dropped)
{
    const auto link = std::get<1>(enroll());
    drop({ link });
    compact();
    BC_REQUIRE_EQUAL(query_.rig_records(), 0u);
    BC_REQUIRE_EQUAL(query_.worker_records(), 0u);
    BC_REQUIRE_EQUAL(query_.share_records(), 0u);
    BC_REQUIRE(at(link).is_terminal());
}

BC_AUTO_TEST_CASE(chaser_template__compact__inactive_above_active__active_kept)
{
    const auto first = std::get<1>(enroll());
    const auto second = std::get<1>(enroll());
    drop({ second });
    compact();
    BC_REQUIRE_EQUAL(query_.rig_records(), 1u);
    BC_REQUIRE_EQUAL(query_.share_records(), 1u);
    BC_REQUIRE(query_.rig.is_active_rig(at(first)));
    BC_REQUIRE(at(second).is_terminal());
}

BC_AUTO_TEST_CASE(chaser_template__compact__inactive_below_active__active_moved_id_kept)
{
    const auto first = std::get<1>(enroll());
    const auto second = std::get<1>(enroll());
    drop({ first });
    compact();
    BC_REQUIRE_EQUAL(query_.rig_records(), 1u);
    BC_REQUIRE_EQUAL(query_.share_records(), 1u);
    BC_REQUIRE(at(first).is_terminal());
    BC_REQUIRE_EQUAL(at(second), 0u);
    BC_REQUIRE(query_.rig.is_active_rig(at(second)));
}

BC_FIXTURE_TEST_CASE(chaser_template__compact__shares_above_maximum__newest_kept, chaser_template_trim_setup_fixture)
{
    const auto first = std::get<2>(enroll({ 1, 0, false, false }));
    credit(first, { 2, 0, false, false });
    credit(first, { 3, 0, false, false });
    settle();
    const auto links = shares(first);
    BC_REQUIRE_EQUAL(links.size(), 2u);
    BC_REQUIRE_EQUAL(share(links.front()).target, 3u);
    BC_REQUIRE_EQUAL(share(links.back()).target, 2u);
}

BC_FIXTURE_TEST_CASE(chaser_template__compact__first_block_of_interval__rows_kept, chaser_template_interval_setup_fixture)
{
    const auto link = std::get<1>(enroll());
    drop({ link });
    settle();
    BC_REQUIRE_EQUAL(query_.rig_records(), 1u);
    BC_REQUIRE_EQUAL(query_.share_records(), 1u);
}

BC_FIXTURE_TEST_CASE(chaser_template__compact__last_block_of_interval__rows_dropped, chaser_template_interval_setup_fixture)
{
    const auto link = std::get<1>(enroll());
    drop({ link });
    settle();
    settle();
    BC_REQUIRE_EQUAL(query_.rig_records(), 0u);
    BC_REQUIRE_EQUAL(query_.share_records(), 0u);
}

BC_FIXTURE_TEST_CASE(chaser_template__compact__zero_interval__rows_kept, chaser_template_uncompacted_setup_fixture)
{
    const auto link = std::get<1>(enroll());
    drop({ link });
    settle();
    BC_REQUIRE_EQUAL(query_.rig_records(), 1u);
    BC_REQUIRE_EQUAL(query_.share_records(), 1u);
}

BC_AUTO_TEST_CASE(chaser_template__demand_template__settled__template_built)
{
    node_.demand_template(true);
    node_.notify(node::error::success, node::chases::block_settled{ node::header_t{ 0 } });
    node::chases::template_ event{};
    const auto built = await(event);
    BC_REQUIRE(built);
    BC_REQUIRE_EQUAL(event.height, 2u);
}

BC_AUTO_TEST_CASE(chaser_template__block_settled__not_demanded__pool_compaction_requested)
{
    settle();
    BC_REQUIRE_EQUAL(node_.compactions(), 1u);
}

BC_AUTO_TEST_CASE(chaser_template__block_settled__demanded__pool_compaction_requested_once_built)
{
    node_.demand_template(true);
    node_.notify(node::error::success, node::chases::block_settled{ node::header_t{ 0 } });
    node::chases::template_ event{};
    const auto built = await(event);
    tallied();
    BC_REQUIRE(built);
    BC_REQUIRE_EQUAL(node_.compactions(), 1u);
}

BC_AUTO_TEST_CASE(chaser_template__organized__not_settled__pool_compaction_not_requested)
{
    node_.notify(node::error::success, node::chases::organized{ node::header_t{ 0 } });
    subscribe();
    tallied();
    BC_REQUIRE_EQUAL(node_.compactions(), 0u);
}

BC_AUTO_TEST_CASE(chaser_template__organized__not_settled__rig_rows_kept)
{
    const auto link = std::get<1>(enroll());
    drop({ link });
    node_.notify(node::error::success, node::chases::organized{ node::header_t{ 0 } });
    subscribe();
    tallied();
    BC_REQUIRE_EQUAL(query_.rig_records(), 1u);
}

BC_AUTO_TEST_CASE(chaser_template__deregister_rigs__many__all_inactive)
{
    const auto first = std::get<1>(enroll());
    const auto second = std::get<1>(enroll());
    const auto third = std::get<1>(enroll());
    drop({ first, third });
    BC_REQUIRE(!query_.rig.is_active_rig(at(first)));
    BC_REQUIRE(query_.rig.is_active_rig(at(second)));
    BC_REQUIRE(!query_.rig.is_active_rig(at(third)));
}

BC_AUTO_TEST_CASE(chaser_template__register_rig__listening__rig_registered_and_share_accepted)
{
    listen();
    const auto [ec, link, first] = enroll();
    const auto fired = heard();
    const auto head = newest(first);
    BC_REQUIRE((fired == pool_events{ { events::rig_registered, link }, { events::share_accepted, head.value } }));
}

BC_AUTO_TEST_CASE(chaser_template__register_worker__listening__share_accepted_only)
{
    const auto link = std::get<1>(enroll());
    listen();
    const auto second = join(link, to_worker("second")).second;
    const auto fired = heard();
    const auto head = newest(second);
    BC_REQUIRE((fired == pool_events{ { events::share_accepted, head.value } }));
}

BC_AUTO_TEST_CASE(chaser_template__credit_share__listening__share_accepted_only)
{
    const auto first = std::get<2>(enroll());
    listen();
    credit(first);
    const auto fired = heard();
    const auto head = newest(first);
    BC_REQUIRE((fired == pool_events{ { events::share_accepted, head.value } }));
}

BC_AUTO_TEST_CASE(chaser_template__reject_share__listening__share_rejected_of_rig)
{
    const auto [ec, link, first] = enroll();
    listen();
    reject(link, first);
    const auto fired = heard();
    BC_REQUIRE((fired == pool_events{ { events::share_rejected, link } }));
}

BC_AUTO_TEST_CASE(chaser_template__reject_share__unregistered_listening__none)
{
    const auto link = std::get<1>(enroll());
    listen();
    reject(link);
    const auto fired = heard();
    BC_REQUIRE(fired.empty());
}

BC_AUTO_TEST_CASE(chaser_template__deregister_rigs__two__rig_deregistered_each)
{
    const auto first = std::get<1>(enroll());
    const auto second = std::get<1>(enroll());
    listen();
    drop({ first, second });
    const auto fired = heard();
    BC_REQUIRE((fired == pool_events{ { events::rig_deregistered, first }, { events::rig_deregistered, second } }));
}

BC_AUTO_TEST_CASE(chaser_template__get_tally__no_rigs__zero)
{
    const auto [ec, tally] = tallied();
    BC_REQUIRE(!ec);
    BC_REQUIRE_EQUAL(tally.rigs, 0u);
    BC_REQUIRE_EQUAL(tally.accepted, 0u);
    BC_REQUIRE_EQUAL(tally.rejected, 0u);
    BC_REQUIRE_EQUAL(tally.blocks, 0u);
    BC_REQUIRE(tally.work == 0u);
}

BC_AUTO_TEST_CASE(chaser_template__get_tally__registered_and_deregistered__active_rigs)
{
    const auto first = std::get<1>(enroll());
    enroll();
    enroll();
    drop({ first });
    BC_REQUIRE_EQUAL(tallied().second.rigs, 2u);
}

BC_AUTO_TEST_CASE(chaser_template__get_tally__accepted_shares__count_and_work_of_targets)
{
    const auto first = std::get<2>(enroll({ 0x1d00ffff, 0, false, false }));
    credit(first, { 0x1c00ffff, 0, false, false });
    const auto tally = tallied().second;
    BC_REQUIRE_EQUAL(tally.accepted, 2u);
    BC_REQUIRE(tally.work == chain::header::proof(0x1d00ffff) + chain::header::proof(0x1c00ffff));
    BC_REQUIRE_EQUAL(tally.rejected, 0u);
    BC_REQUIRE_EQUAL(tally.blocks, 0u);
}

BC_AUTO_TEST_CASE(chaser_template__get_tally__rejected_shares__counted_with_those_before)
{
    const auto link = std::get<1>(enroll({ 0x1d00ffff, 0, false, false }, to_rig("client", 2)));
    reject(link);
    const auto tally = tallied().second;
    BC_REQUIRE_EQUAL(tally.rejected, 3u);
    BC_REQUIRE_EQUAL(tally.accepted, 1u);
    BC_REQUIRE(tally.work == chain::header::proof(0x1d00ffff));
}

BC_AUTO_TEST_CASE(chaser_template__get_tally__deregistered_rig__totals_kept)
{
    const auto link = std::get<1>(enroll({ 0x1d00ffff, 0, false, false }));
    drop({ link });
    const auto tally = tallied().second;
    BC_REQUIRE_EQUAL(tally.rigs, 0u);
    BC_REQUIRE_EQUAL(tally.accepted, 1u);
}

BC_AUTO_TEST_CASE(chaser_template__get_tally__stopped__service_stopped)
{
    node_.close();
    BC_REQUIRE_EQUAL(tallied().first, network::error::service_stopped);
}

BC_AUTO_TEST_SUITE_END()

BC_FIXTURE_TEST_SUITE(chaser_template_block_tests, chaser_template_genesis_setup_fixture)

BC_AUTO_TEST_CASE(chaser_template__register_rig__miner_block__block_row_of_archived_block)
{
    const auto [ec, rig, worker] = enroll(mined());
    const auto row = share(newest(worker));
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE(query_.is_associated(query_.to_header(block1().hash())));
    BC_REQUIRE_EQUAL(row.header_fk, archived());
    BC_REQUIRE_EQUAL(row.outcome_, database::table::share::block | database::table::share::miner_built);
}

BC_AUTO_TEST_CASE(chaser_template__register_rig__built_block__block_row_of_archived_block)
{
    const auto [ec, rig, worker] = enroll(pooled());
    const auto row = share(newest(worker));
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE(query_.is_associated(query_.to_header(block1().hash())));
    BC_REQUIRE_EQUAL(row.header_fk, archived());
    BC_REQUIRE_EQUAL(row.outcome_, database::table::share::block);
}

BC_AUTO_TEST_CASE(chaser_template__register_rig__miner_block_of_other_header__code_without_rows)
{
    const auto ec = std::get<0>(enroll(mined(parent_block().header())));
    BC_REQUIRE(ec);
    BC_REQUIRE_EQUAL(query_.rig_records(), 0u);
    BC_REQUIRE_EQUAL(query_.share_records(), 0u);
}

BC_AUTO_TEST_CASE(chaser_template__register_worker__miner_block__block_row_of_archived_block)
{
    const auto rig = std::get<1>(enroll());
    const auto [ec, worker] = join(rig, to_worker("second"), mined());
    const auto row = share(newest(worker));
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE_EQUAL(row.header_fk, archived());
    BC_REQUIRE_EQUAL(row.outcome_, database::table::share::block | database::table::share::miner_built);
}

BC_AUTO_TEST_CASE(chaser_template__register_worker__miner_block_of_other_header__code_without_worker)
{
    const auto rig = std::get<1>(enroll());
    const auto [ec, worker] = join(rig, to_worker("second"), mined(parent_block().header()));
    BC_REQUIRE(ec);
    BC_REQUIRE_EQUAL(worker, 0u);
    BC_REQUIRE_EQUAL(query_.worker_records(), 1u);
    BC_REQUIRE_EQUAL(query_.share_records(), 1u);
}

BC_AUTO_TEST_CASE(chaser_template__credit_share__miner_block__found_share_is_block_row)
{
    const auto worker = std::get<2>(enroll());
    const auto found = find(worker, mined());
    const auto head = newest(worker);
    const auto row = share(head);
    BC_REQUIRE_EQUAL(found, head.value);
    BC_REQUIRE_EQUAL(shares(worker).size(), 2u);
    BC_REQUIRE_EQUAL(row.header_fk, archived());
    BC_REQUIRE_EQUAL(row.outcome_, database::table::share::block | database::table::share::miner_built);
}

BC_AUTO_TEST_CASE(chaser_template__credit_share__handled_miner_block__success_and_block_row)
{
    const auto worker = std::get<2>(enroll());
    const auto ec = submitted(worker, mined());
    const auto row = share(newest(worker));
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE_EQUAL(row.header_fk, archived());
    BC_REQUIRE_EQUAL(row.outcome_, database::table::share::block | database::table::share::miner_built);
}

BC_AUTO_TEST_CASE(chaser_template__credit_share__handled_share__success_and_share_row)
{
    const auto worker = std::get<2>(enroll());
    const auto ec = submitted(worker, { 3, 0, false, true });
    const auto row = share(newest(worker));
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE_EQUAL(row.target, 3u);
    BC_REQUIRE_EQUAL(row.outcome_, database::table::share::pool_paid);
}

BC_AUTO_TEST_CASE(chaser_template__credit_share__handled_miner_block_of_other_header__code_without_row)
{
    const auto worker = std::get<2>(enroll());
    const auto ec = submitted(worker, mined(parent_block().header()));
    BC_REQUIRE(ec);
    BC_REQUIRE_EQUAL(query_.share_records(), 1u);
}

BC_AUTO_TEST_CASE(chaser_template__register_rig__miner_block_listening__registered_and_block_found)
{
    listen();
    const auto [ec, rig, worker] = enroll(mined());
    const auto fired = heard();
    const auto head = newest(worker);
    BC_REQUIRE((fired == pool_events{ { events::rig_registered, rig }, { events::block_found, head.value } }));
}

BC_AUTO_TEST_CASE(chaser_template__get_tally__miner_block__block_and_its_share_counted)
{
    enroll(mined());
    const auto tally = tallied().second;
    BC_REQUIRE_EQUAL(tally.blocks, 1u);
    BC_REQUIRE_EQUAL(tally.accepted, 1u);
    BC_REQUIRE(tally.work == chain::header::proof(block1().header().bits()));
}

BC_AUTO_TEST_SUITE_END()

BC_POP_WARNING()
