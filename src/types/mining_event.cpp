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
#include <bitcoin/node/types/mining_event.hpp>

#include <bitcoin/node/define.hpp>

namespace libbitcoin {
namespace node {

using namespace system;
using namespace network;

BC_PUSH_WARNING(NO_THROW_IN_NOEXCEPT)
BC_PUSH_WARNING(NO_ARRAY_INDEXING)

constexpr uint64_t second = 1'000;

// Each maximal invalid subpart (rfc3629) is replaced by U+FFFD.
static std::string to_valid_utf8(const std::string& text) NOEXCEPT
{
    constexpr std::string_view replacement{ "\xef\xbf\xbd" };
    std::string out{};
    out.reserve(text.size());
    size_t index{};
    while (index < text.size())
    {
        const auto lead = to_unsigned(text[index]);
        size_t needed{};
        uint8_t lower{ 0x80 };
        uint8_t upper{ 0xbf };
        if (lead <= 0x7f)
        {
            out.push_back(text[index++]);
            continue;
        }

        if (lead >= 0xc2 && lead <= 0xdf)
        {
            needed = 1;
        }
        else if (lead >= 0xe0 && lead <= 0xef)
        {
            needed = 2;
            if (lead == 0xe0) lower = 0xa0;
            if (lead == 0xed) upper = 0x9f;
        }
        else if (lead >= 0xf0 && lead <= 0xf4)
        {
            needed = 3;
            if (lead == 0xf0) lower = 0x90;
            if (lead == 0xf4) upper = 0x8f;
        }
        else
        {
            out.append(replacement);
            ++index;
            continue;
        }

        auto end = add1(index);
        for (; !is_zero(needed) && end < text.size(); ++end, --needed)
        {
            const auto byte = to_unsigned(text[end]);
            if (byte < lower || byte > upper)
                break;

            lower = 0x80;
            upper = 0xbf;
        }

        if (is_zero(needed))
            out.append(text, index, end - index);
        else
            out.append(replacement);

        index = end;
    }

    return out;
}

static rpc::object_t to_share(const database::share_link& link,
    const mining_event::share_record& share, database::rig_id rig,
    const mining_event::worker_record& worker, size_t height,
    const hash_digest& hash) NOEXCEPT
{
    using outcome = database::table::share::outcome;
    const auto block = to_bool(bit_and<uint8_t>(share.outcome_,
        outcome::block));
    const auto miner_built = to_bool(bit_and<uint8_t>(share.outcome_,
        outcome::miner_built));
    const auto pool_paid = to_bool(bit_and<uint8_t>(share.outcome_,
        outcome::pool_paid));

    return
    {
        { "share", uint64_t{ link.value } },
        { "rig", std::to_string(rig) },
        { "worker", mining_event::to_text(worker.name) },
        { "kind", mining_event::to_kind(worker.kind) },
        { "payout", encode_base16(worker.address_hash) },
        { "time", share.time * second },
        { "height", uint64_t{ height } },
        { "target", uint64_t{ share.target } },
        { "difficulty", mining_event::to_difficulty(share.target) },
        { "miner_built", miner_built },
        { "pool_paid", pool_paid },
        { "result", std::string{ block ? "submitted" : "accepted" } },
        { "hash", encode_hash(hash) }
    };
}

std::string mining_event::to_service(
    database::table::rig::service value) NOEXCEPT
{
    using service = database::table::rig::service;
    switch (value)
    {
        case service::stratum_v1: return "stratum_v1";
        case service::stratum_v2: return "stratum_v2";
        case service::stratum_sl: return "stratum_sl";
        case service::bitcoind: return "bitcoind";
        case service::btcd: return "btcd";
    }

    return {};
}

std::string mining_event::to_transport(
    database::table::rig::transport value) NOEXCEPT
{
    using transport = database::table::rig::transport;
    switch (value)
    {
        case transport::tcp: return "tcp";
        case transport::tls: return "tls";
        case transport::ws: return "ws";
        case transport::wss: return "wss";
        case transport::noise: return "noise";
        case transport::http: return "http";
        case transport::https: return "https";
    }

    return {};
}

std::string mining_event::to_kind(
    database::table::worker::address_kind value) NOEXCEPT
{
    using kind = database::table::worker::address_kind;
    switch (value)
    {
        case kind::none: return "none";
        case kind::p2pkh: return "p2pkh";
        case kind::p2sh: return "p2sh";
        case kind::p2wpkh: return "p2wpkh";
        case kind::p2wsh: return "p2wsh";
        case kind::p2tr: return "p2tr";
    }

    return {};
}

std::string mining_event::to_reason(mining_pool::rejection value) NOEXCEPT
{
    using rejection = mining_pool::rejection;
    switch (value)
    {
        case rejection::stale: return "stale";
        case rejection::time: return "time";
        case rejection::difficulty: return "difficulty";
        case rejection::duplicate: return "duplicate";
        case rejection::invalid: return "invalid";
    }

    return {};
}

std::string mining_event::to_text(const data_slice& field) NOEXCEPT
{
    const auto end = std::find(field.begin(), field.end(), uint8_t{});
    return to_valid_utf8(std::string{ field.begin(), end });
}

double mining_event::to_difficulty(uint32_t target) NOEXCEPT
{
    static const auto one = (uint256_t{ 0xffff } << 208u).convert_to<double>();
    const auto expanded = chain::compact::expand(target);
    return is_zero(expanded) ? 0.0 : one / expanded.convert_to<double>();
}

mining_event::object mining_event::registered(database::rig_id rid,
    const rig_record& rig, const worker_record& worker) NOEXCEPT
{
    const data_slice extranonce{ rig.extranonce.data(),
        std::next(rig.extranonce.data(), rig.extranonce_size) };
    const network::config::authority address
    {
        network::config::from_address(rig.address), rig.port
    };

    rpc::array_t workers{};
    if (auto name = to_text(worker.name); !name.empty())
        workers.emplace_back(std::move(name));

    return emplace_shared<const rpc::value_t>(rpc::object_t
    {
        { "id", std::to_string(rid) },
        { "service", to_service(rig.service_) },
        { "transport", to_transport(rig.transport_) },
        { "address", address.to_string() },
        { "client", to_text(rig.client) },
        { "extranonce", encode_base16(extranonce) },
        { "workers", std::move(workers) },
        { "connected", rig.connected * second },
        { "rejected", uint64_t{ rig.rejected } }
    });
}

mining_event::object mining_event::deregistered(
    database::rig_id rig, const code& reason) NOEXCEPT
{
    return emplace_shared<const rpc::value_t>(rpc::object_t
    {
        { "rig", std::to_string(rig) },
        { "reason", reason.message() }
    });
}

mining_event::object mining_event::accepted(const database::share_link& link,
    const share_record& share, database::rig_id rig,
    const worker_record& worker, size_t height,
    const hash_digest& hash) NOEXCEPT
{
    return emplace_shared<const rpc::value_t>(to_share(link, share, rig,
        worker, height, hash));
}

mining_event::object mining_event::found(const database::share_link& link,
    const share_record& share, database::rig_id rig,
    const worker_record& worker, size_t height,
    const hash_digest& hash) NOEXCEPT
{
    return emplace_shared<const rpc::value_t>(to_share(link, share, rig,
        worker, height, hash));
}

mining_event::object mining_event::rejected(database::rig_id rig,
    uint32_t count, const worker_record& worker,
    mining_pool::rejection reason) NOEXCEPT
{
    return emplace_shared<const rpc::value_t>(rpc::object_t
    {
        { "rig", std::to_string(rig) },
        { "count", uint64_t{ count } },
        { "worker", to_text(worker.name) },
        { "kind", to_kind(worker.kind) },
        { "payout", encode_base16(worker.address_hash) },
        { "reason", to_reason(reason) }
    });
}

BC_POP_WARNING()
BC_POP_WARNING()

} // namespace node
} // namespace libbitcoin
