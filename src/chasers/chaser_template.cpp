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
#include <bitcoin/node/chasers/chaser_template.hpp>

#include <algorithm>
#include <atomic>
#include <utility>
#include <bitcoin/node/chasers/chaser.hpp>
#include <bitcoin/node/define.hpp>
#include <bitcoin/node/full_node.hpp>

namespace libbitcoin {
namespace node {

#define CLASS chaser_template

using namespace system;
using namespace network;
using namespace std::chrono;
using namespace std::placeholders;

BC_PUSH_WARNING(NO_THROW_IN_NOEXCEPT)

chaser_template::chaser_template(full_node& node) NOEXCEPT
  : chaser(node)
{
}

// start/stop
// ----------------------------------------------------------------------------

code chaser_template::start() NOEXCEPT
{
    // Construct is too early to create the unstarted timer.
    timer_ = emplace_shared<deadline>(log, strand());

    // No rig of a prior run is active.
    set_frontier();

    SUBSCRIBE_CHASE(handle_chase, _1, _2);
    return error::success;
}

void chaser_template::stopping(const code& ec) NOEXCEPT
{
    POST(do_stopping, ec);
}

void chaser_template::do_stopping(const code&) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (timer_)
    {
        timer_->stop();
        timer_.reset();
    }

    complete(network::error::service_stopped);
}

// event handlers
// ----------------------------------------------------------------------------

bool chaser_template::handle_chase(const code&, event_value value) NOEXCEPT
{
    if (closed())
        return false;

    switch (to_chase(value))
    {
        case chase::organized:
        case chase::reorganized:
        {
            POST(do_moved, false);
            break;
        }
        case chase::block_settled:
        {
            POST(do_moved, true);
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

// The settled block has been applied to the pool, so its template is built
// if demanded, and otherwise upon the next request.
void chaser_template::do_moved(bool settled) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
        return;

    ++moves_;
    if (settled && is_nonzero(demand_))
        build();
}

// methods
// ----------------------------------------------------------------------------

uint64_t chaser_template::template_generation() const NOEXCEPT
{
    return generation_.load(std::memory_order_relaxed);
}

void chaser_template::get_template(bool detailed,
    block_template_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_get_template, detailed, std::move(handler));
}

// A detailed template serves a request of either type.
void chaser_template::do_get_template(bool detailed,
    const block_template_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    if (detailed)
    {
        detailed_ = true;
        requested_ = std::chrono::steady_clock::now();
    }

    if (held_ && (moved_ == moves_) && (built_ == pool_generation()) &&
        (held_->detailed || !detailed))
    {
        handler(error::success, held_);
        return;
    }

    waiting_.push_back(handler);
    build();
}

void chaser_template::demand_template(bool demand) NOEXCEPT
{
    if (closed())
        return;

    POST(do_demand_template, demand);
}

void chaser_template::do_demand_template(bool demand) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (demand)
    {
        if (is_zero(demand_++))
            start_timer();
    }
    else if (is_nonzero(demand_) && is_zero(--demand_) && timer_)
    {
        timer_->stop();
    }
}

// mining pool
// ----------------------------------------------------------------------------

database::rig_link chaser_template::rig_frontier() const NOEXCEPT
{
    return frontier_.load(std::memory_order_relaxed);
}

void chaser_template::register_rig(const mining_pool::identity& rig,
    size_t extranonce, mining_pool::rig_handler&& handler) NOEXCEPT
{
    if (closed())
    {
        handler(network::error::service_stopped, {}, {});
        return;
    }

    POST(do_register_rig, rig, extranonce, std::move(handler));
}

// A rig row is written at a free link if there is one, otherwise appended.
void chaser_template::do_register_rig(const mining_pool::identity& rig,
    size_t extranonce, const mining_pool::rig_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    using record = database::table::rig::record;

    if (closed())
    {
        handler(network::error::service_stopped, {}, {});
        return;
    }

    const auto bytes = extranonces_.allocate(extranonce);
    if (bytes.size() != extranonce)
    {
        handler(network::error::oversubscribed, {}, {});
        return;
    }

    record row{};
    row.connected = unix_time();
    row.service_ = rig.service;
    row.transport_ = rig.transport;
    row.extranonce_size = possible_narrow_cast<uint8_t>(bytes.size());
    row.address = rig.address.ip();
    row.port = rig.address.port();
    std::copy_n(bytes.begin(), std::min(bytes.size(), row.extranonce.size()),
        row.extranonce.begin());
    std::copy_n(rig.client.begin(), std::min(rig.client.size(),
        row.client.size()), row.client.begin());

    auto& query = archive();
    database::rig_link link{};
    if (free_rigs_.empty())
    {
        link = query.rig.set_rig(row);
    }
    else if (query.rig.set_rig(free_rigs_.back(), row))
    {
        link = free_rigs_.back();
        free_rigs_.pop_back();
    }

    if (link.is_terminal())
    {
        extranonces_.release(bytes);
        handler(database::error::integrity, {}, {});
        return;
    }

    rigs_.insert(link.value);
    set_frontier();
    fire(events::rig_registered, link.value);
    handler(error::success, link, bytes);
}

void chaser_template::authorize_worker(const database::rig_link& rig,
    const std::string& name, mining_pool::address_kind kind,
    const hash_digest& address, mining_pool::worker_handler&& handler) NOEXCEPT
{
    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    POST(do_authorize_worker, rig, name, kind, address, std::move(handler));
}

// A worker row is written at a free link if there is one, otherwise appended.
void chaser_template::do_authorize_worker(const database::rig_link& rig,
    const std::string& name, mining_pool::address_kind kind,
    const hash_digest& address,
    const mining_pool::worker_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    using record = database::table::worker::record;

    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    record row{};
    row.kind = kind;
    row.address_hash = address;
    std::copy_n(name.begin(), std::min(name.size(), row.name.size()),
        row.name.begin());

    auto& query = archive();
    database::worker_link link{};
    if (free_workers_.empty())
    {
        link = query.rig.set_worker(rig, row);
    }
    else if (query.rig.set_worker(free_workers_.back(), rig, row))
    {
        link = free_workers_.back();
        free_workers_.pop_back();
    }

    if (link.is_terminal())
    {
        handler(database::error::integrity, {});
        return;
    }

    handler(error::success, link);
}

void chaser_template::credit_share(const database::worker_link& worker,
    bool accepted, const mining_pool::work& share) NOEXCEPT
{
    if (closed())
        return;

    POST(do_credit_share, worker, accepted, share);
}

// A rejected share is counted against the rig of the worker, without a row.
void chaser_template::do_credit_share(const database::worker_link& worker,
    bool accepted, const mining_pool::work& share) NOEXCEPT
{
    BC_ASSERT(stranded());
    using record = database::table::worker::record;

    if (closed())
        return;

    if (accepted)
    {
        set_share(worker, share, false);
        return;
    }

    record row{};
    auto& query = archive();
    if (!query.rig.get_worker(row, worker) ||
        !query.rig.set_rejected(row.rig_fk))
    {
        fault(database::error::integrity);
        return;
    }

    tally_.rejected = ceilinged_add(tally_.rejected, one);
    fire(events::share_rejected, row.rig_fk);
}

void chaser_template::found_block(const database::worker_link& worker,
    const mining_pool::work& block) NOEXCEPT
{
    if (closed())
        return;

    POST(do_found_block, worker, block);
}

void chaser_template::do_found_block(const database::worker_link& worker,
    const mining_pool::work& block) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
        return;

