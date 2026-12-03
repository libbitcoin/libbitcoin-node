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
#include <bitcoin/node/types/metric.hpp>

#include <format>
#include <bitcoin/node/define.hpp>

namespace libbitcoin {
namespace node {

BC_PUSH_WARNING(NO_THROW_IN_NOEXCEPT)

metric& add_metric(metric_families& out, std::string name,
    metric::type kind) NOEXCEPT
{
    out.push_back({ std::move(name), kind, {} });
    return out.back();
}

std::string_view to_string(metric::type kind) NOEXCEPT
{
    switch (kind)
    {
        case metric::type::counter:
            return "counter";
        case metric::type::gauge:
            return "gauge";
        case metric::type::summary:
            return "summary";
        case metric::type::histogram:
            return "histogram";
        default:
            return "untyped";
    }
}

static void render_labels(std::string& out,
    const metric::labels& tags) NOEXCEPT
{
    if (tags.empty())
        return;

    auto separator = "{";
    for (const auto& [key, value]: tags)
    {
        out += std::format("{}{}=\"{}\"", separator, key, value);
        separator = ",";
    }

    out += "}";
}

static void render_value(std::string& out,
    const metric::number& value) NOEXCEPT
{
    if (const auto natural = std::get_if<uint64_t>(&value))
        out += std::format(" {}\n", *natural);
    else if (const auto integer = std::get_if<int64_t>(&value))
        out += std::format(" {}\n", *integer);
    else
        out += std::format(" {}\n", std::get<double>(value));
}

std::string to_prometheus(const metric_families& families) NOEXCEPT
{
    std::string out{};
    for (const auto& family: families)
    {
        out += std::format("# TYPE {} {}\n", family.name,
            to_string(family.kind));

        for (const auto& sample: family.samples)
        {
            out += family.name;
            out += sample.suffix;
            render_labels(out, sample.tags);
            render_value(out, sample.value);
        }
    }

    return out;
}

BC_POP_WARNING()

} // namespace node
} // namespace libbitcoin
