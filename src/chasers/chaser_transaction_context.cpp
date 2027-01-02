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

// context
// ----------------------------------------------------------------------------

// Pool is closed until confirmed chain is current, and closes again if
// currency is lost, though store latch is one way, since txs archived while
// it was open outlive it.
void chaser_transaction::do_bump() NOEXCEPT
{
    BC_ASSERT(stranded());
    estimate_.estimating = false;
    const auto opened = pooling_.load();
    pooling_ = false;
    if (closed() || !is_current_chain(true))
    {
        estimate_.seeded = false;
        if (opened)
            ++generation_;

        return;
    }

    // Pooling is a permanent store property, so it requires relay.
    auto& query = archive();
    if (network_settings().enable_relay)
    {
        // Context of block last applied to index (store top may be above).
        size_t height{};
        const auto top = context_.top.is_terminal() ?
            query.to_top_confirmed() : context_.top;
        if (!query.get_height(height, top))
        {
            fault(error::transaction9);
            return;
        }

        const auto state = top_state(top, height);
        if (!state)
        {
            fault(error::transaction1);
            return;
        }

        // The context of the next block, in which a pool tx would confirm.
        const auto previous = context_.pool;
        context_.pool = chain_state{ *state, system_settings() }.context();
        context_.previous = state->hash();

        // Row holds unless a flag changes or height or median time past falls.
        context_.due = context_.due || context_.pool.flags != previous.flags ||
            context_.pool.height < previous.height ||
            context_.pool.median_time_past < previous.median_time_past;

        if (!sweep())
        {
            fault(error::transaction24);
            return;
        }

        if (reusable(context_.pool))
        {
            query.set_pooling();
            pooling_ = true;

            // Rows that arrived while the pool was closed or the chain was
            // catching up are not in it, so arrivals are seeded from the
            // chain once coalesced at pool top.
            if (!estimate_.seeded && query.is_coalesced() &&
                top == query.to_top_confirmed())
            {
                const auto start = now();
                if (!query.pool.get_block_arrivals(estimate_.arrivals, top,
                    conservative_estimate_window))
                {
                    fault(database::error::integrity);
                    return;
                }

                for (auto& takes: estimate_.arrivals)
                    pool::algorithm::accumulate(takes);

                estimate_.seeded = true;
                estimate_.height = context_.pool.height;
                fire_span(events::pool_arrivals_usecs, start);
            }

            // Make sweeps deferred to block.
            relay_.swept = {};
            if (!relay_.sweeping)
                do_sweep_relay();
        }
    }

    if (!pooling_)
        estimate_.seeded = false;

    // Opening or closing the pool changes its templates.
    if (pooling_ != opened)
        ++generation_;

    // Scan starts are mapped after the latch, as pooled rows are unordered.
    if (!query.silent_enabled() || scanning_)
        return;

    // Complete map reaches genesis, and keeps up with top until latched.
    // Rows of a block archived before latch may precede mapped starts.
    const auto top = query.to_top_confirmed();
    const auto unmapped = query.get_scan_start(top).is_terminal();
    if (query.get_scan_start(query.to_confirmed(zero)).is_terminal())
        start_scan(true);
    else if (unmapped && !query.is_pooling())
        start_scan(false);
    else if (unmapped && query.to_coinbase(top) < query.get_latch_tx())
        start_scan(true);
}

// private
chain_state::cptr chaser_transaction::top_state(
    const database::header_link& top, size_t height) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto& query = archive();
    if (context_.state && height == context_.state->height() &&
        query.get_header_key(top) == context_.state->hash())
        return context_.state;

    if (context_.state && height == add1(context_.state->height()))
    {
        const auto header = query.get_header(top);
        if (header && header->previous_block_hash() == context_.state->hash())
        {
            context_.state = to_shared<chain_state>(*context_.state, *header,
                system_settings());
            return context_.state;
        }
    }

    context_.state = query.get_confirmed_chain_state(system_settings(), top,
        height);
    return context_.state;
}

bool chaser_transaction::is_indexing() const NOEXCEPT
{
    return network_settings().enable_relay && archive().is_pooling();
}

