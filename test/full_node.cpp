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
#include "test.hpp"
#include <chrono>
#include <future>
#include <thread>

BC_PUSH_WARNING(NO_THROW_IN_NOEXCEPT)

// A store that can be placed in a fault or disk full state.
class fault_store
  : public node::store
{
public:
    using node::store::store;

    void set_fault(const database::error::error_t& ec) NOEXCEPT
    {
        (header_head_.*(&accessor::set_first_code))(ec);
    }

    void set_full(size_t required) NOEXCEPT
    {
        (header_head_.*(&accessor::set_disk_space))(required);
    }

private:
    struct accessor
      : public database::map
    {
        using database::map::set_first_code;
        using database::map::set_disk_space;
    };
};

// A full node that records the code of a services stop.
class services_full_node
  : public full_node
{
public:
    using full_node::full_node;

    void stop_services(const code& ec) NOEXCEPT override
    {
        services_code = ec;
        full_node::stop_services(ec);
    }

    code services_code{};
};

// A full node without peer connections over a created store.
struct full_node_setup_fixture
{
    DELETE_COPY_MOVE(full_node_setup_fixture);

    using configurator = std::function<void(configuration&)>;
    explicit full_node_setup_fixture(const configurator& configure={})
      : config_{ test::node_configuration() },
        store_
        {
            [&]() NOEXCEPT -> const database::settings&
            {
                config_.database.path = TEST_DIRECTORY;
                config_.network.path = TEST_DIRECTORY;
                config_.network.inbound.connections = 0;
                config_.network.outbound.connections = 0;
                config_.network.outbound.seeds.clear();
                if (configure)
                    configure(config_);

                return config_.database;
            }()
        },
        query_{ store_ },
        node_{ query_, config_, log_ }
    {
        BC_REQUIRE(test::clear(test::directory));
        const auto ec = store_.create([](auto, auto) NOEXCEPT {});
        BC_REQUIRE_MESSAGE(!ec, ec.message());
    }

    ~full_node_setup_fixture()
    {
        close();
        const auto ec = store_.close([](auto, auto) NOEXCEPT {});
        BC_WARN_MESSAGE(!ec, ec.message());
        test::clear(test::directory);
    }

    bool initialize()
    {
        return query_.initialize(config_.bitcoin.genesis_block);
    }

    code start()
    {
        std::promise<code> promise{};
        node_.start([&](const code& ec) NOEXCEPT
        {
            promise.set_value(ec);
        });

        return promise.get_future().get();
    }

    code run()
    {
        std::promise<code> promise{};
        node_.run([&](const code& ec) NOEXCEPT
        {
            promise.set_value(ec);
        });

        return promise.get_future().get();
    }

    void close()
    {
        if (!closed_)
            node_.close();

        closed_ = true;
    }

    using snapshot_result = std::pair<code, chaser_metrics::snapshot_cptr>;

    /// The code and snapshot of a collection now.
    snapshot_result collected()
    {
        std::promise<snapshot_result> promise{};
        node_.collect_metrics([&](const code& ec,
            const chaser_metrics::snapshot_cptr& snapshot) NOEXCEPT
        {
            promise.set_value({ ec, snapshot });
        });

        return promise.get_future().get();
    }

    /// The code and latest snapshot.
    snapshot_result latest()
    {
        std::promise<snapshot_result> promise{};
        node_.get_snapshot([&](const code& ec,
            const chaser_metrics::snapshot_cptr& snapshot) NOEXCEPT
        {
            promise.set_value({ ec, snapshot });
        });

        return promise.get_future().get();
    }

    /// The code and numbered snapshot.
    snapshot_result numbered(uint64_t number)
    {
        std::promise<snapshot_result> promise{};
        node_.get_snapshots(number, [&](const code& ec,
            const chaser_metrics::snapshot_cptr&,
            const chaser_metrics::snapshot_cptr& snapshot) NOEXCEPT
        {
            promise.set_value({ ec, snapshot });
        });

        return promise.get_future().get();
    }

