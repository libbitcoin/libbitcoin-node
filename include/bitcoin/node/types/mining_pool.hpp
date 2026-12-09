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
#ifndef LIBBITCOIN_NODE_TYPES_MINING_POOL_HPP
#define LIBBITCOIN_NODE_TYPES_MINING_POOL_HPP

#include <functional>
#include <bitcoin/network.hpp>
#include <bitcoin/node/chase.hpp>

namespace libbitcoin {
namespace node {

/// The mining pool of the node: the rigs of its mining channels that have
/// done work, and their workers. Handlers are invoked on the pool strand.
class BCN_API mining_pool
{
public:
    DEFAULT_COPY_MOVE_DESTRUCT(mining_pool);
    mining_pool() = default;

    using service_t = database::table::rig::service;
    using transport_t = database::table::rig::transport;
    using address_kind = database::table::worker::address_kind;

    /// A rig, as registered with its first accepted share.
    struct registration
    {
        service_t service{};
        transport_t transport{};
        network::config::address address{};
        std::string client{};
        system::data_chunk extranonce{};

        /// Unix time the rig was created.
        uint32_t connected{};

        /// Shares of the rig rejected before its registration.
        uint32_t rejected{};
    };

    /// A worker, as registered with its first accepted share.
    struct worker
    {
        std::string name{};
        address_kind kind{};
        system::hash_digest address{};
    };

    /// The links of a registered rig and its worker, and of a worker.
    typedef std::function<void(const code&, const database::rig_link&,
        const database::worker_link&)> rig_handler;
    typedef std::function<void(const code&,
        const database::worker_link&)> worker_handler;

    /// The work of an accepted share, or of a block found.
    struct work
    {
        /// The target met, compact.
        uint32_t target{};

        /// The block the job of a share builds on, or the block found.
        database::header_link header{};

        /// The miner built the coinbase, otherwise the pool.
        bool miner_built{};

        /// The coinbase pays the pool, otherwise the miner.
        bool pool_paid{};
    };

    /// Register a rig and its worker, with the worker's accepted share.
    virtual void register_rig(const registration& rig, const worker& worker,
        const work& share, rig_handler&& handler) NOEXCEPT = 0;

    /// Register a worker of the rig, with its accepted share.
    virtual void register_worker(const database::rig_link& rig,
        const worker& worker, const work& share,
        worker_handler&& handler) NOEXCEPT = 0;

    /// Credit an accepted share to the worker.
    virtual void credit_share(const database::worker_link& worker,
        const work& share) NOEXCEPT = 0;

    /// Count a rejected share against the rig.
    virtual void reject_share(const database::rig_link& rig) NOEXCEPT = 0;

    /// Record a block found by the worker, once the block is archived.
    virtual void found_block(const database::worker_link& worker,
        const work& block) NOEXCEPT = 0;

    /// Deregister rigs.
    virtual void deregister_rigs(const database::rig_links& rigs) NOEXCEPT = 0;

    /// The totals of the pool since its start.
    struct tally
    {
        /// The active rigs.
        size_t rigs{};

        /// The shares accepted and rejected, and the blocks found.
        uint64_t accepted{};
        uint64_t rejected{};
        uint64_t blocks{};

        /// The work (expected hashes) of the accepted shares.
        uint256_t work{};
    };

    typedef std::function<void(const code&, const tally&)> tally_handler;

    /// The totals of the pool.
    virtual void get_tally(tally_handler&& handler) NOEXCEPT = 0;
};

} // namespace node
} // namespace libbitcoin

#endif
