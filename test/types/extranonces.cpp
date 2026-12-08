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

BC_AUTO_TEST_SUITE(extranonces_tests)

using namespace system;

// Allocate extranonces of the size until one is not drawn.
static data_stack exhaust(node::extranonces& pool, size_t size) NOEXCEPT
{
    data_stack out{};
    for (auto value = pool.allocate(size); !value.empty();
        value = pool.allocate(size))
        out.push_back(value);

    return out;
}

// Release each extranonce of the set.
static void release(node::extranonces& pool, const data_stack& set) NOEXCEPT
{
    for (const auto& value: set)
        pool.release(value);
}

// No extranonce of the set begins with another of the set.
static bool disjoint(const data_stack& set) NOEXCEPT
{
    for (const auto& left: set)
        for (const auto& right: set)
            if (left != right && left.size() <= right.size() &&
                std::equal(left.begin(), left.end(), right.begin()))
                return false;

    return true;
}

BC_AUTO_TEST_CASE(extranonces__allocate__zero_size__empty)
{
    node::extranonces pool{};
    BC_REQUIRE(pool.allocate(0).empty());
    BC_REQUIRE_EQUAL(pool.size(), 0u);
}

BC_AUTO_TEST_CASE(extranonces__allocate__size__expected_size_in_use)
{
    node::extranonces pool{};
    BC_REQUIRE_EQUAL(pool.allocate(4).size(), 4u);
    BC_REQUIRE_EQUAL(pool.size(), 1u);
}

BC_AUTO_TEST_CASE(extranonces__release__without_quarantine__released)
{
    node::extranonces pool{ network::steady_clock::duration{} };
    pool.release(pool.allocate(4));
    BC_REQUIRE_EQUAL(pool.size(), 0u);
}

BC_AUTO_TEST_CASE(extranonces__release__in_quarantine__retained)
{
    node::extranonces pool{};
    pool.release(pool.allocate(4));
    BC_REQUIRE_EQUAL(pool.size(), 1u);
}

BC_AUTO_TEST_CASE(extranonces__allocate__one_byte__at_most_256_disjoint)
{
    node::extranonces pool{};
    const auto set = exhaust(pool, 1);
    BC_REQUIRE(!set.empty());
    BC_REQUIRE(set.size() <= 256u);
    BC_REQUIRE(disjoint(set));
}

BC_AUTO_TEST_CASE(extranonces__allocate__mixed_sizes__disjoint)
{
    node::extranonces pool{};
    auto set = exhaust(pool, 1);
    const auto longer = exhaust(pool, 2);
    set.insert(set.end(), longer.begin(), longer.end());
    BC_REQUIRE(disjoint(set));
}

BC_AUTO_TEST_CASE(extranonces__allocate__exhausted_then_released__allocated)
{
    node::extranonces pool{ network::steady_clock::duration{} };
    release(pool, exhaust(pool, 1));
    BC_REQUIRE_EQUAL(pool.size(), 0u);
    BC_REQUIRE_EQUAL(pool.allocate(1).size(), 1u);
}

BC_AUTO_TEST_SUITE_END()
