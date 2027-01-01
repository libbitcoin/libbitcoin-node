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
/// write the rigs, workers and shares of the mining pool.
class BCN_API chaser_template
  : public chaser,
    public mining_pool
{
public:
    DELETE_COPY_MOVE_DESTRUCT(chaser_template);

    chaser_template(full_node& node) NOEXCEPT;

    code start() NOEXCEPT override;
    void stopping(const code& ec) NOEXCEPT override;

    /// The template held, built first if the chain or pool has moved.
    virtual void get_template(bool detailed,
        block_template_handler&& handler) NOEXCEPT;

    /// Txs of the block at height above the template of sequence as the pool
    /// drains, null if that template is not held or the pool drains first.
    virtual void get_successor(uint64_t sequence, size_t height,
        successor_handler&& handler) NOEXCEPT;

    /// Count a demand for template replacement by interval (or uncount).
    virtual void demand_template(bool demand) NOEXCEPT;

    /// Sequence of the template held, zero if none yet (thread safe).
    virtual uint64_t template_generation() const NOEXCEPT;

    /// Register a rig and its worker, with the worker's accepted share.
    void register_rig(const registration& rig, const worker& worker,
        const work& share, rig_handler&& handler) NOEXCEPT override;

    /// Register a worker of the rig, with its accepted share.
    void register_worker(database::rig_id rig,
        const worker& worker, const work& share,
        worker_handler&& handler) NOEXCEPT override;

    /// Credit an accepted share to the worker.
    void credit_share(database::worker_id worker,
        const work& share) NOEXCEPT override;

    /// Credit an accepted share to the worker, reporting its submission.
    void credit_share(database::worker_id worker,
        const work& share,
        network::result_handler&& handler) NOEXCEPT override;

    /// Count a rejected share of the worker against the rig.
    void reject_share(database::rig_id rig,
        database::worker_id worker, rejection reason) NOEXCEPT override;

    /// Count a rejected share of an unregistered worker against the rig.
    void reject_share(database::rig_id rig) NOEXCEPT override;

    /// Deregister rigs.
    void deregister_rigs(const database::rig_ids& rigs,
        const code& reason) NOEXCEPT override;

    /// The totals of the pool.
    void get_tally(tally_handler&& handler) NOEXCEPT override;


protected:
    virtual bool handle_chase(const code& ec, event_value value) NOEXCEPT;

    virtual void do_stopping(const code& ec) NOEXCEPT;
    virtual void do_get_template(bool detailed,
        const block_template_handler& handler) NOEXCEPT;
    virtual void do_get_successor(uint64_t sequence, size_t height,
        const successor_handler& handler) NOEXCEPT;
    virtual void do_demand_template(bool demand) NOEXCEPT;
    virtual void do_register_rig(const registration& rig,
        const worker& worker, const work& share,
        const rig_handler& handler) NOEXCEPT;
    virtual void do_register_worker(database::rig_id rig,
        const worker& worker, const work& share,
        const worker_handler& handler) NOEXCEPT;
    virtual void do_credit_share(database::worker_id worker,
        const work& share) NOEXCEPT;
    virtual void do_submit_share(database::worker_id worker,
        const work& share, const network::result_handler& handler) NOEXCEPT;
    virtual void do_reject_share(database::rig_id rig,
        database::worker_id worker, rejection reason) NOEXCEPT;
    virtual void do_reject_rig_share(database::rig_id rig) NOEXCEPT;
    virtual void do_deregister_rigs(const database::rig_ids& rigs,
        const code& reason) NOEXCEPT;
    virtual void do_get_tally(const tally_handler& handler) NOEXCEPT;

    /// The chain has moved, so the template held is not of its top.
    virtual void do_moved(bool settled) NOEXCEPT;

    /// A block has been settled, so the rig tables are compacted by
    /// interval.
    virtual void do_compact() NOEXCEPT;

private:
    // The code of a share's block submission, and the block if archived.
    typedef std::function<void(const code&,
        const database::header_link&)> found_handler;

    // A request for the successor at height of the template of sequence.
    struct successor_request
    {
        uint64_t sequence;
        size_t height;
        successor_handler handler;
    };

    void build() NOEXCEPT;
    void handle_build(const code& ec, const system::chain::context& context,
        const system::hash_digest& previous, const pool_template_ptr& built,
        const template_txs_ptr& txs,
        const template_projection::ptr& projection, uint64_t generation,
        size_t moves, bool detailed) NOEXCEPT;
    void do_build(const code& ec, const system::chain::context& context,
        const system::hash_digest& previous, const pool_template_ptr& built,
        const template_txs_ptr& txs,
        const template_projection::ptr& projection, uint64_t generation,
        size_t moves, bool detailed) NOEXCEPT;
    void replace(const system::chain::context& context,
        const system::hash_digest& previous, database::pool_template& built,
        database::template_txs& txs,
        const template_projection::ptr& projection, bool detailed) NOEXCEPT;
    void complete(const code& ec) NOEXCEPT;
    void serve() NOEXCEPT;
    void handle_successors(const code& ec, const pool_templates_ptr& built,
        const template_projection::ptr& projection) NOEXCEPT;
    void do_successors(const code& ec, const pool_templates_ptr& built,
        const template_projection::ptr& projection) NOEXCEPT;
    void start_timer() NOEXCEPT;
    void handle_timer(const code& ec) NOEXCEPT;
    system::chain::view::block::cptr to_block(
        const solution& found) const NOEXCEPT;
    void submit(const work& share, found_handler&& handler) NOEXCEPT;
    void handle_submit(const code& ec, size_t height,
        const system::hash_digest& hash, bool built,
        const found_handler& handler) NOEXCEPT;
    void do_submit(const code& ec, size_t height,
        const system::hash_digest& hash, bool built,
        const found_handler& handler) NOEXCEPT;
    void set_rig(const code& ec, const database::header_link& block,
        const registration& rig, const worker& worker, const work& share,
        const rig_handler& handler) NOEXCEPT;
    void set_worker(const code& ec, const database::header_link& block,
        database::rig_id rig, const worker& worker,
        const work& share, const worker_handler& handler) NOEXCEPT;
    void set_share(const code& ec, const database::header_link& block,
        database::worker_id worker, const work& share) NOEXCEPT;
    void set_submitted(const code& ec, const database::header_link& block,
        database::worker_id worker, const work& share,
        const network::result_handler& handler) NOEXCEPT;
    void set_accepted(const database::share_link& link,
        const database::table::share::record& share,
        database::worker_id worker,
        const system::hash_digest& hash) NOEXCEPT;

    // These are thread safe.
    std::atomic<uint64_t> generation_{};

    // These are protected by strand.
    block_template::cptr held_{};
    template_projection::ptr projection_{};
    std::vector<pool_template_cptr> successors_{};
    std::vector<successor_request> pending_{};
    std::vector<block_template_handler> waiting_{};
    network::deadline::ptr timer_{};
    uint64_t built_{};
    size_t moves_{};
    size_t moved_{};
    size_t demand_{};
    bool building_{};
    bool extending_{};
    bool settled_{};
    bool drained_{};
    bool stale_{};
    bool detailed_{};
    std::chrono::steady_clock::time_point requested_{};
    std::set<database::rig_id> active_{};
    database::rig_id rigs_{};
    database::worker_id workers_{};
    size_t blocks_{};
    tally tally_{};
};

} // namespace node
} // namespace libbitcoin

#endif
