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
    log.subscribe_events(interest_,
        std::bind(&chaser_metrics::handle_event, _1, _2, _3, _4, meters_));
    handle_diagnostics(network::error::operation_timeout);
    handle_totals_timer(network::error::operation_timeout);
}

// private/static
// The meters are bound, as the logger outlives the node.
bool chaser_metrics::handle_event(const code& ec, uint8_t event_, uint64_t value,
    const logger::time&, const meters::ptr& measures) NOEXCEPT
{
    if (ec)
        return false;

    measures->accumulate(event_, value);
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

void chaser_metrics::get_measures(measures_handler&& handler) NOEXCEPT
{
    if (closed())
    {
        handler(network::error::service_stopped, {}, {});
        return;
    }

    POST(do_get_measures, std::move(handler));
}

// private
void chaser_metrics::do_get_measures(
    const measures_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (closed())
    {
        handler(network::error::service_stopped, {}, {});
        return;
    }

    handler(error::success, peers_, totals_);
}

// diagnostics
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

    // The round completes when the last channel releases the message.
    const auto rows = to_shared<diagnostics::rows>();
    const auto complete = emplace_shared<diagnostics::race>(
        BIND(handle_captured, _1, rows));

    broadcast(to_shared<diagnostics>(complete, BIND(handle_row, _1, rows),
        diagnostics::target::all));

    diagnostics_timer_->start(BIND(handle_diagnostics, _1));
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
void chaser_metrics::handle_captured(const code&, const rows_ptr& rows) NOEXCEPT
{
    POST(do_captured, rows);
}

// private
void chaser_metrics::do_captured(const rows_ptr& rows) NOEXCEPT
{
    BC_ASSERT(stranded());
    peers_ = to_peers(*rows);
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
