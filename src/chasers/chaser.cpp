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
#include <bitcoin/node/chasers/chaser.hpp>

#include <bitcoin/node/configuration.hpp>
#include <bitcoin/node/define.hpp>
#include <bitcoin/node/full_node.hpp>

namespace libbitcoin {
namespace node {

using namespace network;
using namespace system::chain;

BC_PUSH_WARNING(NO_THROW_IN_NOEXCEPT)

chaser::chaser(full_node& node) NOEXCEPT
  : reporter(node.log),
    node_(node),
    strand_(node.service().get_executor()),
    top_checkpoint_height_(node.system_settings().top_checkpoint().height())
{
}

// Methods.
// ----------------------------------------------------------------------------

void chaser::stopping(const code&) NOEXCEPT
{
}

void chaser::stop() NOEXCEPT
{
}

bool chaser::closed() const NOEXCEPT
{
    return node_.closed();
}

bool chaser::suspended() const NOEXCEPT
{
    return node_.suspended();
}

code chaser::fault(const code& ec) NOEXCEPT
{
    node_.fault(ec);
    return ec;
}

void chaser::resume() NOEXCEPT
{
    node_.resume();
}

bool chaser::archive_block(code& ec,
    const system::chain::view::block::cptr& block,
    const database::header_link& link, bool strong, bool bypass,
    size_t height, bool prune, network::result_handler&& handler) NOEXCEPT
{
    return node_.archive_block(ec, block, link, strong, bypass, height, prune,
        std::move(handler));
}

void chaser::request_template(bool detailed,
    template_handler&& handler) NOEXCEPT
{
    node_.build_template(detailed, std::move(handler));
}

void chaser::request_successors(const template_projection::ptr& projection,
    size_t count, successors_handler&& handler) NOEXCEPT
{
    node_.build_successors(projection, count, std::move(handler));
}

void chaser::request_compaction() NOEXCEPT
{
    node_.compact_pool();
}

void chaser::organize_submitted(const system::chain::header::cptr& header,
    const system::chain::view::block::cptr& block, bool milestone,
    organize_handler&& handler) NOEXCEPT
{
    node_.organize_submitted(header, block, milestone, std::move(handler));
}

uint64_t chaser::pool_generation() const NOEXCEPT
{
    return node_.pool_generation();
}

code chaser::trim(const store::event_handler& handler) NOEXCEPT
{
    return node_.trim(handler);
}

code chaser::snapshot(const store::event_handler& handler) NOEXCEPT
{
    return node_.snapshot(handler);
}

code chaser::reload(const store::event_handler& handler) NOEXCEPT
{
    return node_.reload(handler);
}

// Events.
// ----------------------------------------------------------------------------

object_key chaser::subscribe_chase(event_notifier&& handler) NOEXCEPT
{
    return node_.subscribe_chase(std::move(handler));
}

void chaser::notify(const code& ec, event_value value) const NOEXCEPT
{
    node_.notify(ec, value);
}

void chaser::notify_one(object_key key, const code& ec,
    event_value value) const NOEXCEPT
{
    node_.notify_one(key, ec, value);
}

// Broadcasts.
// ----------------------------------------------------------------------------

void chaser::broadcast(const network::wire_tx::cptr& message) const NOEXCEPT
{
    node_.broadcast<network::wire_tx>(message, {});
}

void chaser::broadcast(const network::wire_block::cptr& message) const NOEXCEPT
{
    node_.broadcast<network::wire_block>(message, {});
}

void chaser::broadcast(
    const network::diagnostics::cptr& message) const NOEXCEPT
{
    node_.broadcast<network::diagnostics>(message, {});
}

void chaser::fetch_totals(network::net::totals::handler&& handler) NOEXCEPT
{
    node_.fetch_totals(std::move(handler));
}

network::config::address_counts chaser::address_counts() const NOEXCEPT
{
    return node_.address_counts();
}

void chaser::estimate(size_t target, estimate_mode mode,
    estimate_handler&& handler) NOEXCEPT
{
    node_.estimate(target, mode, std::move(handler));
}

void chaser::get_tally(mining_pool::tally_handler&& handler) NOEXCEPT
{
    node_.get_tally(std::move(handler));
}

std::vector<size_t> chaser::service_connections() const NOEXCEPT
{
    return node_.service_connections();
}

bool chaser::wire_tx_demanded() const NOEXCEPT
{
    return node_.wire_tx_demanded();
}

bool chaser::wire_block_demanded() const NOEXCEPT
{
    return node_.wire_block_demanded();
}

// Strand.
// ----------------------------------------------------------------------------

io::strand& chaser::strand() NOEXCEPT
{
    return strand_;
}

bool chaser::stranded() const NOEXCEPT
{
    return strand_.running_in_this_thread();
}

// Properties.
// ----------------------------------------------------------------------------

query& chaser::archive() const NOEXCEPT
{
    return node_.archive();
}

const node::configuration& chaser::node_config() const NOEXCEPT
{
    return node_.node_config();
}

const system::settings& chaser::system_settings() const NOEXCEPT
{
    return node_.system_settings();
}

const database::settings& chaser::database_settings() const NOEXCEPT
{
    return node_.database_settings();
}

const network::settings& chaser::network_settings() const NOEXCEPT
{
    return node_.network_settings();
}

const node::settings& chaser::node_settings() const NOEXCEPT
{
    return node_.node_settings();
}

bool chaser::is_current_chain(bool confirmed) const NOEXCEPT
{
    return node_.is_current_chain(confirmed);
}

bool chaser::is_current_time(uint32_t timestamp) const NOEXCEPT
{
    return node_.is_current_time(timestamp);
}

// get_timestamp error results in false (ok).
bool chaser::is_current_header(const database::header_link& link) const NOEXCEPT
{
    return node_.is_current_header(link);
}

bool chaser::is_recent() const NOEXCEPT
{
    return node_.is_recent();
}

bool chaser::is_under_checkpoint(size_t height) const NOEXCEPT
{
    return height <= checkpoint();
}

size_t chaser::checkpoint() const NOEXCEPT
{
    return top_checkpoint_height_;
}

time_t chaser::start_time() const NOEXCEPT
{
    return node_.start_time();
}

// Position.
// ----------------------------------------------------------------------------

size_t chaser::position() const NOEXCEPT
{
    // Called from start.
    ////BC_ASSERT(stranded());
    return position_;
}

void chaser::set_position(size_t height) NOEXCEPT
{
    // Called from start.
    ////BC_ASSERT(stranded());
    position_ = height;
}

BC_POP_WARNING()

} // namespace node
} // namespace libbitcoin
