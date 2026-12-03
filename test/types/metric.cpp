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

BC_AUTO_TEST_SUITE(metric_tests)

using namespace node;

// to_string

BC_AUTO_TEST_CASE(metric__to_string__types__expected)
{
    BC_REQUIRE_EQUAL(to_string(metric::type::counter), "counter");
    BC_REQUIRE_EQUAL(to_string(metric::type::gauge), "gauge");
    BC_REQUIRE_EQUAL(to_string(metric::type::summary), "summary");
    BC_REQUIRE_EQUAL(to_string(metric::type::histogram), "histogram");
    BC_REQUIRE_EQUAL(to_string(static_cast<metric::type>(42)), "untyped");
}

// to_number

BC_AUTO_TEST_CASE(metric__to_number__unsigned__uint64)
{
    BC_REQUIRE(std::holds_alternative<uint64_t>(metric::to_number(42_u32)));
    BC_REQUIRE(std::holds_alternative<uint64_t>(metric::to_number(size_t{ 42 })));
    BC_REQUIRE(std::holds_alternative<uint64_t>(metric::to_number(true)));
    BC_REQUIRE_EQUAL(std::get<uint64_t>(metric::to_number(max_uint64)), max_uint64);
}

BC_AUTO_TEST_CASE(metric__to_number__signed__int64)
{
    BC_REQUIRE(std::holds_alternative<int64_t>(metric::to_number(-1)));
    BC_REQUIRE_EQUAL(std::get<int64_t>(metric::to_number(-42_i64)), -42);
}

BC_AUTO_TEST_CASE(metric__to_number__floating__double)
{
    BC_REQUIRE(std::holds_alternative<double>(metric::to_number(1.5f)));
    BC_REQUIRE_EQUAL(std::get<double>(metric::to_number(2.5)), 2.5);
}

// add

BC_AUTO_TEST_CASE(metric__add_metric__empty__appended)
{
    metric_families families{};
    auto& family = add_metric(families, "bs_x", metric::type::gauge);
    family.add(42u, { { "a", "b" } }, "_sum");
    BC_REQUIRE_EQUAL(families.size(), one);
    BC_REQUIRE_EQUAL(families.front().name, "bs_x");
    BC_REQUIRE(families.front().kind == metric::type::gauge);
    BC_REQUIRE_EQUAL(families.front().samples.size(), one);
    BC_REQUIRE_EQUAL(families.front().samples.front().suffix, "_sum");
    BC_REQUIRE_EQUAL(families.front().samples.front().tags.front().first, "a");
    BC_REQUIRE_EQUAL(families.front().samples.front().tags.front().second, "b");
}

// to_prometheus

BC_AUTO_TEST_CASE(metric__to_prometheus__empty__empty)
{
    BC_REQUIRE(to_prometheus({}).empty());
}

BC_AUTO_TEST_CASE(metric__to_prometheus__no_samples__type_only)
{
    metric_families families{};
    add_metric(families, "bs_fee_estimate", metric::type::gauge);
    BC_REQUIRE_EQUAL(to_prometheus(families), "# TYPE bs_fee_estimate gauge\n");
}

BC_AUTO_TEST_CASE(metric__to_prometheus__unlabeled__expected)
{
    metric_families families{};
    add_metric(families, "bs_current", metric::type::gauge).add(1);
    add_metric(families, "bs_bytes_sent_total", metric::type::counter).add(42_u64);
    BC_REQUIRE_EQUAL(to_prometheus(families), "# TYPE bs_current gauge\nbs_current 1\n# TYPE bs_bytes_sent_total counter\nbs_bytes_sent_total 42\n");
}

BC_AUTO_TEST_CASE(metric__to_prometheus__labels_and_suffix__expected)
{
    metric_families families{};
    auto& family = add_metric(families, "bs_messages_total", metric::type::counter);
    family.add(3u, { { "direction", "sent" }, { "message", "ping" } });
    BC_REQUIRE_EQUAL(to_prometheus(families), "# TYPE bs_messages_total counter\nbs_messages_total{direction=\"sent\",message=\"ping\"} 3\n");
}

BC_AUTO_TEST_CASE(metric__to_prometheus__histogram__expected)
{
    metric_families families{};
    auto& family = add_metric(families, "bs_trim_seconds", metric::type::histogram);
    family.add(1u, { { "le", "+Inf" } }, "_bucket");
    family.add(1.5, {}, "_sum");
    family.add(1u, {}, "_count");
    BC_REQUIRE_EQUAL(to_prometheus(families), "# TYPE bs_trim_seconds histogram\nbs_trim_seconds_bucket{le=\"+Inf\"} 1\nbs_trim_seconds_sum 1.5\nbs_trim_seconds_count 1\n");
}

BC_AUTO_TEST_CASE(metric__to_prometheus__summary_signed__expected)
{
    metric_families families{};
    add_metric(families, "process_start_time_seconds", metric::type::summary).add(-7_i64);
    BC_REQUIRE_EQUAL(to_prometheus(families), "# TYPE process_start_time_seconds summary\nprocess_start_time_seconds -7\n");
}

BC_AUTO_TEST_SUITE_END()
