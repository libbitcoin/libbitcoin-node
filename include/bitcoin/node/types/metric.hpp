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
#ifndef LIBBITCOIN_NODE_TYPES_METRIC_HPP
#define LIBBITCOIN_NODE_TYPES_METRIC_HPP

#include <type_traits>
#include <utility>
#include <variant>
#include <bitcoin/node/error.hpp>

namespace libbitcoin {
namespace node {

/// A metric family, in the terms of the text exposition format.
struct BCN_API metric
{
    enum class type
    {
        counter,
        gauge,
        summary,
        histogram
    };

    using label = std::pair<std::string, std::string>;
    using labels = std::vector<label>;
    using number = std::variant<uint64_t, int64_t, double>;

    /// A sample, named by the family name and its suffix.
    struct sample
    {
        std::string suffix{};
        labels tags{};
        number value{};
    };

    /// The number of an unsigned, signed or floating point value.
    template <typename Value>
    static constexpr number to_number(Value value) NOEXCEPT
    {
        if constexpr (std::is_floating_point_v<Value>)
            return double{ value };
        else if constexpr (std::is_signed_v<Value>)
            return int64_t{ value };
        else
            return uint64_t{ value };
    }

    /// Append a sample of the value.
    template <typename Value>
    void add(Value value, labels tags={}, std::string suffix={}) NOEXCEPT
    {
        const auto number = to_number(value);
        samples.push_back({ std::move(suffix), std::move(tags), number });
    }

    std::string name{};
    type kind{};
    std::vector<sample> samples{};
};

using metric_families = std::vector<metric>;

/// Append a family of no samples, returning it.
BCN_API metric& add_metric(metric_families& out, std::string name,
    metric::type kind) NOEXCEPT;

/// The name of the family type in the text exposition format.
BCN_API std::string_view to_string(metric::type kind) NOEXCEPT;

/// The families in the text exposition format (0.0.4).
BCN_API std::string to_prometheus(const metric_families& families) NOEXCEPT;

} // namespace node
} // namespace libbitcoin

#endif
