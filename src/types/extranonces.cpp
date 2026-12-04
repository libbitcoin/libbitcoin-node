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
#include <bitcoin/node/types/extranonces.hpp>

#include <algorithm>
#include <iterator>
#include <bitcoin/node/define.hpp>

namespace libbitcoin {
namespace node {

using namespace system;

BC_PUSH_WARNING(NO_THROW_IN_NOEXCEPT)

// Value begins with start (or is equal to it).
static bool begins(const data_chunk& value, const data_chunk& start) NOEXCEPT
{
    return value.size() >= start.size() &&
        std::equal(start.cbegin(), start.cend(), value.cbegin());
}

extranonces::extranonces(
    const network::steady_clock::duration& quarantine) NOEXCEPT
  : quarantine_(quarantine)
{
}

data_chunk extranonces::allocate(size_t size) NOEXCEPT
{
    if (is_zero(size))
        return {};

    sweep();
    for (size_t attempt{}; attempt < maximum_attempts; ++attempt)
    {
        data_chunk candidate(size);
        maybe_random::fill(candidate);
        if (overlaps(candidate))
            continue;

        used_.insert(candidate);
        return candidate;
    }

    return {};
}

// A released extranonce remains in use until its quarantine expires.
void extranonces::release(const data_chunk& value) NOEXCEPT
{
    released_.emplace_back(network::steady_clock::now() + quarantine_, value);
    sweep();
}

size_t extranonces::size() const NOEXCEPT
{
    return used_.size();
}

// private
// Extranonces in use do not overlap, so only the neighbors of a candidate in
// order can be its start or begin with it.
bool extranonces::overlaps(const data_chunk& candidate) const NOEXCEPT
{
    const auto next = used_.lower_bound(candidate);
    if (next != used_.end() && begins(*next, candidate))
        return true;

    return next != used_.begin() && begins(candidate, *std::prev(next));
}

// private
void extranonces::sweep() NOEXCEPT
{
    const auto now = network::steady_clock::now();
    while (!released_.empty() && released_.front().first <= now)
    {
        used_.erase(released_.front().second);
        released_.pop_front();
    }
}

BC_POP_WARNING()

} // namespace node
} // namespace libbitcoin
