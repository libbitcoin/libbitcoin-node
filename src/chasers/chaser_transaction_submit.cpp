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

// submit
// ----------------------------------------------------------------------------

void chaser_transaction::submit(const transactions_cptr& txs, bool test,
    submit_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_submit, txs, test, false, relay_slots, std::move(handler));
}

void chaser_transaction::submit_announced(const transactions_cptr& txs,
    size_t slot, submit_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_submit, txs, false, true, slot, std::move(handler));
}

// private
// Set is reserved on the strand, validated in parallel under the pool context,
// then admitted on the strand group by group. Its unstored txs run in groups,
// a tx joining the groups of running txs in its package, and a group clears
// when its coverage does. It is then admitted and relayed as a set. Announced
// set is a batch, not a package, so a tx of it not accepted, or over a block,
// is passed over as if stored. A tx is accepted only if each parent is
// confirmed, confirmable, or accepted before it in set.
void chaser_transaction::do_submit(const transactions_cptr& txs, bool test,
    bool announced, size_t slot, const submit_handler& handler) NOEXCEPT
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

    enter(std::make_shared<submission>(submission
    {
        txs, slot, network::unix_time(), test, announced, handler, {}, now()
    }));
}

// private
// A set waits for the validation of another set that it includes or spends.
void chaser_transaction::enter(const submission_ptr& set) NOEXCEPT
{
    BC_ASSERT(stranded());
    hold(*set);
    if (is_dependent(*set))
    {
        submit_.waiting.push_back(set);
        return;
    }

    const auto& txs = *set->txs;
    if (txs.empty())
    {
        set->handler(error::empty_package, {});
        return;
    }

    if (std::ranges::all_of(set->stored, std::identity{}))
    {
        set->handler(error::duplicate_transaction, {});
        return;
    }

    for (size_t index{}; index < txs.size(); ++index)
    {
        if (set->stored.at(index))
            continue;

        submit_.validating.insert(txs.at(index)->get_hash(false));
        set->reserved.push_back(index);
    }

    set->ctx = context_.pool;
    PARALLEL(do_validate, set);
}

// private
// Script validation is most costly, and runs here off the pool strand.
void chaser_transaction::do_validate(const submission_ptr& set) NOEXCEPT
{
    if (!closed())
    {
        const auto& txs = *set->txs;
        set->accepted.assign(txs.size(), error::success);
        set->checked = check(txs, set->stored, set->announced, set->ctx);
        if (!set->checked)
        {
            const auto connecting = now();
            for (size_t index{}; index < txs.size(); ++index)
            {
                if (set->stored.at(index))
                    continue;

                const auto& tx = *txs.at(index);
                auto ec = accept(tx, set->ctx);
                if (!ec) ec = tx.connect(set->ctx);
                set->accepted.at(index) = ec;
            }

            fire_span(events::pool_connect_usecs, connecting);
        }
    }

    POST(do_validated, set);
}

// private
// A set validated under a context that no longer holds is validated again.
void chaser_transaction::do_validated(const submission_ptr& set) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        complete(set, network::error::service_stopped, {});
        return;
    }

    if (!pooling_)
    {
        complete(set, error::pooling_disabled, {});
        return;
    }

    if (!is_sufficient(set->ctx))
    {
        set->ctx = context_.pool;
        PARALLEL(do_validate, set);
        return;
    }

    if (set->checked)
    {
        complete(set, set->checked, {});
        return;
    }

    const auto& txs = *set->txs;
    for (size_t index{}; index < txs.size(); ++index)
    {
        if (set->stored.at(index))
            continue;

        const auto& tx = *txs.at(index);
        auto ec = set->accepted.at(index);
        if (!ec && !spends_held(*set, tx))
            ec = system::error::missing_previous_output;

        if (ec)
        {
            if (!set->announced)
            {
                complete(set, ec, index);
                return;
            }

            pass_over(*set, index, ec);
            continue;
        }

        bool covered{};
        set->held.insert(tx.get_hash(false));
        ec = extend(covered, *set, index);
        if (ec == database::error::pool_limit)
        {
            if (!set->announced)
            {
                complete(set, ec, index);
                return;
            }

            pass_over(*set, index, ec);
            ec = restore(*set);
            if (ec)
            {
                complete(set, ec, index);
                return;
            }

            continue;
        }

        if (ec)
        {
            complete(set, ec, index);
            return;
        }

        auto rest = ungrouped;
        if (!covered)
        {
            ec = divide(covered, rest, *set, index, false);
            if (ec)
            {
                complete(set, ec, index);
                return;
            }
        }

        if (!covered)
            continue;

        size_t at{};
        ec = clear(at, *set, set->first);
        if (!ec)
            ec = settle(*set, rest);

        if (ec)
        {
            complete(set, ec, at);
            return;
        }
    }

    if (set->cleared)
        fire_span(events::pool_submit_usecs, set->begin);

    // A set that ends with a group uncleared fails at its first running tx.
    size_t running{};
    const auto& groups = set->groups;
    while (running < groups.size() && groups.at(running) == ungrouped)
        ++running;

    if (set->failure)
        complete(set, set->failure, set->passed);
    else if (running < groups.size())
        complete(set, error::insufficient_fee, running);
    else
        complete(set, error::success, {});
}

