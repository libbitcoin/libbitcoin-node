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
#include <bitcoin/node/types/block_template.hpp>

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

    /// The cause of a rejected share.
    enum class rejection : uint8_t
    {
        /// Of a job that is not current.
        stale,

        /// Of a time outside that allowed.
        time,

        /// Above the share target.
        difficulty,

        /// Accepted before.
        duplicate,

        /// Not a valid header.
        invalid
    };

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

    /// The ids of a registered rig and its worker, and of a worker.
    typedef std::function<void(const code&, database::rig_id,
        database::worker_id)> rig_handler;
    typedef std::function<void(const code&,
        database::worker_id)> worker_handler;

    /// The block of a share that meets the block target: that of the miner,
    /// otherwise the template and coinbase of that built by the pool.
    struct solution
    {
        typedef std::shared_ptr<const solution> cptr;

        system::chain::header::cptr header{};
        system::chain::view::block::cptr block{};
        block_template::cptr held{};
        system::data_chunk coinbase{};
    };

    /// The work of an accepted share.
    struct work
    {
        /// The target met, compact.
        uint32_t target{};

        /// The block the job of the share builds on.
        database::header_link header{};

        /// The miner built the coinbase, otherwise the pool.
        bool miner_built{};

        /// The coinbase pays the pool, otherwise the miner.
        bool pool_paid{};

        /// The block of the share, if it meets the block target.
        solution::cptr found{};

        /// The hash of the header of the share.
        system::hash_digest hash{};
    };

    // A share that meets the block target is submitted as its block, and is
    // that block found if the block is archived. If the submission fails
    // nothing is written, and a handler is invoked with its code.

    /// Register a rig and its worker, with the worker's accepted share.
    virtual void register_rig(const registration& rig, const worker& worker,
        const work& share, rig_handler&& handler) NOEXCEPT = 0;

    /// Register a worker of the rig, with its accepted share.
    virtual void register_worker(database::rig_id rig,
        const worker& worker, const work& share,
        worker_handler&& handler) NOEXCEPT = 0;

    /// Credit an accepted share to the worker.
    virtual void credit_share(database::worker_id worker,
        const work& share) NOEXCEPT = 0;

    /// Credit an accepted share to the worker, reporting its submission.
    virtual void credit_share(database::worker_id worker,
        const work& share, network::result_handler&& handler) NOEXCEPT = 0;

    /// Count a rejected share of the worker against the rig.
    virtual void reject_share(database::rig_id rig,
        database::worker_id worker, rejection reason) NOEXCEPT = 0;

    /// Count a rejected share of an unregistered worker against the rig.
    virtual void reject_share(database::rig_id rig) NOEXCEPT = 0;

    /// Deregister rigs, for the reason their channel stopped.
    virtual void deregister_rigs(const database::rig_ids& rigs,
        const code& reason) NOEXCEPT = 0;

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
