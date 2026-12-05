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
#ifndef LIBBITCOIN_NODE_CHASERS_CHASER_METRICS_HPP
#define LIBBITCOIN_NODE_CHASERS_CHASER_METRICS_HPP

#include <bitcoin/node/chasers/chaser.hpp>
#include <bitcoin/node/define.hpp>
#include <bitcoin/node/types/types.hpp>

namespace libbitcoin {
namespace node {

class full_node;

/// Collect node metrics: accumulated events, peer channel diagnostics and
/// network totals, each collection on its own interval.
class BCN_API chaser_metrics
  : public chaser
{
public:
    using counters = network::diagnostics::counters;

    /// Peer channel measures of the last diagnostics round.
    struct peers
    {
        size_t inbound{};
        size_t outbound{};
        size_t manual{};
        size_t encrypted{};
        double minimum_ping{};
        double average_ping{};
        double maximum_ping{};
        uint32_t oldest_created{};
        uint32_t newest_created{};
        uint64_t bytes_sent{};
        uint64_t bytes_received{};
        counters bytes_sent_by_message{};
        counters bytes_received_by_message{};
        counters messages_sent_by_message{};
        counters messages_received_by_message{};
    };

    /// Closed peer channel totals and pooled address counts.
    struct totals
    {
        network::net::totals closed{};
        network::config::address_counts addresses{};
    };

    DELETE_COPY_MOVE_DESTRUCT(chaser_metrics);

    chaser_metrics(full_node& node) NOEXCEPT;

    code start() NOEXCEPT override;
    void stopping(const code& ec) NOEXCEPT override;

    typedef std::function<void(const code&, const peers&,
        const totals&)> measures_handler;

    /// Accumulated event measures (thread safe).
    const meters::ptr& get_meters() const NOEXCEPT;

    /// The measures last collected.
    void get_measures(measures_handler&& handler) NOEXCEPT;

private:
    using rows_ptr = network::diagnostics::rows_ptr;
    static peers to_peers(const network::diagnostics::rows& rows) NOEXCEPT;
    static bool handle_event(const code& ec, uint8_t event_, uint64_t value,
        const network::logger::time& point,
        const meters::ptr& measures) NOEXCEPT;

    void do_start() NOEXCEPT;
    void do_stopping(const code& ec) NOEXCEPT;
    void do_get_measures(const measures_handler& handler) NOEXCEPT;
    void handle_diagnostics(const code& ec) NOEXCEPT;
    void handle_row(network::diagnostics::row&& row,
        const rows_ptr& rows) NOEXCEPT;
    void do_add_row(const network::diagnostics::row& row,
        const rows_ptr& rows) NOEXCEPT;
    void handle_captured(const code& ec, const rows_ptr& rows) NOEXCEPT;
    void do_captured(const rows_ptr& rows) NOEXCEPT;
    void handle_totals_timer(const code& ec) NOEXCEPT;
    void handle_totals(const code& ec,
        const network::net::totals::cptr& value) NOEXCEPT;
    void do_totals(const network::net::totals::cptr& value) NOEXCEPT;

    // These are thread safe.
    const settings::metering& settings_;
    const meters::ptr meters_;

    // These are protected by strand.
    network::logger::interest::ptr interest_{};
    network::deadline::ptr diagnostics_timer_{};
    network::deadline::ptr totals_timer_{};
    peers peers_{};
    totals totals_{};
};

} // namespace node
} // namespace libbitcoin

#endif
