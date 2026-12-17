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
#ifndef LIBBITCOIN_NODE_PROTOCOLS_PROTOCOL_TRANSACTION_OUT_106_HPP
#define LIBBITCOIN_NODE_PROTOCOLS_PROTOCOL_TRANSACTION_OUT_106_HPP

#include <bitcoin/node/define.hpp>
#include <bitcoin/node/protocols/protocol_peer.hpp>

namespace libbitcoin {
namespace node {
    
class BCN_API protocol_transaction_out_106
  : public node::protocol_peer,
    protected network::tracker<protocol_transaction_out_106>
{
public:
    typedef std::shared_ptr<protocol_transaction_out_106> ptr;

    protocol_transaction_out_106(const auto& session,
        const network::channel::ptr& channel) NOEXCEPT
      : node::protocol_peer(session, channel),
        network::tracker<protocol_transaction_out_106>(session->log),
        node_witness_(session->node_settings().provide_witness)
    {
    }

    /// Start protocol (strand required).
    void start() NOEXCEPT override;

    /// The channel is stopping (called on strand by stop subscription).
    void stopping(const code& ec) NOEXCEPT override;

protected:
    using relay_items = chases::relay::items;
    using inventory_items = network::messages::peer::inventory_items;
    using inventory_item = network::messages::peer::inventory_item;

    /// The inventory type of tx announcements sent to the peer.
    virtual type_id inventory_type() const NOEXCEPT;

    /// The hash by which the tx is announced to the peer.
    virtual system::hash_digest tx_identifier(
        transaction_t link) const NOEXCEPT;

    /// The tx of a tx inventory item, terminal if not archived.
    virtual database::tx_link to_transaction(
        const inventory_item& item) const NOEXCEPT;

    /// Handle chaser events.
    virtual bool handle_chase(const code& ec, event_value value) NOEXCEPT;
    void subscribed(const code& ec, object_key key) NOEXCEPT override;

    /// Announce the relayed txs with the channel's slot in the word.
    virtual bool do_announce(
        const std::shared_ptr<const relay_items>& txs) NOEXCEPT;

    /// The channel's relay slot is in the word.
    virtual bool is_relayed(uint64_t slots) const NOEXCEPT;

    virtual bool handle_receive_get_data(const code& ec,
        const network::messages::peer::get_data::cptr& message) NOEXCEPT;
    virtual void send_transaction(const code& ec, size_t index,
        const network::messages::peer::get_data::cptr& message,
        const gate_t::ptr& gate) NOEXCEPT;

    /// The item cannot be served, false terminates the send loop.
    virtual bool handle_unservable(const inventory_item& item) NOEXCEPT;

    /// Replies not_found with the accumulated items, false if none.
    virtual bool report_unservable(size_t index,
        const network::messages::peer::get_data::cptr& message,
        const gate_t::ptr& gate) NOEXCEPT;

    /// Queue the tx for announcement, unless known to the peer.
    virtual bool announce(const system::hash_digest& hash) NOEXCEPT;

    /// Announce the queued txs unless an announcement is being written.
    virtual void do_flush() NOEXCEPT;
    virtual void handle_flush(const code& ec) NOEXCEPT;

private:
    void send_queued() NOEXCEPT;

    // These are thread safe.
    const bool node_witness_;

    // These are protected by strand.
    inventory_items queued_{};
    bool writing_{};
};

} // namespace node
} // namespace libbitcoin

#endif
