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
#include <bitcoin/node/chasers/chaser_metrics.hpp>

#include <chrono>
#include <bitcoin/node/chasers/chaser.hpp>
#include <bitcoin/node/define.hpp>
#include <bitcoin/node/full_node.hpp>

namespace libbitcoin {
namespace node {

#define CLASS chaser_metrics

using namespace system;
using namespace network;
using namespace std::chrono;
using namespace std::placeholders;

BC_PUSH_WARNING(NO_THROW_IN_NOEXCEPT)

chaser_metrics::chaser_metrics(full_node& node) NOEXCEPT
  : chaser(node),
    settings_(node.node_settings().metrics),
    meters_(emplace_shared<meters>())
{
}

// start/stop
// ----------------------------------------------------------------------------

code chaser_metrics::start() NOEXCEPT
{
    if (!settings_.enabled)
        return error::success;

    // Construct is too early to create the unstarted timers.
    diagnostics_timer_ = std::make_shared<deadline>(log, strand(),
        settings_.diagnostics());
    totals_timer_ = std::make_shared<deadline>(log, strand(),
        settings_.totals());

    POST(do_start);
    return error::success;
}

void chaser_metrics::stopping(const code& ec) NOEXCEPT
{
    POST(do_stopping, ec);
}

// private
void chaser_metrics::do_start() NOEXCEPT
{
    BC_ASSERT(stranded());

    // The events measured, below unknown.
    const auto count = static_cast<size_t>(events::unknown);
    const auto measured = sub1(power2<uint64_t>(count));
    interest_ = emplace_shared<logger::interest>(log, measured,
        logger::topic::events);

    meters_->enable();
    log.subscribe_events(interest_, BIND(handle_event, _1, _2, _3, _4));
    handle_diagnostics(network::error::operation_timeout);
    handle_totals_timer(network::error::operation_timeout);
}

// private
bool chaser_metrics::handle_event(const code& ec, uint8_t event_,
    const logger::event_value& value, const logger::time&) NOEXCEPT
{
    if (ec)
        return false;

    meters_->accumulate(event_, logger::to_integer(value));
    return true;
}

// private
void chaser_metrics::do_stopping(const code&) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (interest_)
        interest_->set(zero);

    if (diagnostics_timer_)
    {
        diagnostics_timer_->stop();
        diagnostics_timer_.reset();
    }

    if (totals_timer_)
    {
        totals_timer_->stop();
        totals_timer_.reset();
    }
}

// properties
// ----------------------------------------------------------------------------

const meters::ptr& chaser_metrics::get_meters() const NOEXCEPT
{
    return meters_;
}

void chaser_metrics::get_snapshot(snapshot_handler&& handler) NOEXCEPT
{
    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    POST(do_get_snapshot, std::move(handler));
}

void chaser_metrics::get_snapshots(uint64_t number,
    snapshots_handler&& handler) NOEXCEPT
{
    if (closed())
    {
        handler(network::error::service_stopped, {}, {});
        return;
    }

    POST(do_get_snapshots, number, std::move(handler));
}

void chaser_metrics::collect(snapshot_handler&& handler) NOEXCEPT
{
    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    POST(do_collect, std::move(handler));
}

// private
void chaser_metrics::do_get_snapshot(const snapshot_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    handler(error::success,
        snapshots_.empty() ? snapshot_cptr{} : snapshots_.back().second);
}

// private
// Numbers are consecutive, so the numbered snapshot is found by offset.
void chaser_metrics::do_get_snapshots(uint64_t number,
    const snapshots_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
    {
        handler(network::error::service_stopped, {}, {});
        return;
    }

    if (snapshots_.empty())
    {
        handler(error::success, {}, {});
        return;
    }

    snapshot_cptr numbered{};
    const auto first = snapshots_.front().second->number;
    if (number >= first)
    {
        const auto offset = number - first;
        if (offset < snapshots_.size())
            numbered = snapshots_.at(possible_narrow_cast<size_t>(offset))
                .second;
    }

    handler(error::success, snapshots_.back().second, numbered);
}

// private
void chaser_metrics::do_collect(const snapshot_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
    {
        handler(network::error::service_stopped, {});
        return;
    }

    if (!settings_.enabled)
    {
        handler(error::success, {});
        return;
    }

    start_round(handler);
}

// collection
// ----------------------------------------------------------------------------

// private
void chaser_metrics::handle_diagnostics(const code& ec) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed() || !diagnostics_timer_ ||
        ec == network::error::operation_canceled)
        return;

    if (ec && ec != network::error::operation_timeout)
    {
        LOGF("Metrics chaser timer fault, " << ec.message());
        return;
    }

    start_round({});
    diagnostics_timer_->start(BIND(handle_diagnostics, _1));
}