bool chaser_transaction::reusable(const chain::context& ctx) const NOEXCEPT
{
    const auto evaluated = database::context::from(ctx);
    return archive().is_sufficient(evaluated, evaluated);
}

bool chaser_transaction::is_sufficient(
    const chain::context& ctx) const NOEXCEPT
{
    return archive().is_sufficient(database::context::from(context_.pool),
        database::context::from(ctx));
}

// Rows are of pool top, so a pass waits for it to be confirmed top, and
// revalidation holds links to rows, so a pass waits for it to complete.
// Rebuilt cells take their causes of insufficiency.
void chaser_transaction::do_compact() NOEXCEPT
{
    BC_ASSERT(stranded());

    auto& query = archive();
    if (closed() || !pooling_ || context_.revalidating ||
        !query.is_coalesced() || context_.top != query.to_top_confirmed())
        return;

    // Only rows that cannot confirm are removed, so none removed is kept.
    if (!renew())
    {
        fault(database::error::integrity);
        return;
    }

    bool compacted{};
    database::pool_links kept{};
    const auto start = now();
    const auto ec = query.pool.compact(compacted, kept,
        [](auto, auto) NOEXCEPT {});

    if (ec == database::error::not_coalesced)
        return;

    if (ec)
    {
        fault(ec);
        return;
    }

    if (!compacted)
        return;

    fire_span(events::pool_compaction_usecs, start);
    row_marks marks(kept.size());
    for (size_t row{}; row < kept.size(); ++row)
        if (kept.at(row) < relay_.marks.size())
            marks.at(row) = relay_.marks.at(kept.at(row));

    relay_.marks = std::move(marks);
    pool::algorithm::renumber(cover_.kept, kept);
    for (auto& held: relay_.kept)
        if (!held.templates.empty())
            pool::algorithm::renumber(held, kept);

    estimate_.estimating = false;
    resolution_ = {};
    ++compactions_;
    cover_.due = true;
    context_.due = true;
    fire(events::pool_rows, query.pool_records());
    if (!sweep())
    {
        fault(error::transaction25);
        return;
    }

    if (!renew())
        fault(database::error::integrity);
}

// Arrivals are held newest first, to the widest window that reads them.
bool chaser_transaction::arrive() NOEXCEPT
{
    BC_ASSERT(stranded());
    query::pool_arrivals closed{};
    if (!archive().pool.get_pool_arrivals(closed, context_.pool.height, one))
        return false;

    auto& arrivals = estimate_.arrivals;
    pool::algorithm::accumulate(closed.front());
    arrivals.insert(arrivals.begin(), std::move(closed.front()));
    if (arrivals.size() > conservative_estimate_window)
        arrivals.pop_back();

    estimate_.height = context_.pool.height;
    return true;
}

// Sweep remains due while it leaves any row unsatisfied, so row is restored
// once pool context satisfies it.
bool chaser_transaction::sweep() NOEXCEPT
{
    BC_ASSERT(stranded());
    auto& query = archive();
    if (!context_.due || !query.is_pooling())
        return true;

    size_t count{};
    const auto start = now();
    const auto applied = query.pool.set_pool_context(count,
        database::context::from(context_.pool));

    report(pool_scan::context, start);
    cover_.due = true;
    context_.due = !applied || is_nonzero(count);
    if (applied && is_nonzero(count))
        start_revalidation();

    return applied;
}

// Rows no longer confirmable leave, with rows they paid, and each confirmable
// row not kept is asked: one pooled by block, reorganization or compact block,
// or left without payment.
bool chaser_transaction::renew() NOEXCEPT
{
    BC_ASSERT(stranded());
    auto& query = archive();
    if (!cover_.due || !pooling_)
        return true;

    size_t lacking{};
    const auto start = now();
    if (!query.pool.get_pool_kept(lacking, cover_.kept,
        node_settings().pool.minimum_fee_rate_(), block_limit()))
        return false;

    using std::chrono::microseconds;
    const auto elapsed = now() - start;
    const auto span = std::chrono::duration_cast<microseconds>(elapsed).count();
    LOGP("Pool kept (" << query.pool_records() << ") rows, (" << lacking
        << ") not kept, in " << span << " usecs.");

    cover_.due = false;
    relay_.due = bit_all<uint64_t>;
    return true;
}