// private
// Reservations are released before the handler, then waiting sets reenter.
void chaser_transaction::complete(const submission_ptr& set, const code& ec,
    size_t index) NOEXCEPT
{
    BC_ASSERT(stranded());
    for (const auto at: set->reserved)
        submit_.validating.erase(set->txs->at(at)->get_hash(false));

    set->reserved.clear();
    set->handler(ec, index);

    auto waiting = std::move(submit_.waiting);
    submit_.waiting.clear();
    for (const auto& next: waiting)
    {
        if (closed())
            next->handler(network::error::service_stopped, {});
        else
            enter(next);
    }
}

// private
// An unstored tx of the set, or a tx that one spends, is under validation.
bool chaser_transaction::is_dependent(const submission& set) const NOEXCEPT
{
    BC_ASSERT(stranded());
    if (submit_.validating.empty())
        return false;

    for (size_t index{}; index < set.txs->size(); ++index)
    {
        if (set.stored.at(index))
            continue;

        const auto& tx = *set.txs->at(index);
        if (submit_.validating.contains(tx.get_hash(false)))
            return true;

        for (const auto& in: *tx.inputs_ptr())
            if (submit_.validating.contains(in->point().hash()))
                return true;
    }

    return false;
}

// private
// Set tx is stored if confirmed or confirmable (not coinbase), held by peer.
void chaser_transaction::hold(submission& set) NOEXCEPT
{
    set.stored.resize(set.txs->size());
    set.sigops_of.resize(set.txs->size());
    set.groups.resize(set.txs->size(), ungrouped);
    set.given.resize(set.txs->size());
    database::tx_links links{};
    for (size_t index{}; index < set.txs->size(); ++index)
    {
        const auto& tx = *set.txs->at(index);
        const auto link = to_stored(tx);
        set.stored.at(index) = !tx.is_coinbase() && is_held(link);

        if (!set.stored.at(index))
            continue;

        set.held.insert(tx.get_hash(false));
        links.push_back(link);
    }

    if (set.slot < relay_slots && !set_held(set.slot, links))
        fault(database::error::integrity);
}

// private
bool chaser_transaction::spends_held(const submission& set,
    const chain::transaction& tx) const NOEXCEPT
{
    return std::ranges::all_of(*tx.inputs_ptr(), [&](const auto& in) NOEXCEPT
    {
        return set.held.contains(in->point().hash()) || is_held(*in);
    });
}

// private
bool chaser_transaction::spends_held(
    const chain::transaction& tx) const NOEXCEPT
{
    return std::ranges::all_of(*tx.inputs_ptr(), [&](const auto& in) NOEXCEPT
    {
        return is_held(*in);
    });
}

// private
bool chaser_transaction::is_held(const chain::input& in) const NOEXCEPT
{
    return is_held(database::tx_link{ in.metadata.parent_tx });
}

// private
bool chaser_transaction::is_held(const database::tx_link& link) const NOEXCEPT
{
    if (link.is_terminal())
        return false;

    const auto state = archive().get_tx_state(link);
    return state == database::tx_state::confirmed ||
        state == database::tx_state::confirmable;
}

// private
void chaser_transaction::pass_over(submission& set, size_t index,
    const code& ec) NOEXCEPT
{
    if (!set.failure)
    {
        set.failure = ec;
        set.passed = index;
    }

    set.stored.at(index) = true;
    set.held.erase(set.txs->at(index)->get_hash(false));
}

