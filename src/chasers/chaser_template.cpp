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

    if (!archive().rig.clear())
        return database::error::integrity;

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
        {
            POST(do_moved, false);
            break;
        }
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
// if demanded, and otherwise upon the next request. The pool and the rig
// tables are compacted after that template, and otherwise after the block.
void chaser_template::do_moved(bool settled) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
        return;

    ++moves_;
    if (!settled)
        return;

    if (is_zero(demand_))
    {
        request_compaction();
        do_compact();
        return;
    }

    settled_ = true;
    build();
}

void chaser_template::do_compact() NOEXCEPT
{
    BC_ASSERT(stranded());
    using namespace std::chrono;
    if (closed())
        return;

    const auto& settings = node_settings().mine;
    const size_t interval = settings.compactor_blocks;
    if (is_zero(interval) || is_nonzero(++blocks_ % interval))
        return;

    bool compacted{};
    const auto start = steady_clock::now();
    const size_t shares = settings.maximum_shares;
    const auto handler = [](auto, auto) NOEXCEPT {};
    if (archive().rig.compact(compacted, shares, handler))
    {
        fault(database::error::integrity);
        return;
    }

    if (!compacted)
        return;

    const auto span = duration_cast<microseconds>(steady_clock::now() - start);
    fire(events::rig_compaction_usecs, limit<size_t>(span.count()));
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

void chaser_template::get_successor(uint64_t sequence, size_t height,
    successor_handler&& handler) NOEXCEPT
{
    if (closed())
        return;

    POST(do_get_successor, sequence, height, std::move(handler));
}

void chaser_template::do_get_successor(uint64_t sequence, size_t height,
    const successor_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    pending_.push_back({ sequence, height, handler });
    serve();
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

// The rows of a worker and of the work of a share or block.
static database::table::worker::record to_row(
    const mining_pool::worker& worker) NOEXCEPT
{
    database::table::worker::record row{};
    row.payout = worker.payout;
    std::copy_n(worker.name.begin(), std::min(worker.name.size(),
        row.name.size()), row.name.begin());

    return row;
}

// A share is of the block found, otherwise of that its job builds on.
static database::table::share::record to_row(const mining_pool::work& work,
    const database::header_link& block) NOEXCEPT
{
    using share = database::table::share;
    const auto found = !block.is_terminal();

    share::record row{};
    row.target = work.target;
    row.time = unix_time();
    row.header_fk = found ? block.value : work.header.value;

    if (found)
        row.outcome_ = bit_or<uint8_t>(row.outcome_, share::block);

    if (work.miner_built)
        row.outcome_ = bit_or<uint8_t>(row.outcome_, share::miner_built);

    if (work.pool_paid)
        row.outcome_ = bit_or<uint8_t>(row.outcome_, share::pool_paid);

    return row;
}

void chaser_template::register_rig(const mining_pool::registration& rig,
    const mining_pool::worker& worker, const mining_pool::work& share,
    mining_pool::rig_handler&& handler) NOEXCEPT
{
    if (closed())
    {
        handler(network::error::service_stopped, {}, {});
        return;
    }

    POST(do_register_rig, rig, worker, share, std::move(handler));
}

void chaser_template::do_register_rig(const mining_pool::registration& rig,
    const mining_pool::worker& worker, const mining_pool::work& share,
    const mining_pool::rig_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
    {
        handler(network::error::service_stopped, {}, {});
        return;
    }

    if (share.found)
    {
        submit(share, BIND(set_rig, _1, _2, rig, worker, share, handler));
        return;
    }

    set_rig(error::success, {}, rig, worker, share, handler);
}

// private
// The rig, its worker and the share are written together.
void chaser_template::set_rig(const code& ec,
    const database::header_link& block,
    const mining_pool::registration& rig, const mining_pool::worker& worker,
    const mining_pool::work& share,
    const mining_pool::rig_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (ec)
    {
        handler(ec, {}, {});
        return;
    }

    if (rigs_ == maximum<database::rig_id>)
    {
        LOGN("Mining pool rig identifiers exhausted.");
        handler(network::error::oversubscribed, {}, {});
        return;
    }

    const auto& bytes = rig.extranonce;
    database::table::rig::record row{};
    row.connected = rig.connected;
    row.rejected = rig.rejected;
    row.service_ = rig.service;
    row.transport_ = rig.transport;
    row.extranonce_size = possible_narrow_cast<uint8_t>(bytes.size());
    row.address = rig.address.ip();
    row.port = rig.address.port();
    std::copy_n(bytes.begin(), std::min(bytes.size(), row.extranonce.size()),
        row.extranonce.begin());
    std::copy_n(rig.client.begin(), std::min(rig.client.size(),
        row.client.size()), row.client.begin());

    database::share_link out{};
    const auto link = rigs_++;
    const auto first = workers_++;
    const auto owner = to_row(worker);
    const auto credit = to_row(share, block);
    if (!archive().rig.set_rig(out, link, first, row, owner, credit))
    {
        fault(database::error::integrity);
        handler(database::error::integrity, {}, {});
        return;
    }

    active_.insert(link);
    tally_.rejected = ceilinged_add(tally_.rejected,
        uint64_t{ rig.rejected });

    if (log.subscribed(events::rig_registered))
    {
        fire(events::rig_registered, mining_event::registered(link, row,
            owner));
    }

    set_accepted(out, credit, first, share.hash);
    handler(error::success, link, first);
}

void chaser_template::register_worker(database::rig_id rig,
    const mining_pool::worker& worker, const mining_pool::work& share,
    mining_pool::worker_handler&& handler) NOEXCEPT
{
    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    POST(do_register_worker, rig, worker, share, std::move(handler));
}

void chaser_template::do_register_worker(database::rig_id rig,
    const mining_pool::worker& worker, const mining_pool::work& share,
    const mining_pool::worker_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    if (share.found)
    {
        submit(share, BIND(set_worker, _1, _2, rig, worker, share, handler));
        return;
    }

    set_worker(error::success, {}, rig, worker, share, handler);
}

// private
// The worker and the share are written together.
void chaser_template::set_worker(const code& ec,
    const database::header_link& block, database::rig_id rig,
    const mining_pool::worker& worker, const mining_pool::work& share,
    const mining_pool::worker_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (ec)
    {
        handler(ec, {});
        return;
    }

    database::share_link out{};
    const auto link = workers_++;
    const auto owner = to_row(worker);
    const auto credit = to_row(share, block);
    if (!archive().rig.set_worker(out, rig, link, owner, credit))
    {
        fault(database::error::integrity);
        handler(database::error::integrity, {});
        return;
    }

    set_accepted(out, credit, link, share.hash);
    handler(error::success, link);
}

void chaser_template::credit_share(database::worker_id worker,
    const mining_pool::work& share) NOEXCEPT
{
    if (closed())
        return;

    POST(do_credit_share, worker, share);
}

void chaser_template::do_credit_share(database::worker_id worker,
    const mining_pool::work& share) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
        return;

    if (share.found)
    {
        submit(share, BIND(set_share, _1, _2, worker, share));
        return;
    }

    set_share(error::success, {}, worker, share);
}

void chaser_template::credit_share(database::worker_id worker,
    const mining_pool::work& share,
    network::result_handler&& handler) NOEXCEPT
{
    if (closed())
    {
        handler(network::error::service_stopped);
        return;
    }

    POST(do_submit_share, worker, share, std::move(handler));
}

void chaser_template::do_submit_share(database::worker_id worker,
    const mining_pool::work& share,
    const network::result_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
    {
        handler(network::error::service_stopped);
        return;
    }

    if (share.found)
    {
        submit(share, BIND(set_submitted, _1, _2, worker, share, handler));
        return;
    }

    set_submitted(error::success, {}, worker, share, handler);
}

// private
void chaser_template::set_share(const code& ec,
    const database::header_link& block, database::worker_id worker,
    const mining_pool::work& share) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (ec)
        return;

    const auto credit = to_row(share, block);
    const auto out = archive().rig.set_share(worker, credit);
    if (out.is_terminal())
    {
        fault(database::error::integrity);
        return;
    }

    set_accepted(out, credit, worker, share.hash);
}

