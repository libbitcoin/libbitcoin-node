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
#include <bitcoin/node/protocols/protocol_transaction_out_60002.hpp>

#include <bitcoin/node/define.hpp>

namespace libbitcoin {
namespace node {

#define CLASS protocol_transaction_out_60002

using namespace system;
using namespace network::messages::peer;
using namespace std::placeholders;

// Shared pointers required for lifetime in handler parameters.
BC_PUSH_WARNING(SMART_PTR_NOT_NEEDED)
BC_PUSH_WARNING(NO_VALUE_OR_CONST_REF_SHARED_PTR)

// start
// ----------------------------------------------------------------------------

void protocol_transaction_out_60002::start() NOEXCEPT
{
    BC_ASSERT(stranded());

    if (started())
        return;

    if (enable_memory_pool_)
    {
        SUBSCRIBE_CHANNEL(memory_pool, handle_receive_memory_pool, _1, _2);
    }

    protocol_transaction_out_106::start();
}

// Inbound (mempool).
// ----------------------------------------------------------------------------

// bip35: answered once per channel and regardless of bloom filter service,
// unlike Core.
bool protocol_transaction_out_60002::handle_receive_memory_pool(
    const code& ec, const memory_pool::cptr&) NOEXCEPT
{
    BC_ASSERT(stranded());
    if (stopped(ec))
        return false;

    relay_pool();
    return false;
}

BC_POP_WARNING()
BC_POP_WARNING()

} // namespace node
} // namespace libbitcoin
