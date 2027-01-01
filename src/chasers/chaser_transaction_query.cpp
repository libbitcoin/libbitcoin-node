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
#include <bitcoin/node/chasers/chaser_transaction.hpp>

#include <bitcoin/node/chasers/chaser.hpp>
#include <bitcoin/node/define.hpp>
#include <bitcoin/node/full_node.hpp>

namespace libbitcoin {
namespace node {

#define CLASS chaser_transaction

using namespace system;
using namespace system::chain;
using namespace std::placeholders;

BC_PUSH_WARNING(NO_THROW_IN_NOEXCEPT)
BC_PUSH_WARNING(NO_VALUE_OR_CONST_REF_SHARED_PTR)

// queries
// ----------------------------------------------------------------------------

// The count of blocks within the target, from the next block as zero.
size_t chaser_transaction::blocks_of(size_t target, estimate_mode mode) NOEXCEPT
{
    const auto blocks = add1(target);
    switch (mode)
    {
        case estimate_mode::economical:
        case estimate_mode::conservative:
            return std::max(blocks, minimum_estimate_blocks);
        default:
            return blocks;
    }
}

// The weight left below the estimate in a block of the space.
uint64_t chaser_transaction::room_of(uint64_t space, uint32_t room,
    estimate_mode mode) NOEXCEPT
{
    switch (mode)
    {
        case estimate_mode::economical:
            return floored_divide(space, economical_estimate_room);
        case estimate_mode::conservative:
            return floored_divide(space, conservative_estimate_room);
        default:
            return ceilinged_multiply<uint64_t>(room, light_weight_factor);
    }
}

// The size arriving in each of count blocks at or above the rate.
uint64_t chaser_transaction::arriving(const query::pool_arrivals& arrivals,
    uint64_t rate, size_t count, estimate_mode mode) NOEXCEPT
{
    using algorithm = pool::algorithm;
    uint64_t size{};

    switch (mode)
    {
        case estimate_mode::geometric:
        {
            for (const auto& takes: std::views::reverse(arrivals))
            {
                const auto above = algorithm::above(takes, rate);
                size = to_half(ceilinged_add(size, above));
            }

            return size;
        }
        case estimate_mode::economical:
        {
            const auto window = economical_estimate_window;
            const auto intervals = std::min(arrivals.size(), window);
            for (size_t age{}; age < intervals; ++age)
            {
                const auto above = algorithm::above(arrivals.at(age), rate);
                size = ceilinged_add(size, above);
            }

            return is_zero(intervals) ? size : floored_divide(size, intervals);
        }
        case estimate_mode::conservative:
        {
            std::array<uint64_t, conservative_estimate_window> sizes{};
            const auto intervals = std::min(arrivals.size(), sizes.size());
            for (size_t age{}; age < intervals; ++age)
                sizes.at(age) = algorithm::above(arrivals.at(age), rate);

            const auto worst = std::min(count * conservative_estimate_worst,
                intervals);
            const auto first = sizes.begin();
            std::partial_sort(first, std::next(first, worst),
                std::next(first, intervals), std::greater<>{});

            for (size_t index{}; index < worst; ++index)
                size = ceilinged_add(size, sizes.at(index));

            const auto mean = is_zero(worst) ? size :
                floored_divide(size, possible_wide_cast<uint64_t>(worst));

            return std::max(mean, arriving(arrivals, rate, count,
                estimate_mode::economical));
        }
        default:
        {
            return size;
        }
    }
}

uint64_t chaser_transaction::pool_generation() const NOEXCEPT
{
    return generation_.load(std::memory_order_relaxed);
}

void chaser_transaction::build_template(bool detailed,
    template_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_build_template, detailed, std::move(handler));
}

void chaser_transaction::build_successors(
    const template_projection::ptr& projection, size_t count,
    successors_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_build_successors, projection, count, std::move(handler));
}

void chaser_transaction::compact_pool() NOEXCEPT
{
    if (closed())
        return;

    POST(do_compact);
}

void chaser_transaction::estimate(size_t target, estimate_mode mode,
    estimate_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_estimate, target, mode, std::move(handler));
}

void chaser_transaction::get_top_state(state_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_get_top_state, std::move(handler));
}

void chaser_transaction::get_confirmable_txs(bool conflicts,
    confirmable_txs_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_get_confirmable_txs, conflicts, std::move(handler));
}

