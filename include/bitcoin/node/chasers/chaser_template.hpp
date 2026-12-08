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
#ifndef LIBBITCOIN_NODE_CHASERS_CHASER_TEMPLATE_HPP
#define LIBBITCOIN_NODE_CHASERS_CHASER_TEMPLATE_HPP

#include <atomic>
#include <set>
#include <vector>
#include <bitcoin/node/chasers/chaser.hpp>
#include <bitcoin/node/define.hpp>

namespace libbitcoin {
namespace node {

class full_node;

/// Hold the template of the next block, replaced as chain and pool move, and
/// the rigs and workers of the mining pool.
class BCN_API chaser_template
  : public chaser
{
public:
    DELETE_COPY_MOVE_DESTRUCT(chaser_template);

    chaser_template(full_node& node) NOEXCEPT;

    code start() NOEXCEPT override;
    void stopping(const code& ec) NOEXCEPT override;

    /// The template held, built first if the chain or pool has moved.
    virtual void get_template(bool detailed,
        block_template_handler&& handler) NOEXCEPT;

    /// Count a demand for template replacement by interval (or uncount).
    virtual void demand_template(bool demand) NOEXCEPT;

    /// Sequence of the template held, zero if none yet (thread safe).
    virtual uint64_t template_generation() const NOEXCEPT;

    /// Register a rig, with an extranonce of the size (none if zero).
    virtual void register_rig(const mining_pool::identity& rig,
        size_t extranonce, mining_pool::rig_handler&& handler) NOEXCEPT;

    /// Authorize a worker of the rig, by its name and payout address.
    virtual void authorize_worker(const database::rig_link& rig,
        const std::string& name, mining_pool::address_kind kind,
        const system::hash_digest& address,
        mining_pool::worker_handler&& handler) NOEXCEPT;

    /// Credit an accepted share to the worker, or count one rejected
    /// against its rig.
    virtual void credit_share(const database::worker_link& worker,
        bool accepted, const mining_pool::work& share) NOEXCEPT;

    /// Record a block found by the worker, once the block is archived.
    virtual void found_block(const database::worker_link& worker,
        const mining_pool::work& block) NOEXCEPT;

    /// Deregister rigs, their extranonces released.
    virtual void deregister_rigs(const database::rig_links& rigs) NOEXCEPT;

    /// The totals of the pool.
    virtual void get_tally(mining_pool::tally_handler&& handler) NOEXCEPT;

    /// Lowest active rig, the count of rigs if none (thread safe).
    virtual database::rig_link rig_frontier() const NOEXCEPT;

protected:
    virtual bool handle_chase(const code& ec, event_value value) NOEXCEPT;

    virtual void do_stopping(const code& ec) NOEXCEPT;
    virtual void do_get_template(bool detailed,
        const block_template_handler& handler) NOEXCEPT;
    virtual void do_demand_template(bool demand) NOEXCEPT;
    virtual void do_register_rig(const mining_pool::identity& rig,
        size_t extranonce, const mining_pool::rig_handler& handler) NOEXCEPT;
    virtual void do_authorize_worker(const database::rig_link& rig,
        const std::string& name, mining_pool::address_kind kind,
        const system::hash_digest& address,
        const mining_pool::worker_handler& handler) NOEXCEPT;
    virtual void do_credit_share(const database::worker_link& worker,
        bool accepted, const mining_pool::work& share) NOEXCEPT;
    virtual void do_found_block(const database::worker_link& worker,
        const mining_pool::work& block) NOEXCEPT;
    virtual void do_deregister_rigs(const database::rig_links& rigs) NOEXCEPT;
    virtual void do_get_tally(
        const mining_pool::tally_handler& handler) NOEXCEPT;

    /// The chain has moved, so the template held is not of its top.
    virtual void do_moved(bool settled) NOEXCEPT;

private:
    void build() NOEXCEPT;
    void handle_build(const code& ec, const system::chain::context& context,
        const system::hash_digest& previous, const pool_template_ptr& built,
        const template_txs_ptr& txs, uint64_t generation, size_t moves,
        bool detailed) NOEXCEPT;
    void do_build(const code& ec, const system::chain::context& context,
        const system::hash_digest& previous, const pool_template_ptr& built,
        const template_txs_ptr& txs, uint64_t generation, size_t moves,
        bool detailed) NOEXCEPT;
    void replace(const system::chain::context& context,
        const system::hash_digest& previous, database::pool_template& built,
        database::template_txs& txs, bool detailed) NOEXCEPT;
    void complete(const code& ec) NOEXCEPT;
    void start_timer() NOEXCEPT;
    void handle_timer(const code& ec) NOEXCEPT;
    void set_share(const database::worker_link& worker,
        const mining_pool::work& work, bool block) NOEXCEPT;
    void deregister_rig(const database::rig_link& link) NOEXCEPT;
    void set_frontier() NOEXCEPT;

    // These are thread safe.
    std::atomic<uint64_t> generation_{};
    std::atomic<database::rig_link::integer> frontier_{};

    // These are protected by strand.
    block_template::cptr held_{};
    std::vector<block_template_handler> waiting_{};
    network::deadline::ptr timer_{};
    uint64_t built_{};
    size_t moves_{};
    size_t moved_{};
    size_t demand_{};
    bool building_{};
    bool detailed_{};
    std::chrono::steady_clock::time_point requested_{};
    extranonces extranonces_{};
    std::set<database::rig_link::integer> rigs_{};
    database::rig_links free_rigs_{};
    database::worker_links free_workers_{};
    mining_pool::tally tally_{};
};

} // namespace node
} // namespace libbitcoin

#endif
