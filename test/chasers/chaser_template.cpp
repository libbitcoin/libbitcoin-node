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

BC_AUTO_TEST_SUITE_END()

BC_POP_WARNING()