    /// Future code of the next notification of the event.
    std::future<code> subscribe(chase event)
    {
        const auto promise = std::make_shared<std::promise<code>>();
        node_.subscribe_chase([=](const code& ec, event_value value) NOEXCEPT
        {
            if (to_chase(value) != event)
                return true;

            promise->set_value(ec);
            return false;
        }, [](const code&, object_key) NOEXCEPT {});

        return promise->get_future();
    }

    /// Wait (bounded) for the future.
    static bool ready(const std::future<code>& future)
    {
        const auto status = future.wait_for(std::chrono::seconds(10));
        return status == std::future_status::ready;
    }

    /// Wait (bounded) for the condition to be satisfied.
    static bool await(const std::function<bool()>& satisfied)
    {
        using namespace std::chrono;
        const auto deadline = steady_clock::now() + seconds(10);
        while (steady_clock::now() < deadline)
        {
            if (satisfied())
                return true;

            std::this_thread::sleep_for(milliseconds(10));
        }

        return false;
    }

protected:
    configuration config_;
    fault_store store_;
    node::query query_;
    network::logger log_{};
    services_full_node node_;

private:
    bool closed_{};
};

struct full_node_metrics_setup_fixture
  : full_node_setup_fixture
{
    inline full_node_metrics_setup_fixture()
      : full_node_setup_fixture([](configuration& config)
        {
            config.node.metrics.enabled = true;
        })
    {
    }
};

struct full_node_current_setup_fixture
  : full_node_setup_fixture
{
    inline full_node_current_setup_fixture()
      : full_node_setup_fixture([](configuration& config)
        {
            config.node.currency_window_minutes = 0;
        })
    {
    }
};

struct full_node_maximum_height_setup_fixture
  : full_node_setup_fixture
{
    inline full_node_maximum_height_setup_fixture()
      : full_node_setup_fixture([](configuration& config)
        {
            config.node.maximum_height = 1;
        })
    {
    }
};

struct full_node_unfiltered_setup_fixture
  : full_node_setup_fixture
{
    inline full_node_unfiltered_setup_fixture()
      : full_node_setup_fixture([](configuration& config)
        {
            config.node.provide_filters = true;
            config.database.envelope.provide_filters = false;
        })
    {
    }
};

static const system::chain::header orphan
{
    1u,
    system::hash_digest{ 0x42 },
    system::null_hash,
    0u,
    0u,
    0u
};

BC_FIXTURE_TEST_SUITE(full_node_tests, full_node_setup_fixture)

// start/run/close

BC_AUTO_TEST_CASE(full_node__start__uninitialized__store_uninitialized)
{
    BC_REQUIRE_EQUAL(start(), error::store_uninitialized);
}

BC_FIXTURE_TEST_CASE(full_node__start__unfiltered_provide_filters__filter_unindexed, full_node_unfiltered_setup_fixture)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE_EQUAL(start(), error::filter_unindexed);
}

BC_AUTO_TEST_CASE(full_node__start__invalid_candidate_top__organize1)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(query_.push_candidate(database::header_link{ 42 }));
    BC_REQUIRE_EQUAL(start(), error::organize1);
}

BC_AUTO_TEST_CASE(full_node__run__started__success)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    BC_REQUIRE(!run());
    BC_REQUIRE(!node_.suspended());
}

BC_AUTO_TEST_CASE(full_node__run__closed__service_stopped)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    close();
    BC_REQUIRE_EQUAL(run(), network::error::service_stopped);
}

BC_AUTO_TEST_CASE(full_node__run__closed_while_queued__service_stopped)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());

    std::promise<bool> blocked{};
    network::io::post(node_.strand(), [&]() NOEXCEPT
    {
        blocked.set_value(await([&]() { return node_.closed(); }));
    });

    std::promise<code> promise{};
    node_.run([&](const code& ec) NOEXCEPT
    {
        promise.set_value(ec);
    });

    close();
    BC_REQUIRE(blocked.get_future().get());
    BC_REQUIRE_EQUAL(promise.get_future().get(), network::error::service_stopped);
}

// events

