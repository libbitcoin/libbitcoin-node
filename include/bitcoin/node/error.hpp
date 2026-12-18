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
#ifndef LIBBITCOIN_NODE_ERROR_HPP
#define LIBBITCOIN_NODE_ERROR_HPP

#include <bitcoin/node/preprocessor.hpp>
#include <bitcoin/node/version.hpp>

namespace libbitcoin {
namespace node {

/// Alias system code.
/// std::error_code "node" category holds node::error::error_t.
typedef std::error_code code;

namespace error {

/// Asio failures are normalized to error codes below.
/// Stop by explicit call mapped to channel_stopped or service_stopped depending
/// on context. Asio errors returned on cancel calls are ignored.
enum error_t : uint8_t
{
    /// general
    success,

    /// database
    store_uninitialized,
    store_reload,
    store_trim,
    store_snapshot,

    /// network
    slow_channel,
    stalled_channel,
    exhausted_channel,
    sacrificed_channel,
    channel_lowered,
    suspended_channel,
    suspended_service,

    /// blockchain
    orphan_block,
    orphan_header,
    duplicate_block,
    duplicate_header,
    unexpected_header,

    /// transaction pool
    pooling_disabled,
    insufficient_fee,
    empty_package,
    duplicate_transaction,

    /// fee estimation
    estimate_disabled,
    estimate_premature,
    estimate_false,

    /// faults (terminal, code error and store corruption assumed)
    protocol1,
    protocol2,
    protocol3,
    protocol4,
    protocol5,
    header1,
    organize1,
    organize2,
    organize3,
    organize4,
    organize5,
    organize6,
    organize7,
    organize8,
    organize9,
    organize10,
    organize11,
    organize12,
    organize13,
    organize14,
    organize15,
    organize16,
    organize17,
    organize18,
    organize19,
    organize20,
    organize21,
    organize22,
    validate1,
    validate2,
    validate3,
    validate4,
    validate5,
    validate6,
    validate7,
    validate8,
    validate9,
    validate10,
    validate11,
    validate12,
    validate13,
    validate14,
    validate15,
    validate16,
    validate17,
    validate18,
    validate19,
    validate20,
    validate21,
    confirm1,
    confirm2,
    confirm3,
    confirm4,
    confirm5,
    confirm6,
    confirm7,
    confirm8,
    confirm9,
    confirm10,
    confirm11,
    confirm12,
    transaction1,
    transaction2,
    transaction3,
    transaction4,
    transaction5,
    transaction6,
    transaction7,
    transaction8,
    transaction9,
    transaction10,
    transaction11,
    transaction12,
    transaction13,
    transaction14,
    transaction15,
    transaction16,
    transaction17,
    transaction18,
    transaction19,
    transaction20,
    transaction21,
    transaction22,
    transaction23,
    transaction24,
    transaction25,
    transaction26,
    transaction27,
    transaction28,
    batch1,
    batch2,
    batch3,
    batch4,
    batch5,
    batch6,
    batch7,
    batch8,

    /// configuration
    silent_unwitnessed,
    silent_pruned,
    filter_pruned,
    filter_unindexed,
    excessive_cutoff,
    signet_unwitnessed
};

// No current need for error_code equivalence mapping.
DECLARE_ERROR_T_CODE_CATEGORY(error, BCN_API);

} // namespace error
} // namespace node
} // namespace libbitcoin

DECLARE_STD_ERROR_REGISTRATION(bc::node::error::error)

#endif
