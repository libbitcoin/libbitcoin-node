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
#ifndef LIBBITCOIN_NODE_TYPES_TYPE_HPP
#define LIBBITCOIN_NODE_TYPES_TYPE_HPP

#include <bitcoin/network.hpp>
#include <bitcoin/node/chase.hpp>
#include <bitcoin/node/types/block_template.hpp>
#include <bitcoin/node/types/pool_event.hpp>

namespace libbitcoin {
namespace node {

/// Estimate types.
typedef std::function<void(const code&, uint64_t)> estimate_handler;
typedef std::vector<system::pool::algorithm::takes_t> pool_blocks;
typedef std::shared_ptr<const pool_blocks> pool_blocks_cptr;
typedef std::function<void(const code&,
    const pool_blocks_cptr&)> projection_handler;

/// Organization types.
typedef std::function<void(const code&, const uint256_t&)> work_handler;
typedef std::function<void(const code&,
    const system::chain::chain_state::cptr&,
    const uint256_t&)> branch_handler;
typedef std::function<void(const code&, size_t)> organize_handler;
typedef std::function<void(const code&, size_t)> submit_handler;
typedef database::store<database::mmap> store;
typedef database::query<store> query;

/// Work types.
typedef network::race_all<const code&> job;
typedef std::shared_ptr<database::associations> map_ptr;
typedef std::function<void(const code&, const map_ptr&,
    const job::ptr&)> map_handler;

/// Mining types.
typedef std::shared_ptr<database::pool_template> pool_template_ptr;
typedef std::shared_ptr<database::template_txs> template_txs_ptr;
typedef std::function<void(const code&, const system::chain::context&,
    const system::hash_digest&, const pool_template_ptr&,
    const template_txs_ptr&,
    const template_projection::ptr&)> template_handler;
typedef std::function<void(const code&,
    const system::chain::chain_state::cptr&)> state_handler;
typedef std::function<void(const code&,
    const block_template::cptr&)> block_template_handler;
typedef std::shared_ptr<database::pool_templates> pool_templates_ptr;
typedef std::function<void(const code&,
    const pool_templates_ptr&)> successors_handler;
typedef std::shared_ptr<const database::pool_template> pool_template_cptr;
typedef std::function<void(const code&,
    const pool_template_cptr&)> successor_handler;

/// Confirmable types.
typedef std::shared_ptr<const database::tx_links> tx_links_cptr;
typedef std::shared_ptr<const database::fee_rates> fee_rates_cptr;
typedef std::shared_ptr<const database::pool_receipts> pool_receipts_cptr;
typedef std::function<void(const code&,
    const tx_links_cptr&)> confirmable_txs_handler;
typedef std::function<void(const code&,
    const fee_rates_cptr&)> confirmable_fees_handler;
typedef std::function<void(const code&, const database::address_totals&,
    size_t, size_t)> unconfirmed_totals_handler;
typedef std::shared_ptr<const database::pool_states> pool_states_cptr;
typedef std::shared_ptr<const database::pool_entries> pool_entries_cptr;
typedef std::shared_ptr<const database::pool_components> pool_components_cptr;
typedef std::shared_ptr<const database::pool_times> pool_times_cptr;
typedef std::function<void(const code&,
    const pool_states_cptr&)> pool_states_handler;
typedef std::function<void(const code&,
    const pool_entries_cptr&)> pool_entries_handler;
typedef std::function<void(const code&,
    const pool_components_cptr&)> pool_components_handler;
typedef std::function<void(const code&,
    const pool_times_cptr&)> pool_times_handler;

/// Event desubscriber.
typedef network::desubscriber<object_key, event_value> event_subscriber;
typedef event_subscriber::handler event_notifier;
typedef event_subscriber::completer event_completer;

/// Pool unsubscriber.
typedef network::unsubscriber<pool_event> pool_subscriber;
typedef pool_subscriber::handler pool_notifier;

/// Inventory messages.
using type_id = network::messages::peer::inventory_item::type_id;

} // namespace node
} // namespace libbitcoin

#endif
