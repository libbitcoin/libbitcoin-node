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
#include "chaser_transaction_setup_fixture.hpp"

// A spend of the parent to count anyone-can-spend outputs of the value.
static chain::transaction::cptr fan(uint64_t value, size_t count) NOEXCEPT
{
    const chain::point point{ parent().hash(false), 0u };
    const chain::operations ops{ { chain::opcode::push_positive_1 } };
    const chain::output output{ value, chain::script{ ops } };
    return std::make_shared<const chain::transaction>(chain::transaction
    {
        1u,
        chain::inputs{ { point, chain::script{}, max_uint32 } },
        chain::outputs(count, output),
        0u
    });
}

// A spend of the output of the hash at index to an anyone-can-spend output.
static chain::transaction::cptr spend_at(const hash_digest& hash,
    uint32_t index, uint64_t value) NOEXCEPT
{
    const chain::point point{ hash, index };
    const chain::operations ops{ { chain::opcode::push_positive_1 } };
    return std::make_shared<const chain::transaction>(chain::transaction
    {
        1u,
        chain::inputs{ { point, chain::script{}, max_uint32 } },
        chain::outputs{ { value, chain::script{ ops } } },
        0u
    });
}

BC_AUTO_TEST_SUITE(chaser_transaction_relay_tests)

// relay