    set_share(worker, block, true);
}

// private
void chaser_template::set_share(const database::worker_link& worker,
    const mining_pool::work& work, bool block) NOEXCEPT
{
    BC_ASSERT(stranded());
    using share = database::table::share;

    share::record row{};
    row.target = work.target;
    row.time = unix_time();
    row.header_fk = work.header.value;

    if (block)
        row.outcome_ = bit_or<uint8_t>(row.outcome_, share::block);

    if (work.miner_built)
        row.outcome_ = bit_or<uint8_t>(row.outcome_, share::miner_built);

    if (work.pool_paid)
        row.outcome_ = bit_or<uint8_t>(row.outcome_, share::pool_paid);

    auto& query = archive();
    database::table::worker::record owner{};
    const auto link = query.rig.set_share(worker, row);
    if (link.is_terminal() || !query.rig.get_worker(owner, worker))
    {
        fault(database::error::integrity);
        return;
    }

    if (block)
    {
        tally_.blocks = ceilinged_add(tally_.blocks, one);
        fire(events::block_found, link.value);
        return;
    }

    tally_.accepted = ceilinged_add(tally_.accepted, one);
    tally_.work += chain::header::proof(work.target);
    fire(events::share_accepted, link.value);
}

void chaser_template::deregister_rigs(
    const database::rig_links& rigs) NOEXCEPT
{
    if (closed())
        return;

    POST(do_deregister_rigs, rigs);
}

void chaser_template::do_deregister_rigs(
    const database::rig_links& rigs) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
        return;

    for (const auto rig: rigs)
        deregister_rig(rig);

    set_frontier();
}

// private
// The rows of a rig without a share are free to be written again.
void chaser_template::deregister_rig(const database::rig_link& link) NOEXCEPT
{
    BC_ASSERT(stranded());
    using record = database::table::rig::record;

    auto& query = archive();
    record row{};
    if (is_zero(rigs_.erase(link.value)) || !query.rig.get_rig(row, link) ||
        !query.rig.set_inactive(link))
        return;

    const auto end = std::next(row.extranonce.begin(), row.extranonce_size);
    extranonces_.release(data_chunk(row.extranonce.begin(), end));
    fire(events::rig_deregistered, link.value);

    const auto workers = query.rig.to_workers(link);
    for (const auto worker: workers)
        if (!query.rig.to_share(worker).is_terminal())
            return;

    free_rigs_.push_back(link.value);
    free_workers_.insert(free_workers_.end(), workers.begin(), workers.end());
}

