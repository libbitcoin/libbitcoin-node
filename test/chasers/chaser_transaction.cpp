/**
 * Copyright (c) 2011-2027 libbitcoin developers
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
#include "chaser_transaction_setup_fixture.hpp"

BC_AUTO_TEST_SUITE(chaser_transaction_tests)

// do_bump

BC_FIXTURE_TEST_CASE(chaser_transaction__organized__invalid_confirmed_top__suspended_pooling_disabled, chaser_transaction_pooling_setup_fixture)
{
    BC_REQUIRE(query_.push_confirmed(database::header_link{ 42 }, false));
    node_.notify(node::error::success, chases::organized{ node::header_t{ 42 } });
    BC_REQUIRE(suspended());
    BC_REQUIRE_EQUAL(submit(package({ spend(parent_value) })).first, node::error::pooling_disabled);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__start__pool_opened__generation_bumped, chaser_transaction_pooling_setup_fixture)
{
    BC_REQUIRE(!std::get<0>(build_template()));
    BC_REQUIRE_EQUAL(node_.pool_generation(), 1u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__start__pool_not_opened__generation_unchanged, chaser_transaction_inactive_setup_fixture)
{
    BC_REQUIRE_EQUAL(std::get<0>(build_template()), node::error::pooling_disabled);
    BC_REQUIRE_EQUAL(node_.pool_generation(), 0u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__organized__currency_lost__pool_closed_generation_bumped, chaser_transaction_currency_setup_fixture)
{
    BC_REQUIRE(!std::get<0>(build_template()));
    const auto opened = node_.pool_generation();
    const auto link = push({}, 1);
    node_.notify(node::error::success, chases::organized{ link });
    BC_REQUIRE(!link.is_terminal());
    BC_REQUIRE(pool_closed());
    BC_REQUIRE_EQUAL(node_.pool_generation(), opened + 2u);
}

// subscribe_pool

BC_FIXTURE_TEST_CASE(chaser_transaction__subscribe_pool__submit__coverage_then_admission, chaser_transaction_single_setup_fixture)
{
    const auto events = reported(2, [&]()
    {
        submit(package({ spend(parent_value - 1'000) }));
    });

    BC_REQUIRE_EQUAL(events.size(), 2u);
    BC_REQUIRE(events.front().scan == node::pool_scan::coverage);
    BC_REQUIRE(events.back().scan == node::pool_scan::admission);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__subscribe_pool__get_confirmable_fees__confirmable_reported, chaser_transaction_single_setup_fixture)
{
    const auto events = reported(1, [&]()
    {
        get_confirmable_fees();
    });

    BC_REQUIRE_EQUAL(events.size(), 1u);
    BC_REQUIRE(events.front().scan == node::pool_scan::confirmable);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__subscribe_pool__build_template__template_reported, chaser_transaction_single_setup_fixture)
{
    const auto events = reported(1, [&]()
    {
        build_template();
    });

    BC_REQUIRE_EQUAL(events.size(), 1u);
    BC_REQUIRE(events.front().scan == node::pool_scan::template_);
    BC_REQUIRE_EQUAL(events.front().report.passes, 1u);
    BC_REQUIRE(!events.front().report.device);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__subscribe_pool__reorganized__block_out_then_context, chaser_transaction_single_setup_fixture)
{
    const auto block = confirm();
    const auto raised = bumped(3);
    const auto popped = query_.pop_confirmed();
    const auto events = reported(2, [&]()
    {
        node_.notify(node::error::success, chases::reorganized{ block });
    });

    BC_REQUIRE(!block.is_terminal());
    BC_REQUIRE(raised);
    BC_REQUIRE(popped);
    BC_REQUIRE_EQUAL(events.size(), 2u);
    BC_REQUIRE(events.front().scan == node::pool_scan::block_out);
    BC_REQUIRE(events.back().scan == node::pool_scan::context);
}

// do_bump

BC_FIXTURE_TEST_CASE(chaser_transaction__submit__context_without_bip113__pooling_disabled, chaser_transaction_inactive_setup_fixture)
{
    const auto result = submit(package({ spend(parent_value - 1'000) }));
    BC_REQUIRE_EQUAL(result.first, node::error::pooling_disabled);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__reorganized__row_of_later_height__insufficient_until_regained, chaser_transaction_single_setup_fixture)
{
    constexpr auto insufficient = bit_or(pool::algorithm::absent, pool::algorithm::insufficient);
    const auto block = confirm();
    const auto raised = bumped(3);
    const auto tx = spend(parent_value - 1'000);
    const auto result = submit(package({ tx }));
    const auto link = query_.to_tx(tx->hash(false));
    const auto before = cell(link);
    const auto popped = query_.pop_confirmed();
    node_.notify(node::error::success, chases::reorganized{ block });
    const auto marked = celled(link, insufficient);
    const auto pushed = query_.push_confirmed(block, true);
    node_.notify(node::error::success, chases::organized{ block });
    const auto restored = celled(link, pool::algorithm::unlabeled);

    BC_REQUIRE(!block.is_terminal());
    BC_REQUIRE(raised);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE(pool::algorithm::is_present(before));
    BC_REQUIRE(popped);
    BC_REQUIRE(marked);
    BC_REQUIRE(pushed);
    BC_REQUIRE(restored);
}

// do_organized

BC_FIXTURE_TEST_CASE(chaser_transaction__organized__pooled_block_tx__boundary, chaser_transaction_single_setup_fixture)
{
    const auto tx = spend(parent_value - 1'000);
    const auto result = submit(package({ tx }));
    const auto link = query_.to_tx(tx->hash(false));
    const auto before = cell(link);
    const auto confirmed = !confirm(tx).is_terminal();
    const auto bounded = celled(link, pool::algorithm::boundary);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE(pool::algorithm::is_present(before));
    BC_REQUIRE(confirmed);
    BC_REQUIRE(bounded);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__organized__relay_off_pooled_block_tx__index_unchanged, chaser_transaction_relay_off_setup_fixture)
{
    const auto tx = spend(parent_value - 1'000);
    const auto link = query_.to_tx(tx->hash(false));
    const auto before = cell(link);

    // The subscription completes after the chaser is notified of the block.
    auto confirmed = false;
    const auto spans = fired(events::pool_block_in_usecs, [&]()
    {
        confirmed = !confirm(tx).is_terminal();
        subscribe();
    });

    BC_REQUIRE(query_.is_pooling());
    BC_REQUIRE(pool::algorithm::is_present(before));
    BC_REQUIRE(confirmed);
    BC_REQUIRE(spans.empty());
    BC_REQUIRE_EQUAL(cell(link), before);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__organized__pooled_tx__pool_block_in_fired, chaser_transaction_single_setup_fixture)
{
    const auto result = submit(package({ spend(parent_value - 1'000) }));
    const auto spans = fired(events::pool_block_in_usecs, [&]()
    {
        reported(1, [&]() { confirm(); });
    });

    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(spans.size(), 1u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__organized__pooled_tx__pool_rows_fired, chaser_transaction_single_setup_fixture)
{
    const auto result = submit(package({ spend(parent_value - 1'000) }));
    const auto rows = fired(events::pool_rows, [&]()
    {
        reported(1, [&]() { confirm(); });
    });

    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE_EQUAL(rows.size(), 1u);
    BC_REQUIRE_EQUAL(rows.front(), 1u);
}

// The second block is confirmed before the first is applied to the pool.
BC_FIXTURE_TEST_CASE(chaser_transaction__organized__store_ahead__context_of_applied_block, chaser_transaction_pooling_setup_fixture)
{
    const auto first = push();
    const auto second = push();
    node_.notify(node::error::success, chases::organized{ first });
    const auto applied = bumped(3);
    node_.notify(node::error::success, chases::organized{ second });
    const auto followed = bumped(4);

    BC_REQUIRE(!first.is_terminal());
    BC_REQUIRE(!second.is_terminal());
    BC_REQUIRE(applied);
    BC_REQUIRE(followed);
}

// The subscription completes after the chaser is notified of the block.
BC_FIXTURE_TEST_CASE(chaser_transaction__organized__relay_off__pool_rows_not_fired, chaser_transaction_relay_off_setup_fixture)
{
    const auto rows = fired(events::pool_rows, [&]()
    {
        confirm();
        subscribe();
    });

    BC_REQUIRE(query_.is_pooling());
    BC_REQUIRE(rows.empty());
}

// do_start

BC_FIXTURE_TEST_CASE(chaser_transaction__start__pool_top_terminal__store_top, chaser_transaction_single_setup_fixture)
{
    BC_REQUIRE(topped(query_.to_top_confirmed()));
}

BC_FIXTURE_TEST_CASE(chaser_transaction__start__pool_top_popped__block_tx_pooled, chaser_transaction_unapplied_setup_fixture)
{
    const auto& txs = *reorganized_block().transactions_ptr();
    BC_REQUIRE(pooled(query_.to_tx(txs.at(1)->hash(false))));
    BC_REQUIRE(topped(query_.to_top_confirmed()));
    BC_REQUIRE(!query_.is_pooled(query_.to_tx(txs.front()->hash(false))));
}

BC_FIXTURE_TEST_CASE(chaser_transaction__start__pool_top_popped__relative_spender_not_validated, chaser_transaction_unapplied_relative_setup_fixture)
{
    const auto& txs = *reorganized_block().transactions_ptr();
    BC_REQUIRE(pooled(query_.to_tx(txs.at(1)->hash(false))));
    BC_REQUIRE(topped(query_.to_top_confirmed()));

    database::table::pool_scalar height{};
    BC_REQUIRE(store_.pool.heights.get(store_.pool.first(query_.to_tx(unapplied_spender()->hash(false))), height));
    BC_REQUIRE_EQUAL(height.value, max_uint32);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__start__pool_top_popped__pruned_tx_not_pooled_spender_not_confirmable, chaser_transaction_unapplied_pruned_setup_fixture)
{
    const auto& txs = *reorganized_block().transactions_ptr();
    const auto stored = query_.to_tx(txs.at(1)->hash(false));
    const auto spender = query_.to_tx(unapplied_spender()->hash(false));

    // The submission is posted behind the start.
    BC_REQUIRE_EQUAL(submit(package({})).first, node::error::empty_package);
    BC_REQUIRE(!node_.suspended());
    BC_REQUIRE(query_.is_pruned_tx(stored));
    BC_REQUIRE(!query_.is_pooled(stored));
    BC_REQUIRE(query_.is_pooled(spender));
    BC_REQUIRE(query_.get_tx_state(spender) == database::tx_state::unconfirmable);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__start__pool_top_popped__pruned_tx_descendants_not_pooled, chaser_transaction_unapplied_mixed_setup_fixture)
{
    const auto& txs = *reorganized_block().transactions_ptr();

    // The submission is posted behind the start.
    BC_REQUIRE_EQUAL(submit(package({})).first, node::error::empty_package);
    BC_REQUIRE(!node_.suspended());
    BC_REQUIRE(!query_.is_pooled(query_.to_tx(txs.at(1)->hash(false))));
    BC_REQUIRE(!query_.is_pooled(query_.to_tx(mixed_child()->hash(false))));
    BC_REQUIRE(!query_.is_pooled(query_.to_tx(mixed_grandchild()->hash(false))));
    BC_REQUIRE(query_.is_pooled(query_.to_tx(mixed_unrelated()->hash(false))));
}

BC_FIXTURE_TEST_CASE(chaser_transaction__organized__block__pool_top, chaser_transaction_single_setup_fixture)
{
    const auto block = confirm();
    BC_REQUIRE(!block.is_terminal());
    BC_REQUIRE(topped(block));
}

BC_FIXTURE_TEST_CASE(chaser_transaction__reorganized__block__pool_top_parent, chaser_transaction_single_setup_fixture)
{
    const auto block = confirm();
    const auto applied = topped(block);
    const auto parent = query_.to_parent(block);
    const auto popped = query_.pop_confirmed();
    node_.notify(node::error::success, chases::reorganized{ block });

    BC_REQUIRE(!block.is_terminal());
    BC_REQUIRE(applied);
    BC_REQUIRE(popped);
    BC_REQUIRE(topped(parent));
}

// do_reorganized

BC_FIXTURE_TEST_CASE(chaser_transaction__reorganized__pooled_block_tx__present, chaser_transaction_single_setup_fixture)
{
    const auto tx = spend(parent_value - 1'000);
    const auto result = submit(package({ tx }));
    const auto link = query_.to_tx(tx->hash(false));
    const auto before = cell(link);
    const auto block = confirm(tx);
    const auto bounded = celled(link, pool::algorithm::boundary);
    const auto popped = query_.pop_confirmed();
    node_.notify(node::error::success, chases::reorganized{ block });

    const auto restored = celled(link, before);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE(pool::algorithm::is_present(before));
    BC_REQUIRE(!block.is_terminal());
    BC_REQUIRE(bounded);
    BC_REQUIRE(popped);
    BC_REQUIRE(restored);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__reorganized__unpooled_block_tx__pooled, chaser_transaction_reorganized_setup_fixture)
{
    const auto& block = reorganized_block();
    const auto& txs = *block.transactions_ptr();
    const auto link = query_.to_header(block.hash());
    const auto stored = query_.to_tx(txs.at(1)->hash(false));
    BC_REQUIRE(!query_.is_pooled(stored));

    node_.notify(node::error::success, chases::reorganized{ link });
    BC_REQUIRE(pooled(stored));
    BC_REQUIRE(!query_.is_pooled(query_.to_tx(txs.front()->hash(false))));

    database::table::pool::record record{};
    BC_REQUIRE(store_.pool.get(store_.pool.first(stored), record));
    BC_REQUIRE_EQUAL(record.time, block.header().timestamp());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__reorganized__relative_spender_of_reconfirmed_parent__revalidated, chaser_transaction_relative_setup_fixture)
{
    constexpr auto insufficient = bit_or(pool::algorithm::absent, pool::algorithm::insufficient);
    const auto block2 = confirm();
    const auto raised = bumped(3);
    const auto tx = spend_relative(parent().hash(false), parent_value - 1'000, 2);
    const auto result = submit(package({ tx }));
    const auto link = query_.to_tx(tx->hash(false));
    const auto before = cell(link);
    const auto popped2 = query_.pop_confirmed();
    node_.notify(node::error::success, chases::reorganized{ block2 });
    const auto lowered2 = bumped(2);
    const auto block1 = query_.to_header(parent_block().hash());
    const auto popped1 = query_.pop_confirmed();
    node_.notify(node::error::success, chases::reorganized{ block1 });
    const auto lowered1 = bumped(1);
    const auto other1 = confirm();
    const auto other2 = confirm(to_shared<chain::transaction>(parent()));
    const auto regained = bumped(3);
    const auto locked = cell(link);
    const auto other3 = confirm();
    const auto unlocked = celled(link, pool::algorithm::unlabeled);

    BC_REQUIRE(!block2.is_terminal());
    BC_REQUIRE(raised);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE(pool::algorithm::is_present(before));
    BC_REQUIRE(popped2);
    BC_REQUIRE(lowered2);
    BC_REQUIRE(popped1);
    BC_REQUIRE(lowered1);
    BC_REQUIRE(!other1.is_terminal());
    BC_REQUIRE(!other2.is_terminal());
    BC_REQUIRE(regained);
    BC_REQUIRE_EQUAL(locked, insufficient);
    BC_REQUIRE(!other3.is_terminal());
    BC_REQUIRE(unlocked);
}

// The block of a flags zero context is not pooled again when popped.
BC_FIXTURE_TEST_CASE(chaser_transaction__reorganized__spender_of_unpooled_parent__out_until_reconfirmed, chaser_transaction_single_setup_fixture)
{
    constexpr auto insufficient = bit_or(pool::algorithm::absent, pool::algorithm::insufficient);
    const auto first = spend(parent_value - 1'000);
    const auto block = confirm(first);
    const auto raised = bumped(3);
    const auto second = spend(first->hash(false), parent_value - 3'000);
    const auto result = submit(package({ second }));
    const auto link = query_.to_tx(second->hash(false));
    const auto before = cell(link);
    const auto popped = query_.pop_confirmed();
    const auto events = reported(3, [&]()
    {
        node_.notify(node::error::success, chases::reorganized{ block });
    });

    const auto unpooled = !query_.is_pooled(query_.to_tx(first->hash(false)));
    const auto revalidated = cell(link);
    const auto pushed = query_.push_confirmed(block, true);
    node_.notify(node::error::success, chases::organized{ block });
    const auto restored = celled(link, pool::algorithm::unlabeled);

    BC_REQUIRE(!block.is_terminal());
    BC_REQUIRE(raised);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE(pool::algorithm::is_present(before));
    BC_REQUIRE(popped);
    BC_REQUIRE_EQUAL(events.size(), 3u);
    BC_REQUIRE(events.at(0).scan == node::pool_scan::block_out);
    BC_REQUIRE(events.at(1).scan == node::pool_scan::context);
    BC_REQUIRE(events.at(2).scan == node::pool_scan::context);
    BC_REQUIRE(unpooled);
    BC_REQUIRE_EQUAL(revalidated, insufficient);
    BC_REQUIRE(pushed);
    BC_REQUIRE(restored);
}

// Spender pooled again after parent (admitted, not confirmed),
// its context swept before revalidation.
BC_FIXTURE_TEST_CASE(chaser_transaction__reorganized__parent_submitted__spender_swept_then_revalidated, chaser_transaction_single_setup_fixture)
{
    const auto first = spend(parent_value - 1'000);
    const auto block = confirm(first);
    const auto raised = bumped(3);
    const auto second = spend(first->hash(false), parent_value - 3'000);
    const auto result = submit(package({ second }));
    const auto popped = query_.pop_confirmed();
    const auto out = reported(3, [&]()
    {
        node_.notify(node::error::success, chases::reorganized{ block });
    });

    const auto again = reported(4, [&]()
    {
        submit(package({ first }));
    });

    const auto restored = celled(query_.to_tx(second->hash(false)), pool::algorithm::unlabeled);

    BC_REQUIRE(!block.is_terminal());
    BC_REQUIRE(raised);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE(popped);
    BC_REQUIRE_EQUAL(out.size(), 3u);
    BC_REQUIRE_EQUAL(again.size(), 4u);
    BC_REQUIRE(again.at(0).scan == node::pool_scan::coverage || again.at(0).scan == node::pool_scan::context);
    BC_REQUIRE(again.at(1).scan == node::pool_scan::admission || again.at(1).scan == node::pool_scan::coverage);
    BC_REQUIRE(again.at(2).scan == node::pool_scan::context || again.at(2).scan == node::pool_scan::admission);
    BC_REQUIRE(again.at(3).scan == node::pool_scan::context);
    BC_REQUIRE(restored);
}

BC_AUTO_TEST_SUITE_END()

BC_AUTO_TEST_SUITE(chaser_transaction_scan_tests)

// BIP352 send_and_receive_test_vectors.json: "Simple send: two inputs".
static chain::input to_input(const hash_digest& hash, const data_chunk& script,
    const data_chunk& prevout) NOEXCEPT
{
    chain::input in{ { hash, 0 }, { script, false }, {}, max_uint32 };
    const chain::script prevout_script{ prevout, false };
    in.prevout = to_shared<chain::output>(0u, prevout_script);
    return in;
}

static const chain::transaction simple_send
{
    2u,
    chain::inputs
    {
        to_input
        (
            base16_hash("f4184fc596403b9d638783cf57adfe4c75c605f6356fbc91338530e9831e9e16"),
            base16_chunk("483046022100ad79e6801dd9a8727f342f31c71c4912866f59dc6e7981878e92c5844a0ce929022100fb0d2393e813968648b9753b7e9871d90ab3d815ebf91820d704b19f4ed224d621025a1e61f898173040e20616d43e9f496fba90338a39faa1ed98fcbaeee4dd9be5"),
            base16_chunk("76a91419c2f3ae0ca3b642bd3e49598b8da89f50c1416188ac")
        ),
        to_input
        (
            base16_hash("a1075db55d416d3ca199f55b6084e2115b9345e16c5cf302fc80e9d5fbf5d48d"),
            base16_chunk("48304602210086783ded73e961037e77d49d9deee4edc2b23136e9728d56e4491c80015c3a63022100fda4c0f21ea18de29edbce57f7134d613e044ee150a89e2e64700de2d4e83d4e2103bd85685d03d111699b15d046319febe77f8de5286e9e512703cdee1bf3be3792"),
            base16_chunk("76a914d9317c66f54ff0a152ec50b1d19c25be50c8e15988ac")
        )
    },
    chain::outputs
    {
        { 0u, chain::script{ base16_chunk("51203e9fce73d4e77a4809908e3c3a2e54ee147b9312dc5044a193d1fc85de46e3c1"), false } }
    },
    0u
};

// Mainnet block 1 confirmed (coinbase link 1), scan rows linked 1 and 5.
static bool stored_scan(node::query& query) NOEXCEPT
{
    const auto& block1 = p2p_compact_setup_fixture::block1();
    const database::context context1{ 0, 1, 1231006505 };
    const auto work1 = block1.header().proof() * 2u;
    return query.set(block1, context1, work1, false, false)
        && query.push_confirmed(1, true)
        && query.set_silent(1, simple_send)
        && query.set_silent(5, simple_send);
}

struct chaser_transaction_scan_setup_fixture
  : chaser_transaction_setup_fixture
{
    inline chaser_transaction_scan_setup_fixture(bool relay, bool current,
        const initializer& setup=stored_scan)
      : chaser_transaction_setup_fixture([=](configuration& config)
        {
            config.network.enable_relay = relay;
            config.node.currency_window_minutes = current ? 0 : 1440;
            config.node.silent_start_height = 0;
        }, setup)
    {
    }

    bool mapped(const database::header_link& link)
    {
        using namespace std::chrono;
        const auto deadline = steady_clock::now() + seconds(10);
        while (steady_clock::now() < deadline)
        {
            if (!query_.get_scan_start(link).is_terminal())
                return true;

            std::this_thread::sleep_for(milliseconds(10));
        }

        return false;
    }

};

struct scan_current_fixture
  : chaser_transaction_scan_setup_fixture
{
    inline scan_current_fixture()
      : chaser_transaction_scan_setup_fixture(false, true)
    {
    }
};

struct scan_pooling_fixture
  : chaser_transaction_scan_setup_fixture
{
    inline scan_pooling_fixture()
      : chaser_transaction_scan_setup_fixture(true, true)
    {
    }
};

struct scan_stale_fixture
  : chaser_transaction_scan_setup_fixture
{
    inline scan_stale_fixture()
      : chaser_transaction_scan_setup_fixture(false, false)
    {
    }
};

static bool stored_scan_complete(node::query& query) NOEXCEPT
{
    return stored_scan(query)
        && query.set_scan_start(0, 42)
        && query.set_scan_start(1, 43);
}

struct scan_complete_fixture
  : chaser_transaction_scan_setup_fixture
{
    inline scan_complete_fixture()
      : chaser_transaction_scan_setup_fixture(false, true,
            stored_scan_complete)
    {
    }
};

static bool stored_scan_partial(node::query& query) NOEXCEPT
{
    return stored_scan(query) && query.set_scan_start(1, 43);
}

struct scan_partial_fixture
  : chaser_transaction_scan_setup_fixture
{
    inline scan_partial_fixture()
      : chaser_transaction_scan_setup_fixture(false, true, stored_scan_partial)
    {
    }
};

static bool stored_scan_unextended(node::query& query) NOEXCEPT
{
    return stored_scan(query) && query.set_scan_start(0, 0);
}

struct scan_unextended_fixture
  : chaser_transaction_scan_setup_fixture
{
    inline scan_unextended_fixture()
      : chaser_transaction_scan_setup_fixture(false, true,
            stored_scan_unextended)
    {
    }
};

BC_FIXTURE_TEST_CASE(chaser_transaction__scan__current_not_pooling__mapped, scan_current_fixture)
{
    BC_REQUIRE(mapped(0));
    BC_REQUIRE(!query_.is_pooling());
    BC_REQUIRE_EQUAL(query_.get_scan_frontier(), 0u);
    BC_REQUIRE_EQUAL(query_.get_scan_start(0), 0u);
    BC_REQUIRE_EQUAL(query_.get_scan_start(1), 1u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__scan__current_pooling__mapped_and_latched, scan_pooling_fixture)
{
    BC_REQUIRE(mapped(0));
    BC_REQUIRE(query_.is_pooling());
    BC_REQUIRE_EQUAL(query_.get_scan_frontier(), 2u);
    BC_REQUIRE_EQUAL(query_.get_latch_tx(), 2u);
    BC_REQUIRE_EQUAL(query_.get_scan_start(0), 0u);
    BC_REQUIRE_EQUAL(query_.get_scan_start(1), 1u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__scan__not_current__unmapped, scan_stale_fixture)
{
    BC_REQUIRE(query_.get_scan_start(0).is_terminal());
    BC_REQUIRE(query_.get_scan_start(1).is_terminal());
}

BC_FIXTURE_TEST_CASE(chaser_transaction__scan__complete_map__unchanged, scan_complete_fixture)
{
    BC_REQUIRE_EQUAL(query_.get_scan_start(0), 42u);
    BC_REQUIRE_EQUAL(query_.get_scan_start(1), 43u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__scan__partial_map__remapped, scan_partial_fixture)
{
    BC_REQUIRE(mapped(0));
    BC_REQUIRE_EQUAL(query_.get_scan_start(0), 0u);
    BC_REQUIRE_EQUAL(query_.get_scan_start(1), 1u);
}

BC_FIXTURE_TEST_CASE(chaser_transaction__scan__unmapped_top__extended, scan_unextended_fixture)
{
    BC_REQUIRE(mapped(1));
    BC_REQUIRE_EQUAL(query_.get_scan_start(0), 0u);
    BC_REQUIRE_EQUAL(query_.get_scan_start(1), 1u);
}

BC_AUTO_TEST_SUITE_END()

BC_AUTO_TEST_SUITE(chaser_transaction_revalidation_tests)

// A node that runs its network without starting its own chasers.
class revalidation_node
  : public full_node
{
public:
    using full_node::full_node;

protected:
    void do_start(const result_handler& handler) NOEXCEPT override
    {
        network::net::do_start(handler);
    }

    void do_run(const result_handler& handler) NOEXCEPT override
    {
        network::net::do_run(handler);
    }
};

// A transaction chaser whose first revalidation is computed only once
// started, and its result held, unapplied, until released.
class revalidation_accessor
  : public chaser_transaction
{
public:
    using chaser_transaction::chaser_transaction;

    /// Compute the first revalidation (once posted).
    void compute()
    {
        std::call_once(computed_, [this]() NOEXCEPT
        {
            computing_.set_value();
        });
    }

    /// Wait for the first revalidation result to be held.
    void await_held()
    {
        held_future_.wait();
    }

    /// Count of txs passed by the held result (once held).
    size_t passed() const
    {
        return std::count(passed_.begin(), passed_.end(), one);
    }

    /// The result of the query run on the strand.
    bool run(const std::function<bool()>& query)
    {
        std::promise<bool> promise{};
        network::io::post(strand(), [&]() NOEXCEPT
        {
            promise.set_value(query());
        });

        return promise.get_future().get();
    }

    /// Handle organization of the block on the strand.
    void organized(header_t link)
    {
        run([&]() NOEXCEPT
        {
            do_organized(link);
            return true;
        });
    }

    /// Handle reorganization of the block on the strand.
    void reorganized(header_t link)
    {
        run([&]() NOEXCEPT
        {
            do_reorganized(link);
            return true;
        });
    }

    /// Apply the held result on the strand (once held).
    void release()
    {
        run([&]() NOEXCEPT
        {
            chaser_transaction::do_revalidated(links_, passed_, sigops_,
                ctx_);
            return true;
        });
    }

protected:
    void do_revalidate(const tx_links_cptr& links,
        const chain::context& ctx) NOEXCEPT override
    {
        computing_future_.wait();
        chaser_transaction::do_revalidate(links, ctx);
    }

    void do_revalidated(const tx_links_cptr& links,
        const data_chunk& passed, const std::vector<size_t>& sigops,
        const chain::context& ctx) NOEXCEPT override
    {
        if (holding_)
        {
            holding_ = false;
            links_ = links;
            passed_ = passed;
            sigops_ = sigops;
            ctx_ = ctx;
            held_.set_value();
            return;
        }

        chaser_transaction::do_revalidated(links, passed, sigops, ctx);
    }

private:
    bool holding_{ true };
    tx_links_cptr links_{};
    data_chunk passed_{};
    std::vector<size_t> sigops_{};
    chain::context ctx_{};
    std::once_flag computed_{};
    std::promise<void> computing_{};
    std::shared_future<void> computing_future_{ computing_.get_future() };
    std::promise<void> held_{};
    std::future<void> held_future_{ held_.get_future() };
};

// A running node whose only chaser is the transaction chaser under test,
// compacting when any row is dropped.
struct chaser_transaction_revalidation_fixture
{
    DELETE_COPY_MOVE(chaser_transaction_revalidation_fixture);

    chaser_transaction_revalidation_fixture()
      : config_{ configured() },
        store_{ config_.database },
        query_{ store_ },
        node_{ query_, config_, log_ },
        chaser_{ node_ }
    {
        test::clear(test::directory);
        auto ec = store_.create([](auto, auto) {});
        BC_REQUIRE_MESSAGE(!ec, ec.message());
        BC_REQUIRE(query_.initialize(config_.bitcoin.genesis_block));
        BC_REQUIRE(stored_parent(query_));

        std::promise<code> started{};
        node_.start([&](const code& ec) NOEXCEPT
        {
            started.set_value(ec);
        });

        ec = started.get_future().get();
        BC_REQUIRE_MESSAGE(!ec, ec.message());

        std::promise<code> chased{};
        network::io::post(node_.strand(), [&]() NOEXCEPT
        {
            chased.set_value(chaser_.start());
        });

        ec = chased.get_future().get();
        BC_REQUIRE_MESSAGE(!ec, ec.message());

        std::promise<code> running{};
        node_.run([&](const code& ec) NOEXCEPT
        {
            running.set_value(ec);
        });

        ec = running.get_future().get();
        BC_REQUIRE_MESSAGE(!ec, ec.message());
    }

    ~chaser_transaction_revalidation_fixture()
    {
        chaser_.compute();
        chaser_.stopping(network::error::service_stopped);
        node_.close();
        chaser_.stop();
        const auto ec = store_.close([](auto, auto) {});
        BC_WARN_MESSAGE(!ec, ec.message());
        test::clear(test::directory);
    }

    static configuration configured()
    {
        configuration config{ test::node_configuration() };
        config.database.path = TEST_DIRECTORY;
        config.network.path = TEST_DIRECTORY;
        config.network.inbound.connections = 0;
        config.network.inbound.binds.clear();
        config.network.outbound.connections = 0;
        config.network.outbound.seeds.clear();
        config.network.enable_relay = true;
        config.node.currency_window_minutes = 0;
        config.database.compactor_ratio = 1;

        using deployment = chain::chain_state::deployment;
        config.bitcoin.bip9_bit0_deployment.start =
            deployment::always_active;

        config.database.initialize(config.bitcoin, config.node.limited_blocks,
            config.node.provide_filters, config.node.require_witness,
            config.node.silent_start_height);

        return config;
    }

    using result = std::pair<code, size_t>;
    result submit(const chain::transactions_cptr& txs)
    {
        std::promise<result> promise{};
        chaser_.submit(txs, false, [&](const code& ec, size_t index) NOEXCEPT
        {
            promise.set_value({ ec, index });
        });

        return promise.get_future().get();
    }

    // Confirm a block of a coinbase and the txs, under the pool flags.
    database::header_link push(const chain::transaction_cptrs& txs)
    {
        const system::settings bitcoin{ chain::selection::mainnet };
        const auto& genesis = bitcoin.genesis_block.header();
        const auto height = add1(query_.get_top_confirmed());
        const auto at = possible_narrow_cast<uint32_t>(height);
        const chain::transaction coinbase
        {
            1u,
            chain::inputs{ { chain::point{}, chain::script{}, max_uint32 } },
            chain::outputs{ { 42u, chain::script{} } },
            at
        };
        const chain::header header
        {
            1u, query_.get_top_confirmed_hash(), null_hash,
            genesis.timestamp() + at, genesis.bits(), 0u
        };

        chain::transactions block_txs{ coinbase };
        for (const auto& tx: txs)
            block_txs.push_back(*tx);

        const chain::block block{ header, block_txs };
        if (!query_.set(block, database::context{ flags_, at, 0 }, {},
            false, true))
            return {};

        const auto link = query_.to_header(block.hash());
        if (!query_.push_candidate(link) || !query_.push_confirmed(link, true))
            return {};

        return link;
    }

    // Pool context height once strand work posted before this call is
    // complete, retaining pool flags.
    size_t flush()
    {
        std::promise<size_t> promise{};
        chaser_.build_template(false, [&](const code&,
            const system::chain::context& context, const system::hash_digest&,
            const node::pool_template_ptr&, const node::template_txs_ptr&,
            const node::template_projection::ptr&) NOEXCEPT
        {
            flags_ = context.flags;
            promise.set_value(context.height);
        });

        return promise.get_future().get();
    }

    // True if the tx has no pool row (read on the strand).
    bool rowless(const database::tx_link& link)
    {
        return chaser_.run([&]() NOEXCEPT
        {
            return store_.pool.first(link).is_terminal();
        });
    }

    // True if the tx has a present pool row (read on the strand).
    bool present(const database::tx_link& link)
    {
        return chaser_.run([&]() NOEXCEPT
        {
            const auto row = store_.pool.first(link);
            return !row.is_terminal() && pool::algorithm::is_present(
                store_.pool_index.cells.at(row.value));
        });
    }

    configuration config_;
    node::store store_;
    node::query query_;
    network::logger log_{};
    revalidation_node node_;
    revalidation_accessor chaser_;
    uint32_t flags_{};
};

// A spender unvalidated by a reorganization passes revalidation, and a rival
// is confirmed before the result is applied, so the compaction that drops its
// row is held off until the result is applied.
BC_FIXTURE_TEST_CASE(chaser_transaction__revalidated__rival_confirmed_before_applied__compacted_after, chaser_transaction_revalidation_fixture)
{
    const auto first = spend(parent_value - 1'000);
    const auto second = spend(first->hash(false), parent_value - 3'000);
    const auto rival = spend(first->hash(false), parent_value - 2'000);
    const auto opened = flush();
    const auto block = push({ first });
    chaser_.organized(block);
    chaser_.compact_pool();
    const auto raised = flush();
    const auto result = submit(package({ second }));
    const auto link = query_.to_tx(second->hash(false));
    const auto popped = query_.pop_confirmed() && query_.pop_candidate();
    chaser_.reorganized(block);
    const auto lowered = flush();
    chaser_.compute();
    chaser_.await_held();
    const auto again = push({ first, rival });
    chaser_.organized(again);
    chaser_.compact_pool();
    const auto regained = flush();
    const auto kept = !rowless(link);
    chaser_.release();
    const auto settled = flush();
    const auto compacted = rowless(link);

    BC_REQUIRE_EQUAL(opened, 2u);
    BC_REQUIRE(!block.is_terminal());
    BC_REQUIRE_EQUAL(raised, 3u);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE(popped);
    BC_REQUIRE_EQUAL(lowered, 2u);
    BC_REQUIRE_EQUAL(chaser_.passed(), 1u);
    BC_REQUIRE(!again.is_terminal());
    BC_REQUIRE_EQUAL(regained, 3u);
    BC_REQUIRE(kept);
    BC_REQUIRE_EQUAL(settled, 3u);
    BC_REQUIRE(!node_.suspended());
    BC_REQUIRE(compacted);
}

// A block tx and its pooled spender each spend a block output.
BC_FIXTURE_TEST_CASE(chaser_transaction__revalidated__spender_of_unvalidated_parent__passed_with_parent, chaser_transaction_revalidation_fixture)
{
    const auto first = spend(parent_value - 1'000);
    const auto second = spend(first->hash(false), parent_value - 3'000);
    const auto third = spend(second->hash(false), parent_value - 5'000);
    const auto opened = flush();
    const auto result = submit(package({ first, second, third }));
    const auto link = query_.to_tx(third->hash(false));
    const auto block = push({ first, second });
    chaser_.organized(block);
    const auto raised = flush();
    const auto popped = query_.pop_confirmed() && query_.pop_candidate();
    chaser_.reorganized(block);
    const auto lowered = flush();
    const auto unvalidated = !present(link);
    chaser_.compute();
    chaser_.await_held();
    chaser_.release();
    const auto settled = flush();

    BC_REQUIRE_EQUAL(opened, 2u);
    BC_REQUIRE_EQUAL(result.first, node::error::success);
    BC_REQUIRE(!block.is_terminal());
    BC_REQUIRE_EQUAL(raised, 3u);
    BC_REQUIRE(popped);
    BC_REQUIRE_EQUAL(lowered, 2u);
    BC_REQUIRE(unvalidated);
    BC_REQUIRE_EQUAL(chaser_.passed(), 2u);
    BC_REQUIRE_EQUAL(settled, 2u);
    BC_REQUIRE(present(query_.to_tx(second->hash(false))));
    BC_REQUIRE(present(link));
}

BC_AUTO_TEST_SUITE_END()
