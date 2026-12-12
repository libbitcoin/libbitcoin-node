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
#include "../test.hpp"

BC_AUTO_TEST_SUITE(mining_event_tests)

using namespace system;
using namespace network;
using namespace node;
using rig_table = database::table::rig;
using worker_table = database::table::worker;
using share_table = database::table::share;

// A field of an event object, as the type of its value.
template <typename Type>
static Type get(const mining_event::object& event, const std::string& name)
{
    const auto& object = std::get<rpc::object_t>(event->value());
    return std::get<Type>(object.at(name).value());
}

static rig_table::record to_rig()
{
    const network::config::address address{ "1.2.3.4:5" };
    const std::string client{ "client" };
    rig_table::record rig{};
    rig.connected = 42;
    rig.rejected = 3;
    rig.service_ = rig_table::service::stratum_v2;
    rig.transport_ = rig_table::transport::noise;
    rig.address = address.ip();
    rig.port = address.port();
    rig.extranonce_size = 2;
    rig.extranonce[0] = 0xab;
    rig.extranonce[1] = 0xcd;
    std::copy_n(client.begin(), client.size(), rig.client.begin());
    return rig;
}

static worker_table::record to_worker(const std::string& name)
{
    worker_table::record worker{};
    worker.kind = worker_table::address_kind::p2wpkh;
    worker.address_hash.fill(0x11);
    std::copy_n(name.begin(), name.size(), worker.name.begin());
    return worker;
}

static share_table::record to_share(uint8_t outcome)
{
    share_table::record share{};
    share.target = 0x1d00ffff;
    share.time = 43;
    share.outcome_ = outcome;
    return share;
}

// names

BC_AUTO_TEST_CASE(mining_event__to_service__all__expected)
{
    BC_REQUIRE_EQUAL(mining_event::to_service(rig_table::service::stratum_v1), "stratum_v1");
    BC_REQUIRE_EQUAL(mining_event::to_service(rig_table::service::stratum_v2), "stratum_v2");
    BC_REQUIRE_EQUAL(mining_event::to_service(rig_table::service::stratum_sl), "stratum_sl");
    BC_REQUIRE_EQUAL(mining_event::to_service(rig_table::service::bitcoind), "bitcoind");
    BC_REQUIRE_EQUAL(mining_event::to_service(rig_table::service::btcd), "btcd");
}

BC_AUTO_TEST_CASE(mining_event__to_transport__all__expected)
{
    BC_REQUIRE_EQUAL(mining_event::to_transport(rig_table::transport::tcp), "tcp");
    BC_REQUIRE_EQUAL(mining_event::to_transport(rig_table::transport::tls), "tls");
    BC_REQUIRE_EQUAL(mining_event::to_transport(rig_table::transport::ws), "ws");
    BC_REQUIRE_EQUAL(mining_event::to_transport(rig_table::transport::wss), "wss");
    BC_REQUIRE_EQUAL(mining_event::to_transport(rig_table::transport::noise), "noise");
    BC_REQUIRE_EQUAL(mining_event::to_transport(rig_table::transport::http), "http");
    BC_REQUIRE_EQUAL(mining_event::to_transport(rig_table::transport::https), "https");
}

BC_AUTO_TEST_CASE(mining_event__to_kind__all__expected)
{
    BC_REQUIRE_EQUAL(mining_event::to_kind(worker_table::address_kind::none), "none");
    BC_REQUIRE_EQUAL(mining_event::to_kind(worker_table::address_kind::p2pkh), "p2pkh");
    BC_REQUIRE_EQUAL(mining_event::to_kind(worker_table::address_kind::p2sh), "p2sh");
    BC_REQUIRE_EQUAL(mining_event::to_kind(worker_table::address_kind::p2wpkh), "p2wpkh");
    BC_REQUIRE_EQUAL(mining_event::to_kind(worker_table::address_kind::p2wsh), "p2wsh");
    BC_REQUIRE_EQUAL(mining_event::to_kind(worker_table::address_kind::p2tr), "p2tr");
}