// private
void chaser_template::set_submitted(const code& ec,
    const database::header_link& block, database::worker_id worker,
    const mining_pool::work& share,
    const network::result_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (ec)
    {
        handler(ec);
        return;
    }

    const auto credit = to_row(share, block);
    const auto out = archive().rig.set_share(worker, credit);
    if (out.is_terminal())
    {
        handler(fault(database::error::integrity));
        return;
    }

    set_accepted(out, credit, worker, share.hash);
    handler(error::success);
}

void chaser_template::reject_share(database::rig_id rig,
    database::worker_id worker, rejection reason) NOEXCEPT
{
    if (closed())
        return;

    POST(do_reject_share, rig, worker, reason);
}

void chaser_template::reject_share(database::rig_id rig) NOEXCEPT
{
    if (closed())
        return;

    POST(do_reject_rig_share, rig);
}

void chaser_template::do_reject_share(database::rig_id rig,
    database::worker_id worker, rejection reason) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
        return;

    auto& query = archive();
    const auto link = query.rig.to_rig(rig);
    if (!query.rig.set_rejected(link))
    {
        fault(database::error::integrity);
        return;
    }

    tally_.rejected = ceilinged_add(tally_.rejected, one);
    if (!log.subscribed(events::share_rejected))
        return;

    database::table::worker::record owner{};
    query.rig.get_worker(owner, query.rig.to_worker(worker));
    fire(events::share_rejected, mining_event::rejected(rig,
        query.rig.get_rejected(link), owner, reason));
}

