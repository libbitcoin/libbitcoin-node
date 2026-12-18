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
#include <bitcoin/node/chasers/chaser_header.hpp>

#include <ranges>
#include <bitcoin/node/chasers/chaser.hpp>
#include <bitcoin/node/define.hpp>
#include <bitcoin/node/full_node.hpp>

namespace libbitcoin {
namespace node {

#define CLASS chaser_header

using namespace system;
using namespace system::chain;
using namespace std::placeholders;

BC_PUSH_WARNING(NO_THROW_IN_NOEXCEPT)

// Public
// ----------------------------------------------------------------------------

// static
code chaser_header::validate(const header& header, const chain_state& state,
    const system::settings& settings) NOEXCEPT
{
    if (const auto ec = header.check(
        settings.timestamp_limit_seconds,
        settings.proof_of_work_limit,
        settings.forks.ltc_scrypt_proof_of_work))
        return ec;

    if (const auto ec = header.accept(state.context(),
        settings.retargeting_interval()))
        return ec;

    const auto height = state.height();
    const auto& checkpoints = settings.checkpoints;
    if (checkpoint::is_conflict(checkpoints, header.get_hash(), height))
        return system::error::checkpoint_conflict;

    return error::success;
}

chaser_header::chaser_header(full_node& node) NOEXCEPT
  : chaser(node),
    settings_(system_settings()),
    checkpoints_(system_settings().checkpoints)
{
}

code chaser_header::start() NOEXCEPT
{
    // Initialize cache of top candidate chain state.
    // Spans full chain to obtain cumulative work. Can be optimized by storing
    // it with each header, though scan is fast. Same occurs when block first
    // branches below current chain top. Chain work is questionable DoS
    // protection scheme only, so could also toss it.
    const auto& query = archive();
    const auto top = query.get_top_candidate();
    state_ = query.get_candidate_chain_state(settings_, top);

    if (!state_)
    {
        fault(error::organize1);
        return error::organize1;
    }

    LOGN("Candidate top [" << encode_hash(state_->hash()) << ":"
        << state_->height() << "].");

    update_checkpoint(top);
    prune_tree(top);
    SUBSCRIBE_CHASE(handle_chase, _1, _2);
    return error::success;
}

void chaser_header::organize(const header::cptr& header,
    organize_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_organize, header, block_cptr{}, false, false, false, false,
        std::move(handler));
}

void chaser_header::organize(const header::cptr& header, bool milestone,
    organize_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_organize, header, block_cptr{}, false, milestone, false, true,
        std::move(handler));
}

void chaser_header::organize_compact(const header::cptr& header,
    organize_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_organize, header, block_cptr{}, false, false, true, false,
        std::move(handler));
}

void chaser_header::organize_submitted(const header::cptr& header,
    const block_cptr& block, bool milestone,
    organize_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_organize, header, block, true, milestone, false, false,
        std::move(handler));
}

void chaser_header::prioritize(const hash_digest& hash,
    organize_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_prioritize, hash, std::move(handler));
}

void chaser_header::get_minimum_work(work_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_get_minimum_work, std::move(handler));
}

void chaser_header::get_branch_state(const hash_digest& previous,
    branch_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_get_branch_state, previous, std::move(handler));
}

// Methods
// ----------------------------------------------------------------------------

bool chaser_header::handle_chase(const code&, event_value value) NOEXCEPT
{
    if (closed())
        return false;

    switch (to_chase(value))
    {
        // Roll back the candidate chain to confirmed top (via fork point).
        case chase::unchecked:
        {
            if (database_settings().mark_unconfirmable)
            {
                POST(do_disorganize, to_payload<chase::unchecked>(value).link);
            }

            break;
        }
        case chase::unvalid:
        {
            if (database_settings().mark_unconfirmable)
            {
                POST(do_disorganize, to_payload<chase::unvalid>(value).link);
            }

            break;
        }
        case chase::unconfirmable:
        {
            if (database_settings().mark_unconfirmable)
            {
                POST(do_disorganize,
                    to_payload<chase::unconfirmable>(value).link);
            }

            break;
        }
        case chase::stop:
        {
            return false;
        }
        default:
        {
            break;
        }
    }

    return true;
}

