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
#ifndef LIBBITCOIN_NODE_TYPES_METERS_HPP
#define LIBBITCOIN_NODE_TYPES_METERS_HPP

#include <atomic>
#include <bitcoin/node/events.hpp>
#include <bitcoin/node/types/metric.hpp>

namespace libbitcoin {
namespace node {

/// Cumulative measures of node events, for administration. Rendered in the
/// Prometheus text exposition format (0.0.4). Thread safe.
class BCN_API meters
{
public:
    typedef std::shared_ptr<meters> ptr;

    /// Measures are accumulated and rendered once enabled.
    void enable() NOEXCEPT;
    bool enabled() const NOEXCEPT;

    /// Accumulate an event of the value.
    void accumulate(uint8_t event, uint64_t value) NOEXCEPT;

    /// Append the measures as metric families.
    void collect(metric_families& out) const NOEXCEPT;

    /// The measures in text exposition format.
    std::string render() const NOEXCEPT;

private:
    static constexpr size_t event_count = node::events::unknown;
    static constexpr size_t buckets = 14;
    using counter = std::atomic<uint64_t>;
    using histogram = std::array<counter, buckets>;

    void collect_height(metric_families& out, size_t event) const NOEXCEPT;
    void collect_count(metric_families& out, size_t event) const NOEXCEPT;
    void collect_gauge(metric_families& out, size_t event) const NOEXCEPT;
    void collect_reasons(metric_families& out, size_t event) const NOEXCEPT;
    void collect_directions(metric_families& out,
        size_t event) const NOEXCEPT;
    void collect_histogram(metric_families& out,
        size_t event) const NOEXCEPT;

    // These are thread safe.
    std::atomic_bool enabled_{};
    std::array<counter, event_count> counts_{};
    std::array<counter, event_count> sums_{};
    std::array<histogram, event_count> histograms_{};
};

} // namespace node
} // namespace libbitcoin

#endif