// Rows left out by flags are revalidated once per change of flags, and rows
// not validated once per change of pool context, so failing row is retried
// only under another context.
void chaser_transaction::start_revalidation() NOEXCEPT
{
    BC_ASSERT(stranded());
    if (context_.revalidating)
        return;

    const auto flagged = context_.pool.flags != context_.retried.flags;
    const auto moved = context_.unvalidated ||
        context_.pool.height != context_.retried.height ||
        context_.pool.median_time_past != context_.retried.median_time_past;

    if (!flagged && !moved)
        return;

    auto& query = archive();
    database::tx_links links{};
    database::tx_links unvalidated{};
    const auto ctx = database::context::from(context_.pool);
    if ((flagged && !query.pool.get_pool_revalidation(links, ctx)) ||
        !query.pool.get_pool_unvalidated(unvalidated))
    {
        fault(database::error::integrity);
        return;
    }

    links.insert(links.end(), unvalidated.begin(), unvalidated.end());

    context_.retried = context_.pool;
    context_.unvalidated = false;
    if (links.empty())
        return;

    context_.revalidating = true;
    network::io::post(revalidation_threadpool_.service(),
        BIND(do_revalidate, to_shared(std::move(links)), context_.pool));
}

// Revalidation is admission under context, as confirmation of what a row spends
// may differ from when it was pooled. Sigops are counted under flags of
// context, so a passing tx is counted again. Row passes with rows it spends.
void chaser_transaction::do_revalidate(const tx_links_cptr& links,
    const chain::context& ctx) NOEXCEPT
{
    const auto& query = archive();
    const auto bip16 = ctx.is_enabled(flags::bip16_rule);
    const auto bip141 = ctx.is_enabled(flags::bip141_rule);
    const auto count = links->size();
    data_chunk valid(count);
    data_chunk passed(count);
    std::vector<size_t> sigops(count);
    std::vector<database::tx_links> parents(count);
    std::for_each(poolstl::execution::par, links->cbegin(), links->cend(),
        [&](const auto& link) NOEXCEPT
        {
            if (stopping_)
                return;

            const auto offset = std::distance(links->data(), &link);
            const auto at = sign_cast<size_t>(offset);
            const auto tx = query.get_transaction(link, true);
            if (!tx || accept(*tx, ctx) || tx->connect(ctx))
                return;

            for (const auto& in: *tx->inputs_ptr())
                if (!is_held(*in))
                    parents.at(at).push_back(in->metadata.parent_tx);

            sigops.at(at) = tx->signature_operations(bip16, bip141);
            valid.at(at) = one;
        });

    std::unordered_map<database::tx_link::integer, size_t> indexes{};
    indexes.reserve(count);
    for (size_t at{}; at < count; ++at)
        indexes.emplace(links->at(at), at);

    const auto ready = [&](size_t at) NOEXCEPT
    {
        return std::ranges::all_of(parents.at(at), [&](auto parent) NOEXCEPT
        {
            const auto it = indexes.find(parent);
            return it != indexes.end() && is_nonzero(passed.at(it->second));
        });
    };

    for (auto changed = true; changed;)
    {
        changed = false;
        for (size_t at{}; at < count; ++at)
        {
            if (is_zero(valid.at(at)) || is_nonzero(passed.at(at)) ||
                !ready(at))
                continue;

            passed.at(at) = one;
            changed = true;
        }
    }

    POST(do_revalidated, links, std::move(passed), std::move(sigops), ctx);
}