// private
// The round completes when the last channel releases the message.
void chaser_metrics::start_round(const snapshot_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    const auto rows = to_shared<diagnostics::rows>();
    const auto complete = emplace_shared<diagnostics::race>(
        BIND(handle_captured, _1, rows, handler));

    broadcast(to_shared<diagnostics>(complete, BIND(handle_row, _1, rows),
        diagnostics::target::all));
}

// private
void chaser_metrics::handle_row(diagnostics::row&& row,
    const rows_ptr& rows) NOEXCEPT
{
    POST(do_add_row, std::move(row), rows);
}

// private
void chaser_metrics::do_add_row(const diagnostics::row& row,
    const rows_ptr& rows) NOEXCEPT
{
    BC_ASSERT(stranded());
    rows->push_back(row);
}

// private
void chaser_metrics::handle_captured(const code&, const rows_ptr& rows,
    const snapshot_handler& handler) NOEXCEPT
{
    POST(do_captured, rows, handler);
}

// private
void chaser_metrics::do_captured(const rows_ptr& rows,
    const snapshot_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    const auto out = emplace_shared<snapshot>();
    out->active = to_peers(*rows);
    out->network = totals_;
    estimate_fees(zero, out, handler);
}

// private
// Each estimate is obtained in turn, then the pool tally.
void chaser_metrics::estimate_fees(size_t index, const snapshot_ptr& out,
    const snapshot_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (index == targets.size())
    {
        get_tally(BIND(handle_tally, _1, _2, out, handler));
        return;
    }

    estimate(targets.at(index), estimate_mode::basic,
        BIND(handle_estimate, _1, _2, index, out, handler));
}

// private
void chaser_metrics::handle_estimate(const code& ec, uint64_t rate,
    size_t index, const snapshot_ptr& out,
    const snapshot_handler& handler) NOEXCEPT
{
    POST(do_estimate, ec, rate, index, out, handler);
}

// private
void chaser_metrics::do_estimate(const code& ec, uint64_t rate, size_t index,
    const snapshot_ptr& out, const snapshot_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
    {
        if (handler) handler(network::error::service_stopped, {});
        return;
    }

    if (!ec)
        out->rates.at(index) = rate;

    estimate_fees(add1(index), out, handler);
}

// private
void chaser_metrics::handle_tally(const code& ec,
    const mining_pool::tally& tally, const snapshot_ptr& out,
    const snapshot_handler& handler) NOEXCEPT
{
    POST(do_tally, ec, tally, out, handler);
}

// private
void chaser_metrics::do_tally(const code& ec, const mining_pool::tally& tally,
    const snapshot_ptr& out, const snapshot_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
    {
        if (handler) handler(network::error::service_stopped, {});
        return;
    }

    if (ec)
    {
        if (handler) handler(ec, {});
        return;
    }

    out->tally = tally;
    do_snapshot(out, handler);
}

// private
void chaser_metrics::do_snapshot(const snapshot_ptr& out,
    const snapshot_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    meters_->collect(out->events);
    out->chain = collect_chain();
    out->store = collect_store();
    out->process = collect_process();
    out->host = collect_host();
    out->services = service_connections();
    out->number = ++number_;

    // The latest snapshot is retained regardless of age.
    const auto now = steady_clock::now();
    const auto expiry = settings_.retention();
    snapshots_.emplace_back(now, out);
    while (snapshots_.size() > one && now - snapshots_.front().first > expiry)
        snapshots_.pop_front();

    notify(error::success, chases::metrics{ out->number });
    if (handler)
        handler(error::success, out);
}

// private
chaser_metrics::chain_state chaser_metrics::collect_chain() const NOEXCEPT
{
    const auto& query = archive();
    chain_state out
    {
        .candidate = query.get_top_candidate(),
        .confirmed = query.get_top_confirmed(),
        .current = is_current_chain(true)
    };

    const auto top = query.to_confirmed(out.confirmed);
    if (const auto header = query.get_header(top))
        out.difficulty = header->difficulty();

    return out;
}