void chaser_header::do_organize(const header::cptr& header_ptr,
    const block_cptr& block, bool prioritized, bool milestone, bool compact,
    bool proven, const organize_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    const auto& query = archive();
    const auto& header = *header_ptr;
    const auto& hash = header.get_hash();

    // Skip existing/orphan, get state.
    // ........................................................................

    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    // A submitted block reorganizes its cached header.
    const auto it = tree_.find(hash);
    if (it != tree_.cend())
    {
        if (!block)
        {
            const auto& state = it->second->get_state();
            handler(error::duplicate_header, state->height());
            return;
        }

        tree_.erase(it);
    }

    // A submitted block of an archived header is archived.
    size_t height{};
    if (const auto ec = duplicate(height, hash))
    {
        if (block && (ec == error::duplicate_header))
        {
            archive_stored(block, query.to_header(hash), handler);
            return;
        }

        handler(ec, height);
        return;
    }

    // Validate parent and obtain header chain state.
    // ........................................................................

    // Shortcircuit parent unconfirmable (looping over failed block).
    const auto& previous = header.previous_block_hash();
    if (query.is_unconfirmable(query.to_header(previous)))
    {
        handler(database::error::block_unconfirmable, {});
        return;
    }

    // Shortcircuit fork at/under the top reached checkpoint.
    if (is_under_active_checkpoint(previous))
    {
        handler(system::error::checkpoint_conflict, {});
        return;
    }

    // Obtain parent state from state_, tree, or store as applicable.
    const auto parent = get_chain_state(previous);
    if (!parent)
    {
        handler(error::orphan_header, {});
        return;
    }

    // Roll chain state forward from archived parent to new header.
    const auto state = emplace_shared<chain_state>(*parent, header, settings_);
    height = state->height();

    if (checkpoint::is_conflict(checkpoints_, hash, height))
    {
        handler(system::error::checkpoint_conflict, height);
        return;
    }

    // A proven header was validated by the protocol, all are storable.
    if (!proven)
    {
        if (const auto ec = validate(header, *state, settings_))
        {
            handler(ec, height);
            return;
        }
    }

    // A submitted block must match its header.
    if (block)
    {
        if (const auto ec = guard(*block, state->context()))
        {
            handler(ec, height);
            return;
        }
    }

    // Compute relative work.
    // ........................................................................

    uint256_t work{};
    hashes tree_branch{};
    header_states store_branch{};
    if (!get_branch_work(work, tree_branch, store_branch, header))
    {
        handler(fault(error::organize2), height);
        return;
    }

    bool strong{};
    const auto branch_size = tree_branch.size() + store_branch.size();
    const auto branch_point = height - add1(branch_size);
    if (!query.get_strong_branch(strong, work, branch_point, prioritized))
    {
        handler(fault(error::organize3), height);
        return;
    }

    // A submitted block of minimum work is archived before it is organized.
    const auto minimum = state->cumulative_work() >= get_minimum_work();
    if (block && (strong || minimum))
    {
        header_link link{};
        if (const auto ec = archive_branch(tree_branch))
        {
            handler(fault(ec), height);
            return;
        }

        if (const auto ec = archive_header(link, header, state->context(),
            state->cumulative_work(), milestone, false))
        {
            handler(fault(ec), height);
            return;
        }

        store_block(block, link, height,
            BIND(do_organize_archived, _1, header_ptr, link, parent, state,
                handler));
        return;
    }

    // New top of a weak branch.
    if (!strong)
    {
        log_state_change(*parent, *state);
        cache(header_ptr, state);
        handler(error::success, height);
        return;
    }

    // Reorganize candidate chain.
    // ........................................................................

    if (const auto ec = reorganize(branch_point, tree_branch, store_branch))
    {
        handler(fault(ec), height);
        return;
    }

    // Push new header as top of candidate chain.
    header_link link{};
    if (const auto ec = push_header(link, header, state->context(),
        state->cumulative_work(), milestone, compact))
    {
        handler(fault(ec), height);
        return;
    }

    organized(header, *parent, state, link, branch_point, handler);
}

