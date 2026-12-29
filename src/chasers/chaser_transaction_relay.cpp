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

// relay slots
// ----------------------------------------------------------------------------

// A tier takes the lowest free slot outside the reserves of the tiers above.
size_t chaser_transaction::reserve_relay(relay_tier tier) NOEXCEPT
{
    uint64_t excluded{};
    if (tier == relay_tier::outbound)
        excluded = outbound_excluded_;
    else if (tier == relay_tier::inbound)
        excluded = inbound_excluded_;

    auto reserved = reserved_.load();
    auto blocked = bit_or(reserved, excluded);
    while (blocked != bit_all<uint64_t>)
    {
        const auto slot = right_ones(blocked);
        if (reserved_.compare_exchange_weak(reserved,
            set_right(reserved, slot)))
            return slot;

        blocked = bit_or(reserved, excluded);
    }

    return relay_slots;
}

void chaser_transaction::activate_relay(size_t slot, object_key key) NOEXCEPT
{
    if (closed() || slot >= relay_slots)
        return;

    POST(do_activate_relay, slot, key);
}

void chaser_transaction::release_relay(size_t slot) NOEXCEPT
{
    if (closed() || slot >= relay_slots)
        return;

    POST(do_release_relay, slot);
}

void chaser_transaction::set_relay_rate(size_t slot, uint64_t rate) NOEXCEPT
{
    if (closed() || slot >= relay_slots)
        return;

    POST(do_set_relay_rate, slot, rate);
}

void chaser_transaction::set_relayed(size_t slot,
    database::tx_links&& links) NOEXCEPT
{
    if (closed() || slot >= relay_slots)
        return;

    POST(do_set_relayed, slot, std::move(links));
}

void chaser_transaction::relay_pool(size_t slot) NOEXCEPT
{
    if (closed() || slot >= relay_slots)
        return;

    POST(do_relay_pool, slot);
}

// Slot is relayed to once its channel is notified, else marks precede sends.
void chaser_transaction::do_activate_relay(size_t slot,
    object_key key) NOEXCEPT
{
    BC_ASSERT(stranded());
    relay_.keys.at(slot) = key;
    set_right_into(relay_.relaying, slot);
    if (!relay_.sweeping)
        do_sweep_relay();
}

void chaser_transaction::do_release_relay(size_t slot) NOEXCEPT
{
    BC_ASSERT(stranded());
    for (auto& mark: relay_.marks)
        set_right_into(mark, slot, false);

    relay_.rates.at(slot) = zero;
    relay_.keys.at(slot) = {};
    relay_.kept.at(slot) = {};
    set_right_into(relay_.due, slot, false);
    set_right_into(relay_.unasked, slot, false);
    set_right_into(relay_.relaying, slot, false);
    set_right_into(relay_.owed, slot, false);
    set_right_into(relay_.swept, slot, false);
    reserved_.fetch_and(bit_not(bit_right<uint64_t>(slot)));
}

// A rise leaves the slot's marks, a fall relays to it what now clears. Rows
// kept for slot are kept at its rate, so are asked again.
void chaser_transaction::do_set_relay_rate(size_t slot, uint64_t rate) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto prior = relay_.rates.at(slot);
    relay_.rates.at(slot) = rate;
    if (rate != prior)
    {
        relay_.kept.at(slot) = {};
        set_right_into(relay_.unasked, slot);
    }

    if (rate < prior)
        owe_relay(slot);
}

void chaser_transaction::do_relay_pool(size_t slot) NOEXCEPT
{
    BC_ASSERT(stranded());
    owe_relay(slot);
}

// private
// Sweep is a pool scan at peer request, so one per slot between blocks.
void chaser_transaction::owe_relay(size_t slot) NOEXCEPT
{
    BC_ASSERT(stranded());
    set_right_into(relay_.owed, slot);
    if (!relay_.sweeping)
        do_sweep_relay();
}

// private
uint64_t chaser_transaction::sweepable() const NOEXCEPT
{
    return bit_and(bit_and(relay_.owed, relay_.relaying),
        bit_not(relay_.swept));
}

// One slot swept per strand turn, so sweeps do not hold up other work.
void chaser_transaction::do_sweep_relay() NOEXCEPT
{
    BC_ASSERT(stranded());
    relay_.sweeping = false;
    if (closed() || !pooling_ || is_zero(sweepable()))
        return;

    const auto slot = right_zeros(sweepable());
    set_right_into(relay_.owed, slot, false);
    set_right_into(relay_.swept, slot);
    if (!sweep_relay(slot))
    {
        fault(database::error::integrity);
        return;
    }

    if (is_zero(sweepable()))
        return;

    relay_.sweeping = true;
    POST(do_sweep_relay);
}

// private
bool chaser_transaction::sweep_relay(size_t slot) NOEXCEPT
{
    constexpr auto conflicts = true;
    database::tx_links links{};
    const auto& query = archive();
    if (!query.pool.get_confirmable_txs(links, conflicts))
        return false;

    database::tx_links lacked{};
    for (const auto& link: links)
    {
        const auto row = query.pool.to_pool_row(link);
        if (!row.is_terminal() && !get_right(marks(row.value), slot))
            lacked.push_back(link);
    }

    return relay(lacked, relay_slots, bit_right<uint64_t>(slot),
        relay_.keys.at(slot));
}