void chaser_transaction::get_projection(size_t count,
    projection_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_get_projection, count, std::move(handler));
}

void chaser_transaction::get_confirmable_fees(bool conflicts,
    confirmable_fees_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_get_confirmable_fees, conflicts, std::move(handler));
}

void chaser_transaction::get_unconfirmed_totals(
    const pool_receipts_cptr& receipts, database::pool_outcome outcome,
    unconfirmed_totals_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_get_unconfirmed_totals, receipts, outcome, std::move(handler));
}

void chaser_transaction::get_pool_states(const tx_links_cptr& links,
    bool conflicts, pool_states_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_get_pool_states, links, conflicts, std::move(handler));
}

void chaser_transaction::get_unconfirmed_states(const tx_links_cptr& links,
    const pool_receipts_cptr& receipts, database::pool_outcome outcome,
    pool_states_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_get_unconfirmed_states, links, receipts, outcome,
        std::move(handler));
}

void chaser_transaction::get_pool_entries(const tx_links_cptr& links,
    bool conflicts, pool_entries_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_get_pool_entries, links, conflicts, std::move(handler));
}

void chaser_transaction::get_pool_components(
    const pool_receipts_cptr& receipts,
    pool_components_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_get_pool_components, receipts, std::move(handler));
}

void chaser_transaction::get_confirmable_entries(bool conflicts,
    pool_entries_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_get_confirmable_entries, conflicts, std::move(handler));
}

void chaser_transaction::get_confirmable_times(bool conflicts,
    pool_times_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_get_confirmable_times, conflicts, std::move(handler));
}

void chaser_transaction::get_confirmable_relatives(const tx_links_cptr& links,
    bool ancestors, bool conflicts,
    confirmable_txs_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_get_confirmable_relatives, links, ancestors, conflicts,
        std::move(handler));
}

void chaser_transaction::get_relative_entries(const tx_links_cptr& links,
    bool ancestors, bool conflicts,
    pool_entries_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_get_relative_entries, links, ancestors, conflicts,
        std::move(handler));
}

// private
void chaser_transaction::do_build_template(bool detailed,
    const template_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        handler(network::error::service_stopped, {}, {}, {}, {}, {});
        return;
    }

    if (!pooling_)
    {
        handler(error::pooling_disabled, {}, {}, {}, {}, {});
        return;
    }

    // The template is the first block of a projection.
    const auto& query = archive();
    const auto projection = to_shared<template_projection>();
    const auto built = to_shared<database::pool_template>();
    const auto txs = to_shared<database::template_txs>();
    const auto start = now();
    const auto ok = query.pool.get_pool_template(*built,
        projection->projection, resolution_, block_limit()) && (!detailed ||
        query.pool.get_template_txs(*txs, built->links));

    report(pool_scan::template_, start);
    if (!ok)
    {
        handler(fault(database::error::integrity), {}, {}, {}, {}, {});
        return;
    }

    projection->compactions = compactions_;
    handler(database::error::success, context_.pool, context_.previous, built,
        txs, projection);
}

// private
// Rows of a projection are of the pool it was resolved from.
void chaser_transaction::do_build_successors(
    const template_projection::ptr& projection, size_t count,
    const successors_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    if (!pooling_)
    {
        handler(error::pooling_disabled, {});
        return;
    }

    if (projection->compactions != compactions_)
    {
        handler(error::success, {});
        return;
    }

    const auto built = to_shared<database::pool_templates>();
    const auto start = now();
    const auto ok = archive().pool.get_pool_successors(*built,
        projection->projection, count, block_limit());

    report(pool_scan::projection, start);
    if (!ok)
    {
        handler(fault(database::error::integrity), {});
        return;
    }

    handler(database::error::success, built);
}

// private
void chaser_transaction::do_estimate(size_t target, estimate_mode mode,
    const estimate_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    if (!network_settings().enable_relay)
    {
        handler(error::estimate_disabled, {});
        return;
    }

    if (!pooling_)
    {
        handler(error::estimate_premature, {});
        return;
    }

    if (mode == estimate_mode::unknown || target >= maximum_estimate_horizon)
    {
        handler(error::estimate_false, {});
        return;
    }

    const auto& settings = node_settings().pool;
    const auto count = blocks_of(target, mode);
    const auto limit = block_limit();
    if (!project(count))
    {
        handler(fault(database::error::integrity), {});
        return;
    }

    const auto arrive = [&](uint64_t rate) NOEXCEPT
    {
        return arriving(estimate_.arrivals, rate, count, mode);
    };

    using algorithm = pool::algorithm;
    const auto space = limit.weight;
    const auto room = room_of(space, settings.estimate_room, mode);
    const auto rate = algorithm::estimate(estimate_.projection, count, space,
        room, arrive);
    if (rate == max_uint64)
    {
        handler(error::estimate_false, {});
        return;
    }

    handler(error::success, std::max(rate, settings.minimum_fee_rate_()));
}

