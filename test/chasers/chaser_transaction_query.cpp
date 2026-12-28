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
#include "chaser_transaction_setup_fixture.hpp"

BC_AUTO_TEST_SUITE(chaser_transaction_query_tests)

// build_template

BC_FIXTURE_TEST_CASE(chaser_transaction__build_template__relay_disabled__pooling_disabled, chaser_transaction_setup_fixture)
{
    const auto [ec, height, links] = build_template();
    BC_REQUIRE_EQUAL(ec, node::error::pooling_disabled);
    BC_REQUIRE(links.empty());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__build_template__empty_pool__empty_at_next_height, chaser_transaction_pooling_setup_fixture)
{
    const auto [ec, height, links] = build_template();
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(height, 2u);
    BC_REQUIRE(links.empty());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__build_template__parent_and_child__parent_first, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(first->hash(false), parent_value);
    const auto result = submit(package({ first, second }));
    const auto [ec, height, links] = build_template();
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(links.size(), 2u);
    BC_REQUIRE_EQUAL(links.front(), query_.to_tx(first->hash(false)));
    BC_REQUIRE_EQUAL(links.back(), query_.to_tx(second->hash(false)));
}

BC_FIXTURE_TEST_CASE(chaser_transaction__build_template__conflict__higher_fee_only, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(sub1(parent_value));
    const auto first_result = submit(package({ first }));
    const auto second_result = submit(package({ second }));
    const auto [ec, height, links] = build_template();
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(links.size(), 1u);
    BC_REQUIRE_EQUAL(links.front(), query_.to_tx(second->hash(false)));
}

BC_FIXTURE_TEST_CASE(chaser_transaction__build_template__child_of_losing_rival__excluded, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto child = spend(first->hash(false), parent_value);
    const auto second = spend(sub1(parent_value));
    const auto first_result = submit(package({ first, child }));
    const auto second_result = submit(package({ second }));
    const auto [ec, height, links] = build_template();
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(links.size(), 1u);
    BC_REQUIRE_EQUAL(links.front(), query_.to_tx(second->hash(false)));
}

