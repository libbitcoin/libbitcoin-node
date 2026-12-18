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
#include <bitcoin/node/protocols/protocol_header_in_31800.hpp>

#include <bitcoin/node/chasers/chasers.hpp>
#include <bitcoin/node/define.hpp>

namespace libbitcoin {
namespace node {

#define CLASS protocol_header_in_31800

using namespace system;
using namespace network;
using namespace network::messages::peer;
using namespace std::placeholders;

// Shared pointers required for lifetime in handler parameters.
BC_PUSH_WARNING(SMART_PTR_NOT_NEEDED)
BC_PUSH_WARNING(NO_VALUE_OR_CONST_REF_SHARED_PTR)

// Sample budget when header rows are not configured (expected is zero).
constexpr size_t default_samples = 1024;

// Start.
// ----------------------------------------------------------------------------

void protocol_header_in_31800::start() NOEXCEPT
{
    BC_ASSERT(stranded());

    if (started())
        return;

    SUBSCRIBE_CHANNEL(headers, handle_receive_headers, _1, _2);
    get_minimum_work(BIND(handle_minimum_work, _1, _2));
    protocol_peer::start();
}

// not stranded
void protocol_header_in_31800::handle_minimum_work(const code& ec,
    const uint256_t& work) NOEXCEPT
{
    // Chaser may be stopped before protocol.
    if (stopped() || ec == network::error::service_stopped)
        return;

    POST(do_minimum_work, ec, work);
}

// A proven branch must reach this work, sync begins once it is first set.
void protocol_header_in_31800::do_minimum_work(const code& ec,
    const uint256_t& work) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (stopped())
        return;

    if (ec)
    {
        stop(ec);
        return;
    }

    minimum_work_ = work;
    SEND(create_get_headers(), handle_send, _1);
}

// Inbound (headers).
// ----------------------------------------------------------------------------

// Each channel synchronizes its own header branch from startup to complete.
// Send get_headers and process responses in order until peer is exhausted.
bool protocol_header_in_31800::handle_receive_headers(const code& ec,
    const headers::cptr& message) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (stopped(ec))
        return false;

    const auto& ptrs = message->header_ptrs;
    LOGP("Headers (" << ptrs.size() << ") from [" << opposite() << "].");

    if (subscribed)
        for (const auto& ptr: ptrs)
            set_announced(ptr->get_hash());

    // Protocol presumes max_get_headers unless complete.
    // Completeness assumes empty response from peer if caught up at 2000.
    const auto full = (ptrs.size() == max_get_headers);

    // An announcement received while archiving stops the peer.
    if (archiving_)
        collect(*message, full);
    else
        synchronize(message, full);

    return true;
}

// Message that does not extend branch restarts from parent of its first
// header, the read deferred until the parent state is obtained.
void protocol_header_in_31800::synchronize(const headers::cptr& message,
    bool full) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto& ptrs = message->header_ptrs;
    if (ptrs.empty())
    {
        finish();
        return;
    }

    const auto& first = ptrs.front()->previous_block_hash();
    if (!state_ || first != state_->hash())
    {
        get_branch_state(first,
            BIND(handle_branch_state, _1, _2, _3, message, full, gate()));
        return;
    }

    extend(*message, full);
}

// not stranded
void protocol_header_in_31800::handle_branch_state(const code& ec,
    const chain_state::cptr& state, const uint256_t& work,
    const headers::cptr& message, bool full, const gate_t::ptr& gate) NOEXCEPT
{
    // Chaser may be stopped before protocol.
    if (stopped() || ec == network::error::service_stopped)
        return;

    POST(do_branch_state, ec, state, work, message, full, gate);
}

// Parent state not cached by the organizer is obtained from the store. Single
// header with unknown parent is an announcement from a peer that is ahead, so
// headers are requested from top candidate. Multiple headers with unknown
// parent are a response from a peer that does not connect to locator, so peer
// is dropped.
void protocol_header_in_31800::do_branch_state(const code& ec,
    const chain_state::cptr& state, const uint256_t& work,
    const headers::cptr& message, bool full, const gate_t::ptr&) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (stopped())
        return;

    if (ec)
    {
        stop(ec);
        return;
    }

    minimum_work_ = work;
    const auto& query = archive();
    const auto& ptrs = message->header_ptrs;
    const auto& first = ptrs.front()->previous_block_hash();
    const auto parent = state ? state :
        query.get_confirmed_chain_state(system_settings(), first);

    if (!parent)
    {
        state_.reset();
        const code orphan{ error::orphan_header };
        if (!is_one(ptrs.size()))
        {
            LOGR("Headers (" << ptrs.size() << ") from [" << opposite()
                << "] " << orphan.message());
            stop(orphan);
            return;
        }

        LOGP("Header [" << encode_hash(ptrs.front()->get_hash()) << "] from ["
            << opposite() << "] " << orphan.message());
        SEND(create_get_headers(), handle_send, _1);
        return;
    }

    restart(parent);
    extend(*message, full);
}

