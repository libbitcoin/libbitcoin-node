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
#ifndef LIBBITCOIN_NODE_PROTOCOLS_PROTOCOL_BLOCK_IN_31800_HPP
#define LIBBITCOIN_NODE_PROTOCOLS_PROTOCOL_BLOCK_IN_31800_HPP

#include <bitcoin/node/chasers/chasers.hpp>
#include <bitcoin/node/define.hpp>
#include <bitcoin/node/protocols/protocol_performer.hpp>

namespace libbitcoin {
namespace node {
    
/// Headers-first block download (bip130 announcements via headers).
class BCN_API protocol_block_in_31800
  : public protocol_performer,
    protected network::tracker<protocol_block_in_31800>
{
public:
    typedef std::shared_ptr<protocol_block_in_31800> ptr;

    protocol_block_in_31800(const auto& session,
        const network::channel::ptr& channel, bool performance_enabled=true) NOEXCEPT
      : protocol_performer(session, channel, performance_enabled),
        network::tracker<protocol_block_in_31800>(session->log),
        top_checkpoint_height_(
            session->system_settings().top_checkpoint().height()),
        block_type_(session->node_settings().require_witness ?
            type_id::witness_block : type_id::block),
        node_pruned_(session->node_settings().limited_blocks),
        map_(chaser_download::empty_map())
    {
    }

    /// Start/stop protocol (strand required).
    void start() NOEXCEPT override;

    /// The channel is stopping (called on strand by stop subscription).
    void stopping(const code& ec) NOEXCEPT override;

protected:
    /// Handle event subscription completion.
    void subscribed(const code& ec, object_key key) NOEXCEPT override;

    /// Get published download identifiers.
    virtual void do_get_downloads(count_t count) NOEXCEPT;

    /// Handle chaser events.
    virtual bool handle_chase(const code& ec, event_value value) NOEXCEPT;

    /// Manage work splitting.
    bool is_idle() const NOEXCEPT override;
    virtual void do_purge(peer_t) NOEXCEPT;
    virtual void do_split(peer_t) NOEXCEPT;
    virtual void do_stall(peer_t) NOEXCEPT;
    virtual void do_report(count_t count) NOEXCEPT;

    /// Check incoming block message.
    virtual bool handle_receive_block(const code& ec,
        const network::messages::peer::block::cptr& message) NOEXCEPT;

private:
    code identify(const system::chain::view::block& block,
        const system::chain::context& ctx, bool bypass) const NOEXCEPT;

    void do_download(const map_ptr& map, const job::ptr& job) NOEXCEPT;
    void send_get_data(const map_ptr& map, const job::ptr& job) NOEXCEPT;
    network::messages::peer::get_data create_get_data(
        const database::associations& map) const NOEXCEPT;

    void announce(const code& ec, const system::hash_digest& hash,
        size_t height) NOEXCEPT;
    bool archived(const code& ec, const system::hash_digest& hash,
        size_t height, size_t size) NOEXCEPT;
    void handle_archive_block(const code& ec, const system::hash_digest& hash,
        size_t height, size_t size) NOEXCEPT;
    void do_archive_block(const code& ec, const system::hash_digest& hash,
        size_t height, size_t size) NOEXCEPT;

    void restore(const map_ptr& map) NOEXCEPT;
    bool is_under_checkpoint(size_t height) const NOEXCEPT;
    type_id to_block_type(const database::association& item) const NOEXCEPT;
    void handle_put_hashes(const code& ec, size_t count) NOEXCEPT;
    void handle_get_hashes(const code& ec, const map_ptr& map,
        const job::ptr& job) NOEXCEPT;

    // These are thread safe.
    const size_t top_checkpoint_height_;
    const type_id block_type_;
    const bool node_pruned_;

    // These are protected by strand.
    map_ptr map_;
    job::ptr job_{};

    std::vector<system::chain::block::cptr> blocks_{};
};

} // namespace node
} // namespace libbitcoin

#endif