// private
// Change by which measured candidates are pooled with rows kept, and with
// candidates given in a test.
code chaser_transaction::measure(bool& covered, submission& set,
    const std::vector<size_t>& measured) NOEXCEPT
{
    covered = false;
    if (!renew())
        return fault(database::error::integrity);

    const auto start = now();
    const auto& kept = set.trial ? *set.trial : cover_.kept;
    const auto ec = archive().pool.get_pool_change(covered, set.change, kept,
        set.graph, measured, node_settings().pool.minimum_fee_rate_(),
        block_limit());

    if (ec)
        return fault(ec);

    if (!covered)
    {
        using std::chrono::microseconds;
        const auto elapsed = now() - start;
        LOGP("Pool not covered (" << measured.size() << ") txs in "
            << std::chrono::duration_cast<microseconds>(elapsed).count()
            << " usecs.");
    }

    return error::success;
}

// private
// Tx is measured with running groups of its package, unless over a block.
code chaser_transaction::extend(bool& covered, submission& set,
    size_t index) NOEXCEPT
{
    covered = false;
    auto& query = archive();
    const auto& tx = *set.txs->at(index);
    const auto ctx = database::context::from(context_.pool);
    if (!query.pool.get_pool_candidate(set.graph, tx, ctx))
        return fault(database::error::integrity);

    set.candidates.push_back(index);
    const auto limit = block_limit();
    const auto totals = pool::algorithm::from_column(set.graph.totals.back());
    set.sigops_of.at(index) = totals.sigops;
    if (totals.weight > limit.weight || totals.sigops > limit.sigops)
    {
        LOGP("Pool limit [" << encode_hash(tx.get_hash(false))
            << "] tx over a block.");
        return database::error::pool_limit;
    }

    // Tx of parents in the group refused of sums alone joins it, if not
    // paying what that lacks.
    std::vector<size_t> parents{};
    auto lack = set.lack;
    const auto rate = node_settings().pool.minimum_fee_rate_();
    if (set.lacking != ungrouped &&
        query.pool.get_pool_lack(lack, parents, set.graph, rate) &&
        !parents.empty() && std::ranges::all_of(parents,
            [&](size_t at) NOEXCEPT
            {
                return set.groups.at(set.candidates.at(at)) == set.lacking;
            }))
    {
        set.chained = std::ranges::any_of(parents, [&](size_t at) NOEXCEPT
        {
            return set.candidates.at(at) == set.tail;
        });

        if (!set.chained)
            set.tail = ungrouped;

        set.lack = lack;
        set.first = set.lacking;
        set.groups.at(index) = set.lacking;
        return error::success;
    }

    // A package beyond bounds joins all running groups.
    set.chained = false;
    set.tail = ungrouped;
    std::vector<size_t> related{};
    const auto relating = query.pool.get_pool_related(related, set.graph,
        limit);
    if (relating == database::error::pool_limit)
    {
        for (size_t at{}; at < sub1(set.candidates.size()); ++at)
            related.push_back(at);
    }
    else if (relating)
    {
        return fault(relating);
    }

    std::unordered_set<size_t> joined{};
    for (const auto at: related)
    {
        const auto group = set.groups.at(set.candidates.at(at));
        if (group != ungrouped)
            joined.insert(group);
    }

    std::vector<size_t> measured{};
    for (size_t at{}; at < set.candidates.size(); ++at)
    {
        const auto tx_index = set.candidates.at(at);
        if (set.given.at(tx_index))
            continue;

        const auto group = set.groups.at(tx_index);
        if (tx_index == index || joined.contains(group))
            measured.push_back(at);
    }

    set.first = set.candidates.at(measured.front());
    const auto start = now();
    if (const auto ec = measure(covered, set, measured))
        return ec;

    report(pool_scan::coverage, start);
    for (const auto at: measured)
        set.groups.at(set.candidates.at(at)) = set.first;

    if (covered)
        fire_span(events::pool_coverage_usecs, start);

    set.lack = set.change.lack;
    set.lacking = is_zero(set.lack.in) ? ungrouped : set.first;
    return error::success;
}