BC_AUTO_TEST_CASE(mining_event__to_reason__all__expected)
{
    BC_REQUIRE_EQUAL(mining_event::to_reason(mining_pool::rejection::stale), "stale");
    BC_REQUIRE_EQUAL(mining_event::to_reason(mining_pool::rejection::time), "time");
    BC_REQUIRE_EQUAL(mining_event::to_reason(mining_pool::rejection::difficulty), "difficulty");
    BC_REQUIRE_EQUAL(mining_event::to_reason(mining_pool::rejection::duplicate), "duplicate");
    BC_REQUIRE_EQUAL(mining_event::to_reason(mining_pool::rejection::invalid), "invalid");
}

// to_text

BC_AUTO_TEST_CASE(mining_event__to_text__zero_padded__text_before_zero)
{
    BC_REQUIRE_EQUAL(mining_event::to_text(data_chunk{ 'a', 'b', 0x00, 'c' }), "ab");
}

BC_AUTO_TEST_CASE(mining_event__to_text__unpadded__all)
{
    BC_REQUIRE_EQUAL(mining_event::to_text(data_chunk{ 'a', 'b' }), "ab");
}

BC_AUTO_TEST_CASE(mining_event__to_text__invalid_utf8__replaced)
{
    BC_REQUIRE_EQUAL(mining_event::to_text(data_chunk{ 'a', 0xff, 'b' }), "a\xef\xbf\xbd" "b");
}

BC_AUTO_TEST_CASE(mining_event__to_text__truncated_sequence__replaced_once)
{
    BC_REQUIRE_EQUAL(mining_event::to_text(data_chunk{ 0xe2, 0x82 }), "\xef\xbf\xbd");
}

BC_AUTO_TEST_CASE(mining_event__to_text__valid_multibyte__unchanged)
{
    BC_REQUIRE_EQUAL(mining_event::to_text(data_chunk{ 0xe2, 0x82, 0xac }), "\xe2\x82\xac");
}

BC_AUTO_TEST_CASE(mining_event__to_text__valid_two_and_four_byte__unchanged)
{
    BC_REQUIRE_EQUAL(mining_event::to_text(data_chunk{ 0xc3, 0xa9, 0xf0, 0x9f, 0x98, 0x80 }), "\xc3\xa9\xf0\x9f\x98\x80");
}

BC_AUTO_TEST_CASE(mining_event__to_text__overlong_three_byte__each_byte_replaced)
{
    BC_REQUIRE_EQUAL(mining_event::to_text(data_chunk{ 0xe0, 0x80, 0xaf }), "\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd");
}

BC_AUTO_TEST_CASE(mining_event__to_text__surrogate__each_byte_replaced)
{
    BC_REQUIRE_EQUAL(mining_event::to_text(data_chunk{ 0xed, 0xa0, 0x80 }), "\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd");
}

BC_AUTO_TEST_CASE(mining_event__to_text__overlong_four_byte__each_byte_replaced)
{
    BC_REQUIRE_EQUAL(mining_event::to_text(data_chunk{ 0xf0, 0x80, 0x80, 0x80 }), "\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd");
}

BC_AUTO_TEST_CASE(mining_event__to_text__above_maximum_code_point__each_byte_replaced)
{
    BC_REQUIRE_EQUAL(mining_event::to_text(data_chunk{ 0xf4, 0x90, 0x80, 0x80 }), "\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd");
}

BC_AUTO_TEST_CASE(mining_event__to_text__truncated_four_byte__replaced_once)
{
    BC_REQUIRE_EQUAL(mining_event::to_text(data_chunk{ 0xf0, 0x9f, 0x98, 'a' }), "\xef\xbf\xbd" "a");
}

// to_difficulty

BC_AUTO_TEST_CASE(mining_event__to_difficulty__difficulty_one_target__one)
{
    BC_REQUIRE_EQUAL(mining_event::to_difficulty(0x1d00ffff), 1.0);
}

BC_AUTO_TEST_CASE(mining_event__to_difficulty__quarter_target__four)
{
    BC_REQUIRE_EQUAL(mining_event::to_difficulty(0x1c3fffc0), 4.0);
}

BC_AUTO_TEST_CASE(mining_event__to_difficulty__zero_target__zero)
{
    BC_REQUIRE_EQUAL(mining_event::to_difficulty(0), 0.0);
}

// registered

