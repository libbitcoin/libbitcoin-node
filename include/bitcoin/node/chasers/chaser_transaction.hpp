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
#ifndef LIBBITCOIN_NODE_CHASERS_CHASER_TRANSACTION_HPP
#define LIBBITCOIN_NODE_CHASERS_CHASER_TRANSACTION_HPP

#include <array>
#include <atomic>
#include <chrono>
#include <optional>
#include <unordered_set>
#include <bitcoin/node/chasers/chaser.hpp>
#include <bitcoin/node/define.hpp>

namespace libbitcoin {
namespace node {

class full_node;

/// Chase down unconfirmed transactions.
class BCN_API chaser_transaction
  : public chaser
{
public:
    DELETE_COPY_MOVE_DESTRUCT(chaser_transaction);

    chaser_transaction(full_node& node) NOEXCEPT;

    code start() NOEXCEPT override;
    void stopping(const code& ec) NOEXCEPT override;
    void stop() NOEXCEPT override;

    /// Validate and archive submitted set, admitted prefix by prefix until one
    /// tx fails. Set is only validated when test, nothing archived.
    virtual void submit(const system::chain::transactions_cptr& txs,
        bool test, submit_handler&& handler) NOEXCEPT;

    /// Validate and archive announced set, admitted prefix by prefix, tx not
    /// accepted passed over (first such failure reported).
    virtual void submit_announced(
        const system::chain::transactions_cptr& txs, size_t slot,
        submit_handler&& handler) NOEXCEPT;

    /// Validate, archive and associate txs of identified compact block, in
    /// block order, txs filling terminal links.
    virtual void submit_compact(const system::chain::transactions_cptr& txs,
        database::tx_links&& links, const database::header_link& link,
        submit_handler&& handler) NOEXCEPT;

    /// Archive and associate txs of identified block. Not pooling, on calling
    /// thread, returning true with code. Pooling, on strand with compact
    /// blocks, returning false and handling code (thread safe).
    bool archive_block(code& ec,
        const system::chain::view::block::cptr& block,
        const database::header_link& link, bool strong, bool bypass,
        size_t height, bool prune,
        network::result_handler&& handler) NOEXCEPT override;

    /// Build a template of pooled txs, parents first, and its height.
    virtual void build_template(bool detailed,
        template_handler&& handler) NOEXCEPT;

    /// Build the blocks after the projection of a template, to count, null
    /// if the pool has been compacted since the projection.
    virtual void build_successors(const template_projection::ptr& projection,
        size_t count, successors_handler&& handler) NOEXCEPT;

    /// Compact the pool of rows that cannot confirm.
    virtual void compact_pool() NOEXCEPT;

    /// Lowest rate (per virtual kilobyte) confirmed by the target block.
    void estimate(size_t target, estimate_mode mode,
        estimate_handler&& handler) NOEXCEPT override;

    /// Chunks (rate per virtual kilobyte and chargeable weight) taken by each
    /// of count projected blocks, fewer where the pool is exhausted.
    virtual void get_projection(size_t count,
        projection_handler&& handler) NOEXCEPT;

    /// Chain state of the confirmed top.
    virtual void get_top_state(state_handler&& handler) NOEXCEPT;

    /// Tx links of the confirmable txs, in pool order.
    virtual void get_confirmable_txs(bool conflicts,
        confirmable_txs_handler&& handler) NOEXCEPT;

    /// Fee rate tuples of the confirmable txs, in pool order.
    virtual void get_confirmable_fees(bool conflicts,
        confirmable_fees_handler&& handler) NOEXCEPT;

    /// Totals of receipts by outcome, with count of its txs and count of
    /// confirmable txs, among the receipts and their spenders.
    virtual void get_unconfirmed_totals(const pool_receipts_cptr& receipts,
        database::pool_outcome outcome,
        unconfirmed_totals_handler&& handler) NOEXCEPT;

    /// State and fee of each pooled tx of links, by link.
    virtual void get_pool_states(const tx_links_cptr& links, bool conflicts,
        pool_states_handler&& handler) NOEXCEPT;

    /// As get_pool_states, by outcome of receipts.
    virtual void get_unconfirmed_states(const tx_links_cptr& links,
        const pool_receipts_cptr& receipts, database::pool_outcome outcome,
        pool_states_handler&& handler) NOEXCEPT;

    /// Entry of each confirmable tx of links, in order.
    virtual void get_pool_entries(const tx_links_cptr& links, bool conflicts,
        pool_entries_handler&& handler) NOEXCEPT;

    /// Conflict component of each pooled tx or spender of receipts in one,
    /// each once, with its outcomes to the receipts.
    virtual void get_pool_components(const pool_receipts_cptr& receipts,
        pool_components_handler&& handler) NOEXCEPT;

    /// Entries of the confirmable txs, in pool order.
    virtual void get_confirmable_entries(bool conflicts,
        pool_entries_handler&& handler) NOEXCEPT;

    /// Tx links with times of the confirmable txs, in pool order.
    virtual void get_confirmable_times(bool conflicts,
        pool_times_handler&& handler) NOEXCEPT;

    /// Tx links of the confirmable relatives of the confirmable tx of links.
    virtual void get_confirmable_relatives(const tx_links_cptr& links,
        bool ancestors, bool conflicts,
        confirmable_txs_handler&& handler) NOEXCEPT;

    /// Entries of the confirmable relatives of the confirmable tx of links.
    virtual void get_relative_entries(const tx_links_cptr& links,
        bool ancestors, bool conflicts,
        pool_entries_handler&& handler) NOEXCEPT;

    /// Count of changes to the pool (thread safe).
    uint64_t pool_generation() const NOEXCEPT override;

    /// Subscribe to pool scans (notified on the strand).
    virtual void subscribe_pool(pool_notifier&& handler) NOEXCEPT;

    /// Reserve a free slot of the tier, relay_slots if none (thread safe).
    virtual size_t reserve_relay(relay_tier tier) NOEXCEPT;

    /// Start relay to slot, its channel notified by events key.
    virtual void activate_relay(size_t slot, object_key key) NOEXCEPT;

    /// Release the relay slot, free once cleared from the marks.
    virtual void release_relay(size_t slot) NOEXCEPT;

    /// Set the fee rate of the slot's peer, a fall sweeping the pool to it.
    virtual void set_relay_rate(size_t slot, uint64_t rate) NOEXCEPT;

    /// Mark the pooled txs as held by the slot's peer.
    virtual void set_relayed(size_t slot,
        database::tx_links&& links) NOEXCEPT;

    /// Relay to the slot's peer the pooled txs it lacks that clear its rate.
    virtual void relay_pool(size_t slot) NOEXCEPT;

protected:
    using chaser::broadcast;

    /// Post a method in base or derived class in parallel (use PARALLEL).
    template <class Derived, typename Method, typename... Args>
    inline auto parallel(Method&& method, Args&&... args) NOEXCEPT
    {
        return network::io::post(validation_threadpool_.service(),
            BIND_TO(method, args));
    }

    virtual bool handle_chase(const code& ec, event_value value) NOEXCEPT;

    virtual void do_submit(const system::chain::transactions_cptr& txs,
        bool test, bool announced, size_t slot,
        const submit_handler& handler) NOEXCEPT;
    virtual void do_submit_compact(
        const system::chain::transactions_cptr& txs,
        const database::tx_links& links, const database::header_link& link,
        const submit_handler& handler) NOEXCEPT;
    virtual void do_archive_block(
        const system::chain::view::block::cptr& block,
        const database::header_link& link, bool strong, bool bypass,
        size_t height, bool prune,
        const network::result_handler& handler) NOEXCEPT;
    virtual void do_build_template(bool detailed,
        const template_handler& handler) NOEXCEPT;
    virtual void do_build_successors(
        const template_projection::ptr& projection, size_t count,
        const successors_handler& handler) NOEXCEPT;
    virtual void do_estimate(size_t target, estimate_mode mode,
        const estimate_handler& handler) NOEXCEPT;
    virtual void do_get_projection(size_t count,
        const projection_handler& handler) NOEXCEPT;
    virtual void do_get_top_state(
        const state_handler& handler) NOEXCEPT;
    virtual void do_get_confirmable_txs(bool conflicts,
        const confirmable_txs_handler& handler) NOEXCEPT;
    virtual void do_get_confirmable_fees(bool conflicts,
        const confirmable_fees_handler& handler) NOEXCEPT;
    virtual void do_get_unconfirmed_totals(const pool_receipts_cptr& receipts,
        database::pool_outcome outcome,
        const unconfirmed_totals_handler& handler) NOEXCEPT;
    virtual void do_get_pool_states(const tx_links_cptr& links, bool conflicts,
        const pool_states_handler& handler) NOEXCEPT;
    virtual void do_get_unconfirmed_states(const tx_links_cptr& links,
        const pool_receipts_cptr& receipts, database::pool_outcome outcome,
        const pool_states_handler& handler) NOEXCEPT;
    virtual void do_get_pool_entries(const tx_links_cptr& links,
        bool conflicts, const pool_entries_handler& handler) NOEXCEPT;
    virtual void do_get_pool_components(const pool_receipts_cptr& receipts,
        const pool_components_handler& handler) NOEXCEPT;
    virtual void do_get_confirmable_entries(bool conflicts,
        const pool_entries_handler& handler) NOEXCEPT;
    virtual void do_get_confirmable_times(bool conflicts,
        const pool_times_handler& handler) NOEXCEPT;
    virtual void do_get_confirmable_relatives(const tx_links_cptr& links,
        bool ancestors, bool conflicts,
        const confirmable_txs_handler& handler) NOEXCEPT;
    virtual void do_get_relative_entries(const tx_links_cptr& links,
        bool ancestors, bool conflicts,
        const pool_entries_handler& handler) NOEXCEPT;

    /// Confirmable tx of links, not_found if none.
    virtual code get_confirmable(database::tx_link& out,
        const database::tx_links& links, bool conflicts) NOEXCEPT;

    /// Recompute pool context and sweep index by it if due, closing pool if not
    /// current or context not reusable, and map scan starts: built once
    /// current, extended by block until pooling, and remapped when block
    /// archived before latch is organized.
    virtual void do_bump() NOEXCEPT;

    /// Bump, then reorganize blocks popped since pool top, top that of store.
    virtual void do_start() NOEXCEPT;

    /// Retain the pool subscription.
    virtual void do_subscribe_pool(const pool_notifier& handler) NOEXCEPT;

    /// Relay slot management.
    virtual void do_activate_relay(size_t slot, object_key key) NOEXCEPT;
    virtual void do_release_relay(size_t slot) NOEXCEPT;
    virtual void do_set_relay_rate(size_t slot, uint64_t rate) NOEXCEPT;
    virtual void do_set_relayed(size_t slot,
        const database::tx_links& links) NOEXCEPT;
    virtual void do_relay_pool(size_t slot) NOEXCEPT;

    /// Sweep pool to one slot owed a sweep, then post for next.
    virtual void do_sweep_relay() NOEXCEPT;

    /// Apply the organized block to the pool index, then bump.
    virtual void do_organized(header_t link) NOEXCEPT;

    /// Announce the current block as settled in the pool.
    virtual void do_block(header_t link) NOEXCEPT;

    /// Apply the reorganized block to the pool index and pool its unpooled txs.
    virtual void do_reorganized(header_t link) NOEXCEPT;

    /// Map scan starts from the confirmed top (scan threadpool).
    virtual void do_scan(const database::header_link& top, size_t bound,
        bool remap) NOEXCEPT;

    /// Complete the scan start map.
    virtual void do_scanned(bool mapped) NOEXCEPT;

    /// Revalidate the pooled txs under the context (revalidation threadpool).
    virtual void do_revalidate(const tx_links_cptr& links,
        const system::chain::context& ctx) NOEXCEPT;

    /// Restore the pooled txs that passed, if the context still holds.
    virtual void do_revalidated(const tx_links_cptr& links,
        const system::data_chunk& passed, const std::vector<size_t>& sigops,
        const system::chain::context& ctx) NOEXCEPT;

    // Override base class strand because it sits on the network thread pool.
    network::io::strand& strand() NOEXCEPT override;
    bool stranded() const NOEXCEPT override;

private:
    // Group of a tx that is not running.
    static constexpr size_t ungrouped = max_size_t;

    // A set under submission, its running groups and outcome.
    struct submission
    {
        system::chain::transactions_cptr txs;
        size_t slot;
        uint32_t time;
        bool test;
        bool announced;
        submit_handler handler{};
        system::chain::context ctx{};
        std::chrono::steady_clock::time_point begin{};
        std::vector<size_t> reserved{};
        std::vector<code> accepted{};
        code checked{};
        std::vector<bool> stored{};
        std::vector<size_t> sigops_of{};
        std::unordered_set<system::hash_digest> held{};
        database::pool_graph graph{};
        std::vector<size_t> candidates{};
        std::vector<size_t> groups{};
        std::vector<bool> given{};
        system::pool::algorithm::change_t change{};
        system::pool::algorithm::lack_t lack{};
        size_t lacking{ ungrouped };
        size_t tail{ ungrouped };
        bool chained{};
        std::optional<system::pool::algorithm::kept_t> trial{};
        size_t first{};
        size_t passed{};
        size_t attempts{};
        bool cleared{};
        code failure{};
    };
    using submission_ptr = std::shared_ptr<submission>;
    using submission_ptrs = std::vector<submission_ptr>;
    using hash_set = std::unordered_set<system::hash_digest>;
    using row_marks = std::vector<uint64_t>;
    using rate_slots = std::array<uint64_t, relay_slots>;
    using kept_slots = std::array<system::pool::algorithm::kept_t,
        relay_slots>;
    using key_slots = std::array<object_key, relay_slots>;

    static size_t to_rate(const system::chain::transaction& tx) NOEXCEPT;
    system::pool::algorithm::totals_t block_limit() const NOEXCEPT;

    // Chain state of top, the held state advanced by top, else from store.
    system::chain::chain_state::cptr top_state(const database::header_link& top,
        size_t height) NOEXCEPT;

    // Submission steps.
    void enter(const submission_ptr& set) NOEXCEPT;
    void do_validate(const submission_ptr& set) NOEXCEPT;
    void do_validated(const submission_ptr& set) NOEXCEPT;
    void complete(const submission_ptr& set, const code& ec,
        size_t index) NOEXCEPT;
    bool is_dependent(const submission& set) const NOEXCEPT;
    void hold(submission& set) NOEXCEPT;
    bool spends_held(const submission& set,
        const system::chain::transaction& tx) const NOEXCEPT;
    bool spends_held(const system::chain::transaction& tx) const NOEXCEPT;
    bool is_held(const system::chain::input& in) const NOEXCEPT;
    bool is_held(const database::tx_link& link) const NOEXCEPT;
    void pass_over(submission& set, size_t index, const code& ec) NOEXCEPT;
    code measure(bool& covered, submission& set,
        const std::vector<size_t>& measured) NOEXCEPT;
    code extend(bool& covered, submission& set, size_t index) NOEXCEPT;
    code divide(bool& covered, size_t& rest, submission& set, size_t index,
        bool whole) NOEXCEPT;
    code settle(submission& set, size_t group) NOEXCEPT;
    code restore(submission& set) NOEXCEPT;
    code clear(size_t& at, submission& set, size_t group) NOEXCEPT;

    code check(const system::chain::transaction_cptrs& txs,
        const std::vector<bool>& stored, bool announced,
        const system::chain::context& ctx) NOEXCEPT;
    code accept(const system::chain::transaction& tx,
        const system::chain::context& ctx) NOEXCEPT;
    code admit(database::tx_link& out, const system::chain::transaction& tx,
        uint32_t time, size_t sigops) NOEXCEPT;
    code validate(bool& guarded, const system::chain::transaction& tx,
        const system::chain::context& ctx) NOEXCEPT;
    database::tx_link to_stored(
        const system::chain::transaction& tx) const NOEXCEPT;
    code fill(database::tx_link& out, const system::chain::transaction& tx,
        const system::chain::context& ctx) NOEXCEPT;
    bool set_pooled(const database::tx_link& link,
        const system::chain::transaction& tx,
        const system::chain::context& ctx) NOEXCEPT;
    code unconfirmable(const database::header_link& link, size_t height,
        const code& ec) NOEXCEPT;
    void broadcast(const system::chain::transaction& tx) const NOEXCEPT;
    void start_scan(bool remap) NOEXCEPT;
    void start_revalidation() NOEXCEPT;

    // Relay origin's txs, with ancestry, to slots whose rows kept take them.
    bool relay(const database::tx_links& links, size_t origin,
        uint64_t slots, object_key key={}) NOEXCEPT;

    // Relay confirmable txs slot lacks, in row order, as relay.
    bool sweep_relay(size_t slot) NOEXCEPT;

    // Owe slot a sweep, made now unless swept since last block.
    void owe_relay(size_t slot) NOEXCEPT;

    // Relaying slots owed a sweep and not swept since last block.
    uint64_t sweepable() const NOEXCEPT;

    // The marks of the pool row, grown with the table.
    uint64_t& marks(size_t row) NOEXCEPT;

    // Mark txs and unconfirmed ancestry held by slot, asked of its rows kept.
    bool set_held(size_t slot, const database::tx_links& links) NOEXCEPT;

    // Mark pooled txs of block held by every reserved slot.
    void set_held(header_t link) NOEXCEPT;

    // Carry marks to rows of txs pooled again from row on.
    void follow(size_t row) NOEXCEPT;

    // The pool index follows blocks (pooling store and relay enabled).
    bool is_indexing() const NOEXCEPT;

    // A validation under the context holds at a later block.
    bool reusable(const system::chain::context& ctx) const NOEXCEPT;

    // Set pooled spenders of block's txs not validated, parent pool top.
    bool unvalidate(header_t link) NOEXCEPT;

    // Pool block's unpooled txs under its context, false if faulted.
    bool repool(header_t link) NOEXCEPT;

    // A validation under the context holds under the pool context.
    bool is_sufficient(const system::chain::context& ctx) const NOEXCEPT;

    // Sweep the index by the pool context if due, false on store failure.
    bool sweep() NOEXCEPT;

    // Rows kept follow the index if due, false on store failure.
    bool renew() NOEXCEPT;

    // Rows kept for slot follow the index if due, false on store failure.
    bool renew(size_t slot) NOEXCEPT;

    // Hold arrivals of the interval closed by block, false on store failure.
    bool arrive() NOEXCEPT;

    // Compact the pool at its confirmed top, carrying relay marks.
    void do_compact() NOEXCEPT;
    static uint64_t arriving(const query::pool_arrivals& arrivals,
        uint64_t rate, size_t count, estimate_mode mode) NOEXCEPT;
    static size_t blocks_of(size_t target, estimate_mode mode) NOEXCEPT;
    static uint64_t room_of(uint64_t space, uint32_t room,
        estimate_mode mode) NOEXCEPT;

    // Project count blocks, continuing the projection while it is held.
    bool project(size_t count) NOEXCEPT;

    // Notify pool subscribers of scan, timed from its start, and fire its
    // event (other than for coverage, which fires only when it clears).
    using time_point = std::chrono::steady_clock::time_point;
    static time_point now() NOEXCEPT;
    void report(pool_scan scan, const time_point& start) NOEXCEPT;

    // Fire the event with the microseconds since the start.
    void fire_span(events event, const time_point& start) NOEXCEPT;

    // Pool context, its chain position and the sweep that follows it.
    struct context_state
    {
        system::chain::context pool{};
        system::chain::chain_state::cptr state{};
        system::hash_digest previous{};
        database::header_link top{};
        bool due{ true };
        bool revalidating{};
        bool unvalidated{};
        system::chain::context retried{};
    };

    // Projection held across estimates and the arrivals it draws on.
    struct estimate_state
    {
        bool estimating{};
        bool seeded{};
        size_t height{};
        time_point estimated{};
        query::pool_projection projection{};
        query::pool_arrivals arrivals{};
    };

    // Relay slots with their rates, keys, row marks and rows kept.
    struct relay_state
    {
        row_marks marks{};
        rate_slots rates{};
        key_slots keys{};
        kept_slots kept{};
        uint64_t due{};
        uint64_t unasked{};
        uint64_t relaying{};
        uint64_t owed{};
        uint64_t swept{};
        bool sweeping{};
    };

    // Txs under validation, and sets waiting on them.
    struct submit_state
    {
        hash_set validating{};
        submission_ptrs waiting{};
    };

    // Pool rows kept as covered, and whether due to follow the index.
    struct cover_state
    {
        system::pool::algorithm::kept_t kept{};
        bool due{ true };
    };

    // These are not thread safe.
    network::threadpool transaction_threadpool_;
    network::threadpool validation_threadpool_;

    // These are thread safe.
    network::io::strand transaction_strand_;
    network::threadpool scan_threadpool_;
    network::threadpool revalidation_threadpool_;
    stopper stopping_{};
    std::atomic_bool pooling_{};
    std::atomic<size_t> writers_{};
    std::atomic<uint64_t> reserved_{};
    std::atomic<uint64_t> generation_{};
    const uint64_t outbound_excluded_;
    const uint64_t inbound_excluded_;

    // These are protected by strand.
    pool_subscriber subscriber_{};
    context_state context_{};
    estimate_state estimate_{};
    relay_state relay_{};
    submit_state submit_{};
    cover_state cover_{};
    query::pool_resolution resolution_{};
    uint64_t compactions_{};
    bool scanning_{};
};

} // namespace node
} // namespace libbitcoin

#endif