// private
// Tx with running ancestors is grouped apart if covered (unless whole, not if
// they are all of its group). Attempts of set are no more than its txs.
code chaser_transaction::divide(bool& covered, size_t& rest, submission& set,
    size_t index, bool whole) NOEXCEPT
{
    covered = false;
    rest = ungrouped;
    if (set.attempts == set.txs->size())
        return error::success;

    // Group of tail is its running ancestors, so also those of tx spending it.
    if (!whole && set.chained)
    {
        set.tail = index;
        return error::success;
    }

    const auto& graph = set.graph;
    const auto group = set.groups.at(index);
    std::vector<bool> apart(set.candidates.size());
    std::vector<size_t> pending{};
    const auto add = [&](const hash_digest& hash) NOEXCEPT
    {
        const auto it = graph.positions.find(hash);
        if (it == graph.positions.end())
            return;

        const auto at = possible_wide_cast<size_t>(floored_subtract(
            it->second, graph.table_rows));
        if (apart.at(at) || set.given.at(set.candidates.at(at)))
            return;

        apart.at(at) = true;
        pending.push_back(at);
    };

    // Candidates are in order of tx.
    const auto self = std::ranges::lower_bound(set.candidates, index);
    pending.push_back(to_unsigned(std::distance(set.candidates.begin(),
        self)));
    apart.at(pending.back()) = true;
    while (!pending.empty())
    {
        const auto& tx = *set.txs->at(set.candidates.at(pending.back()));
        pending.pop_back();
        for (const auto& in: *tx.inputs_ptr())
            add(in->point().hash());
    }

    size_t grouped{};
    std::vector<size_t> measured{};
    for (size_t at{}; at < set.candidates.size(); ++at)
    {
        const auto tx_index = set.candidates.at(at);
        if (set.given.at(tx_index))
            continue;

        if (apart.at(at))
            measured.push_back(at);

        if (set.groups.at(tx_index) == group)
            ++grouped;
    }

    if (!whole && measured.size() == grouped)
    {
        set.tail = index;
        return error::success;
    }

    ++set.attempts;
    const auto start = now();
    if (const auto ec = measure(covered, set, measured))
        return ec;

    report(pool_scan::coverage, start);
    if (!covered)
        return error::success;

    // Group is named by its first tx.
    fire_span(events::pool_coverage_usecs, start);
    set.first = set.candidates.at(measured.front());
    for (size_t at{}; at < set.candidates.size(); ++at)
    {
        const auto tx_index = set.candidates.at(at);
        if (set.given.at(tx_index))
            continue;

        if (apart.at(at))
        {
            set.groups.at(tx_index) = set.first;
            continue;
        }

        if (set.groups.at(tx_index) != group)
            continue;

        if (rest == ungrouped)
            rest = tx_index;

        set.groups.at(tx_index) = rest;
    }

    return error::success;
}

// private
// Each running tx of group is cleared with running ancestors if covered.
code chaser_transaction::settle(submission& set, size_t group) NOEXCEPT
{
    for (auto changed = true; changed && group != ungrouped;)
    {
        changed = false;
        for (auto index = group; !changed && index < set.txs->size(); ++index)
        {
            if (set.groups.at(index) != group)
                continue;

            bool covered{};
            auto rest = ungrouped;
            if (const auto ec = divide(covered, rest, set, index, true))
                return ec;

            if (!covered)
                continue;

            size_t at{};
            if (const auto ec = clear(at, set, set.first))
                return ec;

            group = rest;
            changed = true;
        }
    }

    return error::success;
}

// private
// Running and given txs of the set, without any tx passed over or stored.
code chaser_transaction::restore(submission& set) NOEXCEPT
{
    auto& query = archive();
    const auto ctx = database::context::from(context_.pool);
    set.graph = {};
    set.candidates.clear();
    set.lacking = ungrouped;
    set.tail = ungrouped;
    set.chained = false;
    for (size_t at{}; at < set.txs->size(); ++at)
    {
        const bool given = set.given.at(at);
        if (set.stored.at(at) || (!given && set.groups.at(at) == ungrouped))
            continue;

        const auto& tx = *set.txs->at(at);
        if (!query.pool.get_pool_candidate(set.graph, tx, ctx))
            return fault(database::error::integrity);

        set.candidates.push_back(at);
    }

    return error::success;
}

