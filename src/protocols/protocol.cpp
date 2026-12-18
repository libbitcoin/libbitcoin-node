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
#include <bitcoin/node/protocols/protocol.hpp>

#include <bitcoin/node/configuration.hpp>
#include <bitcoin/node/define.hpp>

namespace libbitcoin {
namespace node {

#define CLASS protocol

using namespace std::placeholders;

// Properties.
// ----------------------------------------------------------------------------

query& protocol::archive() const NOEXCEPT
{
    return session_->archive();
}

const node::configuration& protocol::node_config() const NOEXCEPT
{
    return session_->node_config();
}

const system::settings& protocol::system_settings() const NOEXCEPT
{
    return session_->system_settings();
}

const database::settings& protocol::database_settings() const NOEXCEPT
{
    return session_->database_settings();
}

////const network::settings& protocol::network_settings() const NOEXCEPT
////{
////    return session_->network_settings();
////}

const node::settings& protocol::node_settings() const NOEXCEPT
{
    return session_->node_settings();
}

bool protocol::is_current_chain(bool confirmed) const NOEXCEPT
{
    return session_->is_current_chain(confirmed);
}

bool protocol::is_current_time(uint32_t timestamp) const NOEXCEPT
{
    return session_->is_current_time(timestamp);
}

uint64_t protocol::minimum_fee_rate() const NOEXCEPT
{
    return is_current_chain(true) ? node_settings().pool.minimum_fee_rate_() :
        system_settings().max_money();
}

time_t protocol::start_time() const NOEXCEPT
{
    return session_->start_time();
}

size_t protocol::channel_count() const NOEXCEPT
{
    return session_->channel_count();
}

size_t protocol::inbound_channel_count() const NOEXCEPT
{
    return session_->inbound_channel_count();
}

// Methods.
// ----------------------------------------------------------------------------

void protocol::get_template(bool detailed,
    block_template_handler&& handler) NOEXCEPT
{
    session_->get_template(detailed, std::move(handler));
}

void protocol::get_successor(uint64_t sequence, size_t height,
    successor_handler&& handler) NOEXCEPT
{
    session_->get_successor(sequence, height, std::move(handler));
}

void protocol::demand_template(bool demand) NOEXCEPT
{
    session_->demand_template(demand);
}

uint64_t protocol::template_generation() const NOEXCEPT
{
    return session_->template_generation();
}

void protocol::estimate(size_t target, estimate_mode mode,
    estimate_handler&& handler) NOEXCEPT
{
    session_->estimate(target, mode, std::move(handler));
}

void protocol::get_projection(size_t count,
    projection_handler&& handler) NOEXCEPT
{
    session_->get_projection(count, std::move(handler));
}

void protocol::get_top_state(state_handler&& handler) NOEXCEPT
{
    session_->get_top_state(std::move(handler));
}

void protocol::get_confirmable_txs(bool conflicts,
    confirmable_txs_handler&& handler) NOEXCEPT
{
    session_->get_confirmable_txs(conflicts, std::move(handler));
}

void protocol::get_confirmable_fees(bool conflicts,
    confirmable_fees_handler&& handler) NOEXCEPT
{
    session_->get_confirmable_fees(conflicts, std::move(handler));
}

void protocol::get_unconfirmed_totals(const pool_receipts_cptr& receipts,
    database::pool_outcome outcome,
    unconfirmed_totals_handler&& handler) NOEXCEPT
{
    session_->get_unconfirmed_totals(receipts, outcome, std::move(handler));
}

void protocol::get_pool_states(const tx_links_cptr& links,
    bool conflicts, pool_states_handler&& handler) NOEXCEPT
{
    session_->get_pool_states(links, conflicts, std::move(handler));
}

void protocol::get_unconfirmed_states(const tx_links_cptr& links,
    const pool_receipts_cptr& receipts, database::pool_outcome outcome,
    pool_states_handler&& handler) NOEXCEPT
{
    session_->get_unconfirmed_states(links, receipts, outcome,
        std::move(handler));
}

void protocol::get_pool_entries(const tx_links_cptr& links,
    bool conflicts, pool_entries_handler&& handler) NOEXCEPT
{
    session_->get_pool_entries(links, conflicts, std::move(handler));
}

void protocol::get_pool_components(const pool_receipts_cptr& receipts,
    pool_components_handler&& handler) NOEXCEPT
{
    session_->get_pool_components(receipts, std::move(handler));
}

void protocol::get_confirmable_entries(bool conflicts,
    pool_entries_handler&& handler) NOEXCEPT
{
    session_->get_confirmable_entries(conflicts, std::move(handler));
}

void protocol::get_confirmable_times(bool conflicts,
    pool_times_handler&& handler) NOEXCEPT
{
    session_->get_confirmable_times(conflicts, std::move(handler));
}

void protocol::get_confirmable_relatives(const tx_links_cptr& links,
    bool ancestors, bool conflicts,
    confirmable_txs_handler&& handler) NOEXCEPT
{
    session_->get_confirmable_relatives(links, ancestors, conflicts,
        std::move(handler));
}

void protocol::get_relative_entries(const tx_links_cptr& links,
    bool ancestors, bool conflicts,
    pool_entries_handler&& handler) NOEXCEPT
{
    session_->get_relative_entries(links, ancestors, conflicts,
        std::move(handler));
}

// Events subscription.
// ----------------------------------------------------------------------------

size_t protocol::address_count() const NOEXCEPT
{
    return session_->address_count();
}

void protocol::connect(const network::config::endpoint& endpoint) NOEXCEPT
{
    session_->connect(endpoint);
}

void protocol::connect(const network::config::endpoint& endpoint,
    network::net::channel_notifier&& handler) NOEXCEPT
{
    session_->connect(endpoint, std::move(handler));
}

bool protocol::suspended() const NOEXCEPT
{
    return session_->suspended();
}

void protocol::suspend(const code& ec) NOEXCEPT
{
    session_->suspend(ec);
}

bool protocol::resume() NOEXCEPT
{
    return session_->resume();
}

// Organizers.
// ----------------------------------------------------------------------------

void protocol::organize(const system::chain::header::cptr& header,
    organize_handler&& handler) NOEXCEPT
{
    session_->organize(header, std::move(handler));
}

void protocol::organize(const system::chain::header::cptr& header,
    bool milestone, organize_handler&& handler) NOEXCEPT
{
    session_->organize(header, milestone, std::move(handler));
}

void protocol::organize_compact(const system::chain::header::cptr& header,
    organize_handler&& handler) NOEXCEPT
{
    session_->organize_compact(header, std::move(handler));
}

void protocol::organize_submitted(const system::chain::header::cptr& header,
    const system::chain::view::block::cptr& block, bool milestone,
    organize_handler&& handler) NOEXCEPT
{
    session_->organize_submitted(header, block, milestone,
        std::move(handler));
}

void protocol::prioritize(const system::hash_digest& hash,
    organize_handler&& handler) NOEXCEPT
{
    session_->prioritize(hash, std::move(handler));
}

void protocol::get_minimum_work(work_handler&& handler) NOEXCEPT
{
    session_->get_minimum_work(std::move(handler));
}

void protocol::get_branch_state(const system::hash_digest& previous,
    branch_handler&& handler) NOEXCEPT
{
    session_->get_branch_state(previous, std::move(handler));
}

void protocol::submit(const system::chain::transactions_cptr& txs, bool test,
    submit_handler&& handler) NOEXCEPT
{
    session_->submit(txs, test, std::move(handler));
}

void protocol::submit_announced(const system::chain::transactions_cptr& txs,
    size_t slot, submit_handler&& handler) NOEXCEPT
{
    session_->submit_announced(txs, slot, std::move(handler));
}

void protocol::submit_compact(const system::chain::transactions_cptr& txs,
    database::tx_links&& links, const database::header_link& link,
    submit_handler&& handler) NOEXCEPT
{
    session_->submit_compact(txs, std::move(links), link, std::move(handler));
}

bool protocol::archive_block(code& ec,
    const system::chain::view::block::cptr& block,
    const database::header_link& link, bool strong, bool bypass, size_t height,
    bool prune, network::result_handler&& handler) NOEXCEPT
{
    return session_->archive_block(ec, block, link, strong, bypass, height,
        prune, std::move(handler));
}

void protocol::subscribe_chase(event_notifier&& handler) NOEXCEPT
{
    // This is a shared instance multiply-derived from network::protocol.
    const auto self = dynamic_cast<network::protocol&>(*this)
        .shared_from_sibling<node::protocol, network::protocol>();

    event_completer completer = std::bind(&protocol::handle_subscribed, self,
        _1, _2);

    session_->subscribe_chase(std::move(handler),
        std::bind(&protocol::handle_subscribe,
            self, _1, _2, std::move(completer)));
}

// private
void protocol::handle_subscribe(const code& ec, object_key key,
    const event_completer& complete) NOEXCEPT
{
    // The key member is protected by one event subscription per protocol.
    BC_ASSERT_MSG(is_zero(key_), "unsafe access");

    // Protocol stop is thread safe.
    if (ec)
    {
        channel_->stop(ec);
        return;
    }

    key_ = key;
    complete(ec, key_);
}

void protocol::handle_subscribed(const code& ec, object_key key) NOEXCEPT
{
    // This is a shared instance multiply-derived from network::protocol.
    const auto self = dynamic_cast<network::protocol&>(*this)
        .shared_from_sibling<node::protocol, network::protocol>();

    network::io::post(channel_->strand(),
        std::bind(&protocol::subscribed, self, ec, key));
}

void protocol::subscribed(const code& ec, object_key) NOEXCEPT
{
    BC_ASSERT(channel_->stranded());

    // Unsubscriber race is ok.
    if (channel_->stopped() || ec)
        unsubscribe_chase();
}

// As this has no completion handler resubscription is not allowed.
void protocol::unsubscribe_chase() NOEXCEPT
{
    session_->unsubscribe_chase(key_);
    key_ = {};
}

object_key protocol::events_key() const NOEXCEPT
{
    return key_;
}

void protocol::notify(const code& ec, event_value value) const NOEXCEPT
{
    session_->notify(ec, value);
}

void protocol::notify_one(object_key key, const code& ec,
    event_value value) const NOEXCEPT
{
    session_->notify_one(key, ec, value);
}

} // namespace node
} // namespace libbitcoin
