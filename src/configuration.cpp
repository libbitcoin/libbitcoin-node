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
#include <bitcoin/node/configuration.hpp>

#include <bitcoin/node/define.hpp>
#include <bitcoin/node/settings.hpp>

namespace libbitcoin {
namespace node {

// Construct with defaults derived from given context.
configuration::configuration(system::chain::selection context) NOEXCEPT
  : bitcoin(context),
    database(context),
    network(context),
    node(context)
{
}

// Silent payment indexing requires witness data, which a pruned store does not
// archive for checkpointed or milestoned (bypassed) blocks.
code configuration::initialize() NOEXCEPT
{
    const auto silent = node.silent_start_height != max_uint32;
    if (silent && !node.require_witness)
        return error::silent_unwitnessed;

    if (silent && node.limited_blocks &&
        node.silent_start_height <= bypassed_height())
        return error::silent_pruned;

    if (node.provide_filters && node.limited_blocks)
        return error::filter_pruned;

    if (bitcoin.forks.signet && !bitcoin.forks.bip141)
        return error::signet_unwitnessed;

    if (database.cutoff_rate_() > node.pool.minimum_fee_rate_())
        return error::excessive_cutoff;

    // Disabled indexes are created empty.
    if (!silent)
        database.scan.buckets = 0;

    if (!node.provide_filters)
    {
        database.filter_bk.buckets = 0;
        database.filter_tx.buckets = 0;
    }

    using namespace system;
    batched::accelerate(node.use_gpu);

    // Batch tables are unused when their batching cannot run.
    const auto gpu = node.use_gpu && batched::compiled() && cuda_device();

    if (!node.batch_verify_enabled() || !(node.cpu_batch_verify || gpu))
    {
        database.ecdsa.size = 0;
        database.schnorr.size = 0;
        database.prevalid.size = 0;
    }

    if (!node.batch_silent_enabled() || !(node.cpu_batch_silent || gpu))
    {
        database.silent.size = 0;
        database.presilent.size = 0;
    }

    if (!gpu)
        database.gpu_scan_minimum = max_uint32;

    // The signet message identifier is derived from its challenge [bip325].
    if (bitcoin.forks.signet)
    {
        const auto challenge = bitcoin.signet_challenge.to_data(true);
        const auto hash = bitcoin_hash(challenge);
        network.identifier = from_little_endian<uint32_t>(hash);
    }

    node.manual_relay_slots = possible_narrow_cast<uint16_t>(
        manual_relay_slots());
    node.outbound_relay_slots = possible_narrow_cast<uint16_t>(
        outbound_relay_slots());

    bitcoin.initialize();
    database.initialize(bitcoin, node.limited_blocks, node.provide_filters,
        node.require_witness, node.silent_start_height);
    return network.initialize();
}

// Unset reserves default to configured manual peers and outbound connections
// (current connections once reduced).
size_t configuration::manual_relay_slots() const NOEXCEPT
{
    size_t reserve = node.manual_relay_slots;
    if (reserve == max_uint16)
        reserve = network.manual.peers.size();

    return std::min(reserve, relay_slots);
}

size_t configuration::outbound_relay_slots() const NOEXCEPT
{
    size_t connections = node.current_connections;
    if (is_zero(connections))
        connections = network.outbound.connections;

    size_t reserve = node.outbound_relay_slots;
    if (reserve == max_uint16)
        reserve = connections;

    return std::min(reserve, relay_slots - manual_relay_slots());
}

size_t configuration::bypassed_height() const NOEXCEPT
{
    const auto checkpoint = bitcoin.top_checkpoint().height();
    const auto milestone = bitcoin.milestone.height();
    return std::max(checkpoint, milestone);
}

bool configuration::prune(bool bypass, size_t height) const NOEXCEPT
{
    return node.limited_blocks && bypass && height <= bypassed_height();
}

} // namespace node
} // namespace libbitcoin