// private
// Change of the group is kept, each tx at the row it is pooled at. In a test,
// cleared txs are not pooled, so remain given candidates, kept in a copy.
code chaser_transaction::clear(size_t& at, submission& set,
    size_t group) NOEXCEPT
{
    using algorithm = pool::algorithm;
    using link_t = algorithm::link_t;
    auto& query = archive();
    database::tx_links admitted{};
    std::unordered_map<link_t, link_t> pooled{};
    for (at = group; at < set.txs->size(); ++at)
    {
        if (set.groups.at(at) != group)
            continue;

        set.groups.at(at) = ungrouped;
        if (set.test)
        {
            set.given.at(at) = true;
            continue;
        }

        database::tx_link link{};
        const auto& tx = *set.txs->at(at);
        if (const auto ec = admit(link, tx, set.time, set.sigops_of.at(at)))
            return ec;

        const auto row = query.pool.to_pool_row(link);
        if (row.is_terminal())
            return fault(database::error::integrity);

        // Candidates are in order of tx.
        const auto position = std::distance(set.candidates.begin(),
            std::ranges::lower_bound(set.candidates, at));

        pooled.emplace(set.graph.candidates.at(to_unsigned(position)),
            row.value);

        admitted.push_back(link);
        set.stored.at(at) = true;
        set.cleared = true;
    }

    at = group;
    auto& change = set.change;
    if (set.test)
    {
        if (!set.trial)
            set.trial = cover_.kept;

        algorithm::commit(*set.trial, change);
    }
    else
    {
        const auto move = [&](link_t& row) NOEXCEPT
        {
            const auto it = pooled.find(row);
            if (it != pooled.end())
                row = it->second;
        };

        for (auto& row: change.rows)
            move(row);

        for (auto& row: change.adjacent)
            move(row);

        for (auto& payments: change.payments)
            for (auto& payment: payments)
                move(payment.payer);

        algorithm::commit(cover_.kept, change);
    }

    change = {};
    if (!admitted.empty() && !relay(admitted, set.slot, relay_.relaying))
        return fault(database::error::integrity);

    return restore(set);
}

// validation
// ----------------------------------------------------------------------------

// Tx of announced set preceding its parent is not accepted, and its txs that
// spend one point are rivals.
code chaser_transaction::check(const transaction_cptrs& txs,
    const std::vector<bool>& stored, bool announced,
    const chain::context& ctx) NOEXCEPT
{
    if (txs.empty())
        return error::empty_package;

    if (std::ranges::all_of(stored, std::identity{}))
        return error::duplicate_transaction;

    if (!announced && block::is_forward_reference(txs, false))
        return system::error::forward_reference;

    if (!announced && block::is_internal_double_spend(txs, false))
        return system::error::block_internal_double_spend;

    return block::populate(txs, ctx, false);
}

code chaser_transaction::admit(database::tx_link& link,
    const chain::transaction& tx, uint32_t time, size_t sigops) NOEXCEPT
{
    bool archived{};
    auto& query = archive();

    // Disk full may leave a set partly archived, resolves by resubmit.
    if (const auto ec = query.set_code(link, archived, tx))
        return fault(ec);

    if (!query.is_pooled(link))
    {
        size_t repooled{};
        const auto start = now();
        const auto rows = query.pool_records();
        const auto admitted = query.pool.set_pooled(repooled, link, tx,
            database::context::from(context_.pool), time, sigops, archived);

        report(pool_scan::admission, start);
        if (!admitted)
            return fault(error::transaction15);

        // Spender pooled again keeps its context, and may now pass if failed.
        if (is_nonzero(repooled))
        {
            follow(rows);
            cover_.due = true;
            context_.due = true;
            context_.unvalidated = true;
            if (!sweep())
                return fault(error::transaction28);
        }
    }

    if (!archived && query.silent_enabled() && !query.set_silent(link, tx))
        return fault(error::transaction17);

    fire(events::tx_archived, to_rate(tx));
    ++generation_;
    notify(error::success, chases::transaction{ link });
    broadcast(tx);
    return error::success;
}

code chaser_transaction::accept(const chain::transaction& tx,
    const chain::context& ctx) NOEXCEPT
{
    code ec{};

    // Ensure tx does not violate tx consensus rules.
    // Guards ensure tx does not violate presumed block consensus rules.
    // These are DoS guards when validating a tx outside of a block.
    if (!ec) ec = tx.check();
    if (!ec) ec = tx.check(ctx);
    if (!ec) ec = tx.check_guard();
    if (!ec) ec = tx.check_guard(ctx);

    // Store population follows all checks that do not require it.
    if (!ec) archive().populate_with_metadata(tx, true, true);
    if (!ec) ec = tx.accept(ctx);
    if (!ec) ec = tx.accept_guard(ctx);
    if (!ec) ec = tx.confirm_guard(ctx);

    // An unconfirmed conflict is admitted by coverage.
    return ec == system::error::double_spend ? error::success : ec;
}

BC_POP_WARNING()
BC_POP_WARNING()

} // namespace node
} // namespace libbitcoin