BC_AUTO_TEST_CASE(full_node__notify__subscribed__notified)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    auto future = subscribe(chase::template_);
    node_.notify(error::orphan_header, chases::template_{ 42 });
    BC_REQUIRE(ready(future));
    BC_REQUIRE_EQUAL(future.get(), error::orphan_header);
}

BC_AUTO_TEST_CASE(full_node__notify_one__subscribed__notified)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());

    std::promise<object_key> keyed{};
    std::promise<code> notified{};
    node_.subscribe_chase([&](const code& ec, event_value value) NOEXCEPT
    {
        if (to_chase(value) != chase::template_)
            return true;

        notified.set_value(ec);
        return false;
    }, [&](const code&, object_key key) NOEXCEPT
    {
        keyed.set_value(key);
    });

    node_.notify_one(keyed.get_future().get(), error::orphan_header, chases::template_{ 42 });
    BC_REQUIRE_EQUAL(notified.get_future().get(), error::orphan_header);
}

BC_AUTO_TEST_CASE(full_node__unsubscribe_chase__subscribed__service_stopped)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());

    std::promise<object_key> keyed{};
    std::promise<code> stopped{};
    node_.subscribe_chase([&](const code& ec, event_value value) NOEXCEPT
    {
        if (to_chase(value) != chase::stop)
            return true;

        stopped.set_value(ec);
        return false;
    }, [&](const code&, object_key key) NOEXCEPT
    {
        keyed.set_value(key);
    });

    node_.unsubscribe_chase(keyed.get_future().get());
    BC_REQUIRE_EQUAL(stopped.get_future().get(), network::error::service_stopped);
}

// suspensions

BC_AUTO_TEST_CASE(full_node__fault__node_error__suspended)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    BC_REQUIRE(!run());
    auto future = subscribe(chase::suspend);
    node_.fault(error::orphan_header);
    BC_REQUIRE(ready(future));
    BC_REQUIRE_EQUAL(future.get(), error::suspended_channel);
    BC_REQUIRE(node_.suspended());
}

BC_AUTO_TEST_CASE(full_node__fault__node_error__fault_locked)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    BC_REQUIRE(!run());
    BC_REQUIRE(!query_.is_fault_locked());
    node_.fault(error::orphan_header);
    BC_REQUIRE(query_.is_fault_locked());
}

BC_AUTO_TEST_CASE(full_node__fault__node_error__services_stopped)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    BC_REQUIRE(!run());
    node_.fault(error::orphan_header);
    BC_REQUIRE_EQUAL(node_.services_code, error::orphan_header);
}

BC_AUTO_TEST_CASE(full_node__fault__disk_full__services_not_stopped)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    BC_REQUIRE(!run());
    store_.set_full(42);
    node_.fault(error::orphan_header);
    BC_REQUIRE(!node_.services_code);
    BC_REQUIRE(!query_.is_fault_locked());
    BC_REQUIRE(node_.suspended());
}

BC_AUTO_TEST_CASE(full_node__fault__store_fault__services_stopped)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    BC_REQUIRE(!run());
    store_.set_fault(database::error::mmap_failure);
    node_.fault(error::orphan_header);
    BC_REQUIRE_EQUAL(node_.services_code, error::orphan_header);
    BC_REQUIRE(query_.is_fault_locked());
    BC_REQUIRE(node_.suspended());
}

BC_AUTO_TEST_CASE(full_node__fault__success__not_fault_locked)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    BC_REQUIRE(!run());
    node_.fault(error::success);
    BC_REQUIRE(!query_.is_fault_locked());
}

BC_AUTO_TEST_CASE(full_node__resume__faulted__not_resumed)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    BC_REQUIRE(!run());
    node_.fault(error::orphan_header);
    BC_REQUIRE(node_.suspended());
    BC_REQUIRE(!node_.resume());
    BC_REQUIRE(node_.suspended());
}

