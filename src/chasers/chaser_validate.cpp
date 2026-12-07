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

#include <bitcoin/node/chasers/chaser.hpp>
#include <bitcoin/node/define.hpp>
#include <bitcoin/node/full_node.hpp>

namespace libbitcoin {
namespace node {

#define CLASS chaser_validate

using namespace system;
using namespace database;
using namespace std::placeholders;

BC_PUSH_WARNING(NO_THROW_IN_NOEXCEPT)

// Independent threadpool and strand (base class strand uses network pool).
chaser_validate::chaser_validate(full_node& node) NOEXCEPT
  : chaser(node),
    validation_threadpool_(node.node_settings().threads_(),
        node.node_settings().thread_priority_()),
    validation_strand_(validation_threadpool_.service().get_executor()),
    subsidy_interval_(node.system_settings().subsidy_interval_blocks),
    initial_subsidy_(node.system_settings().initial_subsidy()),
    signet_challenge_(node.system_settings().signet_challenge),
    maximum_backlog_(node.node_settings().maximum_concurrency_()),
    maximum_height_(node.node_settings().maximum_height_()),
    verify_target_(node.node_settings().batch_verify),
    silent_target_(node.node_settings().batch_silent),
    gpu_(node.node_settings().use_gpu_()),
    verify_enabled_(node.node_settings().batch_verify_()),
    silent_enabled_(node.node_settings().batch_silent_()),
    node_witness_(node.node_settings().require_witness),
    filter_(node.archive().filter_enabled())
{
}

code chaser_validate::start() NOEXCEPT
{
    const auto reason = !system::batched::compiled() ? "not compiled" :
        !node_settings().use_gpu ? "gpu disabled" : "no gpu";

    if (node_settings().batch_verify_enabled() && !verify_enabled_)
    {
        LOGN("Signature batching disabled (" << reason << ").");
    }

    if (node_settings().batch_silent_enabled() && !silent_enabled_)
    {
        LOGN("Silent batching disabled (" << reason << ").");
    }

    if (verify_enabled_ && !gpu_)
    {
        LOGN("Signature batching on the cpu (" << reason << ").");
    }

    if (silent_enabled_ && !gpu_)
    {
        LOGN("Silent batching on the cpu (" << reason << ").");
    }

    set_position(archive().get_fork());
    if (const auto ec = start_batch())
        return fault(ec);

    if (const auto ec = start_silent_batch())
        return fault(ec);

    SUBSCRIBE_CHASE(handle_chase, _1, _2);
    return error::success;
}

bool chaser_validate::handle_chase(const code&, event_value value) NOEXCEPT
{
    if (closed())
        return false;

    const auto event_ = to_chase(value);

    // Latch recovering from disk full, before suspension is lifted.
    // Because in-flight blocks are lost, reset position when backlog clears.
    if (event_ == chase::unfull)
    {
        disk_recovering_.store(true);
        return true;
    }

    // Record durable state before suspension gate. Consequently, recovery with
    // window_archived_ drains small batches until next checked.
    if (event_ == chase::windowed)
        window_archived_.store(true);
    else if (event_ == chase::checked)
        window_archived_.store(false);

    // Regress position before suspension gate, as resume bumps from it.
    if (event_ == chase::regressed)
    {
        POST(do_regressed,
            to_payload<chase::regressed>(value).branch_point);
        return true;
    }

    if (event_ == chase::disorganized)
    {
        POST(do_regressed,
            to_payload<chase::disorganized>(value).branch_point);
        return true;
    }

    // Stop generating query during suspension.
    // Incoming events may already be flushed to strand at this point.
    if (suspended())
        return true;

    switch (event_)
    {
        case chase::start:
        case chase::bump:
        {
            POST(do_bump, height_t{});
            break;
        }
        case chase::resume:
        {
            // A windowed drain may have been elided during suspension.
            process_batch(is_residual());
            process_silent_batch(is_residual());
            POST(do_bump, height_t{});
            break;
        }
        case chase::checked:
        {
            POST(do_checked, to_payload<chase::checked>(value).height);
            break;
        }
        case chase::windowed:
        {
            // Called directly (not posted): drain must never depend on
            // scheduling, which saturated validations can exhaust for entire
            // window (strand for admission-side control, never for
            // release-side).
            process_batch(is_residual());
            process_silent_batch(is_residual());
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

// Track downloaded
// ----------------------------------------------------------------------------

void chaser_validate::do_regressed(height_t branch_point) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (branch_point >= position())
        return;

    set_position(branch_point);
}

void chaser_validate::do_checked(height_t height) NOEXCEPT
{
    BC_ASSERT(stranded());

    // Cannot validate next block until all previous blocks are archived.
    if (height == add1(position()))
        do_bumped(height);
}

void chaser_validate::do_bump(height_t) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (disk_recovering_.load() && is_zero(validate_backlog_.load()))
    {
        disk_recovering_.store(false);
        set_position(archive().get_fork());
    }

    const auto height = add1(position());
    if (archive().is_validateable(height))
        do_bumped(height);
}

// Validate (cancellable)
// ----------------------------------------------------------------------------

void chaser_validate::do_bumped(height_t height) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto& query = archive();

    // Bypass until next event if validation backlog is full.
    // Stop when suspended as write error does not terminate asynchronous loop.
    while ((validate_backlog_ < maximum_backlog_) && !closed() && !suspended())
    {
        const auto link = query.to_candidate(height);
        const auto state = query.get_block_state(link);

        // Must exit on unassociated so they are not set valid in bypass.
        // Given height-based iteration, any block state may be enountered.
        if (!database::is_associated(state))
            return;

        // The last job requiring validation has been posted.
        if (height == maximum_height_)
            maximum_posted_ = true;

        if (database::is_unconfirmable(state))
            return;

        const auto bypass = database::is_bypass(state);
        if (database::is_validated(state))
        {
            // Prevouts are cached for confirmation, so only if not confirmable.
            const auto silent = !database::is_scanned(state);
            const auto filter = filter_ && !database::is_filtered(state);
            const auto cache = !bypass && !database::is_confirmable(state) &&
                !query.is_cached_prevouts(link);

            if (silent && !is_silent_empty())
            {
                // Banked, scanned by the drain of its bank (which bumps).
                process_silent_batch(true);
                return;
            }
            else if (cache || filter || silent)
            {
                ++validate_backlog_;
                post_restore(link, bypass, cache, filter, silent);
            }
            else
            {
                complete_block(error::success, link, height, true);
            }
        }
        else if (bypass && !filter_ && !query.is_silent(link, height))
        {
            complete_block(error::success, link, height, true);
        }
        else
        {
            ++validate_backlog_;
            post_block(link, bypass);
        }

        // All posted validations must complete or this is invalid.
        // So posted validations continue despite network suspension.
        set_position(height++);
    }
}

void chaser_validate::post_block(const header_link& link,
    bool bypass) NOEXCEPT
{
    BC_ASSERT(stranded());
    PARALLEL(validate_block, link, bypass);
}

void chaser_validate::post_restore(const header_link& link, bool bypass,
    bool cache, bool filter, bool silent) NOEXCEPT
{
    BC_ASSERT(stranded());
    PARALLEL(restore_block, link, bypass, cache, filter, silent);
}

// May be either concurrent or stranded.
void chaser_validate::complete_block(const code& ec, const header_link& link,
    size_t height, bool bypass, bool batched, bool capturing) NOEXCEPT
{
    // Not stranded when called from validate_block.
    if (is_zero(validate_backlog_.load()) && !stranded())
    {
        // Prevent stall by posting internal event, avoiding external handlers.
        handle_chase({}, chases::bump{});
    }

    // Node errors are fatal (or disk full recoverable).
    if (ec && node::error::error_category::contains(ec))
    {
        LOGF("Fault validating [" << height << "] " << ec.message());
        fault(ec);
        return;
    }

    // Prioritize non-signature validation failures over batch result.
    if (ec)
    {
        notify_block(ec, height, link, bypass);
        return;
    }

    // Falls through to trigger residual batch processing.
    if (!batched)
    {
        notify_block({}, height, link, bypass);
    }

    // Batch jobs (self-serviced from any thread).
    // ------------------------------------------------------------------------

    if (closed())
        return;

    // Silent batch drains when mature or recent, independent of signatures.
    if (silent_enabled_)
    {
        const auto recent = !bypass && is_current_header(link);
        process_silent_batch(recent || is_residual());
    }

    if (!verify_enabled_)
        return;

    // Capturing disabled when confirmed chain current (and not under bypass).
    const auto current = !capturing && !bypass;

    if (batched)
    {
        process_batch(is_residual());
        return;
    }

    // Drain batch when recent (current, or window/maximum without backlog).
    if (current || is_residual())
    {
        process_batch(true);
    }

    // Batching has subsided, release slab capacity (no-op once released).
    if (current)
    {
        POST(do_purge_capture);
    }
}

void chaser_validate::notify_block(const code& ec, size_t height, 
    const header_link& link, bool LOG_ONLY(bypass), bool startup) NOEXCEPT
{
    // Not stranded when complete_block is called from validate_block.

    if (ec)
    {
        // INVALID BLOCK (not a fault but discontinue)
        if (!startup) notify(ec, chases::unvalid{ link });
        fire(events::block_unconfirmable, height);
        LOGR("Invalid block [" << height << "] " << ec.message());
        return;
    }

    // VALID BLOCK
    if (!startup)
        notify(ec, chases::valid{ possible_wide_cast<height_t>(height) });
    fire(events::block_validated, height);
    LOGV("Block validated [" << height << "]"
        << (bypass ? " (bypass)" : "") << ".");
}

// Overrides due to independent priority thread pool
// ----------------------------------------------------------------------------

void chaser_validate::stopping(const code& ec) NOEXCEPT
{
    // Stop long-running batch validations.
    stopping_.store(true);

    // Stop threadpool keep-alive, all work must self-terminate to affect join.
    validation_threadpool_.stop();
    chaser::stopping(ec);
}

void chaser_validate::stop() NOEXCEPT
{
    if (!validation_threadpool_.join())
    {
        BC_ASSERT_MSG(false, "failed to join threadpool");
        std::abort();
    }
}

network::io::strand& chaser_validate::strand() NOEXCEPT
{
    return validation_strand_;
}

bool chaser_validate::stranded() const NOEXCEPT
{
    return validation_strand_.running_in_this_thread();
}

BC_POP_WARNING()

} // namespace node
} // namespace libbitcoin