// Pool context may have moved under revalidation, and a reorganization under
// it may have unvalidated a row it passed.
void chaser_transaction::do_revalidated(const tx_links_cptr& links,
    const data_chunk& passed, const std::vector<size_t>& sigops,
    const chain::context& ctx) NOEXCEPT
{
    BC_ASSERT(stranded());
    context_.revalidating = false;
    if (closed())
        return;

    // Compaction is queued behind revalidation that held it off.
    POST(do_compact);

    if (context_.unvalidated || !is_sufficient(ctx))
    {
        context_.retried.flags = {};
        context_.unvalidated = true;
        context_.due = true;
        if (!sweep())
            fault(error::transaction26);

        return;
    }

    database::tx_links valid{};
    std::vector<size_t> counts{};
    for (size_t at{}; at < links->size(); ++at)
    {
        if (is_zero(passed.at(at)))
            continue;

        valid.push_back(links->at(at));
        counts.push_back(sigops.at(at));
    }

    const auto count = valid.size();
    const auto rows = archive().pool_records();
    const auto revalidated = database::context::from(ctx);
    if (!archive().pool.set_pooled_contexts(valid, counts, revalidated))
    {
        fault(error::transaction13);
        return;
    }

    follow(rows);
    cover_.due = true;

    LOGN("Revalidated (" << count << ") of (" << links->size()
        << ") pooled txs.");

    context_.due = true;
    if (!sweep())
        fault(error::transaction27);
}

void chaser_transaction::start_scan(bool remap) NOEXCEPT
{
    BC_ASSERT(stranded());
    scanning_ = true;

    const auto& query = archive();
    const auto bound = query.is_pooling() ? query.get_scan_frontier() :
        max_size_t;
    const auto top = query.to_top_confirmed();
    network::io::post(scan_threadpool_.service(),
        BIND(do_scan, top, bound, remap));
}

void chaser_transaction::do_scan(const database::header_link& top,
    size_t bound, bool remap) NOEXCEPT
{
    POST(do_scanned, archive().set_scan_starts(stopping_, top, bound, remap));
}

// Blocks organized during the map are mapped by the bump that follows.
void chaser_transaction::do_scanned(bool mapped) NOEXCEPT
{
    BC_ASSERT(stranded());
    scanning_ = false;
    if (closed())
        return;

    if (!mapped)
    {
        fault(error::transaction8);
        return;
    }

    do_bump();
    if (!renew())
        fault(database::error::integrity);
}

// Block's parent becomes pool top with spenders set.
bool chaser_transaction::unvalidate(header_t link) NOEXCEPT
{
    BC_ASSERT(stranded());
    size_t count{};
    const auto rows = archive().pool_records();
    if (!archive().pool.set_pool_unvalidated(count, link))
        return false;

    follow(rows);
    cover_.due = true;
    context_.unvalidated = context_.unvalidated || is_nonzero(count);
    context_.due = context_.due || is_nonzero(count);
    return true;
}

// Pooled in block order under block context, excluding any confirmed (by
// another block), any pruned, and any descendant of a pruned tx in the block.
bool chaser_transaction::repool(header_t link) NOEXCEPT
{
    BC_ASSERT(stranded());
    auto& query = archive();
    chain::context ctx{};
    const auto txs = query.to_transactions(link);
    if (txs.empty() || !query.get_context(ctx, link))
    {
        fault(error::transaction7);
        return false;
    }

    if (!reusable(ctx))
        return true;

    hash_set excluded{};
    const auto spends_excluded = [&](const auto& in) NOEXCEPT
    {
        return excluded.contains(in->point().hash());
    };

    // The coinbase is never pooled.
    for (auto it = std::next(txs.cbegin()); it != txs.cend(); ++it)
    {
        const database::tx_link fk{ *it };
        if (query.is_pooled(fk) || query.is_confirmed_tx(fk))
            continue;

        if (query.is_pruned_tx(fk))
        {
            excluded.insert(query.get_tx_key(fk));
            continue;
        }

        const auto tx = query.get_transaction(fk, true);
        if (tx && std::ranges::any_of(*tx->inputs_ptr(), spends_excluded))
        {
            excluded.insert(tx->get_hash(false));
            continue;
        }

        if (!tx || !query.populate_with_metadata(*tx))
        {
            fault(error::transaction18);
            return false;
        }

        // Block txs are already silent indexed.
        if (!set_pooled(fk, *tx, ctx))
        {
            fault(error::transaction14);
            return false;
        }

        ++generation_;
        notify(error::success, chases::transaction{ fk });
        broadcast(*tx);
    }

    return true;
}

BC_POP_WARNING()
BC_POP_WARNING()

} // namespace node
} // namespace libbitcoin