// Organize the archived header of an archived submitted block.
void chaser_header::do_organize_archived(const code& ec,
    const header::cptr& header_ptr, const header_link& link,
    const chain_state::cptr& parent, const chain_state::cptr& state,
    const organize_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    const auto& query = archive();
    const auto& header = *header_ptr;
    const auto height = state->height();

    if (closed())
    {
        handler(network::error::service_stopped, height);
        return;
    }

    if (ec && (ec != error::duplicate_block))
    {
        handler(fault(ec), height);
        return;
    }

    if (!ec)
        fire(events::block_archived, height);

    // May have been organized meanwhile by a stronger child.
    if (query.is_candidate_header(link))
    {
        notify(error::success, chases::checked{ height });
        handler(error::success, height);
        return;
    }

    uint256_t work{};
    hashes tree_branch{};
    header_states store_branch{};
    if (!get_branch_work(work, tree_branch, store_branch, header))
    {
        handler(fault(error::organize18), height);
        return;
    }

    bool strong{};
    const auto branch_size = tree_branch.size() + store_branch.size();
    const auto branch_point = height - add1(branch_size);
    if (!query.get_strong_branch(strong, work, branch_point, true))
    {
        handler(fault(error::organize19), height);
        return;
    }

    // Archived top of a weak branch.
    if (!strong)
    {
        log_state_change(*parent, *state);
        handler(error::success, height);
        return;
    }

    if (const auto failed = reorganize(branch_point, tree_branch,
        store_branch))
    {
        handler(fault(failed), height);
        return;
    }

    if (!set_organized(link, height))
    {
        handler(fault(error::organize14), height);
        return;
    }

    notify(error::success, chases::checked{ height });
    organized(header, *parent, state, link, branch_point, handler);
}

// Archive the submitted block of a header archived before it.
void chaser_header::archive_stored(const block_cptr& block,
    const header_link& link, const organize_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    size_t height{};
    context ctx{};
    const auto& query = archive();
    if (!query.get_height(height, link) || !query.get_context(ctx, link))
    {
        handler(fault(database::error::integrity), {});
        return;
    }

    if (query.is_associated(link))
    {
        handler(error::duplicate_header, height);
        return;
    }

    if (const auto ec = guard(*block, ctx))
    {
        handler(ec, height);
        return;
    }

    store_block(block, link, height,
        BIND(do_stored_archived, _1, link, height, handler));
}

void chaser_header::do_stored_archived(const code& ec,
    const header_link& link, size_t height,
    const organize_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        handler(network::error::service_stopped, height);
        return;
    }

    if (ec && (ec != error::duplicate_block))
    {
        handler(fault(ec), height);
        return;
    }

    if (!ec)
    {
        fire(events::block_archived, height);
        if (archive().is_candidate_header(link))
            notify(error::success, chases::checked{ height });
    }

    handler(error::duplicate_header, height);
}

// Archive txs and association of the block of an archived header.
void chaser_header::store_block(const block_cptr& block,
    const header_link& link, size_t height,
    const network::result_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    using namespace database;

    code ec{};
    const auto state = archive().get_block_state(link);
    const auto bypass = is_bypass(state);
    const auto prune = node_config().prune(bypass, height);
    const auto strong = is_any(state, block_state::checkpointed);
    if (archive_block(ec, block, link, strong, bypass, height, prune,
        BIND(handle_store_block, _1, handler)))
        handler(ec);
}

void chaser_header::handle_store_block(const code& ec,
    const network::result_handler& handler) NOEXCEPT
{
    POST(do_store_block, ec, handler);
}

void chaser_header::do_store_block(const code& ec,
    const network::result_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    handler(ec);
}

// A block that does not match its header is not storable.
code chaser_header::guard(const view::block& block,
    const context& ctx) NOEXCEPT
{
    if (const auto ec = block.check_guard())
        return ec;

    return block.check_guard(ctx);
}