void chaser_transaction::do_set_relayed(size_t slot,
    const database::tx_links& links) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (!set_held(slot, links))
        fault(database::error::integrity);
}

// private
// Peer holding tx holds its unconfirmed ancestry.
bool chaser_transaction::set_held(size_t slot,
    const database::tx_links& links) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto& query = archive();
    database::tx_links pooled{};
    for (const auto& link: links)
        if (!query.pool.to_pool_row(link).is_terminal())
            pooled.push_back(link);

    database::pooled_rows rows{};
    if (!query.pool.get_pooled_ancestry(rows, pooled))
        return false;

    for (const auto& row: rows)
        set_right_into(marks(row.link), slot);

    if (pooled.empty())
        return true;

    // Index is not followed until pooling.
    if (!pooling_)
    {
        set_right_into(relay_.unasked, slot);
        return true;
    }

    if (!renew() || !renew(slot))
        return false;

    database::pool_relays relays{};
    return query.pool.get_pool_relay(relays, relay_.kept, pooled,
        bit_right<uint64_t>(slot), relay_.rates, block_limit());
}

// private
// Every peer holds txs of reorganized block.
void chaser_transaction::set_held(header_t link) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto& query = archive();
    const auto slots = reserved_.load();
    for (const auto& tx: query.to_transactions(link))
    {
        const auto row = query.pool.to_pool_row(database::tx_link{ tx });
        if (!row.is_terminal())
            marks(row.value) = bit_or(marks(row.value), slots);
    }

    relay_.unasked = bit_or(relay_.unasked, slots);
}

// private
// Tx pooled again holds new row.
void chaser_transaction::follow(size_t row) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto& query = archive();
    for (const auto rows = query.pool_records(); row < rows; ++row)
    {
        const auto prior = query.pool.to_pool_prior(
            possible_narrow_cast<database::pool_link::integer>(row));

        if (prior.value >= relay_.marks.size())
            continue;

        const auto held = relay_.marks.at(prior.value);
        if (is_zero(held))
            continue;

        marks(row) = bit_or(marks(row), held);
        relay_.unasked = bit_or(relay_.unasked, held);
    }
}

// private
bool chaser_transaction::renew(size_t slot) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto word = bit_right<uint64_t>(slot);
    if (is_zero(bit_and(bit_or(relay_.due, relay_.unasked), word)))
        return true;

    size_t lacking{};
    if (!archive().pool.get_pool_kept(lacking, relay_.kept.at(slot),
        relay_.marks, bit_and(relay_.unasked, word), relay_.rates.at(slot),
        block_limit()))
        return false;

    set_right_into(relay_.due, slot, false);
    set_right_into(relay_.unasked, slot, false);
    return true;
}

// private
// Relay events go to every channel, or with a key only to its own.
bool chaser_transaction::relay(const database::tx_links& links,
    size_t origin, uint64_t slots, object_key key) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto sender = origin < relay_slots ? bit_right<uint64_t>(origin) :
        uint64_t{};

    // Origin holds what it sends.
    if (is_nonzero(sender) && !set_held(origin, links))
        return false;

    if (!renew())
        return false;

    const auto others = bit_and(slots, bit_not(sender));
    for (auto left = others; is_nonzero(left);)
    {
        const auto slot = right_zeros(left);
        set_right_into(left, slot, false);
        if (!renew(slot))
            return false;
    }

    database::pool_relays relays{};
    if (!archive().pool.get_pool_relay(relays, relay_.kept, links, others,
        relay_.rates, block_limit()))
        return false;

    chases::relay::items items{};
    for (const auto& next: relays)
    {
        chases::relay::templates templates{};
        for (const auto& rows: next.templates)
        {
            std::vector<transaction_t> txs{};
            for (const auto& row: rows)
            {
                auto& mark = marks(row.link);
                if (get_right(mark, next.slot))
                    continue;

                set_right_into(mark, next.slot);
                txs.push_back(row.tx);
            }

            if (!txs.empty())
                templates.push_back(std::move(txs));
        }

        if (templates.empty())
            continue;

        const auto word = bit_right<uint64_t>(next.slot);
        const auto same = std::ranges::find(items, templates,
            &chases::relay::item::txs);

        if (same == items.end())
            items.push_back({ std::move(templates), word });
        else
            same->slots = bit_or(same->slots, word);
    }

    if (items.empty())
        return true;

    const chases::relay event{ to_shared(std::move(items)) };
    if (is_zero(key))
        notify(error::success, event);
    else
        notify_one(key, error::success, event);

    return true;
}

// private
uint64_t& chaser_transaction::marks(size_t row) NOEXCEPT
{
    if (row >= relay_.marks.size())
        relay_.marks.resize(add1(row));

    return relay_.marks.at(row);
}

BC_POP_WARNING()
BC_POP_WARNING()

} // namespace node
} // namespace libbitcoin