void chaser_template::do_reject_rig_share(database::rig_id rig) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
        return;

    auto& query = archive();
    if (!query.rig.set_rejected(query.rig.to_rig(rig)))
    {
        fault(database::error::integrity);
        return;
    }

    tally_.rejected = ceilinged_add(tally_.rejected, one);
}

void chaser_template::deregister_rigs(const database::rig_ids& rigs,
    const code& reason) NOEXCEPT
{
    if (closed())
        return;

    POST(do_deregister_rigs, rigs, reason);
}

void chaser_template::do_deregister_rigs(const database::rig_ids& rigs,
    const code& reason) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
        return;

    for (const auto rig: rigs)
    {
        active_.erase(rig);
        if (!archive().rig.set_inactive(archive().rig.to_rig(rig)))
        {
            fault(database::error::integrity);
            return;
        }

        if (log.subscribed(events::rig_deregistered))
        {
            fire(events::rig_deregistered, mining_event::deregistered(rig,
                reason));
        }
    }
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
    out.rigs = active_.size();
    handler(error::success, out);
}

// private
// The block of a share built by the pool is its template with the coinbase.
chain::view::block::cptr chaser_template::to_block(
    const mining_pool::solution& found) const NOEXCEPT
{
    const auto& query = archive();
    const auto& links = found.held->links;

    data_chunk data{};
    write::bytes::data sink{ data };
    found.header->to_data(sink);
    sink.write_variable(add1(links.size()));
    sink.write_bytes(found.coinbase);

    for (const auto& link: links)
    {
        const auto tx = query.get_wire_tx(link, true);
        if (tx.empty())
            return {};

        sink.write_bytes(tx);
    }

    sink.flush();
    const auto block = to_shared<chain::view::block>(std::move(data), true);
    return block->is_valid() ? block : nullptr;
}

// private
// A block built by the pool is valid by construction, so is a milestone.
void chaser_template::submit(const mining_pool::work& share,
    found_handler&& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto& found = *share.found;
    const auto built = !found.block;
    const auto block = built ? to_block(found) : found.block;
    if (!block)
    {
        handler(fault(database::error::integrity), {});
        return;
    }

    organize_submitted(found.header, block, built,
        BIND(handle_submit, _1, _2, found.header->get_hash(), built,
            std::move(handler)));
}

// private
void chaser_template::handle_submit(const code& ec, size_t height,
    const hash_digest& hash, bool built,
    const found_handler& handler) NOEXCEPT
{
    POST(do_submit, ec, height, hash, built, handler);
}

// private
// A header short of minimum work is not archived, so is not a block found.
void chaser_template::do_submit(const code& ec, size_t height,
    const hash_digest& hash, bool built,
    const found_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    if (ec)
    {
        if (built && ec != network::error::service_stopped)
        {
            LOGF("Block built invalid [" << encode_hash(hash) << ":"
                << height << "] " << ec.message());
            fault(database::error::integrity);
        }

        handler(ec, {});
        return;
    }

    const auto link = archive().to_header(hash);
    if (!link.is_terminal())
    {
        LOGN("Block found [" << encode_hash(hash) << ":" << height << "].");
    }

    handler(error::success, link);
}

// private
// A share is of the block after that its job builds on, a block of its own.
void chaser_template::set_accepted(const database::share_link& link,
    const database::table::share::record& share,
    database::worker_id worker, const hash_digest& hash) NOEXCEPT
{
    BC_ASSERT(stranded());
    using outcome = database::table::share::outcome;
    const auto found = to_bool(bit_and<uint8_t>(share.outcome_,
        outcome::block));

    tally_.accepted = ceilinged_add(tally_.accepted, one);
    tally_.work += chain::header::proof(share.target);
    if (found)
        tally_.blocks = ceilinged_add(tally_.blocks, one);

    const auto event_ = found ? events::block_found : events::share_accepted;
    if (!log.subscribed(event_))
        return;

    size_t height{};
    const auto& query = archive();
    database::table::worker::record owner{};
    const database::header_link header{ share.header_fk };
    query.rig.get_worker(owner, query.rig.to_worker(worker));
    query.get_height(height, header);

    if (found)
    {
        fire(event_, mining_event::found(link, share, owner.rid, owner,
            height, query.get_header_key(header)));
        return;
    }

    fire(event_, mining_event::accepted(link, share, owner.rid, owner,
        add1(height), hash));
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
    request_template(detailed_, BIND(handle_build, _1, _2, _3, _4, _5, _6,
        pool_generation(), moves_, detailed_));
}