// Pop candidates above the branch point and push the branch.
code chaser_header::reorganize(size_t branch_point, const hashes& tree_branch,
    const header_states& store_branch) NOEXCEPT
{
    BC_ASSERT(stranded());

    // Cannot be branching above top.
    auto top = state_->height();
    if (branch_point > top)
        return error::organize4;

    // Pop top down to the branch point.
    const auto regress = branch_point < top;
    while (branch_point < top)
        if (!set_reorganized(top--))
            return error::organize5;

    // Reset chasers to the branch point.
    if (regress)
    {
        notify(error::success, chases::regressed{ branch_point });
        bumped_ = false;
    }

    // Push stored strong headers to candidate chain.
    for (const auto& stored: std::views::reverse(store_branch))
        if (!set_organized(stored.link, ++top))
            return error::organize6;

    // Archive strong tree headers and push to candidate chain.
    for (const auto& key: std::views::reverse(tree_branch))
        if (const auto ec = push_header(key))
            return ec;

    return error::success;
}

// Reset top chain state to the new top candidate and notify.
void chaser_header::organized(const header& header, const chain_state& parent,
    const chain_state::cptr& state, const header_link& link,
    size_t branch_point, const organize_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto height = state->height();

    // Delay so headers can get current before block download starts.
    // Checking currency before notify also avoids excessive work backlog.
    const auto current = is_current_time(header.timestamp());
    if (current)
    {
        if (!bumped_)
        {
            // If at start fork point is top of both chains, and next candidate
            // already downloaded, then new header will arrive and download will
            // be skipped, resulting in stall until restart, at which time start
            // event will advance through all downloaded candidates and progress
            // on arrivals. This bumps validation for first current strong
            // header, and for first following each regression, as candidate
            // above branch point may already be downloaded when reorganizing
            // back to stored branch.
            notify(error::success, chases::bump{ add1(branch_point) });
            bumped_ = true;
        }

        // Prevents download stall, download chaser races ahead.
        // Start block downloads, which upon completion bumps validation.
        notify(error::success, chases::headers{ branch_point });
    }

    // Logs from candidate block parent to the candidate (forward sequential).
    log_state_change(parent, *state);

    // A header on the top is activated from the states in hand, a branch from
    // the stored contexts of its candidates.
    const auto top = state_->height();
    const auto extended = branch_point == top && height == add1(top);
    const auto activated = extended ? set_activation(parent, *state, link) :
        set_activations(*state_, branch_point, height);

    if (!activated)
    {
        handler(fault(error::organize16), height);
        return;
    }

    state_ = state;

    // Advance top reached checkpoint and prune the tree.
    update_checkpoint(height);
    prune_tree(height);
    shrink_tree(current);
    handler(error::success, height);
}

// Manual tie break between equal work branches, reorganized branch wins ties.
void chaser_header::do_prioritize(const hash_digest& hash,
    const organize_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
        return;

    // Only the top of a cached branch can tie the candidate top.
    if (std::any_of(tree_.cbegin(), tree_.cend(), [&](const auto& item) NOEXCEPT
        {
            return item.second->previous_block_hash() == hash;
        }))
    {
        handler(error::success, {});
        return;
    }

    // A tied branch is cached, extract it for reevaluation as prioritized.
    auto handle = tree_.extract(hash);
    if (!handle)
    {
        handler(database::error::not_found, {});
        return;
    }

    do_organize(handle.mapped(), {}, true, false, false, true, handler);
}

// The greater of configured minimum work and candidate work less a window.
void chaser_header::do_get_minimum_work(const work_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    handler(error::success, get_minimum_work());
}

void chaser_header::do_get_branch_state(const hash_digest& previous,
    const branch_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    handler(error::success, get_cached_state(previous), get_minimum_work());
}

