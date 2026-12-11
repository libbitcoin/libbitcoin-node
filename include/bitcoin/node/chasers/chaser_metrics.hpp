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

/// Collect node metrics into numbered snapshots, one at the end of each peer
/// diagnostics round, retained for a limited time. Network totals are
/// collected on their own interval.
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

    /// Chain tops, currency and the difficulty of the confirmed top.
    struct chain_state
    {
        size_t candidate{};
        size_t confirmed{};
        bool current{};
        std::optional<double> difficulty{};
    };

    /// Store and archive sizes, disk measures and store condition.
    struct store_state
    {
        size_t store_head{};
        size_t store_body{};
        size_t archive_head{};
        size_t archive_body{};
        size_t pool{};
        size_t space_required{};
        std::optional<uint64_t> disk_free{};
        std::optional<uint64_t> disk_read{};
        std::optional<uint64_t> disk_written{};
        bool fault{};
        bool full{};
    };

    /// Process measures, zero where the platform provides no source.
    struct process_state
    {
        double processor{};
        uint64_t resident{};
        uint64_t memory{};
        size_t handles{};
        uint64_t handle_limit{};
    };

    /// Host measures, zero where the platform provides no source.
    struct host_state
    {
        uint64_t physical{};
        uint64_t available{};
        uint64_t free{};
        size_t pressure{};
        uint64_t compressed{};
        size_t cores{};
    };

    /// Confirmation targets of the fee estimates, in blocks.
    static constexpr std::array<size_t, 4> targets{ 2, 6, 12, 144 };

    /// Fee estimates by target, absent where not estimable.
    using estimates = std::array<std::optional<uint64_t>, targets.size()>;

    /// Connected channels by service value.
    using connections = std::vector<size_t>;

    /// The measures of one collection.
    struct snapshot
    {
        uint64_t number{};
        metric_families events{};
        peers active{};
        totals network{};
        estimates rates{};
        mining_pool::tally tally{};
        chain_state chain{};
        store_state store{};
        process_state process{};
        host_state host{};
        connections services{};
    };

    typedef std::shared_ptr<const snapshot> snapshot_cptr;
    typedef std::function<void(const code&, const snapshot_cptr&)>
        snapshot_handler;
    typedef std::function<void(const code&, const snapshot_cptr&,
        const snapshot_cptr&)> snapshots_handler;

    DELETE_COPY_MOVE_DESTRUCT(chaser_metrics);

    chaser_metrics(full_node& node) NOEXCEPT;

    code start() NOEXCEPT override;
    void stopping(const code& ec) NOEXCEPT override;

    /// Accumulated event measures (thread safe).
    const meters::ptr& get_meters() const NOEXCEPT;

    /// The latest snapshot, null if none.
    void get_snapshot(snapshot_handler&& handler) NOEXCEPT;

    /// The latest snapshot and the numbered one, each null if not retained.
    void get_snapshots(uint64_t number, snapshots_handler&& handler) NOEXCEPT;

    /// Collect a snapshot now, null if not enabled.
    void collect(snapshot_handler&& handler) NOEXCEPT;

private:
    using rows_ptr = network::diagnostics::rows_ptr;
    using snapshot_ptr = std::shared_ptr<snapshot>;
    using retained = std::pair<network::steady_clock::time_point,
        snapshot_cptr>;

    static peers to_peers(const network::diagnostics::rows& rows) NOEXCEPT;
    static process_state collect_process() NOEXCEPT;
    static host_state collect_host() NOEXCEPT;
    chain_state collect_chain() const NOEXCEPT;
    store_state collect_store() const NOEXCEPT;

    bool handle_event(const code& ec, uint8_t event_,
        const network::logger::event_value& value,
        const network::logger::time& point) NOEXCEPT;
    void do_start() NOEXCEPT;
    void do_stopping(const code& ec) NOEXCEPT;
    void do_get_snapshot(const snapshot_handler& handler) NOEXCEPT;
    void do_get_snapshots(uint64_t number,
        const snapshots_handler& handler) NOEXCEPT;
    void do_collect(const snapshot_handler& handler) NOEXCEPT;

    // Collection sequence.
    void handle_diagnostics(const code& ec) NOEXCEPT;
    void start_round(const snapshot_handler& handler) NOEXCEPT;
    void handle_row(network::diagnostics::row&& row,
        const rows_ptr& rows) NOEXCEPT;
    void do_add_row(const network::diagnostics::row& row,
        const rows_ptr& rows) NOEXCEPT;
    void handle_captured(const code& ec, const rows_ptr& rows,
        const snapshot_handler& handler) NOEXCEPT;
    void do_captured(const rows_ptr& rows,
        const snapshot_handler& handler) NOEXCEPT;
    void estimate_fees(size_t index, const snapshot_ptr& out,
        const snapshot_handler& handler) NOEXCEPT;
    void handle_estimate(const code& ec, uint64_t rate, size_t index,
        const snapshot_ptr& out, const snapshot_handler& handler) NOEXCEPT;
    void do_estimate(const code& ec, uint64_t rate, size_t index,
        const snapshot_ptr& out, const snapshot_handler& handler) NOEXCEPT;
    void handle_tally(const code& ec, const mining_pool::tally& tally,
        const snapshot_ptr& out, const snapshot_handler& handler) NOEXCEPT;
    void do_tally(const code& ec, const mining_pool::tally& tally,
        const snapshot_ptr& out, const snapshot_handler& handler) NOEXCEPT;
    void do_snapshot(const snapshot_ptr& out,
        const snapshot_handler& handler) NOEXCEPT;

    // Totals.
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
    std::deque<retained> snapshots_{};
    uint64_t number_{};
    totals totals_{};
};

} // namespace node
} // namespace libbitcoin

#endif