// private
void chaser_template::handle_build(const code& ec,
    const chain::context& context, const hash_digest& previous,
    const pool_template_ptr& built, const template_txs_ptr& txs,
    const template_projection::ptr& projection, uint64_t generation,
    size_t moves, bool detailed) NOEXCEPT
{
    POST(do_build, ec, context, previous, built, txs, projection, generation,
        moves, detailed);
}

// private
// A build of a moved chain, or lacking requested details, is built again.
void chaser_template::do_build(const code& ec,
    const chain::context& context, const hash_digest& previous,
    const pool_template_ptr& built, const template_txs_ptr& txs,
    const template_projection::ptr& projection, uint64_t generation,
    size_t moves, bool detailed) NOEXCEPT
{
    BC_ASSERT(stranded());
    building_ = false;

    if (closed())
    {
        complete(network::error::service_stopped);
        return;
    }

    if (ec == network::error::service_stopped)
    {
        held_.reset();
        projection_.reset();
        successors_.clear();
        complete(ec);
        return;
    }

    // A dropped template is announced, as its jobs are no longer current.
    if (ec == error::pooling_disabled)
    {
        const auto held = std::exchange(held_, {});
        projection_.reset();
        successors_.clear();
        complete(ec);
        if (held)
            notify(error::success, chases::template_{ held->context.height });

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
    replace(context, previous, *built, *txs, projection, detailed);
    moved_ = moves;
    complete(error::success);
    if (std::exchange(settled_, false))
    {
        request_compaction();
        do_compact();
    }
}

// private
// Held template is replaced if not of top, less detailed, outbid, or its
// projection is no longer of the pool.
void chaser_template::replace(const chain::context& context,
    const hash_digest& previous, database::pool_template& built,
    database::template_txs& txs, const template_projection::ptr& projection,
    bool detailed) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto increase = node_settings().mine.template_fee_increase;
    const auto current = held_ && !stale_ && (moved_ == moves_) &&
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
        unix_time(),
        built.fees,
        std::move(built.links),
        sha256::double_hash(root, null_hash),
        chain::block::merkle_branch(zero, std::move(leaves)),
        detailed,
        std::move(txs)
    });

    projection_ = projection;
    successors_.clear();
    drained_ = projection->projection.exhausted;
    stale_ = false;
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

    serve();
}

// successors
// ----------------------------------------------------------------------------

// private
// Successors of a moved chain, or of a projection no longer of the pool, wait
// for the held template to be replaced, which then answers them as not held.
void chaser_template::serve() NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
    {
        const auto requests = std::exchange(pending_, {});
        for (const auto& request: requests)
            request.handler(network::error::service_stopped, {});

        return;
    }

    if (extending_)
        return;

    size_t count{};
    auto rebuild = false;
    const auto requests = std::exchange(pending_, {});
    for (const auto& request: requests)
    {
        if (!held_ || held_->sequence != request.sequence ||
            request.height <= held_->context.height)
        {
            request.handler(error::success, {});
            continue;
        }

        const auto offset = request.height - held_->context.height;
        if (stale_ || (moved_ != moves_))
        {
            rebuild = true;
            pending_.push_back(request);
        }
        else if (offset <= successors_.size())
        {
            request.handler(error::success, successors_.at(sub1(offset)));
        }
        else if (drained_)
        {
            request.handler(error::success, {});
        }
        else
        {
            count = std::max(count, offset);
            pending_.push_back(request);
        }
    }

    if (rebuild)
    {
        build();
        return;
    }

    if (is_zero(count))
        return;

    // The template is the first block of its projection.
    extending_ = true;
    request_successors(projection_, add1(count),
        BIND(handle_successors, _1, _2, projection_));
}

// private
void chaser_template::handle_successors(const code& ec,
    const pool_templates_ptr& built,
    const template_projection::ptr& projection) NOEXCEPT
{
    POST(do_successors, ec, built, projection);
}

// private
// Successors built from a template since replaced are discarded.
void chaser_template::do_successors(const code& ec,
    const pool_templates_ptr& built,
    const template_projection::ptr& projection) NOEXCEPT
{
    BC_ASSERT(stranded());
    extending_ = false;

    if (ec)
    {
        const auto expected = (ec == network::error::service_stopped) ||
            (ec == error::pooling_disabled);
        const auto failed = expected ? ec : fault(ec);
        const auto requests = std::exchange(pending_, {});
        for (const auto& request: requests)
            request.handler(failed, {});

        return;
    }

    if (projection == projection_)
    {
        if (built)
        {
            for (auto& block: *built)
                successors_.push_back(to_shared(std::move(block)));

            drained_ = projection->projection.exhausted || built->empty();
        }
        else
        {
            stale_ = true;
        }
    }

    serve();
}

// timer
// ----------------------------------------------------------------------------

// private
void chaser_template::start_timer() NOEXCEPT
{
    BC_ASSERT(stranded());

    const auto interval = node_settings().mine.template_interval();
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