void chaser_header::do_disorganize(header_t link) NOEXCEPT
{
    BC_ASSERT(stranded());
    auto& query = archive();

    if (closed())
        return;

    // May have been reorganized already by previous unconfirmable.
    if (!query.is_candidate_header(link))
        return;

    // Get list of links to pop (weak branch), may be empty (previous disorg).
    // ........................................................................

    size_t fork_point{};
    auto candidates = query.get_candidate_fork(fork_point);

    // Move candidates above the invalid link into an independent list.
    header_links invalids{};
    if (!part(candidates, invalids, link))
        return;

    // Copy valid portion of branch (below link) into header tree with state.
    // ........................................................................

    auto state = query.get_candidate_chain_state(settings_, fork_point);
    if (!state)
    {
        fault(error::organize7);
        return;
    }

    for (const auto& candidate: candidates)
    {
        const auto header_ptr = query.get_header(candidate);
        if (is_null(header_ptr))
        {
            fault(error::organize8);
            return;
        }

        state = to_shared<chain_state>(*state, *header_ptr, settings_);
        cache(header_ptr, state);
    }

    // Pop invalids (top to link), set unconfirmable (stops validation).
    // ........................................................................

    auto top = state_->height();
    for (const auto& invalid: std::views::reverse(invalids))
    {
        if (!query.set_block_unconfirmable(invalid))
        {
            fault(error::organize9);
            return;
        }

        if (!set_reorganized(top--))
        {
            fault(error::organize10);
            return;
        }
    }

    // Pop weak candidates (below link to fork point).
    // ........................................................................

    while (top > fork_point)
    {
        if (!set_reorganized(top--))
        {
            fault(error::organize11);
            return;
        }
    }

    // Push all confirmeds above fork point onto candidate chain.
    // ........................................................................

    // Candidate fork link used to ensure consistency with confirmed chain.
    const auto fork = query.to_candidate(fork_point);
    const auto branch_point = fork_point;

    for (const auto& confirmed: query.get_confirmed_fork(fork))
    {
        if (!set_organized(confirmed, ++fork_point))
        {
            fault(error::organize12);
            return;
        }
    }

    // Reset top candidate state to match confirmed, log and notify.
    // ........................................................................

    // fork_point reflects the new candidate top.
    state = query.get_candidate_chain_state(settings_, fork_point);
    if (!state)
    {
        fault(error::organize13);
        return;
    }

    // Logs from previous top candidate to previous fork point (jumps back).
    log_state_change(*state_, *state);
    if (!set_activations(*state_, branch_point, fork_point))
    {
        fault(error::organize17);
        return;
    }

    state_ = state;

    // Candidate is same as confirmed, reset chasers to new top.
    notify(error::success, chases::disorganized{ fork_point });

    // Reset all connections to ensure that new connections exist.
    notify(error::success, chases::suspend{});
}

// Validation (private).
// ----------------------------------------------------------------------------

code chaser_header::duplicate(size_t& height,
    const hash_digest& hash) const NOEXCEPT
{
    // With candidate reorg that drops strong below valid header chain, a
    // sequence of headers is bypassed, such that parent of a block that doesn't
    // exist will not be candidate, resulting in get_chain_state failure, as it
    // depends on candidate state. So get_chain_state must be chain independent.

    height = max_size_t;
    const auto& query = archive();
    const auto id = query.to_header(hash);
    if (!id.is_terminal())
    {
        // All header states are duplicates, one implies fail.
        if (query.is_unconfirmable(id))
        {
            height = query.get_height(id);
            return database::error::block_unconfirmable;
        }

        // height set to max_size_t unless unconfirmable.
        return error::duplicate_header;
    }

    return error::success;
}

// Setters (private).
// ----------------------------------------------------------------------------

bool chaser_header::set_reorganized(height_t candidate_height) NOEXCEPT
{
    BC_ASSERT(stranded());
    BC_ASSERT(!is_under_checkpoint(candidate_height));
    if (!archive().pop_candidate())
        return false;

    fire(events::header_reorganized, candidate_height);
    LOGV("Header reorganized [" << candidate_height << "].");
    return true;
}

