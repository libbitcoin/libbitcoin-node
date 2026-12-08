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
#ifndef LIBBITCOIN_NODE_TYPES_EXTRANONCES_HPP
#define LIBBITCOIN_NODE_TYPES_EXTRANONCES_HPP

#include <deque>
#include <set>
#include <utility>
#include <bitcoin/network.hpp>
#include <bitcoin/node/chase.hpp>

namespace libbitcoin {
namespace node {

/// Random coinbase extranonces, none in use the start of another, so no two
/// mining rigs search the same work. Not thread safe.
class BCN_API extranonces
{
public:
    /// Attempts to draw an extranonce not overlapping one in use.
    static constexpr size_t maximum_attempts = 256;

    /// Seconds a released extranonce remains in use (for late shares).
    static constexpr size_t quarantine_seconds = 120;

    explicit extranonces(const network::steady_clock::duration& quarantine=
        network::seconds(quarantine_seconds)) NOEXCEPT;

    /// An extranonce of the size, empty if zero size or none was drawn.
    system::data_chunk allocate(size_t size) NOEXCEPT;

    /// Release an extranonce allocated, in use until its quarantine expires.
    void release(const system::data_chunk& value) NOEXCEPT;

    /// The number of extranonces in use, including those in quarantine.
    size_t size() const NOEXCEPT;

private:
    using released = std::pair<network::steady_clock::time_point,
        system::data_chunk>;

    bool overlaps(const system::data_chunk& candidate) const NOEXCEPT;
    void sweep() NOEXCEPT;

    const network::steady_clock::duration quarantine_;
    std::set<system::data_chunk> used_{};
    std::deque<released> released_{};
};

} // namespace node
} // namespace libbitcoin

#endif
