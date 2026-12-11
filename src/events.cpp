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
#include <bitcoin/node/events.hpp>

#include <bitcoin/node/define.hpp>

namespace libbitcoin {
namespace node {

constexpr std::array<std::string_view, add1(events::unknown)> names
{
    "header_archived",
    "header_organized",
    "header_reorganized",

    "block_archived",
    "block_validated",
    "block_confirmed",
    "block_unconfirmable",

    "block_organized",
    "block_reorganized",

    "tx_archived",

    "tx_refused",
    "tx_unserved",
    "tx_dropped",
    "channel_opened",
    "channel_closed",

    "template_issued",
    "rig_registered",
    "rig_deregistered",
    "share_accepted",
    "share_rejected",
    "block_found",

    "pool_rows",

    "snapshot_secs",
    "trim_msecs",
    "reload_msecs",
    "block_usecs",
    "ancestry_msecs",
    "filter_msecs",
    "filterhashes_msecs",
    "filterchecks_msecs",
    "ecdsa_secs",
    "schnorr_secs",
    "silent_secs",
    "validate_usecs",
    "top_usecs",

    "pool_submit_usecs",
    "pool_coverage_usecs",
    "pool_connect_usecs",
    "pool_admit_usecs",
    "pool_compact_usecs",
    "pool_block_in_usecs",
    "pool_block_out_usecs",
    "pool_context_usecs",
    "pool_template_usecs",
    "pool_project_usecs",
    "pool_confirmable_usecs",
    "pool_compaction_usecs",
    "pool_arrivals_usecs",

    "rig_compaction_usecs",

    "unknown"
};

static_assert(names.back() == "unknown");
static_assert(names.at(events::tx_unserved) == "tx_unserved");

std::string_view to_string(events event) NOEXCEPT
{
    BC_ASSERT(event <= events::unknown);
    return names[event];
}

} // namespace node
} // namespace libbitcoin
