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
#ifndef LIBBITCOIN_NODE_EVENTS_HPP
#define LIBBITCOIN_NODE_EVENTS_HPP

#include <bitcoin/node/error.hpp>

namespace libbitcoin {
namespace node {

/// Reporting events.
enum events : uint8_t
{
    /// Candidate chain.
    header_archived,        // header checked, accepted
    header_organized,       // header pushed (previously archived)
    header_reorganized,     // header popped

    /// Blocks.
    block_archived,         // block checked
    block_validated,        // block checked, accepted, connected
    block_confirmed,        // block checked, accepted, connected, confirmable
    block_unconfirmable,    // block invalid (after headers-first archive)

    /// Confirmed chain.
    block_organized,        // block pushed (previously confirmable)
    block_reorganized,      // block popped

    /// Transactions.
    tx_archived,            // unassociated tx checked, accepted, connected

    /// Peers.
    tx_refused,             // tx set not admitted in full, peer kept (set size)
    tx_unserved,            // requested txs not sent by the peer (count)
    tx_dropped,             // peer dropped for a tx set (set size)
    channel_opened,         // peer channel opened (diagnostics target)
    channel_closed,         // peer channel closed (closure reason)

    /// Mining.
    template_issued,        // block template issued for mining
    rig_registered,         // rig registered (rig object)
    rig_deregistered,       // rig deregistered (rig object)
    share_accepted,         // share credited to its worker (share object)
    share_rejected,         // share counted against its rig (rig object)
    block_found,            // block credited to its worker (share object)

    /// Transaction pool.
    pool_rows,             // pool table rows at each organized block

    /// Timespans.
    snapshot_secs,          // snapshot timespan in seconds.
    trim_msecs,             // trim timespan in milliseconds.
    reload_msecs,           // store reload timespan in milliseconds.
    block_usecs,            // getblock timespan in microseconds.
    ancestry_msecs,         // getancestry timespan in milliseconds.
    filter_msecs,           // getfilter timespan in milliseconds.
    filterhashes_msecs,     // getfilterhashes timespan in milliseconds.
    filterchecks_msecs,     // getcfcheckpt timespan in milliseconds.
    ecdsa_secs,             // ecdsa batch verify timespan in seconds.
    schnorr_secs,           // schnorr batch verify timespan in seconds.
    silent_secs,            // silent payment scan timespan in seconds.
    validate_usecs,         // block validation timespan in microseconds.
    top_usecs,              // candidate header to top timespan in microseconds.

    /// Transaction pool timespans.
    pool_submit_usecs,      // admitting set timespan in microseconds.
    pool_coverage_usecs,    // clearing coverage timespan in microseconds.
    pool_connect_usecs,     // clearing scripts timespan in microseconds.
    pool_admit_usecs,       // tx index write timespan in microseconds.
    pool_compact_usecs,     // compact block fill timespan in microseconds.
    pool_block_in_usecs,    // organized block index timespan in microseconds.
    pool_block_out_usecs,   // reorganized block index timespan in microseconds.
    pool_context_usecs,     // context sweep timespan in microseconds.
    pool_template_usecs,    // template timespan in microseconds.
    pool_project_usecs,     // fee projection timespan in microseconds.
    pool_confirmable_usecs, // confirmable scan timespan in microseconds.
    pool_compaction_usecs,  // pool compaction timespan in microseconds.
    pool_arrivals_usecs,    // arrivals seed timespan in microseconds.

    /// Mining pool timespans.
    rig_compaction_usecs,   // rig compaction timespan in microseconds.

    unknown
};

/// The name of the event.
BCN_API std::string_view to_string(events event) NOEXCEPT;

} // namespace node
} // namespace libbitcoin

#endif