bool chaser_header::set_organized(const header_link& link,
    height_t candidate_height) NOEXCEPT
{
    BC_ASSERT(stranded());
    auto& query = archive();

#if !defined(NDEBUG)
    const auto previous_height = query.get_top_candidate();
    if (candidate_height != add1(previous_height))
    {
        fault(error::stalled_channel);
        return false;
    }

    const auto parent = query.to_parent(link);
    const auto top = query.to_candidate(previous_height);
    if (parent != top)
    {
        fault(error::suspended_channel);
        return false;
    }
#endif // !NDEBUG

    if (!query.push_candidate(link))
        return false;

    fire(events::header_organized, candidate_height);
    LOGV("Header organized [" << candidate_height << "].");
    return true;
}

// Headers cannot be set strong, only when block is archived.
// Milestone is archived in header and, like checkpoint, cannot change.
// But unlike checkpointed, milestoned blocks may not be strong chain.
code chaser_header::push_header(header_link& link, const header& header,
    const context& ctx, const uint256_t& work, bool milestone,
    bool compact) NOEXCEPT
{
    if (const auto ec = archive_header(link, header, ctx, work, milestone,
        compact))
        return ec;

    return set_organized(link, ctx.height) ? error::success : error::organize20;
}

code chaser_header::archive_header(header_link& link, const header& header,
    const context& ctx, const uint256_t& work, bool milestone,
    bool compact) NOEXCEPT
{
    auto& query = archive();
    const auto ec = query.set_code(link, header, ctx, work, milestone, compact);
    if (ec)
        return ec;

    fire(events::header_archived, ctx.height);
    LOGV("Header archived [" << ctx.height << "].");
    return error::success;
}

// Archive cached headers of a branch, off the candidate chain.
code chaser_header::archive_branch(const hashes& tree_branch) NOEXCEPT
{
    for (const auto& key: std::views::reverse(tree_branch))
    {
        const auto handle = tree_.extract(key);
        if (!handle)
            return error::organize15;

        auto link = archive().to_header(key);
        if (!link.is_terminal())
            continue;

        const auto& header_ptr = handle.mapped();
        const auto& state = header_ptr->get_state();
        if (const auto ec = archive_header(link, *header_ptr, state->context(),
            state->cumulative_work(), false, false))
            return ec;
    }

    return error::success;
}

code chaser_header::push_header(const hash_digest& key) NOEXCEPT
{
    const auto handle = tree_.extract(key);
    if (!handle)
        return error::organize22;

    const auto& header_ptr = handle.mapped();
    const auto& state = header_ptr->get_state();
    auto link = archive().to_header(key);
    if (!link.is_terminal())
        return set_organized(link, state->height()) ? error::success :
            error::organize21;

    return push_header(link, *header_ptr, state->context(),
        state->cumulative_work(), false, false);
}

void chaser_header::cache(const header::cptr& header,
    const chain_state::cptr& state) NOEXCEPT
{
    // Any header obtained from the tree must have state cached.
    header->set_state(state);

    tree_.emplace(header->get_hash(), header);
}

// Checkpoint gate (private).
// ----------------------------------------------------------------------------

bool chaser_header::is_under_active_checkpoint(
    const hash_digest& previous) const NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto& query = archive();

    if (is_zero(active_checkpoint_))
        return false;

    // Extending the candidate top (the common case, necessarily above).
    if (state_->hash() == previous)
        return false;

    // Tree headers are necessarily above (purged as checkpoints are reached).
    if (tree_.find(previous) != tree_.end())
        return false;

    // Unstored parent is the orphan case (handled downstream).
    const auto link = query.to_header(previous);
    if (link.is_terminal())
        return false;

    // The new header is a child, so at/under when its parent is under.
    return query.get_height(link) < active_checkpoint_;
}