BC_AUTO_TEST_CASE(full_node__resume__suspended__resumed)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    BC_REQUIRE(!run());
    node_.suspend(error::orphan_header);
    BC_REQUIRE(node_.suspended());
    auto future = subscribe(chase::resume);
    BC_REQUIRE(node_.resume());
    BC_REQUIRE(ready(future));
    BC_REQUIRE_EQUAL(future.get(), error::success);
    BC_REQUIRE(!node_.suspended());
}

BC_AUTO_TEST_CASE(full_node__snapshot__running__success_suspended)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    BC_REQUIRE(!run());
    BC_REQUIRE(!node_.snapshot([](auto, auto) NOEXCEPT {}));
    BC_REQUIRE(node_.suspended());
}

BC_AUTO_TEST_CASE(full_node__reload__not_full__success_not_suspended)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    BC_REQUIRE(!run());
    BC_REQUIRE_EQUAL(node_.reload([](auto, auto) NOEXCEPT {}), error::success);
    BC_REQUIRE(!node_.suspended());
}

// chasers

BC_AUTO_TEST_CASE(full_node__notify__snap__resumed)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    BC_REQUIRE(!run());
    auto future = subscribe(chase::resume);
    node_.notify(error::success, chases::snap{ 0 });
    BC_REQUIRE(ready(future));
    BC_REQUIRE_EQUAL(future.get(), error::success);
}

BC_AUTO_TEST_CASE(full_node__notify__block_after_trim__not_suspended)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    BC_REQUIRE(!run());
    auto resumed = subscribe(chase::resume);
    node_.notify(error::success, chases::block{ 0 });
    BC_REQUIRE(ready(resumed));
    BC_REQUIRE_EQUAL(resumed.get(), error::success);

    auto templated = subscribe(chase::template_);
    node_.notify(error::success, chases::block{ 0 });
    node_.notify(error::success, chases::template_{ 0 });
    BC_REQUIRE(ready(templated));
    BC_REQUIRE(!node_.suspended());
}

BC_AUTO_TEST_CASE(full_node__notify__space_not_full__not_suspended)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    BC_REQUIRE(!run());
    auto future = subscribe(chase::template_);
    node_.notify(error::success, chases::space{});
    node_.notify(error::success, chases::template_{ 0 });
    BC_REQUIRE(ready(future));
    BC_REQUIRE(!query_.is_full());
    BC_REQUIRE(!node_.suspended());
}

BC_AUTO_TEST_CASE(full_node__notify__transaction__not_suspended)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    BC_REQUIRE(!run());
    auto future = subscribe(chase::template_);
    node_.notify(error::success, chases::transaction{ 0 });
    node_.notify(error::success, chases::template_{ 0 });
    BC_REQUIRE(ready(future));
    BC_REQUIRE(!node_.suspended());
}

// organizers

BC_AUTO_TEST_CASE(full_node__organize__orphan__orphan_header)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());

    std::promise<code> promise{};
    node_.organize(system::to_shared(orphan), [&](const code& ec, size_t) NOEXCEPT
    {
        promise.set_value(ec);
    });

    BC_REQUIRE_EQUAL(promise.get_future().get(), error::orphan_header);
}

BC_AUTO_TEST_CASE(full_node__organize__milestone_orphan__orphan_header)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());

    std::promise<code> promise{};
    node_.organize(system::to_shared(orphan), true, [&](const code& ec, size_t) NOEXCEPT
    {
        promise.set_value(ec);
    });

    BC_REQUIRE_EQUAL(promise.get_future().get(), error::orphan_header);
}

BC_AUTO_TEST_CASE(full_node__prioritize__unknown__not_found)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());

    std::promise<code> promise{};
    node_.prioritize(orphan.hash(), [&](const code& ec, size_t) NOEXCEPT
    {
        promise.set_value(ec);
    });

    BC_REQUIRE_EQUAL(promise.get_future().get(), database::error::not_found);
}

BC_AUTO_TEST_CASE(full_node__submit__relay_disabled__pooling_disabled)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());

    std::promise<code> promise{};
    const auto txs = system::to_shared<const system::chain::transaction_cptrs>();
    node_.submit(txs, true, [&](const code& ec, size_t) NOEXCEPT
    {
        promise.set_value(ec);
    });

    BC_REQUIRE_EQUAL(promise.get_future().get(), error::pooling_disabled);
}

