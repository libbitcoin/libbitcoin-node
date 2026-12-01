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
#include <bitcoin/node/chasers/chaser_confirm.hpp>

#include <ranges>
#include <bitcoin/node/chasers/chaser.hpp>
#include <bitcoin/node/define.hpp>
#include <bitcoin/node/full_node.hpp>

namespace libbitcoin {
namespace node {

#define CLASS chaser_confirm

using namespace system;
using namespace network;
using namespace std::chrono;
using namespace std::placeholders;

BC_PUSH_WARNING(NO_THROW_IN_NOEXCEPT)

chaser_confirm::chaser_confirm(full_node& node) NOEXCEPT
  : chaser(node),
    broadcast_strand_(node.service().get_executor()),
    maximum_height_(node.node_settings().maximum_height_())
{
}

code chaser_confirm::start() NOEXCEPT
{
    const auto& query = archive();
    set_position(query.get_fork());

    if (is_current_chain(true))
    {
        LOGN("Node is current at startup block [" << position() << "].");
    }

    // Construct is too early to create the unstarted timer.
    stale_timer_ = std::make_shared<deadline>(log, strand());

    SUBSCRIBE_CHASE(handle_chase, _1, _2);
    return error::success;
}

void chaser_confirm::stopping(const code& ec) NOEXCEPT
{
    POST(do_stopping, ec);
}

// private
void chaser_confirm::do_stopping(const code&) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (stale_timer_)
    {
        stale_timer_->stop();
        stale_timer_.reset();
    }
}

bool chaser_confirm::handle_chase(const code&, event_value value) NOEXCEPT
{
    if (closed())
        return false;

    // Stop generating query during suspension.
    // Incoming events may already be flushed to strand at this point.
    if (suspended())
        return true;

    switch (to_chase(value))
    {
        case chase::resume:
        case chase::start:
        case chase::bump:
        {
            POST(do_bump, height_t{});
            break;
        }
        case chase::headers:
        {
            POST(do_headers, to_payload<chase::headers>(value).branch_point);
            break;
        }
        case chase::valid:
        {
            POST(do_validated, to_payload<chase::valid>(value).height);
            break;
        }
        case chase::regressed:
        {
            POST(do_regressed,
                to_payload<chase::regressed>(value).branch_point);
            break;
        }
        case chase::disorganized:
        {
            POST(do_regressed,
                to_payload<chase::disorganized>(value).branch_point);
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

// Track validation
// ----------------------------------------------------------------------------

// A candidate is timed only as the one block above a current confirmed top.
void chaser_confirm::do_headers(height_t branch_point) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto& query = archive();
    timed_height_ = zero;

    if (!is_current_chain(true) ||
        branch_point != query.get_top_confirmed() ||
        query.get_top_candidate() != add1(branch_point))
        return;

    timed_height_ = add1(branch_point);
    timed_start_ = logger::now();
}

void chaser_confirm::do_regressed(height_t branch_point) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (timed_height_ > branch_point)
        timed_height_ = zero;
}

void chaser_confirm::do_validated(height_t) NOEXCEPT
{
    BC_ASSERT(stranded());
    do_bumped({});
}

void chaser_confirm::do_bump(height_t) NOEXCEPT
{
    BC_ASSERT(stranded());
    do_bumped({});
}

// Confirm (not cancellable)
// ----------------------------------------------------------------------------

// Compute relative work, set fork and fork_point, and invoke reorganize.
void chaser_confirm::do_bumped(height_t) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
        return;

    // Stop while suspended as iteration is O(N^2) if blocks not organized.
    if (suspended())
        return;

    // Guarded by candidate interlock.
    size_t fork_point{};
    const auto& query = archive();
    auto fork = query.get_validated_fork(fork_point);

    // Fork may be empty if candidates were reorganized.
    if (fork.empty())
        return;

    // Cannot be forking above top.
    const auto top = query.get_top_confirmed();
    if (fork_point > top)
    {
        fault(error::confirm1);
        return;
    }

    // Compare work if fork is below top.
    if (fork_point < top)
    {
        // Gets work of candidate branch (above fork point).
        uint256_t work{};
        if (!query.get_work(work, fork))
        {
            fault(error::confirm2);
            return;
        }

        // Compares candidate branch work to confirmed (above fork point).
        // Tie is accepted, as only prioritization creates one.
        bool strong{};
        if (!query.get_strong_fork(strong, work, fork_point, true))
        {
            fault(error::confirm3);
            return;
        }

        // Fork does not have more work than confirmed branch. Position moves
        // up to accumulate blocks until sufficient work, or regression resets.
        if (!strong)
            return;
    }

    reorganize(fork, top, fork_point);
}

// Pop confirmed chain from top down to above fork point, save popped.
void chaser_confirm::reorganize(header_states& fork, size_t top,
    size_t fork_point) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto& query = archive();
    header_links popped{};

