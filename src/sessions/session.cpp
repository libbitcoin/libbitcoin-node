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
#include <bitcoin/node/sessions/session.hpp>

#include <bitcoin/node/configuration.hpp>
#include <bitcoin/node/define.hpp>
#include <bitcoin/node/full_node.hpp>

namespace libbitcoin {
namespace node {

using namespace system::chain;
using namespace database;
using namespace network;

BC_PUSH_WARNING(NO_THROW_IN_NOEXCEPT)

session::session(full_node& node) NOEXCEPT
  : node_(node)
{
}

// Organizers.
// ----------------------------------------------------------------------------

void session::organize(const header::cptr& header,
    organize_handler&& handler) NOEXCEPT
{
    node_.organize(header, std::move(handler));
}

void session::organize(const header::cptr& header, bool milestone,
    organize_handler&& handler) NOEXCEPT
{
    node_.organize(header, milestone, std::move(handler));
}

void session::organize_compact(const header::cptr& header,
    organize_handler&& handler) NOEXCEPT
{
    node_.organize_compact(header, std::move(handler));
}

void session::organize_submitted(const header::cptr& header,
    const system::chain::view::block::cptr& block, bool milestone,
    organize_handler&& handler) NOEXCEPT
{
    node_.organize_submitted(header, block, milestone, std::move(handler));
}

void session::prioritize(const hash_digest& hash,
    organize_handler&& handler) NOEXCEPT
{
    node_.prioritize(hash, std::move(handler));
}

void session::submit(const transactions_cptr& txs, bool test,
    submit_handler&& handler) NOEXCEPT
{
    node_.submit(txs, test, std::move(handler));
}

void session::submit_announced(const transactions_cptr& txs, size_t slot,
    submit_handler&& handler) NOEXCEPT
{
    node_.submit_announced(txs, slot, std::move(handler));
}

void session::submit_compact(const transactions_cptr& txs,
    database::tx_links&& links, const database::header_link& link,
    submit_handler&& handler) NOEXCEPT
{
    node_.submit_compact(txs, std::move(links), link, std::move(handler));
}

bool session::archive_block(code& ec,
    const system::chain::view::block::cptr& block,
    const database::header_link& link, bool strong, bool bypass, size_t height,
    bool prune, network::result_handler&& handler) NOEXCEPT
{
    return node_.archive_block(ec, block, link, strong, bypass, height,
        prune, std::move(handler));
}

void session::get_minimum_work(work_handler&& handler) NOEXCEPT
{
    node_.get_minimum_work(std::move(handler));
}

void session::get_branch_state(const system::hash_digest& previous,
    branch_handler&& handler) NOEXCEPT
{
    node_.get_branch_state(previous, std::move(handler));
}

void session::get_hashes(map_handler&& handler) NOEXCEPT
{
    node_.get_hashes(std::move(handler));
}

void session::put_hashes(const map_ptr& map,
    network::result_handler&& handler) NOEXCEPT
{
    node_.put_hashes(map, std::move(handler));
}

void session::get_unfilled(header_t link, map_handler&& handler) NOEXCEPT
{
    node_.get_unfilled(link, std::move(handler));
}

bool session::reserve_compact() NOEXCEPT
{
    return node_.reserve_compact();
}

void session::release_compact() NOEXCEPT
{
    node_.release_compact();
}

bool session::request_mempool() const NOEXCEPT
{
    return false;
}

relay_tier session::relay_tier_() const NOEXCEPT
{
    return relay_tier::inbound;
}

size_t session::reserve_relay() NOEXCEPT
{
    return node_.reserve_relay(relay_tier_());
}

void session::activate_relay(size_t slot, object_key key) NOEXCEPT
{
    node_.activate_relay(slot, key);
}

void session::release_relay(size_t slot) NOEXCEPT
{
    node_.release_relay(slot);
}

void session::set_relay_rate(size_t slot, uint64_t rate) NOEXCEPT
{
    node_.set_relay_rate(slot, rate);
}

void session::set_relayed(size_t slot,
    database::tx_links&& links) NOEXCEPT
{
    node_.set_relayed(slot, std::move(links));
}

void session::relay_pool(size_t slot) NOEXCEPT
{
    node_.relay_pool(slot);
}

// Events.
// ----------------------------------------------------------------------------

void session::notify(const code& ec, event_value value) const NOEXCEPT
{
    node_.notify(ec, value);
}

void session::notify_one(object_key key, const code& ec,
    event_value value) const NOEXCEPT
{
    node_.notify_one(key, ec, value);
}

object_key session::subscribe_chase(event_notifier&& handler) NOEXCEPT
{
    return node_.subscribe_chase(std::move(handler));
}

void session::subscribe_chase(event_notifier&& handler,
    event_completer&& complete) NOEXCEPT
{
    node_.subscribe_chase(std::move(handler), std::move(complete));
}

void session::unsubscribe_chase(object_key key) NOEXCEPT
{
    node_.unsubscribe_chase(key);
}

// Methods.
// ----------------------------------------------------------------------------

void session::get_template(bool detailed,
    block_template_handler&& handler) NOEXCEPT
{
    node_.get_template(detailed, std::move(handler));
}

void session::get_successor(uint64_t sequence, size_t height,
    successor_handler&& handler) NOEXCEPT
{
    node_.get_successor(sequence, height, std::move(handler));
}

void session::demand_template(bool demand) NOEXCEPT
{
    node_.demand_template(demand);
}

uint64_t session::template_generation() const NOEXCEPT
{
    return node_.template_generation();
}

void session::register_rig(const mining_pool::registration& rig,
    const mining_pool::worker& worker, const mining_pool::work& share,
    mining_pool::rig_handler&& handler) NOEXCEPT
{
    node_.register_rig(rig, worker, share, std::move(handler));
}

void session::register_worker(database::rig_id rig,
    const mining_pool::worker& worker, const mining_pool::work& share,
    mining_pool::worker_handler&& handler) NOEXCEPT
{
    node_.register_worker(rig, worker, share, std::move(handler));
}

void session::credit_share(database::worker_id worker,
    const mining_pool::work& share) NOEXCEPT
{
    node_.credit_share(worker, share);
}

void session::credit_share(database::worker_id worker,
    const mining_pool::work& share, network::result_handler&& handler) NOEXCEPT
{
    node_.credit_share(worker, share, std::move(handler));
}

void session::reject_share(database::rig_id rig,
    database::worker_id worker, rejection reason) NOEXCEPT
{
    node_.reject_share(rig, worker, reason);
}

void session::reject_share(database::rig_id rig) NOEXCEPT
{
    node_.reject_share(rig);
}

void session::deregister_rigs(const database::rig_ids& rigs,
    const code& reason) NOEXCEPT
{
    node_.deregister_rigs(rigs, reason);
}

void session::get_tally(mining_pool::tally_handler&& handler) NOEXCEPT
{
    node_.get_tally(std::move(handler));
}

void session::estimate(size_t target, estimate_mode mode,
    estimate_handler&& handler) NOEXCEPT
{
    node_.estimate(target, mode, std::move(handler));
}

void session::get_projection(size_t count,
    projection_handler&& handler) NOEXCEPT
{
    node_.get_projection(count, std::move(handler));
}

void session::get_top_state(state_handler&& handler) NOEXCEPT
{
    node_.get_top_state(std::move(handler));
}

void session::get_confirmable_txs(bool conflicts,
    confirmable_txs_handler&& handler) NOEXCEPT
{
    node_.get_confirmable_txs(conflicts, std::move(handler));
}

void session::get_confirmable_fees(bool conflicts,
    confirmable_fees_handler&& handler) NOEXCEPT
{
    node_.get_confirmable_fees(conflicts, std::move(handler));
}

void session::get_unconfirmed_totals(const pool_receipts_cptr& receipts,
    database::pool_outcome outcome,
    unconfirmed_totals_handler&& handler) NOEXCEPT
{
    node_.get_unconfirmed_totals(receipts, outcome, std::move(handler));
}

void session::get_pool_states(const tx_links_cptr& links,
    bool conflicts, pool_states_handler&& handler) NOEXCEPT
{
    node_.get_pool_states(links, conflicts, std::move(handler));
}

void session::get_unconfirmed_states(const tx_links_cptr& links,
    const pool_receipts_cptr& receipts, database::pool_outcome outcome,
    pool_states_handler&& handler) NOEXCEPT
{
    node_.get_unconfirmed_states(links, receipts, outcome, std::move(handler));
}

void session::get_pool_entries(const tx_links_cptr& links,
    bool conflicts, pool_entries_handler&& handler) NOEXCEPT
{
    node_.get_pool_entries(links, conflicts, std::move(handler));
}

void session::get_pool_components(const pool_receipts_cptr& receipts,
    pool_components_handler&& handler) NOEXCEPT
{
    node_.get_pool_components(receipts, std::move(handler));
}

void session::get_confirmable_entries(bool conflicts,
    pool_entries_handler&& handler) NOEXCEPT
{
    node_.get_confirmable_entries(conflicts, std::move(handler));
}

void session::get_confirmable_times(bool conflicts,
    pool_times_handler&& handler) NOEXCEPT
{
    node_.get_confirmable_times(conflicts, std::move(handler));
}

void session::get_confirmable_relatives(const tx_links_cptr& links,
    bool ancestors, bool conflicts,
    confirmable_txs_handler&& handler) NOEXCEPT
{
    node_.get_confirmable_relatives(links, ancestors, conflicts,
        std::move(handler));
}

void session::get_relative_entries(const tx_links_cptr& links,
    bool ancestors, bool conflicts,
    pool_entries_handler&& handler) NOEXCEPT
{
    node_.get_relative_entries(links, ancestors, conflicts,
        std::move(handler));
}

void session::performance(object_key key, uint64_t speed,
    result_handler&& handler) NOEXCEPT
{
    node_.performance(key, speed, std::move(handler));
}

// Suspensions.
// ----------------------------------------------------------------------------

void session::fault(const code& ec) NOEXCEPT
{
    node_.fault(ec);
}

// Properties.
// ----------------------------------------------------------------------------

full_node::query& session::archive() const NOEXCEPT
{
    return node_.archive();
}

const node::configuration& session::node_config() const NOEXCEPT
{
    return node_.node_config();
}

const system::settings& session::system_settings() const NOEXCEPT
{
    return node_.system_settings();
}

const database::settings& session::database_settings() const NOEXCEPT
{
    return node_.database_settings();
}

////const network::settings& session::network_settings() const NOEXCEPT
////{
////    return node_.network_settings();
////}

const node::settings& session::node_settings() const NOEXCEPT
{
    return node_.node_settings();
}

bool session::is_current_chain(bool confirmed) const NOEXCEPT
{
    return node_.is_current_chain(confirmed);
}

bool session::is_current_time(uint32_t timestamp) const NOEXCEPT
{
    return node_.is_current_time(timestamp);
}

bool session::is_recent() const NOEXCEPT
{
    return node_.is_recent();
}

time_t session::start_time() const NOEXCEPT
{
    return node_.start_time();
}

size_t session::channel_count() const NOEXCEPT
{
    return node_.channel_count();
}

size_t session::inbound_channel_count() const NOEXCEPT
{
    return node_.inbound_channel_count();
}

size_t session::address_count() const NOEXCEPT
{
    return node_.address_count();
}

void session::connect(const network::config::endpoint& endpoint) NOEXCEPT
{
    node_.connect(endpoint);
}

void session::connect(const network::config::endpoint& endpoint,
    network::net::channel_notifier&& handler) NOEXCEPT
{
    node_.connect(endpoint, std::move(handler));
}

bool session::suspended() const NOEXCEPT
{
    return node_.suspended();
}

void session::suspend(const code& ec) NOEXCEPT
{
    node_.suspend(ec);
}

bool session::resume() NOEXCEPT
{
    return node_.resume();
}

BC_POP_WARNING()

} // namespace node
} // namespace libbitcoin
