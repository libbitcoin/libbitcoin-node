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
#include <bitcoin/node/full_node.hpp>

#include <bitcoin/node/chasers/chasers.hpp>
#include <bitcoin/node/define.hpp>
#include <bitcoin/node/sessions/sessions.hpp>

namespace libbitcoin {
namespace node {

using namespace system;
using namespace database;
using namespace network;
using namespace std::placeholders;

BC_PUSH_WARNING(NO_THROW_IN_NOEXCEPT)

// Closure reasons of node and store codes, otherwise other.
static reasons::reason to_reason(const code& ec) NOEXCEPT
{
    if (node::error::error_category::contains(ec))
    {
        switch (static_cast<node::error::error_t>(ec.value()))
        {
            case node::error::slow_channel:
                return reasons::slow;
            case node::error::stalled_channel:
                return reasons::stalled;
            case node::error::exhausted_channel:
                return reasons::exhausted;
            default:
                return reasons::other_node;
        }
    }

    if (database::error::error_category::contains(ec))
        return reasons::store;

    return reasons::other;
}

// net::strand() is safe to call from constructor (non-virtual).
full_node::full_node(query& query, const configuration& configuration,
    const logger& log) NOEXCEPT
  : net(configuration.network, log, configuration.node.services_required(),
        configuration.node.services_provided()),
    config_(configuration),
    start_time_(zulu_time()),
    query_(query),
    chaser_header_(*this),
    chaser_download_(*this),
    chaser_validate_(*this),
    chaser_confirm_(*this),
    chaser_transaction_(*this),
    chaser_template_(*this),
    chaser_snapshot_(*this),
    chaser_storage_(*this),
    chaser_metrics_(*this)
{
    log.set_reasons(&to_reason);
}

full_node::~full_node() NOEXCEPT
{
}

// Sequences.
// ----------------------------------------------------------------------------

void full_node::start(result_handler&& handler) NOEXCEPT
{
    if (!query_.is_initialized())
    {
        handler(error::store_uninitialized);
        return;
    }

    if (config_.node.provide_filters && !query_.filter_enabled())
    {
        handler(error::filter_unindexed);
        return;
    }

    // Base (net) invokes do_start().
    net::start(std::move(handler));
}

void full_node::do_start(const result_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    code ec{};

    if (((ec = chaser_header_.start())) ||
        ((ec = chaser_download_.start())) ||
        ((ec = chaser_validate_.start())) ||
        ((ec = chaser_confirm_.start())) ||
        ((ec = chaser_transaction_.start())) ||
        ((ec = chaser_template_.start())) ||
        ((ec = chaser_snapshot_.start())) ||
        ((ec = chaser_storage_.start())) ||
        ((ec = chaser_metrics_.start())))
    {
        handler(ec);
        return;
    }

    net::do_start(handler);
}

void full_node::run(result_handler&& handler) NOEXCEPT
{
    // Base (net) invokes do_run().
    net::run(std::move(handler));
}

void full_node::do_run(const result_handler& handler) NOEXCEPT
{
    BC_ASSERT(stranded());

    if (closed())
    {
        handler(network::error::service_stopped);
        return;
    }

    // Bump sequential chasers to their starting heights.
    // Kicks off lagging validations even if not current.
    do_notify(error::success, chases::start{});

    // Start services after network is running.
    net::do_run(handler);
}

void full_node::close() NOEXCEPT
{
    // Base (net) invokes do_close().
    net::close();

    // Block on chaser stop (including dedicated threadpool joins).
    chaser_header_.stop();
    chaser_download_.stop();
    chaser_validate_.stop();
    chaser_confirm_.stop();
    chaser_transaction_.stop();
    chaser_template_.stop();
    chaser_snapshot_.stop();
    chaser_storage_.stop();
    chaser_metrics_.stop();
}

// Base (net) invokes do_close().
void full_node::do_close() NOEXCEPT
{
    BC_ASSERT(stranded());

    // Initiate chaser stopping (including dedicated threadpools).
    chaser_header_.stopping(network::error::service_stopped);
    chaser_download_.stopping(network::error::service_stopped);
    chaser_validate_.stopping(network::error::service_stopped);
    chaser_confirm_.stopping(network::error::service_stopped);
    chaser_transaction_.stopping(network::error::service_stopped);
    chaser_template_.stopping(network::error::service_stopped);
    chaser_snapshot_.stopping(network::error::service_stopped);
    chaser_storage_.stopping(network::error::service_stopped);
    chaser_metrics_.stopping(network::error::service_stopped);

    event_subscriber_.stop(network::error::service_stopped, chases::stop{});
    net::do_close();
}

// Organizers.
// ----------------------------------------------------------------------------

void full_node::organize(const system::chain::header::cptr& header,
    organize_handler&& handler) NOEXCEPT
{
    chaser_header_.organize(header, std::move(handler));
}

void full_node::organize(const system::chain::header::cptr& header,
    bool milestone, organize_handler&& handler) NOEXCEPT
{
    chaser_header_.organize(header, milestone, std::move(handler));
}

void full_node::organize_compact(const system::chain::header::cptr& header,
    organize_handler&& handler) NOEXCEPT
{
    chaser_header_.organize_compact(header, std::move(handler));
}

void full_node::organize_submitted(const system::chain::header::cptr& header,
    const system::chain::view::block::cptr& block, bool milestone,
    organize_handler&& handler) NOEXCEPT
{
    chaser_header_.organize_submitted(header, block, milestone,
        std::move(handler));
}

void full_node::prioritize(const system::hash_digest& hash,
    organize_handler&& handler) NOEXCEPT
{
    chaser_header_.prioritize(hash, std::move(handler));
}

void full_node::get_minimum_work(work_handler&& handler) NOEXCEPT
{
    chaser_header_.get_minimum_work(std::move(handler));
}

void full_node::get_branch_state(const system::hash_digest& previous,
    branch_handler&& handler) NOEXCEPT
{
    chaser_header_.get_branch_state(previous, std::move(handler));
}

void full_node::submit(const system::chain::transactions_cptr& txs, bool test,
    submit_handler&& handler) NOEXCEPT
{
    chaser_transaction_.submit(txs, test, std::move(handler));
}

void full_node::submit_announced(
    const system::chain::transactions_cptr& txs, size_t slot,
    submit_handler&& handler) NOEXCEPT
{
    chaser_transaction_.submit_announced(txs, slot, std::move(handler));
}

void full_node::submit_compact(const system::chain::transactions_cptr& txs,
    database::tx_links&& links, const database::header_link& link,
    submit_handler&& handler) NOEXCEPT
{
    chaser_transaction_.submit_compact(txs, std::move(links), link,
        std::move(handler));
}

bool full_node::archive_block(code& ec,
    const system::chain::view::block::cptr& block,
    const database::header_link& link, bool strong, bool bypass, size_t height,
    bool prune, result_handler&& handler) NOEXCEPT
{
    return chaser_transaction_.archive_block(ec, block, link, strong, bypass,
        height, prune, std::move(handler));
}

void full_node::build_template(bool detailed,
    template_handler&& handler) NOEXCEPT
{
    chaser_transaction_.build_template(detailed, std::move(handler));
}

void full_node::build_successors(const template_projection::ptr& projection,
    size_t count, successors_handler&& handler) NOEXCEPT
{
    chaser_transaction_.build_successors(projection, count,
        std::move(handler));
}

void full_node::compact_pool() NOEXCEPT
{
    chaser_transaction_.compact_pool();
}

void full_node::subscribe_pool(pool_notifier&& handler) NOEXCEPT
{
    chaser_transaction_.subscribe_pool(std::move(handler));
}

uint64_t full_node::pool_generation() const NOEXCEPT
{
    return chaser_transaction_.pool_generation();
}

void full_node::get_template(bool detailed,
    block_template_handler&& handler) NOEXCEPT
{
    chaser_template_.get_template(detailed, std::move(handler));
}

void full_node::get_successor(uint64_t sequence, size_t height,
    successor_handler&& handler) NOEXCEPT
{
    chaser_template_.get_successor(sequence, height, std::move(handler));
}

void full_node::demand_template(bool demand) NOEXCEPT
{
    chaser_template_.demand_template(demand);
}

uint64_t full_node::template_generation() const NOEXCEPT
{
    return chaser_template_.template_generation();
}

void full_node::register_rig(const registration& rig,
    const worker& worker, const work& share,
    rig_handler&& handler) NOEXCEPT
{
    chaser_template_.register_rig(rig, worker, share, std::move(handler));
}

void full_node::register_worker(database::rig_id rig,
    const worker& worker, const work& share,
    worker_handler&& handler) NOEXCEPT
{
    chaser_template_.register_worker(rig, worker, share, std::move(handler));
}

void full_node::credit_share(database::worker_id worker,
    const work& share) NOEXCEPT
{
    chaser_template_.credit_share(worker, share);
}

void full_node::credit_share(database::worker_id worker,
    const work& share, network::result_handler&& handler) NOEXCEPT
{
    chaser_template_.credit_share(worker, share, std::move(handler));
}

void full_node::reject_share(database::rig_id rig,
    database::worker_id worker, rejection reason) NOEXCEPT
{
    chaser_template_.reject_share(rig, worker, reason);
}

void full_node::reject_share(database::rig_id rig) NOEXCEPT
{
    chaser_template_.reject_share(rig);
}

void full_node::deregister_rigs(const database::rig_ids& rigs,
    const code& reason) NOEXCEPT
{
    chaser_template_.deregister_rigs(rigs, reason);
}

void full_node::get_tally(tally_handler&& handler) NOEXCEPT
{
    chaser_template_.get_tally(std::move(handler));
}

void full_node::get_hashes(map_handler&& handler) NOEXCEPT
{
    chaser_download_.get_hashes(std::move(handler));
}

void full_node::put_hashes(const map_ptr& map,
    result_handler&& handler) NOEXCEPT
{
    chaser_download_.put_hashes(map, std::move(handler));
}

void full_node::get_unfilled(header_t link, map_handler&& handler) NOEXCEPT
{
    chaser_download_.get_unfilled(link, std::move(handler));
}

bool full_node::reserve_compact() NOEXCEPT
{
    auto count = compact_peers_.load();
    while (count < maximum_compact_peers)
        if (compact_peers_.compare_exchange_weak(count, add1(count)))
            return true;

    return false;
}

void full_node::release_compact() NOEXCEPT
{
    --compact_peers_;
}

size_t full_node::reserve_relay(relay_tier tier) NOEXCEPT
{
    return chaser_transaction_.reserve_relay(tier);
}

void full_node::activate_relay(size_t slot, object_key key) NOEXCEPT
{
    chaser_transaction_.activate_relay(slot, key);
}

void full_node::release_relay(size_t slot) NOEXCEPT
{
    chaser_transaction_.release_relay(slot);
}

void full_node::set_relay_rate(size_t slot, uint64_t rate) NOEXCEPT
{
    chaser_transaction_.set_relay_rate(slot, rate);
}

void full_node::set_relayed(size_t slot,
    database::tx_links&& links) NOEXCEPT
{
    chaser_transaction_.set_relayed(slot, std::move(links));
}

void full_node::relay_pool(size_t slot) NOEXCEPT
{
    chaser_transaction_.relay_pool(slot);
}

// Events.
// ----------------------------------------------------------------------------

void full_node::notify(const code& ec, event_value value) NOEXCEPT
{
    network::io::post(strand(),
        std::bind(&full_node::do_notify,
            this, ec, value));
}

// private
void full_node::do_notify(const code& ec, event_value value) NOEXCEPT
{
    BC_ASSERT(stranded());
    event_subscriber_.notify(ec, value);
}

void full_node::notify_one(object_key key, const code& ec,
    event_value value) NOEXCEPT
{
    network::io::post(strand(),
        std::bind(&full_node::do_notify_one,
            this, key, ec, value));
}

// private
void full_node::do_notify_one(object_key key, const code& ec,
    event_value value) NOEXCEPT
{
    BC_ASSERT(stranded());
    event_subscriber_.notify_one(key, ec, value);
}

object_key full_node::subscribe_chase(event_notifier&& handler) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto key = create_key();
    event_subscriber_.subscribe(std::move(handler), key);
    return key;
}

void full_node::subscribe_chase(event_notifier&& handler,
    event_completer&& complete) NOEXCEPT
{
    network::io::post(strand(),
        std::bind(&full_node::do_subscribe_chase,
            this, std::move(handler), std::move(complete)));
}

// private
void full_node::do_subscribe_chase(const event_notifier& handler,
    const event_completer& complete) NOEXCEPT
{
    BC_ASSERT(stranded());
    const auto key = create_key();
    complete(event_subscriber_.subscribe(move_copy(handler), key), key);
}

void full_node::unsubscribe_chase(object_key key) NOEXCEPT
{
    notify_one(key, network::error::service_stopped, chases::stop{});
}

// Suspensions.
// ----------------------------------------------------------------------------

bool full_node::resume() NOEXCEPT
{
    if (query_.is_full())
    {
        LOGF("Cannot resume network, disk full.");
        return false;
    }

    if (query_.is_fault())
    {
        LOGF("Cannot resume network, " << query_.get_fault());
        return false;
    }

    if (query_.is_fault_locked())
    {
        LOGF("Cannot resume network, fault locked.");
        return false;
    }

    LOGN("Resuming network.");
    const auto resumed = net::resume();
    notify(error::success, chases::resume{});
    return resumed;
}

// This is just a best effort, the call may have to be repeated.
void full_node::suspend(const code& ec) NOEXCEPT
{
    LOGN("Suspending network, " << ec.message());
    net::suspend(ec);
    notify(error::suspended_channel, chases::suspend{});
}

void full_node::fault(const code& ec) NOEXCEPT
{
    if (query_.is_full())
    {
        LOGF("Disk full [" << query_.get_space()
            << "] bytes required following, " << ec.message());
        notify(ec, chases::space{});
    }
    else if (query_.is_fault())
    {
        LOGF("Store fault (unrecoverable) '" << query_.get_fault().message()
            << "' following, " << ec.message());
        /* bool */ query_.set_fault_lock();
        stop_services(ec);
    }
    else if (ec)
    {
        // The cause did not originate from the memory map (!is_fault).
        LOGF("Node fault, " << ec.message());
        /* bool */ query_.set_fault_lock();
        stop_services(ec);
    }

    // If a call does not get all of the channels, subsequent failures do so.
    suspend(ec);
}

// Leaves network suspended, caller may want to resume upon success.
code full_node::trim(const store::event_handler& handler) NOEXCEPT
{
    if (query_.is_fault())
        return query_.get_code();

    const auto start = logger::now();
    suspend(error::store_trim);
    const auto ec = query_.trim([&](auto event, auto table) NOEXCEPT
    {
        // Suspend channels that missed previous suspend events.
        if (event == database::event_t::wait_lock)
            suspend(error::store_trim);

        handler(event, table);
    });

    net::span<milliseconds>(events::trim_msecs, start);
    return ec;
}

// Leaves network suspended, caller may want to resume upon success.
code full_node::snapshot(const store::event_handler& handler) NOEXCEPT
{
    if (query_.is_fault())
        return query_.get_code();

    const auto start = logger::now();
    suspend(error::store_snapshot);
    const auto ec = query_.snapshot([&](auto event, auto table) NOEXCEPT
    {
        // Suspend channels that missed previous suspend events.
        if (event == database::event_t::wait_lock)
            suspend(error::store_snapshot);

        handler(event, table);
    });

    net::span<seconds>(events::snapshot_secs, start);
    return ec;
}

// Leaves network suspended, caller may want to resume upon success.
code full_node::reload(const store::event_handler& handler) NOEXCEPT
{
    if (!query_.is_full())
        return query_.is_fault() ? query_.get_code() : error::success;

    const auto start = logger::now();
    suspend(error::store_reload);

    // Sets store's dirty flag, causing increased read activity for
    // set(tx/block) due to activation of duplicate detection. Store is however
    // always in a dirty state after startup with non-empty tables.
    const auto ec = query_.reload([&](auto event, auto table) NOEXCEPT
    {
        // Suspend channels that missed previous suspend events.
        if (event == database::event_t::wait_lock)
            suspend(error::store_reload);

        handler(event, table);
    });

    net::span<milliseconds>(events::reload_msecs, start);
    return ec;
}

// Properties.
// ----------------------------------------------------------------------------

query& full_node::archive() const NOEXCEPT
{
    return query_;
}

const node::configuration& full_node::node_config() const NOEXCEPT
{
    return config_;
}

const system::settings& full_node::system_settings() const NOEXCEPT
{
    return config_.bitcoin;
}

const database::settings& full_node::database_settings() const NOEXCEPT
{
    return config_.database;
}

////const network::settings& full_node::network_settings() const NOEXCEPT
////{
////    return network_.network_settings();
////}

const node::settings& full_node::node_settings() const NOEXCEPT
{
    return config_.node;
}

const chaser_metrics& full_node::metrics() const NOEXCEPT
{
    return chaser_metrics_;
}

void full_node::get_snapshot(
    chaser_metrics::snapshot_handler&& handler) NOEXCEPT
{
    chaser_metrics_.get_snapshot(std::move(handler));
}

void full_node::get_snapshots(uint64_t number,
    chaser_metrics::snapshots_handler&& handler) NOEXCEPT
{
    chaser_metrics_.get_snapshots(number, std::move(handler));
}

void full_node::collect_metrics(
    chaser_metrics::snapshot_handler&& handler) NOEXCEPT
{
    chaser_metrics_.collect(std::move(handler));
}

std::vector<size_t> full_node::service_connections() const NOEXCEPT
{
    return {};
}

bool full_node::is_current_chain(bool confirmed) const NOEXCEPT
{
    if (is_zero(config_.node.currency_window_minutes))
        return true;

    return is_current_time(query_.get_top_timestamp(confirmed));
}

bool full_node::is_current_time(uint32_t timestamp) const NOEXCEPT
{
    if (is_zero(config_.node.currency_window_minutes))
        return true;

    const wall_clock::time_point time{ seconds{ timestamp } };
    const auto current = wall_clock::now() - config_.node.currency_window();
    return time >= current;
}

// get_timestamp error results in false (ok).
bool full_node::is_current_header(const header_link& link) const NOEXCEPT
{
    if (is_zero(config_.node.currency_window_minutes))
        return true;

    uint32_t timestamp{};
    if (!query_.get_timestamp(timestamp, link))
        return false;

    return is_current_time(timestamp);
}

bool full_node::is_recent() const NOEXCEPT
{
    if (is_nonzero(config_.node.maximum_height) &&
        (query_.get_top_confirmed() >= config_.node.maximum_height))
        return true;

    return is_current_chain(true);
}

time_t full_node::start_time() const NOEXCEPT
{
    return start_time_;
}

// Methods.
// ----------------------------------------------------------------------------

void full_node::estimate(size_t target, estimate_mode mode,
    estimate_handler&& handler) NOEXCEPT
{
    chaser_transaction_.estimate(target, mode, std::move(handler));
}

void full_node::get_projection(size_t count,
    projection_handler&& handler) NOEXCEPT
{
    chaser_transaction_.get_projection(count, std::move(handler));
}

void full_node::get_top_state(state_handler&& handler) NOEXCEPT
{
    chaser_transaction_.get_top_state(std::move(handler));
}

void full_node::get_confirmable_txs(bool conflicts,
    confirmable_txs_handler&& handler) NOEXCEPT
{
    chaser_transaction_.get_confirmable_txs(conflicts, std::move(handler));
}

void full_node::get_confirmable_fees(bool conflicts,
    confirmable_fees_handler&& handler) NOEXCEPT
{
    chaser_transaction_.get_confirmable_fees(conflicts, std::move(handler));
}

void full_node::get_unconfirmed_totals(const pool_receipts_cptr& receipts,
    database::pool_outcome outcome,
    unconfirmed_totals_handler&& handler) NOEXCEPT
{
    chaser_transaction_.get_unconfirmed_totals(receipts, outcome,
        std::move(handler));
}

void full_node::get_pool_states(const tx_links_cptr& links,
    bool conflicts, pool_states_handler&& handler) NOEXCEPT
{
    chaser_transaction_.get_pool_states(links, conflicts, std::move(handler));
}

void full_node::get_unconfirmed_states(const tx_links_cptr& links,
    const pool_receipts_cptr& receipts, database::pool_outcome outcome,
    pool_states_handler&& handler) NOEXCEPT
{
    chaser_transaction_.get_unconfirmed_states(links, receipts, outcome,
        std::move(handler));
}

void full_node::get_pool_entries(const tx_links_cptr& links,
    bool conflicts, pool_entries_handler&& handler) NOEXCEPT
{
    chaser_transaction_.get_pool_entries(links, conflicts, std::move(handler));
}

void full_node::get_pool_components(const pool_receipts_cptr& receipts,
    pool_components_handler&& handler) NOEXCEPT
{
    chaser_transaction_.get_pool_components(receipts, std::move(handler));
}

void full_node::get_confirmable_entries(bool conflicts,
    pool_entries_handler&& handler) NOEXCEPT
{
    chaser_transaction_.get_confirmable_entries(conflicts, std::move(handler));
}

void full_node::get_confirmable_times(bool conflicts,
    pool_times_handler&& handler) NOEXCEPT
{
    chaser_transaction_.get_confirmable_times(conflicts, std::move(handler));
}

void full_node::get_confirmable_relatives(const tx_links_cptr& links,
    bool ancestors, bool conflicts,
    confirmable_txs_handler&& handler) NOEXCEPT
{
    chaser_transaction_.get_confirmable_relatives(links, ancestors, conflicts,
        std::move(handler));
}

void full_node::get_relative_entries(const tx_links_cptr& links,
    bool ancestors, bool conflicts,
    pool_entries_handler&& handler) NOEXCEPT
{
    chaser_transaction_.get_relative_entries(links, ancestors, conflicts,
        std::move(handler));
}

void full_node::performance(object_key key, uint64_t speed,
    result_handler&& handler) NOEXCEPT
{
    chaser_download_.update(key, speed, std::move(handler));
}

// Session attachments.
// ----------------------------------------------------------------------------

network::session_manual::ptr full_node::attach_manual_session() NOEXCEPT
{
    return net::attach<node::session_manual>(*this);
}

network::session_inbound::ptr full_node::attach_inbound_session() NOEXCEPT
{
    return net::attach<node::session_inbound>(*this);
}

network::session_outbound::ptr full_node::attach_outbound_session() NOEXCEPT
{
    return net::attach<node::session_outbound>(*this);
}

BC_POP_WARNING()

} // namespace node
} // namespace libbitcoin