void chaser_template::get_tally(
    mining_pool::tally_handler&& handler) NOEXCEPT
{
    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    POST(do_get_tally, std::move(handler));
}

void chaser_template::do_get_tally(
    const mining_pool::tally_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    auto out = tally_;
    out.rigs = rigs_.size();
    handler(error::success, out);
}

// private
void chaser_template::set_frontier() NOEXCEPT
{
    using integer = database::rig_link::integer;
    const auto count = archive().rig_records();
    frontier_.store(rigs_.empty() ? possible_narrow_cast<integer>(count) :
        *rigs_.begin(), std::memory_order_relaxed);
}

// build
// ----------------------------------------------------------------------------

// private
void chaser_template::build() NOEXCEPT
{
    BC_ASSERT(stranded());
    if (building_)
        return;

    constexpr std::chrono::seconds expiry{ template_detail_seconds };
    const auto elapsed = std::chrono::steady_clock::now() - requested_;
    detailed_ = detailed_ && (elapsed < expiry);
    building_ = true;
    request_template(detailed_, BIND(handle_build, _1, _2, _3, _4, _5,
        pool_generation(), moves_, detailed_));
}

// private
void chaser_template::handle_build(const code& ec,
    const chain::context& context, const hash_digest& previous,
    const pool_template_ptr& built, const template_txs_ptr& txs,
    uint64_t generation, size_t moves, bool detailed) NOEXCEPT
{
    POST(do_build, ec, context, previous, built, txs, generation, moves,
        detailed);
}

// private
// A build of a moved chain, or lacking requested details, is built again.
void chaser_template::do_build(const code& ec,
    const chain::context& context, const hash_digest& previous,
    const pool_template_ptr& built, const template_txs_ptr& txs,
    uint64_t generation, size_t moves, bool detailed) NOEXCEPT
{
    BC_ASSERT(stranded());
    building_ = false;

    if (closed())
    {
        complete(network::error::service_stopped);
        return;
    }

    if (ec == network::error::service_stopped ||
        ec == error::pooling_disabled)
    {
        held_.reset();
        complete(ec);
        return;
    }

    if (ec)
    {
        complete(fault(ec));
        return;
    }

    if ((moves != moves_) || (detailed_ && !detailed))
    {
        build();
        return;
    }

    built_ = generation;
    replace(context, previous, *built, *txs, detailed);
    moved_ = moves;
    complete(error::success);
}

// private
// Held template is replaced if not of top, less detailed, or outbid.
void chaser_template::replace(const chain::context& context,
    const hash_digest& previous, database::pool_template& built,
    database::template_txs& txs, bool detailed) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto increase = node_settings().pool.template_fee_increase;
    const auto current = held_ && (moved_ == moves_) &&
        (held_->previous == previous) && (held_->detailed || !detailed);

    if (current && (floored_subtract(built.fees, held_->fees) <= increase))
        return;

    // Leaves of the coinbase are null, as it is not of the template.
    const auto count = built.links.size();
    auto leaves = archive().get_merkle_leaves(built.links);
    const auto root = merkle_root(std::move(built.witness_leaves));
    const auto sequence = add1(template_generation());
    held_ = to_shared<block_template>(block_template
    {
        previous,
        archive().to_header(previous),
        context,
        sequence,
        built.fees,
        std::move(built.links),
        sha256::double_hash(root, null_hash),
        chain::block::merkle_branch(zero, std::move(leaves)),
        detailed,
        std::move(txs)
    });

    generation_.store(sequence, std::memory_order_relaxed);
    fire(events::template_issued, count);
    notify(error::success, chases::template_{ context.height });
}

// private
void chaser_template::complete(const code& ec) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto handlers = std::exchange(waiting_, {});
    for (const auto& handler: handlers)
        handler(ec, ec ? block_template::cptr{} : held_);
}

// timer
// ----------------------------------------------------------------------------

// private
void chaser_template::start_timer() NOEXCEPT
{
    BC_ASSERT(stranded());

    const auto interval = node_settings().pool.template_interval();
    if (!timer_ || is_zero(interval.count()))
        return;

    timer_->start(BIND(handle_timer, _1),
        duration_cast<deadline::duration>(interval));
}

// private
void chaser_template::handle_timer(const code& ec) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed() || !timer_ || ec == network::error::operation_canceled)
        return;

    if (ec && ec != network::error::operation_timeout)
    {
        LOGF("Template chaser timer fault, " << ec.message());
        return;
    }

    if (is_zero(demand_))
        return;

    if ((moved_ != moves_) || (built_ != pool_generation()))
        build();

    start_timer();
}

BC_POP_WARNING()

} // namespace node
} // namespace libbitcoin