// private
void chaser_transaction::do_get_top_state(
    const state_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    handler(error::success, context_.state);
}

// private
void chaser_transaction::do_get_confirmable_txs(bool conflicts,
    const confirmable_txs_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    if (!pooling_)
    {
        handler(error::pooling_disabled, {});
        return;
    }

    const auto links = to_shared<database::tx_links>();
    const auto start = now();
    const auto ok = archive().pool.get_confirmable_txs(*links, conflicts);
    report(pool_scan::confirmable, start);
    if (!ok)
    {
        handler(fault(database::error::integrity), {});
        return;
    }

    handler(database::error::success, links);
}

// private
void chaser_transaction::do_get_projection(size_t count,
    const projection_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    if (!network_settings().enable_relay)
    {
        handler(error::estimate_disabled, {});
        return;
    }

    if (!pooling_)
    {
        handler(error::estimate_premature, {});
        return;
    }

    const auto blocks = std::min(count, maximum_estimate_horizon);
    if (!project(blocks))
    {
        handler(fault(database::error::integrity), {});
        return;
    }

    pool_blocks taken{ estimate_.projection.blocks };
    if (taken.size() > blocks)
        taken.resize(blocks);

    handler(error::success, to_shared(std::move(taken)));
}

// private
bool chaser_transaction::project(size_t count) NOEXCEPT
{
    BC_ASSERT(stranded());

    const auto& query = archive();
    const auto& settings = node_settings().pool;
    const auto limit = block_limit();
    const auto start = now();

    // Targets estimated while the projection is held are of one pool.
    const auto held = estimate_.estimating &&
        (start - estimate_.estimated) < settings.estimate_cache();

    if (!held)
    {
        estimate_.projection = {};
        estimate_.estimated = start;
    }

    const auto projected = held ?
        query.pool.get_pool_continuation(estimate_.projection, count, limit) :
        query.pool.get_pool_projection(estimate_.projection, resolution_,
            count, limit);

    report(pool_scan::projection, start);
    estimate_.estimating = projected;
    return projected;
}

// private
void chaser_transaction::do_get_confirmable_fees(bool conflicts,
    const confirmable_fees_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    if (!pooling_)
    {
        handler(error::pooling_disabled, {});
        return;
    }

    const auto rates = to_shared<database::fee_rates>();
    const auto start = now();
    const auto ok = archive().pool.get_confirmable_fees(*rates, conflicts);
    report(pool_scan::confirmable, start);
    if (!ok)
    {
        handler(fault(database::error::integrity), {});
        return;
    }

    handler(database::error::success, rates);
}

// private
void chaser_transaction::do_get_unconfirmed_totals(
    const pool_receipts_cptr& receipts, database::pool_outcome outcome,
    const unconfirmed_totals_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        handler(network::error::service_stopped, {}, {}, {});
        return;
    }

    size_t txs{};
    size_t confirmable{};
    database::address_totals totals{};
    if (!archive().pool.get_unconfirmed_totals(totals, txs, confirmable,
        *receipts, outcome))
    {
        handler(fault(database::error::integrity), {}, {}, {});
        return;
    }

    handler(database::error::success, totals, txs, confirmable);
}

// private
void chaser_transaction::do_get_pool_states(const tx_links_cptr& links,
    bool conflicts, const pool_states_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    const auto states = to_shared<database::pool_states>();
    if (!archive().pool.get_pool_states(*states, *links, conflicts))
    {
        handler(fault(database::error::integrity), {});
        return;
    }

    handler(database::error::success, states);
}

// private
void chaser_transaction::do_get_unconfirmed_states(const tx_links_cptr& links,
    const pool_receipts_cptr& receipts, database::pool_outcome outcome,
    const pool_states_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    const auto states = to_shared<database::pool_states>();
    if (!archive().pool.get_unconfirmed_states(*states, *links, *receipts,
        outcome))
    {
        handler(fault(database::error::integrity), {});
        return;
    }

    handler(database::error::success, states);
}

