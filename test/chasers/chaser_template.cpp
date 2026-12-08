/**
 * Copyright (c) 2011-2026 libbitcoin developers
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
    using registered = std::tuple<code, database::rig_link, data_chunk>;
    using authorized = std::pair<code, database::worker_link>;
    using tallies = std::pair<code, node::mining_pool::tally>;
    using pool_event = std::pair<uint8_t, uint64_t>;
    using pool_events = std::vector<pool_event>;

    inline chaser_template_setup_fixture(uint64_t increase=zero)
      : p2p_setup_fixture(stored_parent, [=](configuration& config)
        {
            using deployment = chain::chain_state::deployment;
            config.network.enable_relay = true;
            config.node.currency_window_minutes = 0;
            config.node.pool.template_fee_increase = increase;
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

    // Register a rig of the client, with an extranonce of the size.
    registered enroll(size_t size=4, const std::string& client="client")
    {
        using pool = node::mining_pool;
        std::promise<registered> promise{};
        node_.register_rig({ pool::service_t::stratum_v2,
            pool::transport_t::noise,
            network::config::address{ "1.2.3.4:5" }, client }, size,
            [&](const code& ec, const database::rig_link& link,
                const data_chunk& extranonce) NOEXCEPT
            {
                promise.set_value({ ec, link, extranonce });
            });

        return promise.get_future().get();
    }

    // Register rigs with one byte extranonces until every value is used.
    database::rig_links exhaust()
    {
        database::rig_links links{};
        while (links.size() < 256u)
        {
            const auto rig = enroll(1);
            if (!std::get<0>(rig))
                links.push_back(std::get<1>(rig));
        }

        return links;
    }

    // Authorize a worker of the rig with a p2tr address of the hash.
    authorized authorize(const database::rig_link& rig,
        const std::string& name="worker", const hash_digest& hash=null_hash)
    {
        using pool = node::mining_pool;
        std::promise<authorized> promise{};
        node_.authorize_worker(rig, name, pool::address_kind::p2tr, hash,
            [&](const code& ec, const database::worker_link& link) NOEXCEPT
            {
                promise.set_value({ ec, link });
            });

        return promise.get_future().get();
    }

    // Deregister the rigs, returning once the pool has done so.
    void drop(const database::rig_links& rigs)
    {
        node_.deregister_rigs(rigs);
        held();
    }

    // Credit a share to the worker, returning once the pool has done so.
    void credit(const database::worker_link& worker, bool accepted,
        const node::mining_pool::work& share={})
    {
        node_.credit_share(worker, accepted, share);
        held();
    }

    // Record a block found by the worker, returning once the pool has.
    void found(const database::worker_link& worker,
        const node::mining_pool::work& block={})
    {
        node_.found_block(worker, block);
        held();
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
            const code& ec, uint8_t event_, uint64_t value,
            const auto&) NOEXCEPT
        {
            if (ec || event_ == events::unknown)
            {
                state->done.set_value(!ec);
                return false;
            }

            state->events.emplace_back(event_, value);
            return true;
        });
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

    database::table::rig::record rig(const database::rig_link& link)
    {
        database::table::rig::record out{};
        query_.rig.get_rig(out, link);
        return out;
    }

    database::table::worker::record worker(const database::worker_link& link)
    {
        database::table::worker::record out{};
        query_.rig.get_worker(out, link);
        return out;
    }

private:
    struct recorder
    {
        std::promise<bool> done{};
        pool_events events{};
    };

    std::shared_ptr<recorder> heard_{ std::make_shared<recorder>() };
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

// mining pool

BC_AUTO_TEST_CASE(chaser_template__rig_frontier__no_rigs__zero)
{
    BC_REQUIRE_EQUAL(node_.rig_frontier().value, 0u);
}

BC_AUTO_TEST_CASE(chaser_template__register_rig__size__active_row_with_extranonce)
{
    const auto [ec, link, extranonce] = enroll(4, "client");
    const auto row = rig(link);
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE_EQUAL(link.value, 0u);
    BC_REQUIRE_EQUAL(extranonce.size(), 4u);
    BC_REQUIRE(query_.rig.is_active_rig(link));
    BC_REQUIRE(row.service_ == database::table::rig::service::stratum_v2);
    BC_REQUIRE(row.transport_ == database::table::rig::transport::noise);
    BC_REQUIRE_EQUAL(row.extranonce_size, 4u);
    BC_REQUIRE(std::equal(extranonce.begin(), extranonce.end(), row.extranonce.begin()));
    BC_REQUIRE_EQUAL(std::string(row.client.begin(), std::next(row.client.begin(), 6)), "client");
    BC_REQUIRE_EQUAL(row.port, 5u);
    BC_REQUIRE_EQUAL(row.worker_fk, database::worker_link::terminal);
    BC_REQUIRE_NE(row.connected, 0u);
}

BC_AUTO_TEST_CASE(chaser_template__register_rig__zero_size__no_extranonce)
{
    const auto [ec, link, extranonce] = enroll(0);
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE(extranonce.empty());
    BC_REQUIRE_EQUAL(rig(link).extranonce_size, 0u);
}

BC_AUTO_TEST_CASE(chaser_template__register_rig__two__sequential_links_distinct_extranonces)
{
    const auto first = enroll();
    const auto second = enroll();
    BC_REQUIRE_EQUAL(std::get<1>(first).value, 0u);
    BC_REQUIRE_EQUAL(std::get<1>(second).value, 1u);
    BC_REQUIRE_NE(std::get<2>(first), std::get<2>(second));
}

BC_AUTO_TEST_CASE(chaser_template__register_rig__long_client__truncated_to_row)
{
    const auto link = std::get<1>(enroll(4, std::string(40, 'x')));
    const auto row = rig(link);
    BC_REQUIRE_EQUAL(std::string(row.client.begin(), row.client.end()), std::string(row.client.size(), 'x'));
}

BC_AUTO_TEST_CASE(chaser_template__register_rig__one_byte_exhausted__oversubscribed)
{
    const auto links = exhaust();
    const auto ec = std::get<0>(enroll(1));
    BC_REQUIRE_EQUAL(links.size(), 256u);
    BC_REQUIRE_EQUAL(ec, network::error::oversubscribed);
}

BC_AUTO_TEST_CASE(chaser_template__register_rig__stopped__service_stopped)
{
    node_.close();
    const auto [ec, link, extranonce] = enroll();
    BC_REQUIRE_EQUAL(ec, network::error::service_stopped);
    BC_REQUIRE(link.is_terminal());
    BC_REQUIRE(extranonce.empty());
}

BC_AUTO_TEST_CASE(chaser_template__authorize_worker__rig__worker_row_at_head)
{
    const auto link = std::get<1>(enroll());
    const auto [ec, first] = authorize(link, "name", one_hash);
    const auto row = worker(first);
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE_EQUAL(first.value, 0u);
    BC_REQUIRE_EQUAL(query_.rig.to_worker(link).value, first.value);
    BC_REQUIRE_EQUAL(row.rig_fk, link.value);
    BC_REQUIRE(row.kind == database::table::worker::address_kind::p2tr);
    BC_REQUIRE_EQUAL(row.address_hash, one_hash);
    BC_REQUIRE_EQUAL(std::string(row.name.begin(), std::next(row.name.begin(), 4)), "name");
    BC_REQUIRE_EQUAL(row.share_fk, database::share_link::terminal);
}

BC_AUTO_TEST_CASE(chaser_template__authorize_worker__two__chain_newest_first)
{
    const auto link = std::get<1>(enroll());
    const auto first = authorize(link, "first").second;
    const auto second = authorize(link, "second").second;
    BC_REQUIRE(query_.rig.to_workers(link) == database::worker_links({ second.value, first.value }));
}

BC_AUTO_TEST_CASE(chaser_template__authorize_worker__stopped__service_stopped)
{
    const auto link = std::get<1>(enroll());
    node_.close();
    const auto [ec, first] = authorize(link);
    BC_REQUIRE_EQUAL(ec, network::error::service_stopped);
    BC_REQUIRE(first.is_terminal());
}

BC_AUTO_TEST_CASE(chaser_template__deregister_rigs__no_shares__inactive_and_rows_reused)
{
    const auto link = std::get<1>(enroll());
    const auto first = authorize(link, "first").second;
    drop({ link.value });
    const auto inactive = !query_.rig.is_active_rig(link);
    const auto again = std::get<1>(enroll());
    const auto second = authorize(again, "second").second;
    BC_REQUIRE(inactive);
    BC_REQUIRE_EQUAL(again.value, link.value);
    BC_REQUIRE_EQUAL(second.value, first.value);
    BC_REQUIRE(query_.rig.is_active_rig(again));
    BC_REQUIRE(query_.rig.to_workers(again) == database::worker_links({ second.value }));
}

BC_AUTO_TEST_CASE(chaser_template__deregister_rigs__worker_with_share__rows_kept)
{
    const auto link = std::get<1>(enroll());
    const auto first = authorize(link).second;
    const auto share = query_.rig.set_share(first, {});
    drop({ link.value });
    const auto again = std::get<1>(enroll());
    const auto second = authorize(again).second;
    BC_REQUIRE(!share.is_terminal());
    BC_REQUIRE(!query_.rig.is_active_rig(link));
    BC_REQUIRE_EQUAL(again.value, 1u);
    BC_REQUIRE_EQUAL(second.value, 1u);
}

BC_AUTO_TEST_CASE(chaser_template__deregister_rigs__many__all_inactive)
{
    const auto first = std::get<1>(enroll());
    const auto second = std::get<1>(enroll());
    const auto third = std::get<1>(enroll());
    drop({ first.value, third.value });
    BC_REQUIRE(!query_.rig.is_active_rig(first));
    BC_REQUIRE(query_.rig.is_active_rig(second));
    BC_REQUIRE(!query_.rig.is_active_rig(third));
}

BC_AUTO_TEST_CASE(chaser_template__deregister_rigs__twice__once)
{
    const auto link = std::get<1>(enroll());
    drop({ link.value, link.value });
    const auto first = std::get<1>(enroll());
    const auto second = std::get<1>(enroll());
    BC_REQUIRE_EQUAL(first.value, link.value);
    BC_REQUIRE_EQUAL(second.value, 1u);
}

BC_AUTO_TEST_CASE(chaser_template__get_template__held__parent_is_link_of_previous)
{
    const auto first = held();
    BC_REQUIRE(!first->parent.is_terminal());
    BC_REQUIRE_EQUAL(first->parent.value, query_.to_header(first->previous).value);
}

BC_AUTO_TEST_CASE(chaser_template__credit_share__accepted__share_row_of_worker)
{
    const auto link = std::get<1>(enroll());
    const auto first = authorize(link).second;
    credit(first, true, { 0x1d00ffff, 3, false, true });
    const auto head = query_.rig.to_share(first);
    const auto row = share(head);
    BC_REQUIRE(!head.is_terminal());
    BC_REQUIRE_EQUAL(row.worker_fk, first.value);
    BC_REQUIRE_EQUAL(row.target, 0x1d00ffffu);
    BC_REQUIRE_EQUAL(row.header_fk, 3u);
    BC_REQUIRE_EQUAL(row.outcome_, database::table::share::pool_paid);
    BC_REQUIRE_NE(row.time, 0u);
    BC_REQUIRE_EQUAL(query_.rig.get_rejected(link), 0u);
}

BC_AUTO_TEST_CASE(chaser_template__credit_share__miner_built__outcome_bit)
{
    const auto first = authorize(std::get<1>(enroll())).second;
    credit(first, true, { 1, 0, true, false });
    BC_REQUIRE_EQUAL(share(query_.rig.to_share(first)).outcome_, database::table::share::miner_built);
}

BC_AUTO_TEST_CASE(chaser_template__credit_share__two__chain_newest_first)
{
    const auto first = authorize(std::get<1>(enroll())).second;
    credit(first, true, { 1, 0, false, false });
    credit(first, true, { 2, 0, false, false });
    const auto links = query_.rig.to_shares(first);
    BC_REQUIRE_EQUAL(links.size(), 2u);
    BC_REQUIRE_EQUAL(share(links.front()).target, 2u);
    BC_REQUIRE_EQUAL(share(links.back()).target, 1u);
}

BC_AUTO_TEST_CASE(chaser_template__credit_share__rejected__counted_against_rig_without_row)
{
    const auto link = std::get<1>(enroll());
    const auto first = authorize(link).second;
    credit(first, false);
    credit(first, false);
    BC_REQUIRE_EQUAL(query_.rig.get_rejected(link), 2u);
    BC_REQUIRE(query_.rig.to_share(first).is_terminal());
    BC_REQUIRE_EQUAL(query_.share_records(), 0u);
}

BC_AUTO_TEST_CASE(chaser_template__credit_share__stopped__no_row)
{
    const auto first = authorize(std::get<1>(enroll())).second;
    node_.close();
    node_.credit_share(first, true, {});
    BC_REQUIRE(query_.rig.to_share(first).is_terminal());
}

BC_AUTO_TEST_CASE(chaser_template__found_block__after_share__second_row_with_block_bit)
{
    const auto first = authorize(std::get<1>(enroll())).second;
    credit(first, true, { 1, 2, false, false });
    found(first, { 3, 4, false, true });
    const auto links = query_.rig.to_shares(first);
    const auto row = share(links.front());
    BC_REQUIRE_EQUAL(links.size(), 2u);
    BC_REQUIRE_EQUAL(row.target, 3u);
    BC_REQUIRE_EQUAL(row.header_fk, 4u);
    BC_REQUIRE_EQUAL(row.outcome_, database::table::share::block | database::table::share::pool_paid);
    BC_REQUIRE_EQUAL(share(links.back()).outcome_, 0u);
}

BC_AUTO_TEST_CASE(chaser_template__deregister_rigs__credited_worker__rows_kept)
{
    const auto link = std::get<1>(enroll());
    const auto first = authorize(link).second;
    credit(first, true);
    drop({ link.value });
    BC_REQUIRE_EQUAL(std::get<1>(enroll()).value, 1u);
}

BC_AUTO_TEST_CASE(chaser_template__rig_frontier__rigs__lowest_active)
{
    const auto first = std::get<1>(enroll());
    const auto second = std::get<1>(enroll());
    BC_REQUIRE_EQUAL(node_.rig_frontier().value, first.value);
    BC_REQUIRE_EQUAL(second.value, 1u);
}

BC_AUTO_TEST_CASE(chaser_template__rig_frontier__lowest_deregistered__advances)
{
    const auto first = std::get<1>(enroll());
    const auto second = std::get<1>(enroll());
    drop({ first.value });
    BC_REQUIRE_EQUAL(node_.rig_frontier().value, second.value);
}

BC_AUTO_TEST_CASE(chaser_template__rig_frontier__all_deregistered__count)
{
    const auto first = std::get<1>(enroll());
    const auto second = std::get<1>(enroll());
    drop({ first.value, second.value });
    BC_REQUIRE_EQUAL(node_.rig_frontier().value, 2u);
}

BC_AUTO_TEST_CASE(chaser_template__rig_frontier__lower_link_reused__moves_down)
{
    const auto first = std::get<1>(enroll());
    const auto second = std::get<1>(enroll());
    drop({ first.value });
    const auto above = node_.rig_frontier().value;
    const auto again = std::get<1>(enroll());
    BC_REQUIRE_EQUAL(above, second.value);
    BC_REQUIRE_EQUAL(again.value, first.value);
    BC_REQUIRE_EQUAL(node_.rig_frontier().value, first.value);
}

BC_AUTO_TEST_CASE(chaser_template__register_rig__listening__rig_registered)
{
    listen();
    const auto link = std::get<1>(enroll());
    const auto fired = heard();
    BC_REQUIRE((fired == pool_events{ { events::rig_registered, link.value } }));
}

BC_AUTO_TEST_CASE(chaser_template__register_rig__oversubscribed__no_event)
{
    exhaust();
    listen();
    const auto ec = std::get<0>(enroll(1));
    const auto fired = heard();
    BC_REQUIRE_EQUAL(ec, network::error::oversubscribed);
    BC_REQUIRE(fired.empty());
}

BC_AUTO_TEST_CASE(chaser_template__credit_share__first_accepted__share_accepted_only)
{
    const auto first = authorize(std::get<1>(enroll())).second;
    listen();
    credit(first, true);
    const auto fired = heard();
    const auto head = query_.rig.to_share(first);
    BC_REQUIRE((fired == pool_events{ { events::share_accepted, head.value } }));
}

BC_AUTO_TEST_CASE(chaser_template__credit_share__second_accepted__share_accepted_only)
{
    const auto first = authorize(std::get<1>(enroll())).second;
    credit(first, true);
    listen();
    credit(first, true);
    const auto fired = heard();
    const auto head = query_.rig.to_share(first);
    BC_REQUIRE((fired == pool_events{ { events::share_accepted, head.value } }));
}

BC_AUTO_TEST_CASE(chaser_template__credit_share__rejected__share_rejected_of_rig)
{
    const auto link = std::get<1>(enroll());
    const auto first = authorize(link).second;
    listen();
    credit(first, false);
    const auto fired = heard();
    BC_REQUIRE((fired == pool_events{ { events::share_rejected, link.value } }));
}

BC_AUTO_TEST_CASE(chaser_template__found_block__after_share__block_found_of_block_row)
{
    const auto first = authorize(std::get<1>(enroll())).second;
    credit(first, true);
    listen();
    found(first);
    const auto fired = heard();
    const auto head = query_.rig.to_share(first);
    BC_REQUIRE((fired == pool_events{ { events::block_found, head.value } }));
}

BC_AUTO_TEST_CASE(chaser_template__deregister_rigs__two__rig_deregistered_each)
{
    const auto first = std::get<1>(enroll());
    const auto second = std::get<1>(enroll());
    listen();
    drop({ first.value, second.value });
    const auto fired = heard();
    BC_REQUIRE((fired == pool_events{ { events::rig_deregistered, first.value }, { events::rig_deregistered, second.value } }));
}

BC_AUTO_TEST_CASE(chaser_template__deregister_rigs__twice__rig_deregistered_once)
{
    const auto link = std::get<1>(enroll());
    listen();
    drop({ link.value });
    drop({ link.value });
    const auto fired = heard();
    BC_REQUIRE((fired == pool_events{ { events::rig_deregistered, link.value } }));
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

BC_AUTO_TEST_CASE(chaser_template__get_tally__registered_and_deregistered__registered_rigs)
{
    const auto first = std::get<1>(enroll());
    enroll();
    enroll();
    drop({ first.value });
    BC_REQUIRE_EQUAL(tallied().second.rigs, 2u);
}

BC_AUTO_TEST_CASE(chaser_template__get_tally__accepted_shares__count_and_work_of_targets)
{
    const auto first = authorize(std::get<1>(enroll())).second;
    credit(first, true, { 0x1d00ffff, 0, false, false });
    credit(first, true, { 0x1c00ffff, 0, false, false });
    const auto tally = tallied().second;
    BC_REQUIRE_EQUAL(tally.accepted, 2u);
    BC_REQUIRE(tally.work == chain::header::proof(0x1d00ffff) + chain::header::proof(0x1c00ffff));
    BC_REQUIRE_EQUAL(tally.rejected, 0u);
    BC_REQUIRE_EQUAL(tally.blocks, 0u);
}

BC_AUTO_TEST_CASE(chaser_template__get_tally__rejected_shares__counted_without_work)
{
    const auto first = authorize(std::get<1>(enroll())).second;
    credit(first, false, { 0x1d00ffff, 0, false, false });
    credit(first, false, { 0x1d00ffff, 0, false, false });
    const auto tally = tallied().second;
    BC_REQUIRE_EQUAL(tally.rejected, 2u);
    BC_REQUIRE_EQUAL(tally.accepted, 0u);
    BC_REQUIRE(tally.work == 0u);
}

BC_AUTO_TEST_CASE(chaser_template__get_tally__found_block__block_counted_apart_from_shares)
{
    const auto first = authorize(std::get<1>(enroll())).second;
    credit(first, true, { 0x1d00ffff, 0, false, false });
    found(first, { 0x1d00ffff, 1, false, false });
    const auto tally = tallied().second;
    BC_REQUIRE_EQUAL(tally.blocks, 1u);
    BC_REQUIRE_EQUAL(tally.accepted, 1u);
    BC_REQUIRE(tally.work == chain::header::proof(0x1d00ffff));
}

BC_AUTO_TEST_CASE(chaser_template__get_tally__deregistered_rig__totals_kept)
{
    const auto link = std::get<1>(enroll());
    const auto first = authorize(link).second;
    credit(first, true, { 0x1d00ffff, 0, false, false });
    drop({ link.value });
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

BC_POP_WARNING()