// Set the highest checkpoint reached in the candidate chain.
void chaser_header::update_checkpoint(height_t top) NOEXCEPT
{
    if (top < next_checkpoint_)
        return;

    next_checkpoint_ = max_size_t;
    const auto previous = active_checkpoint_;
    for (const auto& item: checkpoints_)
    {
        if (item.height() <= top)
            active_checkpoint_ = std::max(active_checkpoint_, item.height());
        else
            next_checkpoint_ = std::min(next_checkpoint_, item.height());
    }

    if (active_checkpoint_ != previous)
    {
        LOGV("Checkpoint [" << active_checkpoint_ << "] reached.");
        prune_tree();
    }
}

// Tree control (private).
// ----------------------------------------------------------------------------

void chaser_header::shrink_tree(bool current) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (shrunk_ || !current)
        return;

    shrunk_ = true;
    tree_ = { tree_.cbegin(), tree_.cend() };
    LOGV("Tree buckets reduced to (" << tree_.bucket_count() << ").");
}

// Purged branches have top work under the window (dead branches).
void chaser_header::prune_tree(const uint256_t& threshold) NOEXCEPT
{
    std::unordered_map<hash_digest, size_t> children{};
    for (const auto& item: tree_)
        ++children[item.second->previous_block_hash()];

    hashes tops{};
    for (const auto& item: tree_)
        if (children.find(item.first) == children.end())
            tops.push_back(item.first);

    size_t count{};
    for (const auto& top: tops)
    {
        auto it = tree_.find(top);
        if (it == tree_.end())
            continue;

        const auto& state = it->second->get_state();
        if (state->cumulative_work() >= threshold)
            continue;

        // Descend while each parent has no other child (copy before erase).
        while (true)
        {
            const auto& head = *it->second;
            const hash_digest previous{ head.previous_block_hash() };
            tree_.erase(it);
            ++count;

            const auto child = children.find(previous);
            if (child == children.end() || !is_zero(--child->second))
                break;

            it = tree_.find(previous);
            if (it == tree_.end())
                break;
        }
    }

    if (!is_zero(count))
    {
        LOGV("Purged (" << count << ") headers under window at ["
            << state_->height() << "].");
    }
}

// Purge once per window of candidate progress, never on arrival.
void chaser_header::prune_tree(height_t top) NOEXCEPT
{
    if (top < next_window_)
        return;

    const auto window = get_window();
    if (is_zero(window))
        return;

    next_window_ = top + window;
    prune_tree(get_window_work());
}

// Purged headers conflict with the reached checkpoint (dead branches).
void chaser_header::prune_tree() NOEXCEPT
{
    const auto count = std::erase_if(tree_, [this](const auto& item) NOEXCEPT
    {
        const auto& state = item.second->get_state();
        return state->height() <= active_checkpoint_;
    });

    if (!is_zero(count))
    {
        LOGV("Purged (" << count << ") headers under checkpoint ["
            << active_checkpoint_ << "].");
    }
}

// Getters (private).
// ----------------------------------------------------------------------------

// The currency window in blocks, zero disables.
size_t chaser_header::get_window() const NOEXCEPT
{
    const auto minutes = node_settings().currency_window_minutes;
    const auto spacing = settings_.block_spacing_seconds;
    return (minutes * 60u) / spacing;
}

// The greater of configured minimum work and candidate work less a window.
uint256_t chaser_header::get_minimum_work() const NOEXCEPT
{
    const uint256_t minimum_work = settings_.minimum_work;
    return std::max(minimum_work, get_window_work());
}

// Candidate top work less a window of its proof, zero if none.
uint256_t chaser_header::get_window_work() const NOEXCEPT
{
    const auto window = get_window();
    const auto& work = state_->cumulative_work();
    const auto proof = chain::header::proof(state_->work_required());
    const auto span = uint256_t{ window } * proof;
    return (is_zero(window) || (work <= span)) ? uint256_t{} : work - span;
}

chaser_header::chain_state::cptr chaser_header::get_cached_state(
    const hash_digest& previous_hash) const NOEXCEPT
{
    if (!state_)
        return {};

    // Top state is cached because it is by far the most commonly retrieved.
    if (state_->hash() == previous_hash)
        return state_;

    // Previous header may be cached because it is not yet strong.
    const auto it = tree_.find(previous_hash);
    if (it != tree_.end())
        return it->second->get_state();

    return {};
}