// private
void chaser_transaction::do_get_pool_entries(const tx_links_cptr& links,
    bool conflicts, const pool_entries_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    if (!pooling_)
    {
        handler(error::pooling_disabled, {});
        return;
    }

    const auto entries = to_shared<database::pool_entries>();
    if (!archive().pool.get_pool_entries(*entries, *links, conflicts))
    {
        handler(fault(database::error::integrity), {});
        return;
    }

    handler(database::error::success, entries);
}

// private
void chaser_transaction::do_get_pool_components(
    const pool_receipts_cptr& receipts,
    const pool_components_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    const auto components = to_shared<database::pool_components>();
    if (!archive().pool.get_pool_components(*components, *receipts))
    {
        handler(fault(database::error::integrity), {});
        return;
    }

    handler(database::error::success, components);
}

// private
void chaser_transaction::do_get_confirmable_entries(bool conflicts,
    const pool_entries_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    if (!pooling_)
    {
        handler(error::pooling_disabled, {});
        return;
    }

    database::tx_links links{};
    const auto& pool = archive().pool;
    const auto entries = to_shared<database::pool_entries>();
    if (!pool.get_confirmable_txs(links, conflicts) ||
        !pool.get_pool_entries(*entries, links, conflicts))
    {
        handler(fault(database::error::integrity), {});
        return;
    }

    handler(database::error::success, entries);
}

// private
void chaser_transaction::do_get_confirmable_times(bool conflicts,
    const pool_times_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    if (!pooling_)
    {
        handler(error::pooling_disabled, {});
        return;
    }

    const auto times = to_shared<database::pool_times>();
    if (!archive().pool.get_confirmable_times(*times, conflicts))
    {
        handler(fault(database::error::integrity), {});
        return;
    }

    handler(database::error::success, times);
}

// private
void chaser_transaction::do_get_confirmable_relatives(
    const tx_links_cptr& links, bool ancestors, bool conflicts,
    const confirmable_txs_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    if (!pooling_)
    {
        handler(error::pooling_disabled, {});
        return;
    }

    database::tx_link link{};
    if (const auto ec = get_confirmable(link, *links, conflicts))
    {
        handler(ec, {});
        return;
    }

    const auto& pool = archive().pool;
    const auto relatives = to_shared<database::tx_links>();
    if (!(ancestors ?
        pool.get_confirmable_ancestors(*relatives, link, conflicts) :
        pool.get_confirmable_descendants(*relatives, link, conflicts)))
    {
        handler(fault(database::error::integrity), {});
        return;
    }

    handler(error::success, relatives);
}

// private
void chaser_transaction::do_get_relative_entries(const tx_links_cptr& links,
    bool ancestors, bool conflicts,
    const pool_entries_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    if (!pooling_)
    {
        handler(error::pooling_disabled, {});
        return;
    }

    database::tx_link link{};
    if (const auto ec = get_confirmable(link, *links, conflicts))
    {
        handler(ec, {});
        return;
    }

    const auto& pool = archive().pool;
    database::tx_links relatives{};
    const auto entries = to_shared<database::pool_entries>();
    if (!(ancestors ?
        pool.get_confirmable_ancestors(relatives, link, conflicts) :
        pool.get_confirmable_descendants(relatives, link, conflicts)) ||
        !pool.get_pool_entries(*entries, relatives, conflicts))
    {
        handler(fault(database::error::integrity), {});
        return;
    }

    handler(database::error::success, entries);
}

// protected
code chaser_transaction::get_confirmable(database::tx_link& out,
    const database::tx_links& links, bool conflicts) NOEXCEPT
{
    BC_ASSERT(stranded());

    database::pool_states states{};
    if (!archive().pool.get_pool_states(states, links, conflicts))
        return fault(database::error::integrity);

    const auto confirmable = [&states](const auto& link) NOEXCEPT
    {
        const auto state = states.find(link);
        return state != states.cend() &&
            state->second.state == database::tx_state::confirmable;
    };

    const auto link = std::find_if(links.cbegin(), links.cend(), confirmable);
    if (link == links.cend())
        return database::error::not_found;

    out = *link;
    return error::success;
}

BC_POP_WARNING()
BC_POP_WARNING()

} // namespace node
} // namespace libbitcoin