// Validate and discard each header, sampling hashes, until proven.
void protocol_header_in_31800::extend(const headers& message,
    bool full) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto& ptrs = message.header_ptrs;
    const auto& settings = system_settings();
    for (const auto& ptr: ptrs)
    {
        const auto& header = *ptr;
        const auto& hash = header.get_hash();
        if (header.previous_block_hash() != state_->hash())
        {
            const code ec{ error::orphan_header };
            LOGR("Header [" << encode_hash(hash) << "] from [" << opposite()
                << "] " << ec.message());
            stop(ec);
            return;
        }

        const auto state = to_shared<chain_state>(*state_, header, settings);
        if (const auto ec = chaser_header::validate(header, *state, settings))
        {
            LOGR("Header [" << encode_hash(hash) << ":" << state->height()
                << "] from [" << opposite() << "] " << ec.message());
            stop(ec);
            return;
        }

        state_ = state;
        const auto height = state->height();
        if (is_zero(height % interval_))
            sample(hash);

        if (settings.milestone.equals(hash, height))
            milestone_ = height;

        // A checkpoint proves the branch to itself, the rest is resynced.
        if (chain::checkpoint::is_at(settings.checkpoints, height))
        {
            prove();
            return;
        }
    }

    if (full)
    {
        SEND(create_get_headers(state_->hash()), handle_send, _1);
        return;
    }

    finish();
}

// Verify each header against the sampled hashes and organize as proven.
void protocol_header_in_31800::collect(const headers& message,
    bool full) NOEXCEPT
{
    BC_ASSERT(stranded());

    for (const auto& ptr: message.header_ptrs)
    {
        const auto& header = *ptr;
        if (header.previous_block_hash() != previous_)
        {
            const code ec{ error::orphan_header };
            LOGR("Header [" << encode_hash(header.get_hash()) << "] from ["
                << opposite() << "] " << ec.message());
            stop(ec);
            return;
        }

        previous_ = header.get_hash();
        buffer_.push_back(ptr);
        ++height_;

        // Buffer until the next sample (at each interval and the top).
        if (!is_zero(height_ % interval_) && height_ != top_)
            continue;

        if (index_ >= samples_.size() || previous_ != samples_.at(index_))
        {
            const code ec{ error::unexpected_header };
            LOGR("Header [" << encode_hash(previous_) << ":" << height_
                << "] from [" << opposite() << "] " << ec.message());
            stop(ec);
            return;
        }

        // Organize verified segment, milestone at/under milestone.
        ++index_;
        auto height = height_ - buffer_.size();
        for (const auto& proven: buffer_)
        {
            const auto milestone = (++height <= milestone_);
            organize(proven, milestone, BIND(handle_organize, _1, _2, proven));
        }

        buffer_.clear();
        if (height_ == top_)
        {
            LOGP("Archived headers to [" << encode_hash(previous_) << ":"
                << height_ << "] from [" << opposite() << "].");

            // Resume synchronization above proven top (state_ retained), which
            // is independent of when organizer archives it.
            samples_.clear();
            milestone_ = zero;
            archiving_ = false;
            interval_ = max_get_headers;
            SEND(create_get_headers(previous_), handle_send, _1);
            return;
        }
    }

    if (full)
    {
        SEND(create_get_headers(previous_), handle_send, _1);
        return;
    }

    // The peer no longer presents the branch (reorganized).
    LOGP("Discarded headers from [" << opposite() << "].");

    archiving_ = false;
    state_.reset();
    buffer_.clear();
    complete();
}

// Start a branch from a stored or cached parent.
void protocol_header_in_31800::restart(
    const chain_state::cptr& parent) NOEXCEPT
{
    BC_ASSERT(stranded());
    state_ = parent;
    samples_.clear();
    milestone_ = zero;
    previous_ = parent->hash();
    height_ = parent->height();
    interval_ = max_get_headers;
}

// At the sample budget the interval doubles, retaining its multiples.
void protocol_header_in_31800::sample(const hash_digest& hash) NOEXCEPT
{
    BC_ASSERT(stranded());
    samples_.push_back(hash);

    // Budget retains the expected header rows at the base interval.
    const auto expected = database_settings().header.expected;
    const auto budget = is_zero(expected) ? default_samples :
        ceilinged_divide(expected, max_get_headers);

    if (samples_.size() < budget)
        return;

    hashes retained{};
    retained.reserve(to_half(samples_.size()));
    const auto first = add1(height_ / interval_);

    // Sample heights are multiples of interval_ above height_ (branch start).
    for (size_t index{}; index < samples_.size(); ++index)
        if (is_zero((first + index) % two))
            retained.push_back(samples_.at(index));

    samples_ = std::move(retained);
    interval_ *= two;
}

