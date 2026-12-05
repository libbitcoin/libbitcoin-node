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

/// The mining pool of the node: the rigs of its mining channels and their
/// workers. Handlers are invoked on the pool strand.
class BCN_API mining_pool
{
public:
    DEFAULT_COPY_MOVE_DESTRUCT(mining_pool);
    mining_pool() = default;

    using service_t = database::table::rig::service;
    using transport_t = database::table::rig::transport;
    using address_kind = database::table::worker::address_kind;

    /// The channel of a rig, as recorded at its registration.
    struct identity
    {
        service_t service{};
        transport_t transport{};
        network::config::address address{};
        std::string client{};
    };

    /// The link and extranonce of a registered rig.
    typedef std::function<void(const code&, const database::rig_link&,
        const system::data_chunk&)> rig_handler;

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

    /// The link of an authorized worker.
    typedef std::function<void(const code&,
        const database::worker_link&)> worker_handler;

    /// Register a rig, with an extranonce of the size (none if zero).
    virtual void register_rig(const identity& rig, size_t extranonce,
        rig_handler&& handler) NOEXCEPT = 0;

    /// Authorize a worker of the rig, by its name and payout address.
    virtual void authorize_worker(const database::rig_link& rig,
        const std::string& name, address_kind kind,
        const system::hash_digest& address,
        worker_handler&& handler) NOEXCEPT = 0;

    /// Credit an accepted share to the worker, or count one rejected
    /// against its rig.
    virtual void credit_share(const database::worker_link& worker,
        bool accepted, const work& share) NOEXCEPT = 0;

    /// Record a block found by the worker, once the block is archived.
    virtual void found_block(const database::worker_link& worker,
        const work& block) NOEXCEPT = 0;

    /// Deregister rigs, their extranonces released.
    virtual void deregister_rigs(const database::rig_links& rigs) NOEXCEPT = 0;

    /// The totals of the pool since its start.
    struct tally
    {
        /// The registered rigs.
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
