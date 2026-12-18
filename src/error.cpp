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
#include <bitcoin/node/error.hpp>

#include <bitcoin/node/define.hpp>

namespace libbitcoin {
namespace node {
namespace error {

DEFINE_ERROR_T_MESSAGE_MAP(error)
{
    // general
    { success, "success" },

    // database
    { store_uninitialized, "store not initialized" },
    { store_reload, "store reload" },
    { store_trim, "store trim" },
    { store_snapshot, "store snapshot" },

    // network
    { slow_channel, "slow channel" },
    { stalled_channel, "stalled channel" },
    { exhausted_channel, "exhausted channel" },
    { sacrificed_channel, "sacrificed channel" },
    { channel_lowered, "channel lowered" },
    { suspended_channel, "suspended channel" },
    { suspended_service, "suspended service" },

    // blockchain
    { orphan_block, "orphan block" },
    { orphan_header, "orphan header" },
    { duplicate_block, "duplicate block" },
    { duplicate_header, "duplicate header" },
    { unexpected_header, "unexpected header" },

    // transaction pool
    { pooling_disabled, "pooling disabled" },
    { insufficient_fee, "insufficient fee" },
    { empty_package, "empty package" },
    { duplicate_transaction, "duplicate transaction" },

    // fee estimation
    { estimate_disabled, "estimate_disabled" },
    { estimate_premature, "estimate_premature" },
    { estimate_false, "estimate_false" },

    // faults
    { protocol1, "protocol1" },
    { protocol2, "protocol2" },
    { protocol3, "protocol3" },
    { protocol4, "protocol4" },
    { protocol5, "protocol5" },
    { header1, "header1" },
    { organize1, "organize1" },
    { organize2, "organize2" },
    { organize3, "organize3" },
    { organize4, "organize4" },
    { organize5, "organize5" },
    { organize6, "organize6" },
    { organize7, "organize7" },
    { organize8, "organize8" },
    { organize9, "organize9" },
    { organize10, "organize10" },
    { organize11, "organize11" },
    { organize12, "organize12" },
    { organize13, "organize13" },
    { organize14, "organize14" },
    { organize15, "organize15" },
    { organize16, "organize16" },
    { organize17, "organize17" },
    { organize18, "organize18" },
    { organize19, "organize19" },
    { organize20, "organize20" },
    { organize21, "organize21" },
    { organize22, "organize22" },
    { validate1, "validate1" },
    { validate2, "validate2" },
    { validate3, "validate3" },
    { validate4, "validate4" },
    { validate5, "validate5" },
    { validate6, "validate6" },
    { validate7, "validate7" },
    { validate8, "validate8" },
    { validate9, "validate9" },
    { validate10, "validate10" },
    { validate11, "validate11" },
    { validate12, "validate12" },
    { validate13, "validate13" },
    { validate14, "validate14" },
    { validate15, "validate15" },
    { validate16, "validate16" },
    { validate17, "validate17" },
    { validate18, "validate18" },
    { validate19, "validate19" },
    { validate20, "validate20" },
    { validate21, "validate21" },
    { confirm1, "confirm1" },
    { confirm2, "confirm2" },
    { confirm3, "confirm3" },
    { confirm4, "confirm4" },
    { confirm5, "confirm5" },
    { confirm6, "confirm6" },
    { confirm7, "confirm7" },
    { confirm8, "confirm8" },
    { confirm9, "confirm9" },
    { confirm10, "confirm10" },
    { confirm11, "confirm11" },
    { confirm12, "confirm12" },
    { transaction1, "transaction1" },
    { transaction2, "transaction2" },
    { transaction3, "transaction3" },
    { transaction4, "transaction4" },
    { transaction5, "transaction5" },
    { transaction6, "transaction6" },
    { transaction7, "transaction7" },
    { transaction8, "transaction8" },
    { transaction9, "transaction9" },
    { transaction10, "transaction10" },
    { transaction11, "transaction11" },
    { transaction12, "transaction12" },
    { transaction13, "transaction13" },
    { transaction14, "transaction14" },
    { transaction15, "transaction15" },
    { transaction16, "transaction16" },
    { transaction17, "transaction17" },
    { transaction18, "transaction18" },
    { transaction19, "transaction19" },
    { transaction20, "transaction20" },
    { transaction21, "transaction21" },
    { transaction22, "transaction22" },
    { transaction23, "transaction23" },
    { transaction24, "transaction24" },
    { transaction25, "transaction25" },
    { transaction26, "transaction26" },
    { transaction27, "transaction27" },
    { transaction28, "transaction28" },
    { batch1, "batch1" },
    { batch2, "batch2" },
    { batch3, "batch3" },
    { batch4, "batch4" },
    { batch5, "batch5" },
    { batch6, "batch6" },
    { batch7, "batch7" },
    { batch8, "batch8" },

    // configuration
    { silent_unwitnessed, "silent payments require witness" },
    { silent_pruned, "silent payments start in pruned blocks" },
    { filter_pruned, "client filters require unpruned blocks" },
    { filter_unindexed, "client filters are not indexed by the store" },
    { excessive_cutoff, "cutoff rate exceeds the minimum fee rate" },
    { signet_unwitnessed, "signet requires witness" }
};

DEFINE_ERROR_T_CATEGORY(error, "node", "node code")

} // namespace error
} // namespace node
} // namespace libbitcoin
