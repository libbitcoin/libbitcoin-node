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
#ifndef LIBBITCOIN_NODE_CHASERS_CHASER_HPP
#define LIBBITCOIN_NODE_CHASERS_CHASER_HPP

#include <bitcoin/node/configuration.hpp>
#include <bitcoin/node/define.hpp>

namespace libbitcoin {
namespace node {

class full_node;

/// Abstract base chaser for thread safe chain state management classes.
/// Chasers impose order on blockchain/pool construction as necessary.
/// Each chaser operates on own strand, implemented here, allowing concurrent
/// chaser operations to extent threads are available.
/// Events are passed between chasers using full_node shared notifier.
/// Unlike protocols, chasers can stop node.
class BCN_API chaser
  : public network::reporter
{
public:
    DELETE_COPY_MOVE_DESTRUCT(chaser);

    /// Should be called from node strand.
    virtual code start() NOEXCEPT = 0;

    /// Override to capture non-blocking stopping.
    virtual void stopping(const code& ec) NOEXCEPT;

    /// Override to capture blocking stop.
    virtual void stop() NOEXCEPT;
    
protected:
    /// Abstract base class protected construct.
    chaser(full_node& node) NOEXCEPT;

    /// Binders.
    /// -----------------------------------------------------------------------

    /// Bind a method (use BIND).
    template <class Derived, typename Method, typename... Args>
    auto bind(Method&& method, Args&&... args) NOEXCEPT
    {
        return BIND_TO(method, args);
    }

    /// Post a method to channel strand (use POST).
    template <class Derived, typename Method, typename... Args>
    auto post(Method&& method, Args&&... args) NOEXCEPT
    {
        return network::io::post(strand(), BIND_TO(method, args));
    }

    /// Methods.
    /// -----------------------------------------------------------------------

    /// Node threadpool is stopped and may still be joining.
    virtual bool closed() const NOEXCEPT;

    /// Network connections are suspended (incoming and/or outgoing).
    virtual bool suspended() const NOEXCEPT;

    /// Suspend all existing and future network connections.
    /// Race condition could result in unsuspended connection.
    virtual code fault(const code& ec)  NOEXCEPT;

    /// Resume all network connections.
    virtual void resume() NOEXCEPT;

    /// Trim the store, suspends and resumes network.
    virtual code trim(const store::event_handler& handler) NOEXCEPT;

    /// Snapshot the store, suspends and resumes network.
    virtual code snapshot(const store::event_handler& handler) NOEXCEPT;

    /// Reset store disk full condition.
    virtual code reload(const store::event_handler& handler) NOEXCEPT;

    /// Archive and associate txs of identified block (see full_node).
    virtual bool archive_block(code& ec,
        const system::chain::view::block::cptr& block,
        const database::header_link& link, bool strong, bool bypass,
        size_t height, bool prune,
        network::result_handler&& handler) NOEXCEPT;

    /// Mining.
    /// -----------------------------------------------------------------------

    /// Build a template of pooled txs, parents first, and its height.
    virtual void request_template(bool detailed,
        template_handler&& handler) NOEXCEPT;

    /// Build the blocks after the projection of a template, to count.
    virtual void request_successors(
        const template_projection::ptr& projection, size_t count,
        successors_handler&& handler) NOEXCEPT;

    /// Compact the pool of rows that cannot confirm.
    virtual void request_compaction() NOEXCEPT;

    /// Organize a submitted header and archive its block (see full_node).
    virtual void organize_submitted(
        const system::chain::header::cptr& header,
        const system::chain::view::block::cptr& block, bool milestone,
        organize_handler&& handler) NOEXCEPT;

    /// Count of changes to the pool.
    virtual uint64_t pool_generation() const NOEXCEPT;

    /// Events.
    /// -----------------------------------------------------------------------

    /// Call from chaser start methods (requires node strand).
    virtual object_key subscribe_chase(event_notifier&& handler) NOEXCEPT;

    /// Set event (does not require node strand).
    virtual void notify(const code& ec, event_value value) const NOEXCEPT;

    /// Set event to one subscriber (does not require node strand).
    virtual void notify_one(object_key key, const code& ec,
        event_value value) const NOEXCEPT;

    /// Broadcasts.
    /// -----------------------------------------------------------------------

    /// Broadcast a wire tx|block to subscribed channels.
    virtual void broadcast(
        const network::wire_tx::cptr& message) const NOEXCEPT;
    virtual void broadcast(
        const network::wire_block::cptr& message) const NOEXCEPT;

    /// Some channel demands wire tx|block broadcasts.
    virtual bool wire_tx_demanded() const NOEXCEPT;

    /// Broadcast a diagnostics round to the peer channels.
    virtual void broadcast(
        const network::diagnostics::cptr& message) const NOEXCEPT;

    /// Closed peer channel totals with the active channel identifiers.
    virtual void fetch_totals(network::net::totals::handler&& handler) NOEXCEPT;

    /// The number of pooled addresses by address type.
    virtual network::config::address_counts address_counts() const NOEXCEPT;

    /// Lowest rate (per virtual kilobyte) confirmed by the target block.
    virtual void estimate(size_t target, estimate_mode mode,
        estimate_handler&& handler) NOEXCEPT;

    /// The totals of the mining pool.
    virtual void get_tally(mining_pool::tally_handler&& handler) NOEXCEPT;

    /// Connected channels by service value.
    virtual std::vector<size_t> service_connections() const NOEXCEPT;
    virtual bool wire_block_demanded() const NOEXCEPT;

    /// Strand.
    /// -----------------------------------------------------------------------

    /// The chaser's strand (on the network threadpool).
    virtual network::io::strand& strand() NOEXCEPT;

    /// True if the current thread is on the chaser strand.
    virtual bool stranded() const NOEXCEPT;

    /// Properties.
    /// -----------------------------------------------------------------------

    /// Thread safe synchronous archival interface.
    query& archive() const NOEXCEPT;

    /// Configuration settings for all libraries.
    const node::configuration& node_config() const NOEXCEPT;
    const system::settings& system_settings() const NOEXCEPT;
    const database::settings& database_settings() const NOEXCEPT;
    const network::settings& network_settings() const NOEXCEPT;
    const node::settings& node_settings() const NOEXCEPT;

    /// Top candidate|confirmed is within configured span from current time.
    bool is_current_chain(bool confirmed) const NOEXCEPT;

    /// Header timestamp is within configured span from current time.
    bool is_current_time(uint32_t timestamp) const NOEXCEPT;

    /// Header's timestamp is within configured span from current time.
    bool is_current_header(const database::header_link& link) const NOEXCEPT;

    /// The confirmed chain is confirmed to maximum height or is current.
    bool is_recent() const NOEXCEPT;

    /// The height is at or below the top checkpoint.
    bool is_under_checkpoint(size_t height) const NOEXCEPT;

    /// The height of the top checkpoint.
    size_t checkpoint() const NOEXCEPT;

    /// The node's start time.
    time_t start_time() const NOEXCEPT;

    /// Position (requires strand).
    /// -----------------------------------------------------------------------

    size_t position() const NOEXCEPT;
    void set_position(size_t height) NOEXCEPT;

private:
    // These are thread safe (mostly).
    full_node& node_;
    network::io::strand strand_;
    const size_t top_checkpoint_height_;

    // These are protected by strand.
    size_t position_{};
};

#define SUBSCRIBE_CHASE(method, ...) \
    subscribe_chase(BIND(method, __VA_ARGS__))

} // namespace node
} // namespace libbitcoin

#endif