chaser_header::chain_state::cptr chaser_header::get_chain_state(
    const hash_digest& previous_hash) const NOEXCEPT
{
    if (!state_)
        return {};

    if (const auto state = get_cached_state(previous_hash))
        return state;

    // previous_hash may or not exist and/or be a candidate.
    return archive().get_confirmed_chain_state(settings_, previous_hash);
}

// Also obtains branch point for work summation termination.
// Also obtains ordered branch identifiers for subsequent reorg.
bool chaser_header::get_branch_work(uint256_t& work, hashes& tree_branch,
    header_states& store_branch, const header& header) const NOEXCEPT
{
    const auto& query = archive();
    hash_cref previous{ header.previous_block_hash() };
    work = header.proof();

    // Get portion of branch from tree and sum its work.
    auto it = tree_.find(previous);
    while (it != tree_.end())
    {
        // Accumulate.
        const auto& head = *it->second;
        tree_branch.push_back(head.hash());
        work += head.proof();

        // Iterate.
        previous = { head.previous_block_hash() };
        it = tree_.find(previous);
    }

    // Get portion of branch that is already stored.
    if (!query.get_branch(store_branch, previous))
        return false;

    // If store_branch is empty then previous is candidate/branch_point.
    if (!store_branch.empty())
    {
        uint256_t store_work{};
        if (!query.get_work(store_work, store_branch))
            return false;

        work += store_work;
    }

    return true;
}

// Activations
// ----------------------------------------------------------------------------

bool chaser_header::set_activation(const chain_state& from,
    const chain_state& to, const header_link& link) NOEXCEPT
{
    BC_ASSERT(stranded());
    auto& query = archive();
    const auto deactivated = bit_and(from.flags(), bit_not(to.flags()));
    const auto activated = bit_and(to.flags(), bit_not(from.flags()));
    return query.clear_activation(deactivated)
        && query.set_activation(activated, link);
}

// Activations above the branch point are cleared, and those of each candidate
// above it are set, so that each is at the first candidate of its flag.
bool chaser_header::set_activations(const chain_state& top,
    size_t branch_point, size_t height) NOEXCEPT
{
    BC_ASSERT(stranded());
    auto& query = archive();
    database::context ctx{};
    if (!query.get_context(ctx, query.to_candidate(branch_point)))
        return false;

    auto flags = ctx.flags;
    if (!query.clear_activation(bit_and(top.flags(), bit_not(flags))))
        return false;

    while (branch_point < height)
    {
        const auto link = query.to_candidate(++branch_point);
        if (!query.get_context(ctx, link))
            return false;

        const auto deactivated = bit_and(flags, bit_not(ctx.flags));
        const auto activated = bit_and(ctx.flags, bit_not(flags));
        if (!query.clear_activation(deactivated) ||
            !query.set_activation(activated, link))
            return false;

        flags = ctx.flags;
    }

    return true;
}

// Logging
// ----------------------------------------------------------------------------

void chaser_header::log_state_change(const chain_state& from,
    const chain_state& to) const NOEXCEPT
{
    if constexpr (network::levels::news_defined)
    {
        if (from.flags() != to.flags())
        {
            constexpr auto flag_bits = to_bits(sizeof(chain::flags));
            const binary prev{ flag_bits, to_big_endian(from.flags()) };
            const binary next{ flag_bits, to_big_endian(to.flags()) };

            LOGN("Fork flags changed from ["
                << prev << "] to ["
                << next << "] at ["
                << encode_hash(to.hash()) << ":" << to.height() << "].");
        }

        if (from.minimum_block_version() != to.minimum_block_version())
        {
            LOGN("Minimum block version changed from ["
                << from.minimum_block_version() << "] to ["
                << to.minimum_block_version()   << "] at ["
                << encode_hash(to.hash()) << ":" << to.height() << "].");
        }
    }
}

BC_POP_WARNING()

} // namespace node
} // namespace libbitcoin
