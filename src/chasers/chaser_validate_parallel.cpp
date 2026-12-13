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
#include <bitcoin/node/chasers/chaser_validate.hpp>

#include <bitcoin/node/define.hpp>

namespace libbitcoin {
namespace node {

using namespace system;
using namespace database;
using namespace std::chrono;

// Non-coinbase txs of the block that cannot be validated from the pool.
static size_t unpooled_count(const query& query, const header_link& link,
    const chain::context& ctx) NOEXCEPT
{
    size_t count{};
    const auto txs = query.to_transactions(link);
    if (txs.empty())
        return count;

    for (auto tx = std::next(txs.cbegin()); tx != txs.cend(); ++tx)
    {
        pooled_tx out{};
        out.prevouts.resize(query.input_count(*tx));
        if (query.get_pooled(out, *tx, context::from(ctx)))
            ++count;
    }

    return count;
}

// Parallel execution path (concurrent by block).
// ----------------------------------------------------------------------------

void chaser_validate::validate_block(const header_link& link,
    bool bypass) NOEXCEPT
{
    if (closed())
        return;

    code ec{};
    chain::context ctx{};
    bool batched{}, capturing{}, pooled{};
    auto& query = archive();
    const auto start = network::logger::now();
    const auto current = !bypass && is_current_header(link);

    // Block timed only if validated alone, as concurrent ones share processor.
    const auto ticket = validating_.begin();

    if (!query.get_context(ctx, link))
    {
        ec = error::validate3;
    }
    else if (current && ((ec = validate_pooled(pooled, link, ctx))))
    {
        if (!node::error::error_category::contains(ec) &&
            !query.set_block_unconfirmable(link))
            ec = error::validate12;
    }
    else if (pooled)
    {
        ec = complete_pooled(link);
    }
    else if (bypass)
    {
        const auto state = query.get_block_state(link);
        const auto filter = filter_ && !database::is_filtered(state);
        const auto silent = !database::is_scanned(state) &&
            query.is_silent(link, ctx.height);

        ec = complete_view(link, filter, silent, silent &&
            is_silent_capturing(link));
    }
    else
    {
        tx_links conflicts{};
        prevout_spends spends{};
        chain::view::block block
        {
            query.get_wire_block(link, node_witness_),
            node_witness_
        };

        if (!block.is_valid())
        {
            ec = error::validate2;
        }
        else if ((ec = populate(block, spends, conflicts, link, ctx)))
        {
            if (!query.set_block_unconfirmable(link))
                ec = error::validate4;
        }
        else if ((ec = validate(batched, capturing, block, spends, conflicts,
            link, ctx)))
        {
            if (!node::error::error_category::contains(ec) &&
                !query.set_block_unconfirmable(link))
                ec = error::validate5;
        }
    }

    const auto alone = validating_.end(ticket);

    if (!ec && current)
    {
        const auto elapsed = network::logger::now() - start;
        const auto count = duration_cast<microseconds>(elapsed).count();
        const auto duration = limit<size_t>(count);
        std::string timed{ "." };
        if (alone)
        {
            fire(events::validate_usecs, duration);
            timed = " in (" + std::to_string(duration) + ") usecs.";
        }

        if (pooled)
        {
            LOGV("Validated pooled block [" << ctx.height << "] of ("
                << query.get_tx_count(link) << ") txs" << timed);
        }
        else
        {
            LOGV("Validated full block [" << ctx.height << "] of ("
                << query.get_tx_count(link) << ") txs with ("
                << unpooled_count(query, link, ctx) << ") unpooled"
                << timed);
        }
    }

    --validate_backlog_;
    complete_block(ec, link, ctx.height, bypass, batched, capturing);
}

// helpers
// ----------------------------------------------------------------------------

code chaser_validate::populate(chain::view::block& block,
    prevout_spends& spends, tx_links& conflicts, const header_link& link,
    const chain::context& ctx) NOEXCEPT
{
    // Spends identify internal spends allowing confirmation bypass.
    system::data_chunk prevouts{};
    if (!archive().get_block_prevouts(prevouts, spends, conflicts, link))
        return system::error::missing_previous_output;

    // Internal maturity and time locks are verified here, as they are the
    // only necessary confirmation checks for internal spends.
    return block.populate(ctx, std::move(prevouts));
}

// Set the prevouts, filter and silent records that a validated block lacks.
void chaser_validate::restore_block(const header_link& link, bool bypass,
    bool cache, bool filter, bool silent) NOEXCEPT
{
    if (closed())
        return;

    code ec{};
    size_t height{};
    if (!archive().get_height(height, link))
        ec = error::validate3;
    else if (cache)
        ec = restore_prevouts(link);

    if (!ec && (filter || silent))
        ec = complete_view(link, filter, silent, false);

    --validate_backlog_;
    complete_block(ec, link, height, bypass);
}

code chaser_validate::restore_prevouts(const header_link& link) NOEXCEPT
{
    auto& query = archive();
    tx_links conflicts{};
    prevout_spends spends{};
    system::data_chunk prevouts{};
    if (!query.get_block_prevouts(prevouts, spends, conflicts, link) ||
        !query.set_prevouts(link, spends, conflicts))
        return error::validate7;

    return error::success;
}

// Bypassed block is read only for its optional indexes, so not materialized.
// Filter requires all prevouts, otherwise only those of
// silent payment eligible txs are populated.
code chaser_validate::validate_view(const header_link& link, bool filter,
    bool silent, bool bank) NOEXCEPT
{
    auto& query = archive();
    const auto witness = node_witness_ && silent;
    auto wire = query.get_wire_block(link, witness);
    chain::view::block block{ std::move(wire), witness };

    if (!block.is_valid())
        return error::validate2;

    data_chunk prevouts{};
    std::vector<bool> selected{};
    if (!(filter ?
        query.get_block_prevouts(prevouts, selected, link, block) :
        query.get_silent_prevouts(prevouts, selected, link, block)) ||
        !block.populate(std::move(prevouts), selected))
        return system::error::missing_previous_output;

    if (filter && !query.set_filter_body(link, block))
        return error::validate8;

    // Banked records are set when the bank drains.
    if (silent && (bank ? !commit_silent_batch(link, block) :
        !query.set_silent(link, block)))
        return error::validate9;

    return error::success;
}

code chaser_validate::complete_view(const header_link& link, bool filter,
    bool silent, bool bank) NOEXCEPT
{
    auto& query = archive();
    const auto ec = validate_view(link, filter, silent, bank);
    if (ec == system::error::missing_previous_output)
        return query.set_block_unconfirmable(link) ? ec : error::validate4;

    if (ec)
        return ec;

    // Valid must be set after set_filter_body.
    return query.set_block_valid(link) ? error::success : error::validate10;
}

// Block with all txs pooled under a sufficient context requires only block
// checks, performed by store. Insufficiency implies full validation.
code chaser_validate::validate_pooled(bool& pooled, const header_link& link,
    const chain::context& ctx) NOEXCEPT
{
    const auto ec = archive().validate_pooled(link, ctx, subsidy_interval_,
        initial_subsidy_, signet_challenge_);

    pooled = !ec;
    if (!ec || ec == database::error::unvalidated)
        return error::success;

    // Store codes are faults, consensus codes imply block invalidity.
    const auto store_code = database::error::error_category::contains(ec);
    return store_code ? error::validate11 : ec;
}

// A pooled block is valid and SP indexed, so produce only for client filters.
code chaser_validate::complete_pooled(const header_link& link) NOEXCEPT
{
    auto& query = archive();
    if (filter_ && !database::is_filtered(query.get_block_state(link)))
    {
        const auto ec = validate_view(link, true, false, false);
        if (ec == system::error::missing_previous_output)
            return error::validate11;

        if (ec)
            return ec;
    }

    // Pooled txs are scanned, and valid must be set after set_filter_body.
    if (!query.set_block_scanned(link))
        return error::validate9;

    return query.set_block_valid(link) ? error::success : error::validate10;
}

code chaser_validate::validate(bool& batched, bool& capturing,
    const chain::view::block& block, const prevout_spends& spends,
    const tx_links& conflicts, const header_link& link,
    const chain::context& ctx) NOEXCEPT
{
    auto& query = archive();

    code ec{};
    if (((ec = block.check())) || ((ec = block.check(ctx, signet_challenge_))))
        return ec;

    if ((ec = block.accept(ctx, subsidy_interval_, initial_subsidy_)))
        return ec;

    // Initialize signature capture (appends to this thread's accumulators).
    const auto capture = get_capture(link);
    capturing = capture.enabled;

    ec = block.connect(ctx, capture);

    // At least one signature batch was attempted (batch completion).
    batched = capture.batched;

    // Prevouts optimize confirmation.
    const auto state = query.get_block_state(link);
    if (!ec && !database::is_confirmable(state) &&
        !query.set_prevouts(link, spends, conflicts))
        ec = error::validate7;

    if (!ec && !database::is_filtered(state) &&
        !query.set_filter_body(link, block))
        ec = error::validate8;

    // Banked records are set when the bank drains.
    if (!ec && !database::is_scanned(state) &&
        query.is_silent(link, ctx.height) &&
        (is_silent_capturing(link) ? !commit_silent_batch(link, block) :
            !query.set_silent(link, block)))
        ec = error::validate9;

    // Commit (or discard) captured signatures, marking block prevalid
    // contingent on batch verification. Commit epoch is mutually exclusive
    // with batch verification (turnstile).
    if (capturing)
    {
        if (!ec && batched)
            ec = commit_capture(batched, link);
        else
            clear_capture();
    }

    if (ec)
        return ec;

    // Defer block state change when batched.
    // Valid and prevalid must be set after set_prevouts and set_filter_body.
    if (!batched && !query.set_block_valid(link))
        return error::validate10;

    return error::success;
}

} // namespace node
} // namespace libbitcoin