// private
chaser_metrics::store_state chaser_metrics::collect_store() const NOEXCEPT
{
    const auto& query = archive();
    const auto indexes = ceilinged_add(query.spends_size(), query.wtxid_size());
    store_state out
    {
        .store_head = query.store_head_size(),
        .store_body = query.store_body_size(),
        .archive_head = query.archive_head_size(),
        .archive_body = query.archive_body_size(),
        .pool = ceilinged_add(query.pool_size(), indexes),
        .space_required = query.get_space(),
        .fault = query.is_fault(),
        .full = query.is_full()
    };

    const auto& path = database_settings().path;
    uint64_t space{};
    if (database::file::space(space, path))
        out.disk_free = space;

    uint64_t read{};
    uint64_t written{};
    if (database::storage_transfer(read, written, path))
    {
        out.disk_read = read;
        out.disk_written = written;
    }

    return out;
}

// private/static
chaser_metrics::process_state chaser_metrics::collect_process() NOEXCEPT
{
    return
    {
        .processor = database::process_processor(),
        .resident = database::process_resident(),
        .memory = database::process_virtual(),
        .handles = database::process_handles(),
        .handle_limit = database::process_handle_limit()
    };
}

// private/static
chaser_metrics::host_state chaser_metrics::collect_host() NOEXCEPT
{
    return
    {
        .physical = database::physical_memory(),
        .available = database::system_available(),
        .free = database::system_free(),
        .pressure = database::system_pressure(),
        .compressed = database::system_compressed(),
        .cores = database::cores()
    };
}

// totals
// ----------------------------------------------------------------------------

// private
void chaser_metrics::handle_totals_timer(const code& ec) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed() || !totals_timer_ || ec == network::error::operation_canceled)
        return;

    if (ec && ec != network::error::operation_timeout)
    {
        LOGF("Metrics chaser timer fault, " << ec.message());
        return;
    }

    fetch_totals(BIND(handle_totals, _1, _2));
    totals_timer_->start(BIND(handle_totals_timer, _1));
}

// private
void chaser_metrics::handle_totals(const code& ec,
    const net::totals::cptr& value) NOEXCEPT
{
    if (!ec)
    {
        POST(do_totals, value);
    }
}

// private
void chaser_metrics::do_totals(const net::totals::cptr& value) NOEXCEPT
{
    BC_ASSERT(stranded());
    totals_ = { *value, address_counts() };
}

// utility
// ----------------------------------------------------------------------------

// private/static
chaser_metrics::peers chaser_metrics::to_peers(
    const diagnostics::rows& rows) NOEXCEPT
{
    using target = diagnostics::target;
    const auto to_seconds = [](steady_clock::duration value) NOEXCEPT
    {
        return duration_cast<duration<double>>(value).count();
    };

    peers out{};
    size_t pinged{};
    double total_ping{};
    for (const auto& row: rows)
    {
        out.inbound += to_int(row.group == target::inbound);
        out.outbound += to_int(row.group == target::outbound);
        out.manual += to_int(row.group == target::manual);
        out.encrypted += to_int(row.encrypted);
        out.oldest_created = is_zero(out.oldest_created) ? row.created :
            std::min(out.oldest_created, row.created);
        out.newest_created = std::max(out.newest_created, row.created);
        out.bytes_sent += row.bytes_sent;
        out.bytes_received += row.bytes_received;

        for (size_t index{}; index < out.bytes_sent_by_message.size(); ++index)
        {
            out.bytes_sent_by_message.at(index) +=
                row.bytes_sent_by_message.at(index);
            out.bytes_received_by_message.at(index) +=
                row.bytes_received_by_message.at(index);
            out.messages_sent_by_message.at(index) +=
                row.messages_sent_by_message.at(index);
            out.messages_received_by_message.at(index) +=
                row.messages_received_by_message.at(index);
        }

        if (is_zero(row.minimum_ping_time.count()))
            continue;

        const auto minimum = to_seconds(row.minimum_ping_time);
        const auto ping = to_seconds(row.ping_time);
        out.minimum_ping = is_zero(pinged) ? minimum :
            std::min(out.minimum_ping, minimum);
        out.maximum_ping = std::max(out.maximum_ping, ping);
        total_ping += ping;
        ++pinged;
    }

    if (!is_zero(pinged))
        out.average_ping = total_ping / to_floating(pinged);

    return out;
}

BC_POP_WARNING()

} // namespace node
} // namespace libbitcoin
