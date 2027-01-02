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
#ifndef LIBBITCOIN_NODE_SETTINGS_HPP
#define LIBBITCOIN_NODE_SETTINGS_HPP

#include <filesystem>
#include <bitcoin/node/define.hpp>

namespace libbitcoin {
namespace node {

/// [node] settings.
class BCN_API settings
{
public:
    DEFAULT_COPY_MOVE_DESTRUCT(settings);
    settings() NOEXCEPT;
    settings(system::chain::selection context) NOEXCEPT;

    /// [pool] settings.
    struct BCN_API transaction_pool
    {
        DEFAULT_COPY_MOVE_DESTRUCT(transaction_pool);
        transaction_pool() NOEXCEPT;

        /// Properties.
        double minimum_fee_rate;
        double advertised_fee_rate;
        uint16_t estimate_cache_seconds;
        uint32_t estimate_room;
        bool thread_priority;

        /// Helpers.
        virtual uint64_t minimum_fee_rate_() const NOEXCEPT;
        virtual uint64_t advertised_fee_rate_() const NOEXCEPT;
        virtual network::steady_clock::duration estimate_cache() const NOEXCEPT;
        virtual network::processing_priority thread_priority_() const NOEXCEPT;
    };

    /// [mine] settings.
    struct BCN_API mining
    {
        DEFAULT_COPY_MOVE_DESTRUCT(mining);
        mining() NOEXCEPT;

        /// Properties.
        uint32_t coinbase_weight;
        uint32_t coinbase_sigops;
        uint16_t template_interval_seconds;
        uint64_t template_fee_increase;
        uint32_t maximum_shares;
        uint16_t compactor_blocks;

        /// Helpers.
        virtual network::steady_clock::duration template_interval() const NOEXCEPT;
    };

    /// [metrics] settings.
    struct BCN_API metering
    {
        DEFAULT_COPY_MOVE_DESTRUCT(metering);
        metering() NOEXCEPT;

        /// Properties.
        bool enabled;
        uint16_t diagnostics_seconds;
        uint16_t totals_seconds;
        uint16_t retention_seconds;

        /// Helpers.
        virtual network::steady_clock::duration diagnostics() const NOEXCEPT;
        virtual network::steady_clock::duration totals() const NOEXCEPT;
        virtual network::steady_clock::duration retention() const NOEXCEPT;
    };

    /// The network of the defaults.
    system::chain::selection network;

    /// The transaction pool.
    transaction_pool pool;

    /// The mining.
    mining mine;

    /// The node metrics.
    metering metrics;

    /// Properties.
    uint32_t threads;
    bool delay_inbound;
    bool thread_priority;
    bool provide_blocks;
    bool require_blocks;
    bool provide_witness;
    bool require_witness;
    bool provide_filters;
    bool provide_privacy;
    bool limited_blocks;
    bool use_gpu;
    bool cpu_batch_verify;
    bool cpu_batch_silent;
    float allowed_deviation;
    uint64_t batch_verify;
    uint64_t batch_silent;
    uint16_t current_connections;
    uint16_t manual_relay_slots;
    uint16_t outbound_relay_slots;
    uint32_t maximum_height;
    uint32_t maximum_concurrency;
    uint32_t silent_start_height;
    uint16_t sample_period_seconds;
    uint16_t compact_timeout_seconds;
    uint8_t compact_missing_percent;
    uint32_t currency_window_minutes;
    uint16_t fee_filter_minutes;
    ////uint64_t snapshot_bytes;
    ////uint32_t snapshot_valid;
    ////uint32_t snapshot_confirm;

    /// Helpers.
    virtual size_t threads_() const NOEXCEPT;
    virtual size_t maximum_height_() const NOEXCEPT;
    virtual size_t maximum_concurrency_() const NOEXCEPT;
    virtual uint64_t services_provided() const NOEXCEPT;
    virtual uint64_t services_required() const NOEXCEPT;
    virtual bool use_gpu_() const NOEXCEPT;
    virtual bool batch_verify_enabled() const NOEXCEPT;
    virtual bool batch_silent_enabled() const NOEXCEPT;
    virtual bool batch_verify_() const NOEXCEPT;
    virtual bool batch_silent_() const NOEXCEPT;
    virtual network::steady_clock::duration sample_period() const NOEXCEPT;
    virtual network::steady_clock::duration compact_timeout() const NOEXCEPT;
    virtual network::wall_clock::duration currency_window() const NOEXCEPT;
    virtual network::steady_clock::duration fee_filter_period() const NOEXCEPT;
    virtual network::processing_priority thread_priority_() const NOEXCEPT;
};

} // namespace node
} // namespace libbitcoin

#endif
