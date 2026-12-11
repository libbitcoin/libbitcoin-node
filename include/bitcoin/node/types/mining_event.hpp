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
#ifndef LIBBITCOIN_NODE_TYPES_MINING_EVENT_HPP
#define LIBBITCOIN_NODE_TYPES_MINING_EVENT_HPP

#include <bitcoin/node/define.hpp>
#include <bitcoin/node/types/mining_pool.hpp>

namespace libbitcoin {
namespace node {

/// The objects of mining pool events, each complete without another.
struct BCN_API mining_event
{
    using object = network::logger::object;
    using rig_record = database::table::rig::record;
    using worker_record = database::table::worker::record;
    using share_record = database::table::share::record;

    /// The name of a rig service, of a rig transport and of an address kind.
    static std::string to_service(database::table::rig::service value) NOEXCEPT;
    static std::string to_transport(
        database::table::rig::transport value) NOEXCEPT;
    static std::string to_kind(
        database::table::worker::address_kind value) NOEXCEPT;

    /// The text of a zero padded field, invalid utf8 subparts replaced.
    static std::string to_text(const system::data_slice& field) NOEXCEPT;

    /// The name of a rejection.
    static std::string to_reason(mining_pool::rejection value) NOEXCEPT;

    /// The difficulty of a compact share target.
    static double to_difficulty(uint32_t target) NOEXCEPT;

    /// The rig registered, with its first worker.
    static object registered(const database::rig_link& link,
        const rig_record& rig, const worker_record& worker) NOEXCEPT;

    /// The rig deregistered, with the reason its channel stopped.
    static object deregistered(const database::rig_link& link,
        const code& reason) NOEXCEPT;

    /// The share accepted, with its worker, the height of its block and the
    /// hash of its header.
    static object accepted(const database::share_link& link,
        const share_record& share, const database::rig_link& rig,
        const worker_record& worker, size_t height,
        const system::hash_digest& hash) NOEXCEPT;

    /// The block found, as its share with the hash of the block.
    static object found(const database::share_link& link,
        const share_record& share, const database::rig_link& rig,
        const worker_record& worker, size_t height,
        const system::hash_digest& hash) NOEXCEPT;

    /// The share rejected, with the count of those of its rig, the name of
    /// its worker (empty if unknown) and the reason.
    static object rejected(const database::rig_link& link, uint32_t count,
        const std::string& worker, mining_pool::rejection reason) NOEXCEPT;
};

} // namespace node
} // namespace libbitcoin

#endif