BC_AUTO_TEST_CASE(mining_event__registered__rig_and_worker__fields)
{
    const auto event = mining_event::registered(7, to_rig(), to_worker("worker"));
    const auto workers = get<rpc::array_t>(event, "workers");
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "id"), "7");
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "service"), "stratum_v2");
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "transport"), "noise");
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "address"), "1.2.3.4:5");
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "client"), "client");
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "extranonce"), "abcd");
    BC_REQUIRE_EQUAL(get<uint64_t>(event, "connected"), 42'000u);
    BC_REQUIRE_EQUAL(get<uint64_t>(event, "rejected"), 3u);
    BC_REQUIRE_EQUAL(workers.size(), 1u);
    BC_REQUIRE_EQUAL(std::get<rpc::string_t>(workers.front().value()), "worker");
}

BC_AUTO_TEST_CASE(mining_event__registered__unnamed_worker__no_workers)
{
    const auto event = mining_event::registered(7, to_rig(), to_worker(""));
    BC_REQUIRE(get<rpc::array_t>(event, "workers").empty());
}

// deregistered

BC_AUTO_TEST_CASE(mining_event__deregistered__link_and_code__rig_and_reason)
{
    const auto event = mining_event::deregistered(7, network::error::channel_stopped);
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "rig"), "7");
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "reason"), code{ network::error::channel_stopped }.message());
}

// accepted

BC_AUTO_TEST_CASE(mining_event__accepted__share__fields)
{
    const auto event = mining_event::accepted(5, to_share(share_table::outcome::pool_paid), 7, to_worker("worker"), 10, one_hash);
    BC_REQUIRE_EQUAL(get<uint64_t>(event, "share"), 5u);
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "rig"), "7");
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "worker"), "worker");
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "kind"), "p2wpkh");
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "payout"), std::string(64, '1'));
    BC_REQUIRE_EQUAL(get<uint64_t>(event, "time"), 43'000u);
    BC_REQUIRE_EQUAL(get<uint64_t>(event, "height"), 10u);
    BC_REQUIRE_EQUAL(get<uint64_t>(event, "target"), 0x1d00ffffu);
    BC_REQUIRE_EQUAL(get<rpc::number_t>(event, "difficulty"), 1.0);
    BC_REQUIRE(!get<rpc::boolean_t>(event, "miner_built"));
    BC_REQUIRE(get<rpc::boolean_t>(event, "pool_paid"));
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "result"), "accepted");
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "hash"), encode_hash(one_hash));
}

BC_AUTO_TEST_CASE(mining_event__accepted__miner_built__flagged)
{
    const auto event = mining_event::accepted(5, to_share(share_table::outcome::miner_built), 7, to_worker("worker"), 10, null_hash);
    BC_REQUIRE(get<rpc::boolean_t>(event, "miner_built"));
    BC_REQUIRE(!get<rpc::boolean_t>(event, "pool_paid"));
}

// found

BC_AUTO_TEST_CASE(mining_event__found__block_share__submitted_with_hash)
{
    const auto event = mining_event::found(5, to_share(share_table::outcome::block), 7, to_worker("worker"), 9, null_hash);
    BC_REQUIRE_EQUAL(get<uint64_t>(event, "share"), 5u);
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "rig"), "7");
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "worker"), "worker");
    BC_REQUIRE_EQUAL(get<uint64_t>(event, "height"), 9u);
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "result"), "submitted");
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "hash"), encode_hash(null_hash));
}

// rejected

BC_AUTO_TEST_CASE(mining_event__rejected__worker_and_reason__fields)
{
    const auto event = mining_event::rejected(7, 2, to_worker("worker"), mining_pool::rejection::stale);
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "rig"), "7");
    BC_REQUIRE_EQUAL(get<uint64_t>(event, "count"), 2u);
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "worker"), "worker");
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "kind"), "p2wpkh");
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "payout"), std::string(64, '1'));
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "reason"), "stale");
}

BC_AUTO_TEST_CASE(mining_event__rejected__unnamed_worker__empty_worker)
{
    const auto event = mining_event::rejected(7, 2, to_worker(""), mining_pool::rejection::invalid);
    BC_REQUIRE(get<rpc::string_t>(event, "worker").empty());
    BC_REQUIRE_EQUAL(get<rpc::string_t>(event, "reason"), "invalid");
}

BC_AUTO_TEST_SUITE_END()