    while (top > fork_point && !closed())
    {
        const auto link = query.to_confirmed(top);
        if (link.is_terminal())
        {
            fault(error::confirm4);
            return;
        }

        popped.push_back(link);
        if (!set_reorganized(link, top--))
        {
            fault(error::confirm5);
            return;
        }
    }

    // Top is now fork_point.
    organize(fork, popped, fork_point);
}

// Push candidates (fork) from above fork point to confirmed chain.
// Restore popped from fork point if any candidate fails to confirm.
// Fork is always shortest candidate chain stronger than confirmed chain.
// No bump required upon complete since fully stranded (no message loss).
void chaser_confirm::organize(header_states& fork, const header_links& popped,
    size_t fork_point) NOEXCEPT
{
    BC_ASSERT(stranded());
    auto& query = archive();
    auto height = add1(fork_point);

    // Continue when suspended as write error terminates synchronous loop.
    for (const auto& item: fork)
    {
        if (closed())
            return;

        if (database::is_bypass(item.state))
        {
            if (!query.set_filter_head(item.link))
            {
                fault(error::confirm6);
                return;
            }

            complete_block(error::success, item.link, height, true);
        }
        else if (database::is_confirmable(item.state))
        {
            // Previously confirmable is not considered bypass.
            complete_block(error::success, item.link, height, false);
        }
        else if (database::is_validated(item.state))
        {
            // False always sets a store fault (including for disk full).
            if (!confirm_block(item.link, height, popped, fork_point))
                return;
        }
        else
        {
            fault(error::confirm7);
            return;
        }

        // After set_block_confirmable.
        if (!set_organized(item.link, height++))
        {
            fault(error::confirm8);
            return;
        }
    }

    // Prevent stall by posting internal event, avoiding external handlers.
    // Posts new work, preventing recursion and releasing reorganization lock.
    handle_chase(error::success, chases::bump{});
}

bool chaser_confirm::confirm_block(const header_link& link, size_t height,
    const header_links& popped, size_t fork_point) NOEXCEPT
{
    BC_ASSERT(stranded());
    auto& query = archive();

    if (const auto ec = query.block_confirmable(link))
    {
        // Database errors are fatal (or disk full recoverable).
        if (database::error::error_category::contains(ec))
            return complete_block(ec, link, height, false);

        if (!query.set_block_unconfirmable(link))
        {
            fault(error::confirm9);
            return false;
        }

        if (!roll_back(popped, fork_point, sub1(height)))
        {
            fault(error::confirm10);
            return false;
        }

        return complete_block(ec, link, height, false);
    }

    // Before set_block_confirmable.
    if (!query.set_filter_head(link))
    {
        fault(error::confirm11);
        return false;
    }

    if (!query.set_block_confirmable(link))
    {
        fault(error::confirm12);
        return false;
    }

    return complete_block(error::success, link, height, false);
}

// Confirmation complete, not yet organized.
bool chaser_confirm::complete_block(const code& ec, const header_link& link,
    size_t height, bool bypass) NOEXCEPT
{
    BC_ASSERT(stranded());

    // Database errors are fatal (or disk full recoverable).
    if (ec && database::error::error_category::contains(ec))
    {
        LOGF("Fault confirming [" << height << "] " << ec.message());
        fault(ec);
        return false;
    }

    return notify_block(ec, height, link, bypass);
}

bool chaser_confirm::notify_block(const code& ec, size_t height,
    const header_link& link, bool LOG_ONLY(bypass)) NOEXCEPT
{
    if (ec)
    {
        // UNCONFIRMABLE BLOCK (not a fault but discontinue)
        notify(ec, chases::unconfirmable{ link });
        fire(events::block_unconfirmable, height);
        LOGR("Unconfirmable block [" << height << "] " << ec.message());
        return false;
    }

    // CONFIRMABLE BLOCK
    notify(error::success, chases::confirmable{ link });
    fire(events::block_confirmed, height);
    LOGV("Block confirmed [" << height << "]"
        << (bypass ? " (bypass)" : "") << ".");
    return true;
}

// private
// ----------------------------------------------------------------------------
// Checkpointed blocks are set strong by archiver, cannot be reorganized.