BC_AUTO_TEST_CASE(full_node__estimate__relay_disabled__estimate_disabled)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());

    std::promise<code> promise{};
    node_.estimate(1, estimate_mode::basic, [&](const code& ec, uint64_t) NOEXCEPT
    {
        promise.set_value(ec);
    });

    BC_REQUIRE_EQUAL(promise.get_future().get(), error::estimate_disabled);
}

// properties

BC_AUTO_TEST_CASE(full_node__start_time__always__not_after_now)
{
    BC_REQUIRE_NE(node_.start_time(), 0);
    BC_REQUIRE(node_.start_time() <= network::zulu_time());
}

BC_AUTO_TEST_CASE(full_node__is_current_header__genesis__false)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!node_.is_current_header(database::header_link{ 0 }));
}

BC_AUTO_TEST_CASE(full_node__is_current_header__missing__false)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!node_.is_current_header(database::header_link{ 42 }));
}

BC_AUTO_TEST_CASE(full_node__is_recent__genesis__false)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!node_.is_recent());
}

BC_AUTO_TEST_CASE(full_node__collect_metrics__disabled__success_null)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    const auto [collect_ec, collect] = collected();
    const auto [latest_ec, last] = latest();
    BC_REQUIRE(!collect_ec);
    BC_REQUIRE(!collect);
    BC_REQUIRE(!latest_ec);
    BC_REQUIRE(!last);
}

BC_AUTO_TEST_CASE(full_node__collect_metrics__closed__service_stopped)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    close();
    BC_REQUIRE_EQUAL(collected().first, network::error::service_stopped);
    BC_REQUIRE_EQUAL(latest().first, network::error::service_stopped);
    BC_REQUIRE_EQUAL(numbered(1).first, network::error::service_stopped);
}

BC_AUTO_TEST_SUITE_END()

BC_FIXTURE_TEST_SUITE(full_node_metrics_tests, full_node_metrics_setup_fixture)

BC_AUTO_TEST_CASE(full_node__collect_metrics__started_without_peers__snapshot_retained)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    const auto [collect_ec, collect] = collected();
    const auto [latest_ec, last] = latest();
    const auto [numbered_ec, number] = numbered(collect->number);
    BC_REQUIRE(!collect_ec);
    BC_REQUIRE(!latest_ec);
    BC_REQUIRE(!numbered_ec);
    BC_REQUIRE(last);
    BC_REQUIRE_GE(last->number, collect->number);
    BC_REQUIRE_EQUAL(number, collect);
    BC_REQUIRE_EQUAL(collect->active.inbound, 0u);
    BC_REQUIRE_EQUAL(collect->chain.confirmed, 0u);
    BC_REQUIRE(collect->services.empty());
}

BC_AUTO_TEST_CASE(full_node__get_snapshots__unretained_number__null)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(!start());
    const auto [collect_ec, collect] = collected();
    const auto [numbered_ec, number] = numbered(zero);
    BC_REQUIRE(!collect_ec);
    BC_REQUIRE(!numbered_ec);
    BC_REQUIRE(!number);
}

BC_AUTO_TEST_SUITE_END()

BC_FIXTURE_TEST_SUITE(full_node_current_tests, full_node_current_setup_fixture)

BC_AUTO_TEST_CASE(full_node__is_current_header__zero_window__true)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(node_.is_current_header(database::header_link{ 42 }));
}

BC_AUTO_TEST_SUITE_END()

BC_FIXTURE_TEST_SUITE(full_node_maximum_height_tests, full_node_maximum_height_setup_fixture)

BC_AUTO_TEST_CASE(full_node__is_recent__confirmed_to_maximum_height__true)
{
    BC_REQUIRE(initialize());
    BC_REQUIRE(query_.push_confirmed(database::header_link{ 0 }, false));
    BC_REQUIRE(node_.is_recent());
}

BC_AUTO_TEST_SUITE_END()

BC_POP_WARNING()