BC_FIXTURE_TEST_CASE(chaser_transaction__reserve_relay__all_reserved__none, chaser_transaction_pooling_setup_fixture)
{
    BC_REQUIRE_EQUAL(node_.reserve_relay(node::relay_tier::manual), 0u);
    BC_REQUIRE_EQUAL(node_.reserve_relay(node::relay_tier::manual), 1u);
    reserve_relays();
    BC_REQUIRE_EQUAL(node_.reserve_relay(node::relay_tier::manual), node::relay_slots);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__reserve_relay__tiers__lowest_outside_reserves_above, chaser_transaction_reserves_setup_fixture)
{
    BC_REQUIRE_EQUAL(node_.reserve_relay(node::relay_tier::inbound), 5u);
    BC_REQUIRE_EQUAL(node_.reserve_relay(node::relay_tier::outbound), 2u);
    BC_REQUIRE_EQUAL(node_.reserve_relay(node::relay_tier::manual), 0u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__reserve_relay__inbound_exhausted__reserves_free, chaser_transaction_reserves_setup_fixture)
{
    BC_REQUIRE_EQUAL(reserve_relays(node::relay_tier::inbound), 59u);
    BC_REQUIRE_EQUAL(node_.reserve_relay(node::relay_tier::inbound), node::relay_slots);
    BC_REQUIRE_EQUAL(reserve_relays(node::relay_tier::outbound), 3u);
    BC_REQUIRE_EQUAL(reserve_relays(node::relay_tier::manual), 2u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__reserve_relay__outbound_reserve_full__inbound_slot, chaser_transaction_reserves_setup_fixture)
{
    BC_REQUIRE_EQUAL(node_.reserve_relay(node::relay_tier::outbound), 2u);
    BC_REQUIRE_EQUAL(node_.reserve_relay(node::relay_tier::outbound), 3u);
    BC_REQUIRE_EQUAL(node_.reserve_relay(node::relay_tier::outbound), 4u);
    BC_REQUIRE_EQUAL(node_.reserve_relay(node::relay_tier::outbound), 5u);
    BC_REQUIRE_EQUAL(node_.reserve_relay(node::relay_tier::inbound), 6u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__reserve_relay__manual_reserve_full__outbound_slot, chaser_transaction_reserves_setup_fixture)
{
    BC_REQUIRE_EQUAL(node_.reserve_relay(node::relay_tier::manual), 0u);
    BC_REQUIRE_EQUAL(node_.reserve_relay(node::relay_tier::manual), 1u);
    BC_REQUIRE_EQUAL(node_.reserve_relay(node::relay_tier::manual), 2u);
    BC_REQUIRE_EQUAL(node_.reserve_relay(node::relay_tier::outbound), 3u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__reserve_relay__outbound_exhausted__manual_reserve_free, chaser_transaction_reserves_setup_fixture)
{
    BC_REQUIRE_EQUAL(reserve_relays(node::relay_tier::outbound), 62u);
    BC_REQUIRE_EQUAL(reserve_relays(node::relay_tier::manual), 2u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__release_relay__inbound__reserved_again, chaser_transaction_reserves_setup_fixture)
{
    BC_REQUIRE_EQUAL(reserve_relays(node::relay_tier::inbound), 59u);
    node_.release_relay(7);
    BC_REQUIRE(!get_confirmable_txs().first);
    BC_REQUIRE_EQUAL(node_.reserve_relay(node::relay_tier::inbound), 7u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__relay__no_slot__not_relayed, chaser_transaction_pooling_setup_fixture)
{
    const auto events = record();
    BC_REQUIRE_EQUAL(submit(package({ spend(parent_value) })).first, node::error::success);
    BC_REQUIRE(recorded(events).empty());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__relay__reserved_slot_not_started__not_relayed, chaser_transaction_pooling_setup_fixture)
{
    BC_REQUIRE_EQUAL(node_.reserve_relay(node::relay_tier::manual), 0u);

    const auto events = record();
    BC_REQUIRE_EQUAL(submit(package({ spend(parent_value) })).first, node::error::success);
    BC_REQUIRE(recorded(events).empty());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__relay__two_slots__relayed_to_both, chaser_transaction_pooling_setup_fixture)
{
    const auto tx = spend(parent_value);
    const relayed expected{ { tx->hash(false), 0b11 } };
    BC_REQUIRE_EQUAL(reserve_relaying(), 0u);
    BC_REQUIRE_EQUAL(reserve_relaying(), 1u);

    const auto events = record();
    BC_REQUIRE_EQUAL(submit(package({ tx })).first, node::error::success);
    BC_REQUIRE(recorded(events) == expected);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__relay__test__not_relayed, chaser_transaction_pooling_setup_fixture)
{
    BC_REQUIRE_EQUAL(reserve_relaying(), 0u);

    const auto events = record();
    BC_REQUIRE_EQUAL(submit(package({ spend(parent_value) }), true).first, node::error::success);
    BC_REQUIRE(recorded(events).empty());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__relay__origin__not_relayed_to_origin, chaser_transaction_pooling_setup_fixture)
{
    const auto tx = spend(parent_value);
    const relayed expected{ { tx->hash(false), 0b10 } };
    BC_REQUIRE_EQUAL(reserve_relaying(), 0u);
    BC_REQUIRE_EQUAL(reserve_relaying(), 1u);

    const auto events = record();
    BC_REQUIRE_EQUAL(submit_announced(package({ tx }), 0).first, node::error::success);
    BC_REQUIRE(recorded(events) == expected);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__relay__below_rate__not_relayed, chaser_transaction_pooling_setup_fixture)
{
    const auto slot = reserve_relaying();
    node_.set_relay_rate(slot, 100'000);

    const auto events = record();
    BC_REQUIRE_EQUAL(submit(package({ spend(parent_value - 1'000) })).first, node::error::success);
    BC_REQUIRE(recorded(events).empty());
}

// Parent (1,000 satoshis on 60 vbytes) below rate,
// child (20,000) clears it with parent.
BC_FIXTURE_TEST_CASE(chaser_transaction__relay__child_pays_for_parent__both_in_order, chaser_transaction_pooling_setup_fixture)
{
    const auto low = spend(parent_value - 1'000);
    const auto high = spend(low->hash(false), parent_value - 21'000);
    const relayed expected{ { low->hash(false), 0b01 }, { high->hash(false), 0b01 } };
    const auto slot = reserve_relaying();
    node_.set_relay_rate(slot, 100'000);

    const auto first = record();
    BC_REQUIRE_EQUAL(submit(package({ low })).first, node::error::success);
    BC_REQUIRE(recorded(first).empty());

    const auto second = record();
    BC_REQUIRE_EQUAL(submit(package({ high })).first, node::error::success);
    BC_REQUIRE_EQUAL(record(), add1(second));
    BC_REQUIRE(recorded(second) == expected);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__relay__parent_held__child_alone, chaser_transaction_pooling_setup_fixture)
{
    const auto low = spend(parent_value - 1'000);
    const auto high = spend(low->hash(false), parent_value - 21'000);
    const relayed expected{ { high->hash(false), 0b01 } };
    const auto slot = reserve_relaying();
    node_.set_relay_rate(slot, 100'000);
    BC_REQUIRE_EQUAL(submit(package({ low })).first, node::error::success);
    node_.set_relayed(slot, { query_.to_tx(low->hash(false)) });

    const auto events = record();
    BC_REQUIRE_EQUAL(submit(package({ high })).first, node::error::success);
    BC_REQUIRE(recorded(events) == expected);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__relay__parent_held_by_one_slot__templates_of_each_slot, chaser_transaction_pooling_setup_fixture)
{
    const auto low = spend(parent_value - 1'000);
    const auto high = spend(low->hash(false), parent_value - 21'000);
    const auto holds = reserve_relaying();
    const auto lacks = reserve_relaying();
    node_.set_relay_rate(holds, 100'000);
    node_.set_relay_rate(lacks, 100'000);
    const auto parent_submitted = submit(package({ low })).first;
    node_.set_relayed(holds, { query_.to_tx(low->hash(false)) });
    const auto child_submitted = submit(package({ high })).first;
    const auto items = last_relay();
    const chases::relay::templates child{ { query_.to_tx(high->hash(false)) } };
    const chases::relay::templates both{ { query_.to_tx(low->hash(false)), query_.to_tx(high->hash(false)) } };
    BC_REQUIRE_EQUAL(parent_submitted, node::error::success);
    BC_REQUIRE_EQUAL(child_submitted, node::error::success);
    BC_REQUIRE_EQUAL(items.size(), two);
    BC_REQUIRE_EQUAL(items.front().slots, 0b01u);
    BC_REQUIRE(items.front().txs == child);
    BC_REQUIRE_EQUAL(items.back().slots, 0b10u);
    BC_REQUIRE(items.back().txs == both);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__relay__same_templates__one_item, chaser_transaction_pooling_setup_fixture)
{
    const auto tx = spend(parent_value);
    reserve_relaying();
    reserve_relaying();
    const auto submitted = submit(package({ tx })).first;
    const auto items = last_relay();
    const chases::relay::templates expected{ { query_.to_tx(tx->hash(false)) } };
    BC_REQUIRE_EQUAL(submitted, node::error::success);
    BC_REQUIRE_EQUAL(items.size(), one);
    BC_REQUIRE_EQUAL(items.front().slots, 0b11u);
    BC_REQUIRE(items.front().txs == expected);
}

// At 100,000 the fan (71 vbytes) costs 7,100 and a spend (61 vbytes) 6,100.
// The fan pays 12,000, a surplus of 4,900, and the child 5,000, short 1,100.
BC_FIXTURE_TEST_CASE(chaser_transaction__relay__parent_held__child_relayed_on_surplus, chaser_transaction_pooling_setup_fixture)
{
    const auto high = fan(44'000, 2);
    const auto low = spend_at(high->hash(false), 0, 39'000);
    const relayed first{ { high->hash(false), 0b01 } };
    const relayed second{ { low->hash(false), 0b01 } };
    const auto slot = reserve_relaying();
    node_.set_relay_rate(slot, 100'000);

    const auto parent_events = record();
    BC_REQUIRE_EQUAL(submit(package({ high })).first, node::error::success);
    BC_REQUIRE(recorded(parent_events) == first);

    const auto child_events = record();
    BC_REQUIRE_EQUAL(submit(package({ low })).first, node::error::success);
    BC_REQUIRE(recorded(child_events) == second);
}

// Sibling pays 1,300, short 4,800, which draws all but 100 of the fan's surplus.
BC_FIXTURE_TEST_CASE(chaser_transaction__relay__sibling_held__child_not_relayed, chaser_transaction_pooling_setup_fixture)
{
    const auto high = fan(44'000, 2);
    const auto sibling = spend_at(high->hash(false), 1, 42'700);
    const auto low = spend_at(high->hash(false), 0, 39'000);
    const relayed second{ { sibling->hash(false), 0b01 } };
    const auto slot = reserve_relaying();
    node_.set_relay_rate(slot, 100'000);
    BC_REQUIRE_EQUAL(submit(package({ high })).first, node::error::success);

    const auto sibling_events = record();
    BC_REQUIRE_EQUAL(submit(package({ sibling })).first, node::error::success);
    BC_REQUIRE(recorded(sibling_events) == second);

    const auto child_events = record();
    BC_REQUIRE_EQUAL(submit(package({ low })).first, node::error::success);
    BC_REQUIRE(recorded(child_events).empty());
}

// Sibling pays 1,000, short 5,100, over the fan's surplus, so is held uncovered and draws nothing.
BC_FIXTURE_TEST_CASE(chaser_transaction__relay__sibling_held_uncovered__child_relayed, chaser_transaction_pooling_setup_fixture)
{
    const auto high = fan(44'000, 2);
    const auto sibling = spend_at(high->hash(false), 1, 43'000);
    const auto low = spend_at(high->hash(false), 0, 39'000);
    const relayed third{ { low->hash(false), 0b01 } };
    const auto slot = reserve_relaying();
    node_.set_relay_rate(slot, 100'000);
    BC_REQUIRE_EQUAL(submit(package({ high })).first, node::error::success);

    const auto sibling_events = record();
    BC_REQUIRE_EQUAL(submit(package({ sibling })).first, node::error::success);
    BC_REQUIRE(recorded(sibling_events).empty());
    node_.set_relayed(slot, { query_.to_tx(sibling->hash(false)) });

    const auto child_events = record();
    BC_REQUIRE_EQUAL(submit(package({ low })).first, node::error::success);
    BC_REQUIRE(recorded(child_events) == third);
}

// The sibling is pooled but not held by the peer, so draws nothing from it.
BC_FIXTURE_TEST_CASE(chaser_transaction__relay__sibling_not_held__child_relayed, chaser_transaction_pooling_setup_fixture)
{
    const auto high = fan(44'000, 2);
    const auto sibling = spend_at(high->hash(false), 1, 43'000);
    const auto low = spend_at(high->hash(false), 0, 39'000);
    const relayed expected{ { low->hash(false), 0b01 } };
    const auto slot = reserve_relaying();
    node_.set_relay_rate(slot, 100'000);
    BC_REQUIRE_EQUAL(submit(package({ high })).first, node::error::success);
    BC_REQUIRE_EQUAL(submit(package({ sibling })).first, node::error::success);

    const auto events = record();
    BC_REQUIRE_EQUAL(submit(package({ low })).first, node::error::success);
    BC_REQUIRE(recorded(events) == expected);
}

// Slot 0 holds the rival (7,000), so 8,000 must pay for both (12,200).
// Slot 1 at 120,000 was not sent the rival (7,320), so 8,000 pays for one.
BC_FIXTURE_TEST_CASE(chaser_transaction__relay__rival_held__charged_to_that_peer, chaser_transaction_pooling_setup_fixture)
{
    const auto rival = spend(parent_value - 7'000);
    const auto tx = spend(parent_value - 8'000);
    const relayed first{ { rival->hash(false), 0b01 } };
    const relayed second{ { tx->hash(false), 0b10 } };
    BC_REQUIRE_EQUAL(reserve_relaying(), 0u);
    BC_REQUIRE_EQUAL(reserve_relaying(), 1u);
    node_.set_relay_rate(0, 100'000);
    node_.set_relay_rate(1, 120'000);

    const auto rival_events = record();
    BC_REQUIRE_EQUAL(submit(package({ rival })).first, node::error::success);
    BC_REQUIRE(recorded(rival_events) == first);

    const auto events = record();
    BC_REQUIRE_EQUAL(submit(package({ tx })).first, node::error::success);
    BC_REQUIRE(recorded(events) == second);
}

// Sibling sent by the peer is kept for it, so draws the fan's surplus.
BC_FIXTURE_TEST_CASE(chaser_transaction__relay__sibling_sent_by_peer__child_not_relayed, chaser_transaction_pooling_setup_fixture)
{
    const auto high = fan(44'000, 2);
    const auto sibling = spend_at(high->hash(false), 1, 42'700);
    const auto low = spend_at(high->hash(false), 0, 39'000);
    const auto slot = reserve_relaying();
    node_.set_relay_rate(slot, 100'000);
    BC_REQUIRE_EQUAL(submit(package({ high })).first, node::error::success);
    BC_REQUIRE_EQUAL(submit_announced(package({ sibling }), slot).first, node::error::success);

    const auto events = record();
    BC_REQUIRE_EQUAL(submit(package({ low })).first, node::error::success);
    BC_REQUIRE(recorded(events).empty());
}

// Parent held with the child the peer sends is not swept to it.
BC_FIXTURE_TEST_CASE(chaser_transaction__relay__child_sent_by_peer__parent_not_swept_to_it, chaser_transaction_pooling_setup_fixture)
{
    const auto low = spend(parent_value - 1'000);
    const auto high = spend(low->hash(false), parent_value - 21'000);
    const auto slot = reserve_relaying();
    node_.set_relay_rate(slot, 100'000);
    BC_REQUIRE_EQUAL(submit(package({ low })).first, node::error::success);
    BC_REQUIRE_EQUAL(submit_announced(package({ high }), slot).first, node::error::success);

    const auto events = record();
    node_.set_relay_rate(slot, 10'000);
    BC_REQUIRE(!get_confirmable_txs().first);
    BC_REQUIRE(recorded(events).empty());
}

// The fan's surplus left the peer's pool with the block, and the child pays 5,000 of its 6,100.
BC_FIXTURE_TEST_CASE(chaser_transaction__relay__parent_confirmed__child_not_relayed_on_its_surplus, chaser_transaction_pooling_setup_fixture)
{
    const auto high = fan(44'000, 2);
    const auto low = spend_at(high->hash(false), 0, 39'000);
    const auto slot = reserve_relaying();
    node_.set_relay_rate(slot, 100'000);
    BC_REQUIRE_EQUAL(submit(package({ high })).first, node::error::success);
    BC_REQUIRE(!confirm(high).is_terminal());
    BC_REQUIRE(bumped(3));

    const auto events = record();
    BC_REQUIRE_EQUAL(submit(package({ low })).first, node::error::success);
    BC_REQUIRE(recorded(events).empty());
}

// At 160,000 the fan costs 11,360, a surplus of 640, and the child 9,760, short 4,760.
BC_FIXTURE_TEST_CASE(chaser_transaction__relay__rate_rise__child_not_relayed_on_prior_surplus, chaser_transaction_pooling_setup_fixture)
{
    const auto high = fan(44'000, 2);
    const auto low = spend_at(high->hash(false), 0, 39'000);
    const auto slot = reserve_relaying();
    node_.set_relay_rate(slot, 100'000);
    BC_REQUIRE_EQUAL(submit(package({ high })).first, node::error::success);
    node_.set_relay_rate(slot, 160'000);

    const auto events = record();
    BC_REQUIRE_EQUAL(submit(package({ low })).first, node::error::success);
    BC_REQUIRE(recorded(events).empty());
}

// At 100,000 the fan's surplus of 4,900 pays the child's 1,100.
BC_FIXTURE_TEST_CASE(chaser_transaction__relay__rate_fall__child_swept_on_surplus, chaser_transaction_pooling_setup_fixture)
{
    const auto high = fan(44'000, 2);
    const auto low = spend_at(high->hash(false), 0, 39'000);
    const relayed expected{ { low->hash(false), 0b01 } };
    const auto slot = reserve_relaying();
    node_.set_relay_rate(slot, 160'000);
    BC_REQUIRE_EQUAL(submit(package({ high })).first, node::error::success);
    BC_REQUIRE_EQUAL(submit(package({ low })).first, node::error::success);

    const auto events = record();
    node_.set_relay_rate(slot, 100'000);
    BC_REQUIRE(!get_confirmable_txs().first);
    BC_REQUIRE(recorded(events) == expected);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__relay__rate_fall__swept, chaser_transaction_pooling_setup_fixture)
{
    const auto low = spend(parent_value - 1'000);
    const relayed expected{ { low->hash(false), 0b01 } };
    const auto slot = reserve_relaying();
    node_.set_relay_rate(slot, 100'000);
    BC_REQUIRE_EQUAL(submit(package({ low })).first, node::error::success);

    const auto events = record();
    node_.set_relay_rate(slot, 10'000);
    BC_REQUIRE(!get_confirmable_txs().first);
    BC_REQUIRE(recorded(events) == expected);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__relay__rate_rise__not_swept, chaser_transaction_pooling_setup_fixture)
{
    const auto low = spend(parent_value - 1'000);
    const auto slot = reserve_relaying();
    node_.set_relay_rate(slot, 100'000);
    BC_REQUIRE_EQUAL(submit(package({ low })).first, node::error::success);

    const auto events = record();
    node_.set_relay_rate(slot, 200'000);
    BC_REQUIRE(!get_confirmable_txs().first);
    BC_REQUIRE(recorded(events).empty());
}

// The slot is swept once between blocks, and its later fall after the next.
BC_FIXTURE_TEST_CASE(chaser_transaction__relay__second_rate_fall__swept_after_block, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value - 1'000);
    const auto second = spend(first->hash(false), parent_value - 2'000);
    const relayed expected{ { second->hash(false), 0b01 } };
    const auto slot = reserve_relaying();
    node_.set_relay_rate(slot, 100'000);
    BC_REQUIRE_EQUAL(submit(package({ first })).first, node::error::success);
    node_.set_relay_rate(slot, 10'000);
    node_.set_relay_rate(slot, 100'000);
    BC_REQUIRE_EQUAL(submit(package({ second })).first, node::error::success);

    const auto deferred = record();
    node_.set_relay_rate(slot, 10'000);
    BC_REQUIRE(!get_confirmable_txs().first);
    BC_REQUIRE(recorded(deferred).empty());

    const auto swept = record();
    BC_REQUIRE(!confirm().is_terminal());
    BC_REQUIRE(bumped(3));
    BC_REQUIRE(recorded(swept) == expected);
}

// The sweep requested of a reserved slot is made when relay to it starts.
BC_FIXTURE_TEST_CASE(chaser_transaction__relay_pool__slot_not_started__swept_when_started, chaser_transaction_pooling_setup_fixture)
{
    const auto tx = spend(parent_value);
    const relayed expected{ { tx->hash(false), 0b01 } };
    const auto slot = node_.reserve_relay(node::relay_tier::manual);
    BC_REQUIRE_EQUAL(submit(package({ tx })).first, node::error::success);

    const auto owed = record();
    node_.relay_pool(slot);
    BC_REQUIRE(!get_confirmable_txs().first);
    BC_REQUIRE(recorded(owed).empty());

    const auto started = record();
    node_.activate_relay(slot, relays_->key);
    BC_REQUIRE(!get_confirmable_txs().first);
    BC_REQUIRE(recorded(started) == expected);
}

// A pooled tx that its peer sends again is held by that peer.
BC_FIXTURE_TEST_CASE(chaser_transaction__relay__pooled_tx_sent_by_peer__not_swept_to_it, chaser_transaction_pooling_setup_fixture)
{
    const auto low = spend(parent_value - 1'000);
    const auto slot = reserve_relaying();
    node_.set_relay_rate(slot, 100'000);
    BC_REQUIRE_EQUAL(submit(package({ low })).first, node::error::success);
    BC_REQUIRE_EQUAL(submit_announced(package({ low }), slot).first, node::error::duplicate_transaction);

    const auto events = record();
    node_.set_relay_rate(slot, 10'000);
    BC_REQUIRE(!get_confirmable_txs().first);
    BC_REQUIRE(recorded(events).empty());
}

// The peer holds the tx pooled from the reorganized block, so is relayed its child alone.
BC_FIXTURE_TEST_CASE(chaser_transaction__reorganized__unpooled_block_tx__held_by_peer, chaser_transaction_single_setup_fixture)
{
    const auto tx = spend(parent_value - 1'000);
    const auto child = spend(tx->hash(false), parent_value - 2'000);
    const relayed expected{ { child->hash(false), 0b01 } };
    const auto block = push(tx, 0, deployed);
    node_.notify(node::error::success, chases::organized{ block });
    BC_REQUIRE(topped(block));
    BC_REQUIRE_EQUAL(reserve_relaying(), 0u);
    BC_REQUIRE(query_.pop_confirmed());
    node_.notify(node::error::success, chases::reorganized{ block });
    BC_REQUIRE(pooled(query_.to_tx(tx->hash(false))));

    const auto events = record();
    BC_REQUIRE_EQUAL(submit(package({ child })).first, node::error::success);
    BC_REQUIRE(recorded(events) == expected);
}

// The slot is reserved while the tx is confirmed, so the tx is not marked for it until reorganized.
BC_FIXTURE_TEST_CASE(chaser_transaction__reorganized__pooled_block_tx__held_by_peer, chaser_transaction_single_setup_fixture)
{
    const auto tx = spend(parent_value - 1'000);
    const auto child = spend(tx->hash(false), parent_value - 2'000);
    const relayed expected{ { child->hash(false), 0b01 } };
    BC_REQUIRE_EQUAL(submit(package({ tx })).first, node::error::success);
    const auto link = query_.to_tx(tx->hash(false));
    const auto before = cell(link);
    const auto block = confirm(tx);
    BC_REQUIRE(celled(link, pool::algorithm::boundary));
    BC_REQUIRE_EQUAL(reserve_relaying(), 0u);
    BC_REQUIRE(query_.pop_confirmed());
    node_.notify(node::error::success, chases::reorganized{ block });
    BC_REQUIRE(celled(link, before));

    const auto events = record();
    BC_REQUIRE_EQUAL(submit(package({ child })).first, node::error::success);
    BC_REQUIRE(recorded(events) == expected);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__release_relay__reserved_again__marks_cleared, chaser_transaction_pooling_setup_fixture)
{
    const auto tx = spend(parent_value);
    const relayed expected{ { tx->hash(false), 0b01 } };
    BC_REQUIRE_EQUAL(reserve_relaying(), 0u);
    BC_REQUIRE_EQUAL(submit(package({ tx })).first, node::error::success);
    node_.release_relay(0);
    BC_REQUIRE(!get_confirmable_txs().first);
    BC_REQUIRE_EQUAL(reserve_relaying(), 0u);

    const auto events = record();
    node_.set_relay_rate(0, 1);
    node_.set_relay_rate(0, 0);
    BC_REQUIRE(!get_confirmable_txs().first);
    BC_REQUIRE(recorded(events) == expected);
}

// A block's dropped row is kept until compaction is requested.
BC_FIXTURE_TEST_CASE(chaser_transaction__organized__compaction_not_requested__row_kept, chaser_transaction_compacting_setup_fixture)
{
    const auto confirmed = spend(parent_value - 1'000);
    const auto held = spend(confirmed->hash(false), parent_value - 2'000);
    BC_REQUIRE_EQUAL(submit(package({ confirmed, held })).first, node::error::success);
    BC_REQUIRE(!confirm(confirmed).is_terminal());
    BC_REQUIRE(bumped(3));
    BC_REQUIRE(!get_confirmable_txs().first);
    BC_REQUIRE_EQUAL(query_.pool_records(), 2u);
}

// A sweep relays the uncovered parent with the child that pays for it.
BC_FIXTURE_TEST_CASE(chaser_transaction__relay_pool__child_pays_for_parent__one_event, chaser_transaction_pooling_setup_fixture)
{
    const auto low = spend(parent_value - 1'000);
    const auto high = spend(low->hash(false), parent_value - 21'000);
    const relayed expected{ { low->hash(false), 0b01 }, { high->hash(false), 0b01 } };
    const auto submitted = submit(package({ low, high })).first;
    recording();
    const auto slot = node_.reserve_relay(node::relay_tier::manual);
    node_.set_relay_rate(slot, 100'000);
    node_.relay_pool(slot);

    const auto events = record();
    node_.activate_relay(slot, relays_->key);
    const auto swept = get_confirmable_txs().first;
    const auto count = record();
    const auto actual = recorded(events);
    BC_REQUIRE_EQUAL(submitted, node::error::success);
    BC_REQUIRE_EQUAL(slot, 0u);
    BC_REQUIRE(!swept);
    BC_REQUIRE_EQUAL(count, add1(events));
    BC_REQUIRE(actual == expected);
}

// A compaction renumbers the kept row, which keeps its mark.
BC_FIXTURE_TEST_CASE(chaser_transaction__compact__held_child_renumbered__not_swept, chaser_transaction_compacting_setup_fixture)
{
    const auto confirmed = spend(parent_value - 1'000);
    const auto held = spend(confirmed->hash(false), parent_value - 2'000);
    const auto slot = reserve_relaying();
    node_.set_relay_rate(slot, 100'000);
    BC_REQUIRE_EQUAL(submit(package({ confirmed, held })).first, node::error::success);
    node_.set_relayed(slot, { query_.to_tx(held->hash(false)) });
    BC_REQUIRE_EQUAL(query_.pool.to_pool_row(query_.to_tx(held->hash(false))).value, 1u);
    BC_REQUIRE(!confirm(confirmed).is_terminal());
    BC_REQUIRE(bumped(3));
    node_.compact_pool();

    const auto events = record();
    node_.set_relay_rate(slot, 10'000);
    BC_REQUIRE(!get_confirmable_txs().first);
    BC_REQUIRE(recorded(events).empty());
    BC_REQUIRE_EQUAL(query_.pool_records(), 1u);
    BC_REQUIRE_EQUAL(query_.pool.to_pool_row(query_.to_tx(held->hash(false))).value, 0u);
}

// An unmarked kept row is swept after the compaction renumbers it.
BC_FIXTURE_TEST_CASE(chaser_transaction__compact__unheld_child_renumbered__swept, chaser_transaction_compacting_setup_fixture)
{
    const auto confirmed = spend(parent_value - 1'000);
    const auto unheld = spend(confirmed->hash(false), parent_value - 2'000);
    const relayed expected{ { unheld->hash(false), 0b01 } };
    const auto slot = reserve_relaying();
    node_.set_relay_rate(slot, 100'000);
    BC_REQUIRE_EQUAL(submit(package({ confirmed, unheld })).first, node::error::success);
    node_.set_relayed(slot, { query_.to_tx(confirmed->hash(false)) });
    BC_REQUIRE(!confirm(confirmed).is_terminal());
    BC_REQUIRE(bumped(3));
    node_.compact_pool();

    const auto events = record();
    node_.set_relay_rate(slot, 10'000);
    BC_REQUIRE(!get_confirmable_txs().first);
    BC_REQUIRE(recorded(events) == expected);
    BC_REQUIRE_EQUAL(query_.pool_records(), 1u);
}

// A compaction that keeps no row clears every mark.
BC_FIXTURE_TEST_CASE(chaser_transaction__compact__all_dropped__marks_cleared, chaser_transaction_compacting_setup_fixture)
{
    const auto confirmed = spend(parent_value - 1'000);
    const auto fresh = spend(confirmed->hash(false), parent_value - 2'000);
    const relayed expected{ { fresh->hash(false), 0b01 } };
    const auto slot = reserve_relaying();
    node_.set_relay_rate(slot, 100'000);
    BC_REQUIRE_EQUAL(submit(package({ confirmed })).first, node::error::success);
    node_.set_relayed(slot, { query_.to_tx(confirmed->hash(false)) });
    BC_REQUIRE(!confirm(confirmed).is_terminal());
    BC_REQUIRE(bumped(3));
    node_.compact_pool();
    BC_REQUIRE_EQUAL(submit(package({ fresh })).first, node::error::success);
    BC_REQUIRE_EQUAL(query_.pool_records(), 1u);
    BC_REQUIRE_EQUAL(query_.pool.to_pool_row(query_.to_tx(fresh->hash(false))).value, 0u);

    const auto events = record();
    node_.set_relay_rate(slot, 10'000);
    BC_REQUIRE(!get_confirmable_txs().first);
    BC_REQUIRE(recorded(events) == expected);
}

BC_AUTO_TEST_SUITE_END()