bool chaser_confirm::set_reorganized(const header_link& link,
    height_t confirmed_height) NOEXCEPT
{
    BC_ASSERT(stranded());
    BC_ASSERT(!is_under_checkpoint(confirmed_height));
    if (!archive().pop_confirmed())
        return false;

    notify(error::success, chases::reorganized{ link });
    broadcast(link, false);
    fire(events::block_reorganized, confirmed_height);
    LOGV("Block reorganized [" << confirmed_height << "].");
    return true;
}

bool chaser_confirm::set_organized(const header_link& link,
    height_t confirmed_height) NOEXCEPT
{
    BC_ASSERT(stranded());
    auto& query = archive();

#if !defined(NDEBUG)
    const auto previous_height = query.get_top_confirmed();
    if (confirmed_height != add1(previous_height))
    {
        fault(error::suspended_channel);
        return false;
    }

    const auto parent = query.to_parent(link);
    const auto top = query.to_confirmed(previous_height);
    if (parent != top)
    {
        fault(error::suspended_service);
        return false;
    }
#endif // !NDEBUG

    // Checkpointed blocks are set strong by archiver.
    if (!query.push_confirmed(link, !is_under_checkpoint(confirmed_height)))
        return false;

    notify(error::success, chases::organized{ link });
    broadcast(link, true);
    fire(events::block_organized, confirmed_height);
    LOGV("Block organized [" << confirmed_height << "].");
    fire_top(confirmed_height);

    if (confirmed_height == maximum_height_)
    {
        maximum_height_ = zero;
        LOG_ONLY(const auto duration = zulu_time() - start_time();)
        LOG_ONLY(const hh_mm_ss elapsed{ seconds{ duration } };)
        LOGN("Organized maximum height [" << confirmed_height << "] in "
            << std::format("{:02}:{:02}:{:02}", elapsed.hours().count(),
                elapsed.minutes().count(), elapsed.seconds().count()) << ".");
    }

    announce(link, confirmed_height);
    return true;
}

void chaser_confirm::fire_top(size_t height) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (height == timed_height_)
        span<microseconds>(events::top_usecs, timed_start_);

    timed_height_ = zero;
}

// Rollback to the fork point, then forward through previously popped.
bool chaser_confirm::roll_back(const header_links& popped, size_t fork_point,
    size_t top) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto& query = archive();
    for (auto height = top; height > fork_point; --height)
        if (!set_reorganized(query.to_confirmed(height), height))
            return false;

    for (const auto& fk: std::views::reverse(popped))
        if (!set_organized(fk, ++fork_point))
            return false;

    return true;
}

void chaser_confirm::announce(const header_link& link, height_t) NOEXCEPT
{
    BC_ASSERT(stranded());

    // Announce newly-organized blocks when confirmed chain is current.
    if (is_current_chain(true))
    {
        notify(error::success, chases::block{ link });
        start_stale_timer();
    }
}

void chaser_confirm::broadcast(const header_link& link,
    bool organized) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (wire_block_demanded() && is_current_chain(true))
        network::io::post(broadcast_strand_,
            BIND(do_broadcast, link, organized));
}

void chaser_confirm::do_broadcast(const header_link& link,
    bool organized) NOEXCEPT
{
    BC_ASSERT(broadcast_strand_.running_in_this_thread());
    if (closed())
        return;

    const auto block = emplace_shared<const chain::view::block>(
        archive().get_wire_block(link, true), true);

    if (block->is_valid())
        broadcast(emplace_shared<const wire_block>(block, organized));
}

// Chain becomes stale at top block timestamp plus window, which may be sooner
// than window, as block may have been mined earlier.
void chaser_confirm::start_stale_timer() NOEXCEPT
{
    BC_ASSERT(stranded());

    const auto window = node_settings().currency_window();
    if (!stale_timer_ || is_zero(window.count()))
        return;

    const auto top = archive().get_top_timestamp(true);
    const auto expiry = wall_clock::time_point{ seconds{ top } } + window;
    const auto span = expiry - wall_clock::now();

    stale_timer_->start(BIND(handle_stale_timer, _1),
        duration_cast<deadline::duration>(span));
}

// private
void chaser_confirm::handle_stale_timer(const code& ec) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed() || !stale_timer_ || ec == network::error::operation_canceled)
        return;

    if (ec && ec != network::error::operation_timeout)
    {
        LOGF("Confirm chaser timer fault, " << ec.message());
        return;
    }

    notify(error::success, chases::stale{});
}

BC_POP_WARNING()

} // namespace node
} // namespace libbitcoin