// The branch is proven, request it again from its parent for archival.
void protocol_header_in_31800::prove() NOEXCEPT
{
    BC_ASSERT(stranded());
    top_ = state_->height();
    if (!is_zero(top_ % interval_))
        samples_.push_back(state_->hash());

    LOGP("Proven headers to [" << encode_hash(state_->hash()) << ":" << top_
        << "] from [" << opposite() << "].");

    index_ = zero;
    buffer_.clear();
    archiving_ = true;
    SEND(create_get_headers(previous_), handle_send, _1);
}

// The peer is exhausted, the branch is proven if current at minimum work.
void protocol_header_in_31800::finish() NOEXCEPT
{
    BC_ASSERT(stranded());
    if (state_ && (state_->height() > height_) &&
        is_current_time(state_->timestamp()) &&
        (state_->cumulative_work() >= minimum_work_))
    {
        prove();
        return;
    }

    LOGP("Completed headers from [" << opposite() << "].");
    state_.reset();
    complete();
}

// not stranded
void protocol_header_in_31800::handle_organize(const code& ec,
    size_t height, const chain::header::cptr& LOG_ONLY(header_ptr)) NOEXCEPT
{
    // Chaser may be stopped before protocol.
    if (stopped() ||
        ec == network::error::service_stopped ||
        ec == error::duplicate_header)
        return;

    // Assuming no store failure this is an orphan or consensus failure.
    if (ec)
    {
        if (is_zero(height))
        {
            LOGP("Header [" << encode_hash(header_ptr->get_hash())
                << "] from [" << opposite() << "] " << ec.message());
        }
        else
        {
            LOGR("Header [" << encode_hash(header_ptr->get_hash()) << ":"
                << height << "] from [" << opposite() << "] " << ec.message());
        }

        stop(ec);
        return;
    }

    LOGP("Header [" << encode_hash(header_ptr->get_hash()) << ":" << height
        << "] from [" << opposite() << "] " << ec.message());
}

// Could be end of a catch-up sequence, or a singleton announcement.
// Distinction is ultimately arbitrary, but this signals peer completeness.
void protocol_header_in_31800::complete() NOEXCEPT
{
    BC_ASSERT(stranded());

    // There are no header announcements at 31800, so translate from inv.
    if (!subscribed && is_current_chain(true))
    {
        subscribed = true;
        SUBSCRIBE_CHANNEL(inventory, handle_receive_inventory, _1, _2);
        LOGP("Subscribed to block announcements at [" << opposite() << "].");
    }
}

// A branch in progress is resumed above its top when archived.
void protocol_header_in_31800::resynchronize() NOEXCEPT
{
    BC_ASSERT(stranded());

    if (!state_)
    {
        SEND(create_get_headers(), handle_send, _1);
    }
}

// Inbound (inv).
// ----------------------------------------------------------------------------
// Handle announcement by requesting headers if last announced is missing.

bool protocol_header_in_31800::handle_receive_inventory(const code& ec,
    const inventory::cptr& message) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (stopped(ec))
        return false;

    // bip144: get_data uses witness type_id but inv does not.
    const auto& items = message->items;
    const auto top = std::find_if(items.crbegin(), items.crend(),
        [](const auto& item) NOEXCEPT
        {
            return item.type == type_id::block;
        });

    // The last block announced is the top of the peer.
    if (top != items.crend() && archive().to_header(top->hash).is_terminal())
        resynchronize();

    return true;
}

// utilities
// ----------------------------------------------------------------------------

get_headers protocol_header_in_31800::create_get_headers() const NOEXCEPT
{
    // Header sync is from archived (strong) candidate chain.
    // Until header tree is current, candidate chain remains empty.
    // So all channels fully sync from top candidate at their startup.
    const auto& query = archive();
    const auto index = get_headers::heights(query.get_top_candidate());
    return create_get_headers(query.get_candidate_hashes(index));
}

get_headers protocol_header_in_31800::create_get_headers(
    const hash_digest& last) const NOEXCEPT
{
    return create_get_headers(hashes{ last });
}

get_headers protocol_header_in_31800::create_get_headers(
    hashes&& hashes) const NOEXCEPT
{
    if (hashes.empty())
        return {};

    if (is_one(hashes.size()))
    {
        LOGP("Request headers after [" << encode_hash(hashes.front())
            << "] from [" << opposite() << "].");
    }
    else
    {
        LOGP("Request headers (" << hashes.size()
            << ") after [" << encode_hash(hashes.front())
            << "] from [" << opposite() << "].");
    }

    return { std::move(hashes) };
}

BC_POP_WARNING()
BC_POP_WARNING()

} // namespace node
} // namespace libbitcoin