// First of the brood (2,000) and its 70 children (400 each) outbid the rival (10,000).
BC_FIXTURE_TEST_CASE(chaser_transaction__build_template__children_over_members_outbid_rival__parent_and_children, chaser_transaction_pooling_setup_fixture)
{
    const auto rival = spend(parent_value - 10'000);
    const auto txs = brood(70, 1'400, 1'000);
    const auto rival_result = submit(package({ rival }));
    const auto result = submit(package(txs));
    const auto [ec, height, links] = build_template();
    BC_REQUIRE_EQUAL(rival_result.first, node::error::success);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(links.size(), 71u);
    BC_REQUIRE_EQUAL(links.front(), query_.to_tx(txs.front()->hash(false)));
}

// Rival (40,000) outbids the first of the brood (2,000) and its 70 children (400 each).
BC_FIXTURE_TEST_CASE(chaser_transaction__build_template__rival_outbids_children_over_members__rival_only, chaser_transaction_pooling_setup_fixture)
{
    const auto rival = spend(parent_value - 40'000);
    const auto txs = brood(70, 1'400, 1'000);
    const auto rival_result = submit(package({ rival }));
    const auto result = submit(package(txs));
    const auto [ec, height, links] = build_template();
    BC_REQUIRE_EQUAL(rival_result.first, node::error::success);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(links.size(), 1u);
    BC_REQUIRE_EQUAL(links.front(), query_.to_tx(rival->hash(false)));
}

BC_FIXTURE_TEST_CASE(chaser_transaction__build_template__children_over_members_built_again__same, chaser_transaction_pooling_setup_fixture)
{
    const auto rival = spend(parent_value - 10'000);
    const auto txs = brood(70, 1'400, 1'000);
    const auto rival_result = submit(package({ rival }));
    const auto result = submit(package(txs));
    const auto first = build_template();
    const auto [ec, height, links] = build_template();
    BC_REQUIRE_EQUAL(rival_result.first, node::error::success);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(links.size(), 71u);
    BC_REQUIRE_EQUAL(links, std::get<2>(first));
}

// Child of the rival (25,000) is pooled after a template, so the rival and its child (35,000) outbid the brood (30,000).
BC_FIXTURE_TEST_CASE(chaser_transaction__build_template__children_over_members_rival_child_pooled__rival_and_child, chaser_transaction_pooling_setup_fixture)
{
    const auto rival = spend(parent_value - 10'000);
    const auto child = spend(rival->hash(false), parent_value - 35'000);
    const auto txs = brood(70, 1'400, 1'000);
    const auto rival_result = submit(package({ rival }));
    const auto result = submit(package(txs));
    const auto first = build_template();
    const auto child_result = submit(package({ child }));
    const auto [ec, height, links] = build_template();
    BC_REQUIRE_EQUAL(rival_result.first, node::error::success);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(child_result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(std::get<2>(first).size(), 71u);
    BC_REQUIRE_EQUAL(links.size(), 2u);
    BC_REQUIRE_EQUAL(links.front(), query_.to_tx(rival->hash(false)));
    BC_REQUIRE_EQUAL(links.back(), query_.to_tx(child->hash(false)));
}

BC_FIXTURE_TEST_CASE(chaser_transaction__build_template__reduced__links_leaves_fees_and_no_details, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value - 300u);
    const auto second = spend(first->hash(false), parent_value - 800u);
    const auto result = submit(package({ first, second }));
    const auto [ec, out, txs] = build_template(false);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(out.links.size(), 2u);
    BC_REQUIRE(out.witness_leaves == system::hashes({ system::null_hash, first->hash(true), second->hash(true) }));
    BC_REQUIRE_EQUAL(out.fees, 800u);
    BC_REQUIRE(txs.empty());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__build_template__detailed__child_depends_on_parent, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value - 300u);
    const auto second = spend(first->hash(false), parent_value - 800u);
    const auto result = submit(package({ first, second }));
    const auto [ec, out, txs] = build_template(true);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(out.links.size(), 2u);
    BC_REQUIRE_EQUAL(txs.size(), 2u);
    BC_REQUIRE(txs.front().wtxid == first->hash(true));
    BC_REQUIRE_EQUAL(txs.front().fee, 300u);
    BC_REQUIRE(txs.front().parents.empty());
    BC_REQUIRE_EQUAL(txs.back().fee, 500u);
    BC_REQUIRE(txs.back().parents == std::vector<size_t>{ 0u });
}

// get_confirmable_txs

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_txs__relay_disabled__pooling_disabled, chaser_transaction_setup_fixture)
{
    const auto [ec, links] = get_confirmable_txs();
    BC_REQUIRE_EQUAL(ec, node::error::pooling_disabled);
    BC_REQUIRE(links.empty());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_txs__not_current__pooling_disabled, chaser_transaction_relay_setup_fixture)
{
    const auto [ec, links] = get_confirmable_txs();
    BC_REQUIRE_EQUAL(ec, node::error::pooling_disabled);
    BC_REQUIRE(links.empty());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_txs__empty_pool__empty, chaser_transaction_pooling_setup_fixture)
{
    const auto [ec, links] = get_confirmable_txs();
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE(links.empty());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_txs__parent_and_child__pool_order, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(first->hash(false), parent_value);
    const auto result = submit(package({ first, second }));
    const auto [ec, links] = get_confirmable_txs();
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(links.size(), 2u);
    BC_REQUIRE_EQUAL(links.front(), query_.to_tx(first->hash(false)));
    BC_REQUIRE_EQUAL(links.back(), query_.to_tx(second->hash(false)));
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_txs__relay_off_pooled_row__pooling_disabled, chaser_transaction_relay_off_setup_fixture)
{
    const auto [ec, links] = get_confirmable_txs();
    BC_REQUIRE_EQUAL(ec, node::error::pooling_disabled);
    BC_REQUIRE(links.empty());
}

// get_confirmable_fees

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_fees__relay_disabled__pooling_disabled, chaser_transaction_setup_fixture)
{
    const auto [ec, rates] = get_confirmable_fees();
    BC_REQUIRE_EQUAL(ec, node::error::pooling_disabled);
    BC_REQUIRE(rates.empty());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_fees__not_current__pooling_disabled, chaser_transaction_relay_setup_fixture)
{
    const auto [ec, rates] = get_confirmable_fees();
    BC_REQUIRE_EQUAL(ec, node::error::pooling_disabled);
    BC_REQUIRE(rates.empty());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_fees__empty_pool__empty, chaser_transaction_pooling_setup_fixture)
{
    const auto [ec, rates] = get_confirmable_fees();
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE(rates.empty());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_fees__pooled_tx__fee_and_size, chaser_transaction_pooling_setup_fixture)
{
    const auto tx = spend(parent_value - 1'000);
    const auto result = submit(package({ tx }));
    const auto [ec, rates] = get_confirmable_fees();
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(rates.size(), 1u);
    BC_REQUIRE_EQUAL(rates.front().fee, 1'000u);
    BC_REQUIRE_EQUAL(rates.front().bytes, tx->virtual_size());
    BC_REQUIRE_EQUAL(rates.front().pooled_height, 2u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_fees__relay_off_pooled_row__pooling_disabled, chaser_transaction_relay_off_setup_fixture)
{
    const auto [ec, rates] = get_confirmable_fees();
    BC_REQUIRE_EQUAL(ec, node::error::pooling_disabled);
    BC_REQUIRE(rates.empty());
}

// get_unconfirmed_totals

BC_FIXTURE_TEST_CASE(chaser_transaction__get_unconfirmed_totals__no_receipts__zeros, chaser_transaction_pooling_setup_fixture)
{
    const auto [ec, total, txs, confirmable] = get_unconfirmed_totals({});
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(total.funded_count, 0u);
    BC_REQUIRE_EQUAL(txs, 0u);
    BC_REQUIRE_EQUAL(confirmable, 0u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_unconfirmed_totals__pooled_tx__its_value, chaser_transaction_pooling_setup_fixture)
{
    const auto tx = spend(parent_value - 1'000);
    const auto result = submit(package({ tx }));
    const auto link = query_.to_tx(tx->hash(false));
    const auto [ec, total, txs, confirmable] = get_unconfirmed_totals({ { link.value, 42u, {} } });
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(total.funded_value, 42u);
    BC_REQUIRE_EQUAL(txs, 1u);
    BC_REQUIRE_EQUAL(confirmable, 1u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_unconfirmed_totals__tx_not_pooled__zeros, chaser_transaction_pooling_setup_fixture)
{
    const auto [ec, total, txs, confirmable] = get_unconfirmed_totals({ { 0u, 42u, {} } });
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(total.funded_count, 0u);
    BC_REQUIRE_EQUAL(txs, 0u);
    BC_REQUIRE_EQUAL(confirmable, 0u);
}

// get_pool_states

BC_FIXTURE_TEST_CASE(chaser_transaction__get_pool_states__not_pooled__empty, chaser_transaction_pooling_setup_fixture)
{
    const auto [ec, states] = get_pool_states({ 0u });
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE(states.empty());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_pool_states__pooled_tx__confirmable_and_fee, chaser_transaction_pooling_setup_fixture)
{
    const auto tx = spend(parent_value - 1'000);
    const auto result = submit(package({ tx }));
    const auto link = query_.to_tx(tx->hash(false));
    const auto [ec, states] = get_pool_states({ 0u, link.value });
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(states.size(), 1u);
    BC_REQUIRE(states.at(link.value).state == database::tx_state::confirmable);
    BC_REQUIRE_EQUAL(states.at(link.value).fee, 1'000u);
}

// conflicts

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_txs__rivals_with_conflicts__both, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(sub1(parent_value));
    const auto first_result = submit(package({ first }));
    const auto second_result = submit(package({ second }));
    const auto [ec, links] = get_confirmable_txs(true);
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(links.size(), 2u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_txs__rivals_without_conflicts__higher_fee, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(sub1(parent_value));
    const auto first_result = submit(package({ first }));
    const auto second_result = submit(package({ second }));
    const auto second_link = query_.to_tx(second->hash(false));
    const auto [ec, links] = get_confirmable_txs(false);
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(links, database::tx_links{ second_link.value });
}

// First of the brood (2,000) and its 70 children (400 each) outbid the rival (10,000).
BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_txs__children_over_members_outbid_rival__parent_and_children, chaser_transaction_pooling_setup_fixture)
{
    const auto rival = spend(parent_value - 10'000);
    const auto txs = brood(70, 1'400, 1'000);
    const auto rival_result = submit(package({ rival }));
    const auto result = submit(package(txs));
    const auto [ec, links] = get_confirmable_txs(false);
    BC_REQUIRE_EQUAL(rival_result.first, node::error::success);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(links.size(), 71u);
    BC_REQUIRE_EQUAL(links.front(), query_.to_tx(txs.front()->hash(false)).value);
}

// Rival (40,000) outbids the first of the brood (2,000) and its 70 children (400 each).
BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_txs__rival_outbids_children_over_members__rival_only, chaser_transaction_pooling_setup_fixture)
{
    const auto rival = spend(parent_value - 40'000);
    const auto txs = brood(70, 1'400, 1'000);
    const auto rival_result = submit(package({ rival }));
    const auto result = submit(package(txs));
    const auto rival_link = query_.to_tx(rival->hash(false));
    const auto [ec, links] = get_confirmable_txs(false);
    BC_REQUIRE_EQUAL(rival_result.first, node::error::success);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(links, database::tx_links{ rival_link.value });
}

// First of the brood (2,000) and its 70 children (400 each) outbid the rival (10,000).
BC_FIXTURE_TEST_CASE(chaser_transaction__get_pool_states__children_over_members_outbid_rival__rival_unconfirmable, chaser_transaction_pooling_setup_fixture)
{
    const auto rival = spend(parent_value - 10'000);
    const auto txs = brood(70, 1'400, 1'000);
    const auto rival_result = submit(package({ rival }));
    const auto result = submit(package(txs));
    const auto rival_link = query_.to_tx(rival->hash(false));
    const auto first_link = query_.to_tx(txs.front()->hash(false));
    const auto [ec, states] = get_pool_states({ rival_link.value, first_link.value }, false);
    BC_REQUIRE_EQUAL(rival_result.first, node::error::success);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE(states.at(rival_link.value).state == database::tx_state::unconfirmable);
    BC_REQUIRE(states.at(first_link.value).state == database::tx_state::confirmable);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_fees__rivals_without_conflicts__higher_fee, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(sub1(parent_value));
    const auto first_result = submit(package({ first }));
    const auto second_result = submit(package({ second }));
    const auto [ec, rates] = get_confirmable_fees(false);
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(rates.size(), 1u);
    BC_REQUIRE_EQUAL(rates.front().fee, 1u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_times__rivals_without_conflicts__higher_fee, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(sub1(parent_value));
    const auto first_result = submit(package({ first }));
    const auto second_result = submit(package({ second }));
    const auto second_link = query_.to_tx(second->hash(false));
    const auto [ec, times] = get_confirmable_times(false);
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(times.size(), 1u);
    BC_REQUIRE_EQUAL(times.front().tx, second_link.value);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_entries__rivals_without_conflicts__higher_fee, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(sub1(parent_value));
    const auto first_result = submit(package({ first }));
    const auto second_result = submit(package({ second }));
    const auto second_link = query_.to_tx(second->hash(false));
    const auto [ec, entries] = get_confirmable_entries(false);
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(entries.size(), 1u);
    BC_REQUIRE_EQUAL(entries.front().tx, second_link.value);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_pool_states__rivals_without_conflicts__lower_fee_unconfirmable, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(sub1(parent_value));
    const auto first_result = submit(package({ first }));
    const auto second_result = submit(package({ second }));
    const auto first_link = query_.to_tx(first->hash(false));
    const auto second_link = query_.to_tx(second->hash(false));
    const auto [ec, states] = get_pool_states({ first_link.value, second_link.value }, false);
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE(states.at(first_link.value).state == database::tx_state::unconfirmable);
    BC_REQUIRE(states.at(second_link.value).state == database::tx_state::confirmable);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_pool_entries__rivals_without_conflicts__higher_fee_only, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(sub1(parent_value));
    const auto first_result = submit(package({ first }));
    const auto second_result = submit(package({ second }));
    const auto first_link = query_.to_tx(first->hash(false));
    const auto second_link = query_.to_tx(second->hash(false));
    const auto [ec, entries] = get_pool_entries({ first_link.value, second_link.value }, false);
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(entries.size(), 1u);
    BC_REQUIRE_EQUAL(entries.front().tx, second_link.value);
}

// get_pool_components

BC_FIXTURE_TEST_CASE(chaser_transaction__get_pool_components__not_pooled__empty, chaser_transaction_pooling_setup_fixture)
{
    const auto [ec, components] = get_pool_components(database::pool_receipts{ { 0u, 0u, {} } });
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE(components.empty());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_pool_components__rivals__one_complete, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(sub1(parent_value));
    const auto first_result = submit(package({ first }));
    const auto second_result = submit(package({ second }));
    const auto first_link = query_.to_tx(first->hash(false));
    const auto second_link = query_.to_tx(second->hash(false));
    const auto [ec, components] = get_pool_components(database::pool_receipts{ { second_link.value, 0u, {} } });
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(components.size(), 1u);
    BC_REQUIRE(components.front().complete);
    BC_REQUIRE_EQUAL(components.front().txs, (database::tx_links{ first_link.value, second_link.value }));
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_unconfirmed_totals__rivals_pessimistic__least, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(sub1(parent_value));
    const auto first_result = submit(package({ first }));
    const auto second_result = submit(package({ second }));
    const auto first_link = query_.to_tx(first->hash(false));
    const auto second_link = query_.to_tx(second->hash(false));
    const auto [ec, total, txs, confirmable] = get_unconfirmed_totals({ { first_link.value, 5u, {} }, { second_link.value, 7u, {} } }, outcome::pessimistic);
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(total.funded_value, 5u);
    BC_REQUIRE_EQUAL(txs, 1u);
    BC_REQUIRE_EQUAL(confirmable, 2u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_unconfirmed_totals__rivals_optimistic__greatest, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(sub1(parent_value));
    const auto first_result = submit(package({ first }));
    const auto second_result = submit(package({ second }));
    const auto first_link = query_.to_tx(first->hash(false));
    const auto second_link = query_.to_tx(second->hash(false));
    const auto [ec, total, txs, confirmable] = get_unconfirmed_totals({ { first_link.value, 5u, {} }, { second_link.value, 7u, {} } }, outcome::optimistic);
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(total.funded_value, 7u);
    BC_REQUIRE_EQUAL(txs, 1u);
    BC_REQUIRE_EQUAL(confirmable, 2u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_unconfirmed_totals__rivals_expected__higher_fee, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(sub1(parent_value));
    const auto first_result = submit(package({ first }));
    const auto second_result = submit(package({ second }));
    const auto first_link = query_.to_tx(first->hash(false));
    const auto second_link = query_.to_tx(second->hash(false));
    const auto [ec, total, txs, confirmable] = get_unconfirmed_totals({ { first_link.value, 9u, {} }, { second_link.value, 7u, {} } }, outcome::expected);
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(total.funded_value, 7u);
    BC_REQUIRE_EQUAL(txs, 1u);
    BC_REQUIRE_EQUAL(confirmable, 2u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_unconfirmed_states__rivals_pessimistic__least_confirmable, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(sub1(parent_value));
    const auto first_result = submit(package({ first }));
    const auto second_result = submit(package({ second }));
    const auto first_link = query_.to_tx(first->hash(false));
    const auto second_link = query_.to_tx(second->hash(false));
    const auto [ec, states] = get_unconfirmed_states({ first_link.value, second_link.value }, { { first_link.value, 5u, {} }, { second_link.value, 7u, {} } }, outcome::pessimistic);
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE(states.at(first_link.value).state == database::tx_state::confirmable);
    BC_REQUIRE(states.at(second_link.value).state == database::tx_state::unconfirmable);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_unconfirmed_states__rivals_optimistic__greatest_confirmable, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(sub1(parent_value));
    const auto first_result = submit(package({ first }));
    const auto second_result = submit(package({ second }));
    const auto first_link = query_.to_tx(first->hash(false));
    const auto second_link = query_.to_tx(second->hash(false));
    const auto [ec, states] = get_unconfirmed_states({ first_link.value, second_link.value }, { { first_link.value, 5u, {} }, { second_link.value, 7u, {} } }, outcome::optimistic);
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE(states.at(first_link.value).state == database::tx_state::unconfirmable);
    BC_REQUIRE(states.at(second_link.value).state == database::tx_state::confirmable);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_unconfirmed_states__rivals_expected__higher_fee_confirmable, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(sub1(parent_value));
    const auto first_result = submit(package({ first }));
    const auto second_result = submit(package({ second }));
    const auto first_link = query_.to_tx(first->hash(false));
    const auto second_link = query_.to_tx(second->hash(false));
    const auto [ec, states] = get_unconfirmed_states({ first_link.value, second_link.value }, { { first_link.value, 9u, {} }, { second_link.value, 7u, {} } }, outcome::expected);
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE(states.at(first_link.value).state == database::tx_state::unconfirmable);
    BC_REQUIRE(states.at(second_link.value).state == database::tx_state::confirmable);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_relatives__lower_fee_rival_without_conflicts__not_found, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(sub1(parent_value));
    const auto first_result = submit(package({ first }));
    const auto second_result = submit(package({ second }));
    const auto first_link = query_.to_tx(first->hash(false));
    const auto [ec, links] = get_confirmable_relatives(first_link, true, false);
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::not_found);
    BC_REQUIRE(links.empty());
}

// get_pool_entries

BC_FIXTURE_TEST_CASE(chaser_transaction__get_pool_entries__relay_disabled__pooling_disabled, chaser_transaction_setup_fixture)
{
    const auto [ec, entries] = get_pool_entries({});
    BC_REQUIRE_EQUAL(ec, node::error::pooling_disabled);
    BC_REQUIRE(entries.empty());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_pool_entries__parent_and_child__relatives, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value - 300);
    const auto second = spend(first->hash(false), parent_value - 800);
    const auto result = submit(package({ first, second }));
    const auto parent = query_.to_tx(first->hash(false));
    const auto child = query_.to_tx(second->hash(false));
    const auto [ec, entries] = get_pool_entries({ child.value, parent.value });
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(entries.size(), 2u);
    BC_REQUIRE_EQUAL(entries.front().tx, child.value);
    BC_REQUIRE_EQUAL(entries.front().totals.fee, 500u);
    BC_REQUIRE_EQUAL(entries.front().parents, database::tx_links{ parent.value });
    BC_REQUIRE_EQUAL(entries.front().ancestors.count, 2u);
    BC_REQUIRE_EQUAL(entries.front().ancestors.fee, 800u);
    BC_REQUIRE_EQUAL(entries.back().tx, parent.value);
    BC_REQUIRE(entries.back().wtxid == first->hash(true));
    BC_REQUIRE_EQUAL(entries.back().children, database::tx_links{ child.value });
    BC_REQUIRE_EQUAL(entries.back().descendants.count, 2u);
}

// get_confirmable_entries

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_entries__relay_disabled__pooling_disabled, chaser_transaction_setup_fixture)
{
    const auto [ec, entries] = get_confirmable_entries();
    BC_REQUIRE_EQUAL(ec, node::error::pooling_disabled);
    BC_REQUIRE(entries.empty());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_entries__parent_and_child__pool_order, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(first->hash(false), parent_value);
    const auto result = submit(package({ first, second }));
    const auto [ec, entries] = get_confirmable_entries();
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(entries.size(), 2u);
    BC_REQUIRE_EQUAL(entries.front().tx, query_.to_tx(first->hash(false)).value);
    BC_REQUIRE_EQUAL(entries.back().tx, query_.to_tx(second->hash(false)).value);
}

// get_confirmable_times

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_times__relay_disabled__pooling_disabled, chaser_transaction_setup_fixture)
{
    const auto [ec, times] = get_confirmable_times();
    BC_REQUIRE_EQUAL(ec, node::error::pooling_disabled);
    BC_REQUIRE(times.empty());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_times__parent_and_child__pool_order, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(first->hash(false), parent_value);
    const auto result = submit(package({ first, second }));
    const auto [ec, times] = get_confirmable_times();
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(times.size(), 2u);
    BC_REQUIRE_EQUAL(times.front().tx, query_.to_tx(first->hash(false)).value);
    BC_REQUIRE_EQUAL(times.back().tx, query_.to_tx(second->hash(false)).value);
}

// get_confirmable_relatives

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_relatives__relay_disabled__pooling_disabled, chaser_transaction_setup_fixture)
{
    const auto [ec, links] = get_confirmable_relatives(0, true);
    BC_REQUIRE_EQUAL(ec, node::error::pooling_disabled);
    BC_REQUIRE(links.empty());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_relatives__parent_and_child__each_other, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(first->hash(false), parent_value);
    const auto result = submit(package({ first, second }));
    const auto parent = query_.to_tx(first->hash(false));
    const auto child = query_.to_tx(second->hash(false));
    const auto ancestors = get_confirmable_relatives(child, true);
    const auto descendants = get_confirmable_relatives(parent, false);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ancestors.first, node::error::success);
    BC_REQUIRE_EQUAL(descendants.first, node::error::success);
    BC_REQUIRE_EQUAL(ancestors.second, database::tx_links{ parent.value });
    BC_REQUIRE_EQUAL(descendants.second, database::tx_links{ child.value });
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_confirmable_relatives__not_pooled__not_found, chaser_transaction_pooling_setup_fixture)
{
    const auto [ec, links] = get_confirmable_relatives(0, true);
    BC_REQUIRE_EQUAL(ec, database::error::not_found);
    BC_REQUIRE(links.empty());
}

// get_relative_entries

BC_FIXTURE_TEST_CASE(chaser_transaction__get_relative_entries__relay_disabled__pooling_disabled, chaser_transaction_setup_fixture)
{
    const auto [ec, entries] = get_relative_entries(0, true);
    BC_REQUIRE_EQUAL(ec, node::error::pooling_disabled);
    BC_REQUIRE(entries.empty());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_relative_entries__child_ancestors__parent_entry, chaser_transaction_pooling_setup_fixture)
{
    const auto first = spend(parent_value);
    const auto second = spend(first->hash(false), parent_value);
    const auto result = submit(package({ first, second }));
    const auto parent = query_.to_tx(first->hash(false));
    const auto child = query_.to_tx(second->hash(false));
    const auto [ec, entries] = get_relative_entries(child, true);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, database::error::success);
    BC_REQUIRE_EQUAL(entries.size(), 1u);
    BC_REQUIRE_EQUAL(entries.front().tx, parent.value);
    BC_REQUIRE_EQUAL(entries.front().children, database::tx_links{ child.value });
}

BC_FIXTURE_TEST_CASE(chaser_transaction__get_relative_entries__not_pooled__not_found, chaser_transaction_pooling_setup_fixture)
{
    const auto [ec, entries] = get_relative_entries(0, true);
    BC_REQUIRE_EQUAL(ec, database::error::not_found);
    BC_REQUIRE(entries.empty());
}

// estimate

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__relay_disabled__estimate_disabled, chaser_transaction_setup_fixture)
{
    BC_REQUIRE_EQUAL(estimate(0).first, node::error::estimate_disabled);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__not_current__estimate_premature, chaser_transaction_relay_setup_fixture)
{
    BC_REQUIRE_EQUAL(estimate(0).first, node::error::estimate_premature);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__unknown_mode__estimate_false, chaser_transaction_pooling_setup_fixture)
{
    BC_REQUIRE_EQUAL(estimate(0, node::estimate_mode::unknown).first, node::error::estimate_false);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__target_at_horizon__estimate_false, chaser_transaction_pooling_setup_fixture)
{
    BC_REQUIRE_EQUAL(estimate(node::maximum_estimate_horizon).first, node::error::estimate_false);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__no_block_space__estimate_false, chaser_transaction_reserve_setup_fixture)
{
    BC_REQUIRE_EQUAL(estimate(0).first, node::error::estimate_false);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__empty_pool__zero, chaser_transaction_pooling_setup_fixture)
{
    const auto [ec, rate] = estimate(0);
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE_EQUAL(rate, 0u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__empty_pool_minimum_fee_rate__minimum_fee_rate, chaser_transaction_fee_setup_fixture)
{
    const auto [ec, rate] = estimate(0);
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE_EQUAL(rate, 1'526u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__full_block__above_lowest_take, chaser_transaction_single_setup_fixture)
{
    const auto first = spend(parent_value - 1'000);
    const auto second = spend(first->hash(false), parent_value - 3'000);
    const auto result = submit(package({ first, second }));
    const auto [ec, rate] = estimate(0);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE_EQUAL(rate, 16'394u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__full_block_without_room__estimate_false, chaser_transaction_room_setup_fixture)
{
    const auto first = spend(parent_value - 1'000);
    const auto second = spend(first->hash(false), parent_value - 3'000);
    const auto result = submit(package({ first, second }));
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(estimate(0).first, node::error::estimate_false);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__open_block__zero, chaser_transaction_single_setup_fixture)
{
    const auto first = spend(parent_value - 1'000);
    const auto second = spend(first->hash(false), parent_value - 3'000);
    const auto result = submit(package({ first, second }));
    const auto [ec, rate] = estimate(1);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE_EQUAL(rate, 0u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__after_template__continued, chaser_transaction_single_setup_fixture)
{
    const auto first = spend(parent_value - 1'000);
    const auto second = spend(first->hash(false), parent_value - 3'000);
    const auto result = submit(package({ first, second }));
    const auto [built_ec, height, links] = build_template();
    const auto next = estimate(0);
    const auto after = estimate(1);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(built_ec, database::error::success);
    BC_REQUIRE_EQUAL(links.size(), 1u);
    BC_REQUIRE_EQUAL(next.first, node::error::success);
    BC_REQUIRE_EQUAL(next.second, 16'394u);
    BC_REQUIRE_EQUAL(after.first, node::error::success);
    BC_REQUIRE_EQUAL(after.second, 0u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__pool_written_projection_held__unchanged, chaser_transaction_held_setup_fixture)
{
    const auto first = spend(parent_value - 1'000);
    const auto second = spend(first->hash(false), parent_value - 3'000);
    const auto first_result = submit(package({ first }));
    const auto before = estimate(0);
    const auto second_result = submit(package({ second }));
    const auto after = estimate(0);
    const auto deeper = estimate(1);
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(before.first, node::error::success);
    BC_REQUIRE_EQUAL(before.second, 0u);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE_EQUAL(after.first, node::error::success);
    BC_REQUIRE_EQUAL(after.second, 0u);
    BC_REQUIRE_EQUAL(deeper.first, node::error::success);
    BC_REQUIRE_EQUAL(deeper.second, 0u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__block_organized_projection_held__projected_again, chaser_transaction_held_setup_fixture)
{
    const auto first = spend(parent_value - 1'000);
    const auto second = spend(first->hash(false), parent_value - 3'000);
    const auto first_result = submit(package({ first }));
    const auto before = estimate(0);
    const auto second_result = submit(package({ second }));
    const auto confirmed = !confirm().is_terminal();
    const auto current = bumped(3);
    const auto after = estimate(0);
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(before.first, node::error::success);
    BC_REQUIRE_EQUAL(before.second, 0u);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE(confirmed);
    BC_REQUIRE(current);
    BC_REQUIRE_EQUAL(after.first, node::error::success);
    BC_REQUIRE_EQUAL(after.second, 16'394u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__pool_written__projected_again, chaser_transaction_live_setup_fixture)
{
    const auto first = spend(parent_value - 1'000);
    const auto second = spend(first->hash(false), parent_value - 3'000);
    const auto first_result = submit(package({ first }));
    const auto before = estimate(0);
    const auto second_result = submit(package({ second }));
    const auto after = estimate(0);
    BC_REQUIRE_EQUAL(first_result.first, node::error::success);
    BC_REQUIRE_EQUAL(before.first, node::error::success);
    BC_REQUIRE_EQUAL(before.second, 0u);
    BC_REQUIRE_EQUAL(second_result.first, node::error::success);
    BC_REQUIRE_EQUAL(after.first, node::error::success);
    BC_REQUIRE_EQUAL(after.second, 16'394u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__basic_after_block__no_arrivals, chaser_transaction_single_setup_fixture)
{
    const auto first = spend(parent_value - 1'000);
    const auto second = spend(first->hash(false), parent_value - 3'000);
    const auto result = submit(package({ first, second }));
    const auto confirmed = !confirm().is_terminal();
    const auto current = bumped(3);
    const auto [ec, rate] = estimate(1, node::estimate_mode::basic);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE(confirmed);
    BC_REQUIRE(current);
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE_EQUAL(rate, 0u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__economical_after_block__arrivals_fill_open_block, chaser_transaction_single_setup_fixture)
{
    const auto first = spend(parent_value - 1'000);
    const auto second = spend(first->hash(false), parent_value - 3'000);
    const auto result = submit(package({ first, second }));
    const auto confirmed = !confirm().is_terminal();
    const auto current = bumped(3);
    const auto [ec, rate] = estimate(1, node::estimate_mode::economical);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE(confirmed);
    BC_REQUIRE(current);
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE_EQUAL(rate, 16'394u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__conservative_after_block__arrivals_fill_open_block, chaser_transaction_single_setup_fixture)
{
    const auto first = spend(parent_value - 1'000);
    const auto second = spend(first->hash(false), parent_value - 3'000);
    const auto result = submit(package({ first, second }));
    const auto confirmed = !confirm().is_terminal();
    const auto current = bumped(3);
    const auto [ec, rate] = estimate(1, node::estimate_mode::conservative);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE(confirmed);
    BC_REQUIRE(current);
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE_EQUAL(rate, 16'394u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__geometric_after_block__arrivals_fill_open_block, chaser_transaction_single_setup_fixture)
{
    const auto first = spend(parent_value - 1'000);
    const auto second = spend(first->hash(false), parent_value - 3'000);
    const auto result = submit(package({ first, second }));
    const auto confirmed = !confirm().is_terminal();
    const auto current = bumped(3);
    const auto [ec, rate] = estimate(1, node::estimate_mode::geometric);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE(confirmed);
    BC_REQUIRE(current);
    BC_REQUIRE_EQUAL(ec, node::error::success);
    BC_REQUIRE_EQUAL(rate, 16'394u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__economical_after_compaction__arrivals_held, chaser_transaction_single_compacting_setup_fixture)
{
    const auto first = spend(parent_value - 1'000);
    const auto second = spend(first->hash(false), parent_value - 3'000);
    const auto third = spend(second->hash(false), parent_value - 5'000);
    const auto result = submit(package({ first, second, third }));
    const auto confirmed = !confirm(first).is_terminal();
    const auto current = bumped(3);
    node_.compact_pool();
    const auto basic = estimate(1, node::estimate_mode::basic);
    const auto economical = estimate(1, node::estimate_mode::economical);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE(confirmed);
    BC_REQUIRE(current);
    BC_REQUIRE_EQUAL(query_.pool_records(), 2u);
    BC_REQUIRE_EQUAL(basic.first, node::error::success);
    BC_REQUIRE_EQUAL(basic.second, 0u);
    BC_REQUIRE_EQUAL(economical.first, node::error::success);
    BC_REQUIRE_EQUAL(economical.second, 32'787u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__economical_at_open__arrivals_seeded, chaser_transaction_paid_setup_fixture)
{
    const auto first = spend(paid().hash(false), parent_value - 11'000);
    const auto second = spend(first->hash(false), parent_value - 13'000);
    const auto result = submit(package({ first, second }));
    const auto basic = estimate(1, node::estimate_mode::basic);
    const auto economical = estimate(1, node::estimate_mode::economical);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(basic.first, node::error::success);
    BC_REQUIRE_EQUAL(basic.second, 0u);
    BC_REQUIRE_EQUAL(economical.first, node::error::success);
    BC_REQUIRE_EQUAL(economical.second, 16'394u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__estimate__geometric_at_coalesced__arrivals_seeded, chaser_transaction_candidate_paid_setup_fixture)
{
    const auto current = bumped(3);
    const auto first = spend(paid().hash(false), parent_value - 11'000);
    const auto second = spend(first->hash(false), parent_value - 13'000);
    const auto result = submit(package({ first, second }));
    const auto geometric = estimate(1, node::estimate_mode::geometric);
    BC_REQUIRE(current);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(geometric.first, node::error::success);
    BC_REQUIRE_EQUAL(geometric.second, 16'394u);
}

BC_AUTO_TEST_SUITE_END()
