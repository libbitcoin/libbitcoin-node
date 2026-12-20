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
#include <chrono>
#include <future>
#include <thread>

using namespace system;

static const system::settings validate_settings{ chain::selection::mainnet };
static const uint64_t validate_subsidy = validate_settings.initial_subsidy();

static const ec_compressed validate_generator = base16_array
(
    "0279be667ef9dcbbac55a06295ce870b07029bfcdb2dce28d959f2815b16f81798"
);
static const ec_xonly validate_generator_xonly = base16_array
(
    "79be667ef9dcbbac55a06295ce870b07029bfcdb2dce28d959f2815b16f81798"
);
static const ec_secret validate_generator_secret = base16_array
(
    "0000000000000000000000000000000000000000000000000000000000000001"
);

static const chain::block& validate_genesis()
{
    static const system::settings bitcoin{ chain::selection::mainnet };
    return bitcoin.genesis_block;
}

static chain::transaction validate_coinbase(uint8_t tag, uint64_t value)
{
    const chain::point null{ null_hash, chain::point::null_index };
    const chain::script tagged{ data_chunk{ 0x01, tag }, false };
    const chain::script op_true{ data_chunk{ 0x51 }, false };
    const chain::input input{ null, tagged, max_uint32 };
    const chain::output output{ value, op_true };
    return { 1u, chain::inputs{ input }, chain::outputs{ output }, 0u };
}

static chain::transaction validate_spend(const chain::point& point,
    uint64_t value)
{
    const chain::script op_true{ data_chunk{ 0x51 }, false };
    const chain::input input{ point, chain::script{}, max_uint32 };
    const chain::output output{ value, op_true };
    return { 1u, chain::inputs{ input }, chain::outputs{ output }, 0u };
}

static chain::block validate_block(const chain::block& parent,
    uint32_t height, const chain::transactions& txs)
{
    const auto& genesis = validate_genesis().header();
    hashes ids{};
    for (const auto& tx: txs)
        ids.push_back(tx.hash(false));

    const auto previous = parent.hash();
    const auto root = sha256::merkle_root(std::move(ids));
    const auto timestamp = genesis.timestamp() + height * 600u;
    const auto bits = genesis.bits();
    const chain::header header{ 1u, previous, root, timestamp, bits, height };
    return { header, txs };
}

static const chain::block& validate_a1()
{
    const auto& parent = validate_genesis();
    const auto coinbase = validate_coinbase(1, validate_subsidy);
    static const auto instance = validate_block(parent, 1, { coinbase });
    return instance;
}

static const chain::block& validate_a2()
{
    const auto& parent = validate_a1();
    const auto coinbase = validate_coinbase(2, validate_subsidy);
    static const auto instance = validate_block(parent, 2, { coinbase });
    return instance;
}

static const chain::block& validate_overspent1()
{
    const auto& parent = validate_genesis();
    const auto coinbase = validate_coinbase(3, add1(validate_subsidy));
    static const auto instance = validate_block(parent, 1, { coinbase });
    return instance;
}

static const chain::block& validate_missing2()
{
    const auto& parent = validate_a1();
    const auto prior = parent.transactions_ptr()->front()->hash(false);
    const chain::point missing{ prior, 7 };
    const auto coinbase = validate_coinbase(4, validate_subsidy);
    const auto spend = validate_spend(missing, validate_subsidy);
    static const auto instance = validate_block(parent, 2, { coinbase, spend });
    return instance;
}

static const chain::block& validate_x1()
{
    const auto& parent = validate_genesis();
    const auto coinbase = validate_coinbase(5, validate_subsidy);
    static const auto instance = validate_block(parent, 1, { coinbase });
    return instance;
}

static const chain::block& validate_a3()
{
    const auto& parent = validate_a2();
    const auto coinbase = validate_coinbase(6, validate_subsidy);
    static const auto instance = validate_block(parent, 3, { coinbase });
    return instance;
}

static const chain::block& validate_immature1()
{
    const auto& parent = validate_genesis();
    const auto coinbase = validate_coinbase(7, validate_subsidy);
    const chain::point spent{ coinbase.hash(false), 0 };
    const auto spend = validate_spend(spent, validate_subsidy);
    static const auto instance = validate_block(parent, 1, { coinbase, spend });
    return instance;
}

static const chain::block& validate_coinbases1()
{
    const auto& parent = validate_genesis();
    const auto first = validate_coinbase(8, validate_subsidy);
    const auto second = validate_coinbase(9, validate_subsidy);
    static const auto instance = validate_block(parent, 1, { first, second });
    return instance;
}

// Batchable (pay key hash) and unbatchable (unpatterned) signature prevouts.
static const chain::script& validate_pay_key_hash()
{
    static const auto hash = bitcoin_short_hash(validate_generator);
    static const chain::script instance
    {
        chain::script::to_pay_key_hash_pattern(hash)
    };

    return instance;
}

static const chain::script& validate_unpatterned_key()
{
    using namespace chain;
    static const script instance
    {
        operations
        {
            { to_chunk(validate_generator), true },
            { opcode::checksigverify },
            { opcode::push_positive_1 }
        }
    };

    return instance;
}

// Silent payment eligible output.
static const chain::script& validate_pay_taproot()
{
    using namespace chain;
    static const script instance
    {
        operations
        {
            { opcode::push_positive_1 },
            { to_chunk(validate_generator_xonly), true }
        }
    };

    return instance;
}

static chain::transaction validate_funding()
{
    const auto half = validate_subsidy / two;
    const chain::point null{ null_hash, chain::point::null_index };
    const chain::script tagged{ data_chunk{ 0x01, 10 }, false };
    const chain::input input{ null, tagged, max_uint32 };
    const chain::output pay_key_hash{ half, validate_pay_key_hash() };
    const chain::output unpatterned{ half, validate_unpatterned_key() };
    const chain::outputs funded{ pay_key_hash, unpatterned };
    return { 1u, chain::inputs{ input }, funded, 0u };
}

static chain::transaction validate_signed(const chain::transaction& funding)
{
    using namespace chain;
    const auto half = validate_subsidy / two;
    const auto hash = funding.hash(false);
    const point first{ hash, 0 };
    const point second{ hash, 1 };
    const script empty{};
    const output out{ validate_subsidy, validate_pay_taproot() };
    const input first_unsigned{ first, empty, max_uint32 };
    const input second_unsigned{ second, empty, max_uint32 };
    const inputs unsigned_inputs{ first_unsigned, second_unsigned };
    const transaction unsigned_tx{ 1u, unsigned_inputs, outputs{ out }, 0u };

    endorsement pay_key_hash{};
    endorsement unpatterned{};
    const auto& secret = validate_generator_secret;
    const auto& pay_key_hash_prevout = validate_pay_key_hash();
    const auto& unpatterned_prevout = validate_unpatterned_key();
    const auto version = script_version::unversioned;
    const auto all = coverage::hash_all;
    if (!unsigned_tx.create_endorsement(pay_key_hash, secret,
            pay_key_hash_prevout, 0, half, all, version, 0) ||
        !unsigned_tx.create_endorsement(unpatterned, secret,
            unpatterned_prevout, 1, half, all, version, 0))
        return {};

    const auto key = to_chunk(validate_generator);
    const script pay_key_hash_script
    {
        operations{ { pay_key_hash, true }, { key, true } }
    };
    const script unpatterned_script{ operations{ { unpatterned, true } } };
    const input first_signed{ first, pay_key_hash_script, max_uint32 };
    const input second_signed{ second, unpatterned_script, max_uint32 };
    return { 1u, inputs{ first_signed, second_signed }, outputs{ out }, 0u };
}

// Funding at height 1, spent with signatures at maturity (height 101).
static const chain::blocks& validate_matured()
{
    static const auto instance = []()
    {
        const auto funding = validate_funding();
        const auto& genesis = validate_genesis();
        chain::blocks blocks{ validate_block(genesis, 1, { funding }) };
        for (uint32_t height = 2; height <= 100; ++height)
        {
            const auto tag = possible_narrow_cast<uint8_t>(height + 100u);
            const auto coinbase = validate_coinbase(tag, validate_subsidy);
            const auto& parent = blocks.back();
            blocks.push_back(validate_block(parent, height, { coinbase }));
        }

        const auto coinbase = validate_coinbase(201, validate_subsidy);
        const auto spend = validate_signed(funding);
        const auto& parent = blocks.back();
        blocks.push_back(validate_block(parent, 101, { coinbase, spend }));
        return blocks;
    }();

    return instance;
}

constexpr shrincs128::secret_t validate_shrincs_secret{ 0x42 };
constexpr uint32_t validate_taproot_rules =
    chain::flags::bip141_rule | chain::flags::bip143_rule |
    chain::flags::bip341_rule | chain::flags::bip342_rule;
constexpr uint32_t validate_shrincs_rules =
    validate_taproot_rules | chain::flags::bip360_rule |
    chain::flags::bip_csmux_rule | chain::flags::bip_panic_rule;

// push(flag, key) op_checksig
static const chain::script& validate_shrincs_leaf()
{
    using namespace chain;
    static const auto key = build_chunk(
    {
        data_chunk{ to_value(key_version::shrincs) },
        shrincs128::to_public(validate_shrincs_secret)
    });

    static const script instance
    {
        operations{ { key, true }, { opcode::checksig } }
    };

    return instance;
}

constexpr uint32_t validate_hashcover_rules =
    validate_taproot_rules | chain::flags::bip360_rule |
    chain::flags::bip_hashcover_rule;

// push(key) op_checkshrincs
static const chain::script& validate_hashcover_leaf()
{
    using namespace chain;
    static const script instance
    {
        operations
        {
            { to_chunk(shrincs128::to_public(validate_shrincs_secret)), true },
            { opcode::checkshrincs }
        }
    };

    return instance;
}

constexpr secp521r1_schnorr::secret_t validate_p521_secret{ 0x00, 0x42 };
constexpr uint32_t validate_p521_rules =
    validate_taproot_rules | chain::flags::bip360_rule |
    chain::flags::bip_p521_rule;

// push(key) op_checksig
static const chain::script& validate_p521_leaf()
{
    using namespace chain;
    static const script instance = []()
    {
        secp521r1_schnorr::key_t key{};
        if (!secp521r1_schnorr::public_key(key, validate_p521_secret))
            return script{};

        return script{ operations{ { to_chunk(key), true },
            { opcode::checksig } } };
    }();

    return instance;
}

constexpr uint32_t validate_p521_csmux_rules =
    validate_shrincs_rules | chain::flags::bip_p521_rule;

// push(flag, key) op_checksig
static const chain::script& validate_p521_csmux_leaf()
{
    using namespace chain;
    static const script instance = []()
    {
        secp521r1_schnorr::key_t key{};
        if (!secp521r1_schnorr::public_key(key, validate_p521_secret))
            return script{};

        const auto flagged = build_chunk(
        {
            data_chunk{ to_value(key_version::p521) },
            key
        });

        return script{ operations{ { flagged, true },
            { opcode::checksig } } };
    }();

    return instance;
}

static const hashes& validate_shrincs_path()
{
    static const hashes instance{ null_hash };
    return instance;
}

// Pay to merkle root of leaf and its sibling.
static chain::transaction validate_merkle_root_funding(
    const chain::script& leaf, uint8_t version)
{
    using namespace chain;
    const auto root = taproot::merkle_root(taproot::leaf_hash(version, leaf),
        validate_shrincs_path());
    const point null{ null_hash, point::null_index };
    const script tagged{ data_chunk{ 0x01, 11 }, false };
    const script pay{ script::to_pay_witness_merkle_root_pattern(root) };
    const input in{ null, tagged, max_uint32 };
    return { 1u, inputs{ in }, outputs{ { validate_subsidy, pay } }, 0u };
}

// Signature hash of leaf spend.
static bool validate_sighash(hash_digest& out, const chain::script& leaf,
    uint8_t version, uint8_t sighash_flags, uint32_t rules,
    chain::key_version key)
{
    using namespace chain;
    const auto funding = validate_merkle_root_funding(leaf, version);
    const point prevout{ funding.hash(false), 0 };
    const script op_true{ data_chunk{ 0x51 }, false };
    const input in{ prevout, script{}, max_uint32 };
    const outputs outs{ { validate_subsidy, op_true } };
    const transaction tx{ 1u, inputs{ in }, outs, 0u };
    const auto& ins = *tx.inputs_ptr();
    ins.front()->prevout = funding.outputs_ptr()->front();
    const auto leaf_hash = to_shared(taproot::leaf_hash(version, leaf));
    return tx.signature_hash(out, ins.begin(), leaf, validate_subsidy,
        leaf_hash, script_version::merkle_root, sighash_flags, rules, key);
}

// Stateless signature of leaf spend, with any non-default sighash byte.
static data_chunk validate_endorse(const chain::script& leaf, uint8_t version,
    uint8_t sighash_flags, uint32_t rules)
{
    using namespace chain;
    hash_digest hash{};
    shrincs128::stateless_t signature{};
    const auto& secret = validate_shrincs_secret;
    if (!validate_sighash(hash, leaf, version, sighash_flags, rules,
            key_version::shrincs) ||
        !shrincs128::sign(signature, secret, shrincs128::to_public(secret),
            hash, shrincs_tapscript_context))
        return {};

    if (sighash_flags == coverage::hash_default)
        return to_chunk(signature);

    return build_chunk({ signature, data_chunk{ sighash_flags } });
}

static const data_chunk& validate_endorsement()
{
    static const auto instance = validate_endorse(validate_shrincs_leaf(),
        chain::csmux_leaf_version, chain::coverage::hash_all,
        validate_shrincs_rules);

    return instance;
}

static const data_chunk& validate_hashcover_endorsement()
{
    static const auto instance = validate_endorse(validate_hashcover_leaf(),
        chain::tapscript_version, chain::coverage::hash_default,
        validate_hashcover_rules);

    return instance;
}

// P-521 signature of leaf spend, with any non-default sighash byte.
static data_chunk validate_p521_endorse(const chain::script& leaf,
    uint8_t version, uint8_t sighash_flags, uint32_t rules)
{
    using namespace chain;
    hash_digest hash{};
    secp521r1_schnorr::signature_t signature{};
    if (!validate_sighash(hash, leaf, version, sighash_flags, rules,
            key_version::p521) ||
        !secp521r1_schnorr::sign(signature, validate_p521_secret, hash,
            secp521r1_schnorr::auxiliary_t{}))
        return {};

    if (sighash_flags == coverage::hash_default)
        return to_chunk(signature);

    return build_chunk({ signature, data_chunk{ sighash_flags } });
}

static const data_chunk& validate_p521_endorsement()
{
    static const auto instance = validate_p521_endorse(validate_p521_leaf(),
        chain::tapscript_version, chain::coverage::hash_default,
        validate_p521_rules);

    return instance;
}

static const data_chunk& validate_p521_csmux_endorsement()
{
    static const auto instance = validate_p521_endorse(
        validate_p521_csmux_leaf(), chain::csmux_leaf_version,
        chain::coverage::hash_all, validate_p521_csmux_rules);

    return instance;
}

static chain::transaction validate_endorsed(const data_chunk& endorsement,
    const chain::script& leaf, uint8_t version)
{
    using namespace chain;
    const auto funding = validate_merkle_root_funding(leaf, version);
    const point prevout{ funding.hash(false), 0 };
    const script op_true{ data_chunk{ 0x51 }, false };
    const witness spender
    {
        data_stack
        {
            endorsement,
            leaf.to_data(false),
            taproot::control_block(version, validate_shrincs_path())
        }
    };
    const input in{ prevout, script{}, spender, max_uint32 };
    const outputs outs{ { validate_subsidy, op_true } };
    return { 1u, inputs{ in }, outs, 0u };
}

// Coinbase committed to witness of one other transaction.
static chain::transaction validate_committed(uint8_t tag,
    const chain::transaction& spend)
{
    using namespace chain;
    const auto root = sha256::merkle_root({ null_hash, spend.hash(true) });
    const auto commitment = sha256::double_hash(root, null_hash);
    const auto head = to_big_endian(witness_head);
    const point null{ null_hash, point::null_index };
    const script tagged{ data_chunk{ 0x01, tag }, false };
    const script op_true{ data_chunk{ 0x51 }, false };
    const script committed
    {
        operations
        {
            { opcode::op_return },
            { build_chunk({ head, commitment }), true }
        }
    };
    const witness reserved{ data_stack{ to_chunk(null_hash) } };
    const input in{ null, tagged, reserved, max_uint32 };
    const outputs outs{ { validate_subsidy, op_true }, { 0, committed } };
    return { 1u, inputs{ in }, outs, 0u };
}

// Pay to merkle root at height 1, spent at maturity (height 101).
static chain::blocks validate_merkle_root_chain(const data_chunk& endorsement,
    const chain::script& leaf, uint8_t version)
{
    const auto funding = validate_merkle_root_funding(leaf, version);
    const auto& genesis = validate_genesis();
    chain::blocks blocks{ validate_block(genesis, 1, { funding }) };
    for (uint32_t height = 2; height <= 100; ++height)
    {
        const auto tag = possible_narrow_cast<uint8_t>(height + 100u);
        const auto coinbase = validate_coinbase(tag, validate_subsidy);
        const auto& parent = blocks.back();
        blocks.push_back(validate_block(parent, height, { coinbase }));
    }

    const auto spend = validate_endorsed(endorsement, leaf, version);
    const auto coinbase = validate_committed(201, spend);
    const auto& parent = blocks.back();
    blocks.push_back(validate_block(parent, 101, { coinbase, spend }));
    return blocks;
}

static const chain::blocks& validate_endorsed_chain()
{
    static const auto instance = validate_merkle_root_chain(
        validate_endorsement(), validate_shrincs_leaf(),
        chain::csmux_leaf_version);

    return instance;
}

static const chain::blocks& validate_unendorsed_chain()
{
    static const auto instance = []()
    {
        auto endorsement = validate_endorsement();
        endorsement.at(zero) = bit_not(endorsement.at(zero));
        return validate_merkle_root_chain(endorsement, validate_shrincs_leaf(),
            chain::csmux_leaf_version);
    }();

    return instance;
}

static const chain::blocks& validate_hashcover_chain()
{
    static const auto instance = validate_merkle_root_chain(
        validate_hashcover_endorsement(), validate_hashcover_leaf(),
        chain::tapscript_version);

    return instance;
}

static const chain::blocks& validate_hashcover_invalid_chain()
{
    static const auto instance = []()
    {
        auto endorsement = validate_hashcover_endorsement();
        endorsement.at(zero) = bit_not(endorsement.at(zero));
        return validate_merkle_root_chain(endorsement,
            validate_hashcover_leaf(), chain::tapscript_version);
    }();

    return instance;
}

static const chain::blocks& validate_p521_chain()
{
    static const auto instance = validate_merkle_root_chain(
        validate_p521_endorsement(), validate_p521_leaf(),
        chain::tapscript_version);

    return instance;
}

static const chain::blocks& validate_p521_invalid_chain()
{
    static const auto instance = []()
    {
        auto endorsement = validate_p521_endorsement();
        endorsement.back() = bit_not(endorsement.back());
        return validate_merkle_root_chain(endorsement, validate_p521_leaf(),
            chain::tapscript_version);
    }();

    return instance;
}

static const chain::blocks& validate_p521_csmux_chain()
{
    static const auto instance = validate_merkle_root_chain(
        validate_p521_csmux_endorsement(), validate_p521_csmux_leaf(),
        chain::csmux_leaf_version);

    return instance;
}

static const chain::blocks& validate_p521_csmux_invalid_chain()
{
    static const auto instance = []()
    {
        auto endorsement = validate_p521_csmux_endorsement();
        endorsement.at(one) = bit_not(endorsement.at(one));
        return validate_merkle_root_chain(endorsement,
            validate_p521_csmux_leaf(), chain::csmux_leaf_version);
    }();

    return instance;
}

static bool validate_store(node::query& query, const chain::block& block,
    uint32_t height)
{
    const auto& genesis = validate_genesis().header();
    const database::context context{ 0, height, genesis.timestamp() };
    const auto work = genesis.proof() * add1(height);
    return query.set(block, context, work, false, false);
}

static bool validate_silent_store(node::query& query,
    const chain::block& block, uint32_t height)
{
    const auto& genesis = validate_genesis().header();
    const database::context context
    {
        chain::flags::bip341_rule, height, genesis.timestamp()
    };
    const auto work = genesis.proof() * add1(height);
    return query.set(block, context, work, false, false);
}

static bool validate_unscanned(node::query& query)
{
    return validate_silent_store(query, validate_a1(), 1) &&
        query.push_candidate(query.to_header(validate_a1().hash())) &&
        query.set_block_valid(query.to_header(validate_a1().hash()));
}

static bool validate_candidate(node::query& query, const chain::block& block,
    uint32_t height)
{
    return validate_store(query, block, height) &&
        query.push_candidate(query.to_header(block.hash()));
}

static bool validate_candidates(node::query& query)
{
    return validate_candidate(query, validate_a1(), 1) &&
        validate_candidate(query, validate_a2(), 2);
}

static bool validate_overspent(node::query& query)
{
    return validate_candidate(query, validate_overspent1(), 1);
}

static bool validate_missing(node::query& query)
{
    return validate_candidate(query, validate_a1(), 1) &&
        validate_candidate(query, validate_missing2(), 2);
}

static bool validate_prevalidated(node::query& query)
{
    return validate_candidates(query) &&
        query.set_block_valid(query.to_header(validate_a1().hash())) &&
        query.set_block_unconfirmable(query.to_header(validate_a2().hash()));
}

static bool validate_noncandidate(node::query& query)
{
    return validate_store(query, validate_x1(), 1);
}

static bool validate_staged(node::query& query)
{
    return validate_noncandidate(query) &&
        query.set_prevalid(query.to_header(validate_x1().hash()), false);
}

static bool validate_staged_second(node::query& query)
{
    return validate_noncandidate(query) &&
        query.set_prevalid(query.to_header(validate_x1().hash()), true);
}

static bool validate_immature(node::query& query)
{
    return validate_candidate(query, validate_immature1(), 1);
}

static bool validate_coinbases(node::query& query)
{
    return validate_candidate(query, validate_coinbases1(), 1);
}

static bool validate_matured_candidates(node::query& query)
{
    uint32_t height{};
    for (const auto& block: validate_matured())
    {
        if (!validate_silent_store(query, block, ++height) ||
            !query.push_candidate(query.to_header(block.hash())))
            return false;
    }

    return true;
}

static bool validate_matured_valid(node::query& query)
{
    if (!validate_matured_candidates(query))
        return false;

    for (const auto& block: validate_matured())
        if (!query.set_block_valid(query.to_header(block.hash())))
            return false;

    return true;
}

static bool validate_matured_scanned(node::query& query)
{
    const auto& top = validate_matured().back();
    return validate_matured_candidates(query) &&
        query.set_block_scanned(query.to_header(top.hash()));
}

static bool validate_matured_confirmable(node::query& query)
{
    const auto& top = validate_matured().back();
    return validate_matured_candidates(query) &&
        query.set_block_confirmable(query.to_header(top.hash()));
}

// Each block valid and confirmable but the top, which is only confirmable.
static bool validate_matured_popped(node::query& query)
{
    if (!validate_matured_valid(query))
        return false;

    for (const auto& block: validate_matured())
        if (!query.set_block_confirmable(query.to_header(block.hash())))
            return false;

    const auto& top = validate_matured().back();
    return query.set_block_unknown(query.to_header(top.hash())) &&
        query.set_block_confirmable(query.to_header(top.hash()));
}

static bool validate_flagged_candidates(node::query& query,
    const chain::blocks& blocks, uint32_t flags)
{
    uint32_t height{};
    const auto& genesis = validate_genesis().header();
    for (const auto& block: blocks)
    {
        const database::context context{ flags, ++height, genesis.timestamp() };
        const auto work = genesis.proof() * add1(height);
        if (!query.set(block, context, work, false, false) ||
            !query.push_candidate(query.to_header(block.hash())))
            return false;
    }

    return true;
}

static bool validate_endorsed_candidates(node::query& query)
{
    return validate_flagged_candidates(query, validate_endorsed_chain(),
        validate_shrincs_rules);
}

static bool validate_unendorsed_candidates(node::query& query)
{
    return validate_flagged_candidates(query, validate_unendorsed_chain(),
        validate_shrincs_rules);
}

static bool validate_inactive_candidates(node::query& query)
{
    return validate_flagged_candidates(query, validate_unendorsed_chain(),
        validate_taproot_rules);
}

static bool validate_hashcover_candidates(node::query& query)
{
    return validate_flagged_candidates(query, validate_hashcover_chain(),
        validate_hashcover_rules);
}

static bool validate_hashcover_invalid_candidates(node::query& query)
{
    return validate_flagged_candidates(query,
        validate_hashcover_invalid_chain(), validate_hashcover_rules);
}

static bool validate_hashcover_inactive_candidates(node::query& query)
{
    return validate_flagged_candidates(query,
        validate_hashcover_invalid_chain(),
        validate_taproot_rules | chain::flags::bip360_rule);
}

static bool validate_p521_candidates(node::query& query)
{
    return validate_flagged_candidates(query, validate_p521_chain(),
        validate_p521_rules);
}

static bool validate_p521_invalid_candidates(node::query& query)
{
    return validate_flagged_candidates(query, validate_p521_invalid_chain(),
        validate_p521_rules);
}

static bool validate_p521_inactive_candidates(node::query& query)
{
    return validate_flagged_candidates(query, validate_p521_invalid_chain(),
        validate_taproot_rules | chain::flags::bip360_rule);
}

static bool validate_p521_csmux_candidates(node::query& query)
{
    return validate_flagged_candidates(query, validate_p521_csmux_chain(),
        validate_p521_csmux_rules);
}

static bool validate_p521_csmux_invalid_candidates(node::query& query)
{
    return validate_flagged_candidates(query,
        validate_p521_csmux_invalid_chain(), validate_p521_csmux_rules);
}

static bool validate_p521_csmux_inactive_candidates(node::query& query)
{
    return validate_flagged_candidates(query,
        validate_p521_csmux_invalid_chain(), validate_shrincs_rules);
}

static bool validate_silent_candidates(node::query& query)
{
    return validate_silent_store(query, validate_a1(), 1) &&
        query.push_candidate(query.to_header(validate_a1().hash())) &&
        validate_silent_store(query, validate_a2(), 2) &&
        query.push_candidate(query.to_header(validate_a2().hash()));
}

static void validate_silent_batched(configuration& config)
{
    config.node.use_gpu = false;
    config.node.batch_silent = 1;
    config.node.cpu_batch_silent = true;
    config.node.silent_start_height = 0;
}

static void validate_uncheckpointed(configuration& config)
{
    config.bitcoin.checkpoints.clear();
}

static void validate_current(configuration& config)
{
    config.bitcoin.checkpoints.clear();
    config.node.currency_window_minutes = 0;
}

static bool is_valid_only(database::block_state state)
{
    return database::is_validated(state) && !database::is_confirmable(state);
}

struct validate_setup_fixture
{
    DELETE_COPY_MOVE(validate_setup_fixture);

    using condition = std::function<bool()>;
    using initializer = std::function<bool(node::query&)>;
    using configurator = std::function<void(configuration&)>;

    static configuration configure(const configurator& configurer)
    {
        configuration config{ test::node_configuration() };
        config.database.path = TEST_DIRECTORY;
        config.network.path = TEST_DIRECTORY;
        config.network.inbound.connections = 0;
        config.network.inbound.binds.clear();
        config.network.outbound.connections = 0;
        config.network.outbound.seeds.clear();
        config.node.provide_filters = true;
        if (configurer)
            configurer(config);

        system::batched::accelerate(config.node.use_gpu);

        config.database.initialize(config.bitcoin, config.node.limited_blocks,
            config.node.provide_filters, config.node.require_witness,
            config.node.silent_start_height);

        return config;
    }

    validate_setup_fixture(const initializer& setup,
        const configurator& configurer)
      : config_{ configure(configurer) },
        store_{ config_.database },
        query_{ store_ },
        node_{ query_, config_, log_ }
    {
        test::clear(test::directory);
        auto ec = store_.create([](auto, auto) {});
        BC_REQUIRE_MESSAGE(!ec, ec.message());
        BC_REQUIRE(query_.initialize(config_.bitcoin.genesis_block));
        BC_REQUIRE(setup(query_));

        std::promise<code> started{};
        node_.start([&](const code& ec) NOEXCEPT { started.set_value(ec); });
        ec = started.get_future().get();
        BC_REQUIRE_MESSAGE(!ec, ec.message());

        std::promise<code> running{};
        node_.run([&](const code& ec) NOEXCEPT { running.set_value(ec); });
        ec = running.get_future().get();
        BC_REQUIRE_MESSAGE(!ec, ec.message());
    }

    ~validate_setup_fixture()
    {
        node_.close();
        const auto ec = store_.close([](auto, auto) {});
        BC_WARN_MESSAGE(!ec, ec.message());
        test::clear(test::directory);
    }

    configuration config_;
    node::store store_;
    node::query query_;
    network::logger log_{};
    full_node node_;

    bool await(const condition& satisfied)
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

    database::block_state state(const chain::block& block) const
    {
        return query_.get_block_state(query_.to_header(block.hash()));
    }

    bool confirmed(size_t top)
    {
        return await([&]() { return query_.get_top_confirmed() == top; });
    }

    bool stated(const chain::block& block,
        bool(*expected)(database::block_state))
    {
        return await([&]() { return expected(state(block)); });
    }
};

struct validate_unvalidated_fixture
  : validate_setup_fixture
{
    validate_unvalidated_fixture()
      : validate_setup_fixture(validate_candidates, validate_uncheckpointed)
    {
    }
};

struct validate_current_fixture
  : validate_setup_fixture
{
    validate_current_fixture()
      : validate_setup_fixture(validate_candidates, [](configuration& config)
        {
            config.bitcoin.checkpoints.clear();
            config.node.currency_window_minutes = 0;
            config.node.silent_start_height = 0;
        })
    {
    }
};

struct validate_unscanned_fixture
  : validate_setup_fixture
{
    validate_unscanned_fixture()
      : validate_setup_fixture(validate_unscanned, [](configuration& config)
        {
            config.bitcoin.checkpoints.clear();
            config.node.silent_start_height = 0;
        })
    {
    }
};

struct validate_overspent_fixture
  : validate_setup_fixture
{
    validate_overspent_fixture()
      : validate_setup_fixture(validate_overspent, validate_uncheckpointed)
    {
    }
};

struct validate_missing_fixture
  : validate_setup_fixture
{
    validate_missing_fixture()
      : validate_setup_fixture(validate_missing, validate_uncheckpointed)
    {
    }
};

struct validate_checkpointed_missing_fixture
  : validate_setup_fixture
{
    validate_checkpointed_missing_fixture()
      : validate_setup_fixture(validate_missing, {})
    {
    }
};

struct validate_checkpointed_fixture
  : validate_setup_fixture
{
    validate_checkpointed_fixture()
      : validate_setup_fixture(validate_candidates, {})
    {
    }
};

struct validate_unfiltered_fixture
  : validate_setup_fixture
{
    validate_unfiltered_fixture()
      : validate_setup_fixture(validate_candidates, [](configuration& config)
        {
            config.node.provide_filters = false;
        })
    {
    }
};

struct validate_prevalidated_fixture
  : validate_setup_fixture
{
    validate_prevalidated_fixture()
      : validate_setup_fixture(validate_prevalidated, [](configuration& config)
        {
            config.bitcoin.checkpoints.clear();
            config.node.provide_filters = false;
        })
    {
    }
};

struct validate_maximum_fixture
  : validate_setup_fixture
{
    validate_maximum_fixture()
      : validate_setup_fixture(validate_candidates, [](configuration& config)
        {
            config.bitcoin.checkpoints.clear();
            config.node.maximum_height = 1;
        })
    {
    }
};

struct validate_staged_fixture
  : validate_setup_fixture
{
    validate_staged_fixture()
      : validate_setup_fixture(validate_staged, [](configuration& config)
        {
            config.node.batch_verify = 1;
        })
    {
    }
};

struct validate_staged_second_fixture
  : validate_setup_fixture
{
    validate_staged_second_fixture()
      : validate_setup_fixture(validate_staged_second, [](configuration& config)
        {
            config.node.batch_verify = 1;
        })
    {
    }
};

struct validate_windowed_fixture
  : validate_setup_fixture
{
    validate_windowed_fixture()
      : validate_setup_fixture(validate_noncandidate, {})
    {
    }
};

struct validate_windowed_cpu_fixture
  : validate_setup_fixture
{
    validate_windowed_cpu_fixture()
      : validate_setup_fixture(validate_noncandidate, [](configuration& config)
        {
            config.node.use_gpu = false;
            config.node.batch_verify = 1;
            config.node.cpu_batch_verify = true;
        })
    {
    }
};

struct validate_immature_fixture
  : validate_setup_fixture
{
    validate_immature_fixture()
      : validate_setup_fixture(validate_immature, validate_uncheckpointed)
    {
    }
};

struct validate_coinbases_fixture
  : validate_setup_fixture
{
    validate_coinbases_fixture()
      : validate_setup_fixture(validate_coinbases, validate_uncheckpointed)
    {
    }
};

struct validate_current_overspent_fixture
  : validate_setup_fixture
{
    validate_current_overspent_fixture()
      : validate_setup_fixture(validate_overspent, validate_current)
    {
    }
};

static void validate_captured(configuration& config)
{
    config.bitcoin.checkpoints.clear();
    config.node.batch_verify = 1;
    config.node.cpu_batch_verify = true;
    validate_silent_batched(config);
}

struct validate_captured_fixture
  : validate_setup_fixture
{
    validate_captured_fixture()
      : validate_setup_fixture(validate_matured_candidates, validate_captured)
    {
    }
};

static void validate_silent(configuration& config)
{
    config.bitcoin.checkpoints.clear();
    config.node.silent_start_height = 0;
}

struct validate_uncached_fixture
  : validate_setup_fixture
{
    validate_uncached_fixture()
      : validate_setup_fixture(validate_matured_valid, validate_silent)
    {
    }
};

struct validate_silent_fixture
  : validate_setup_fixture
{
    validate_silent_fixture()
      : validate_setup_fixture(validate_matured_candidates, validate_silent)
    {
    }
};

struct validate_endorsed_fixture
  : validate_setup_fixture
{
    validate_endorsed_fixture()
      : validate_setup_fixture(validate_endorsed_candidates,
            validate_uncheckpointed)
    {
    }
};

struct validate_unendorsed_fixture
  : validate_setup_fixture
{
    validate_unendorsed_fixture()
      : validate_setup_fixture(validate_unendorsed_candidates,
            validate_uncheckpointed)
    {
    }
};

struct validate_inactive_fixture
  : validate_setup_fixture
{
    validate_inactive_fixture()
      : validate_setup_fixture(validate_inactive_candidates,
            validate_uncheckpointed)
    {
    }
};

struct validate_hashcover_fixture
  : validate_setup_fixture
{
    validate_hashcover_fixture()
      : validate_setup_fixture(validate_hashcover_candidates,
            validate_uncheckpointed)
    {
    }
};

struct validate_hashcover_invalid_fixture
  : validate_setup_fixture
{
    validate_hashcover_invalid_fixture()
      : validate_setup_fixture(validate_hashcover_invalid_candidates,
            validate_uncheckpointed)
    {
    }
};

struct validate_hashcover_inactive_fixture
  : validate_setup_fixture
{
    validate_hashcover_inactive_fixture()
      : validate_setup_fixture(validate_hashcover_inactive_candidates,
            validate_uncheckpointed)
    {
    }
};

struct validate_p521_fixture
  : validate_setup_fixture
{
    validate_p521_fixture()
      : validate_setup_fixture(validate_p521_candidates,
            validate_uncheckpointed)
    {
    }
};

struct validate_p521_invalid_fixture
  : validate_setup_fixture
{
    validate_p521_invalid_fixture()
      : validate_setup_fixture(validate_p521_invalid_candidates,
            validate_uncheckpointed)
    {
    }
};

struct validate_p521_inactive_fixture
  : validate_setup_fixture
{
    validate_p521_inactive_fixture()
      : validate_setup_fixture(validate_p521_inactive_candidates,
            validate_uncheckpointed)
    {
    }
};

struct validate_p521_csmux_fixture
  : validate_setup_fixture
{
    validate_p521_csmux_fixture()
      : validate_setup_fixture(validate_p521_csmux_candidates,
            validate_uncheckpointed)
    {
    }
};

struct validate_p521_csmux_invalid_fixture
  : validate_setup_fixture
{
    validate_p521_csmux_invalid_fixture()
      : validate_setup_fixture(validate_p521_csmux_invalid_candidates,
            validate_uncheckpointed)
    {
    }
};

struct validate_p521_csmux_inactive_fixture
  : validate_setup_fixture
{
    validate_p521_csmux_inactive_fixture()
      : validate_setup_fixture(validate_p521_csmux_inactive_candidates,
            validate_uncheckpointed)
    {
    }
};

struct validate_scanned_fixture
  : validate_setup_fixture
{
    validate_scanned_fixture()
      : validate_setup_fixture(validate_matured_scanned, validate_silent)
    {
    }
};

struct validate_confirmable_fixture
  : validate_setup_fixture
{
    validate_confirmable_fixture()
      : validate_setup_fixture(validate_matured_confirmable, validate_silent)
    {
    }
};

struct validate_popped_fixture
  : validate_setup_fixture
{
    validate_popped_fixture()
      : validate_setup_fixture(validate_matured_popped, validate_silent)
    {
    }
};

static void validate_silent_bypass(configuration& config)
{
    validate_silent_batched(config);
    config.node.maximum_height = 2;
}

struct validate_silent_bypass_fixture
  : validate_setup_fixture
{
    validate_silent_bypass_fixture()
      : validate_setup_fixture(validate_silent_candidates,
            validate_silent_bypass)
    {
    }
};

BC_AUTO_TEST_SUITE(chaser_validate_tests)

static bool validate_noncandidates(node::query& query)
{
    return validate_noncandidate(query) && validate_store(query, validate_a1(), 1);
}

struct validate_noncandidates_fixture
  : validate_setup_fixture
{
    validate_noncandidates_fixture()
      : validate_setup_fixture(validate_noncandidates, {})
    {
    }
};

// Commits prevalid to admitting bank, loses drain claim during first drain,
// as completing validation does.
struct validate_drain_accessor
  : chaser_validate
{
    validate_drain_accessor(full_node& node, const database::header_link& link) NOEXCEPT
      : chaser_validate(node), link_(link)
    {
    }

    void drain() NOEXCEPT
    {
        process_batch(true);
    }

    code do_process_batch(bool bank, bool startup) NOEXCEPT override
    {
        if (!lost_)
        {
            lost_ = true;
            if (!archive().set_prevalid(link_, !bank))
                return node::error::batch1;

            process_batch(true);
        }

        return chaser_validate::do_process_batch(bank, startup);
    }

    const database::header_link link_;
    bool lost_{};
};

// Handles events directly and records the branch point of regression.
struct validate_regress_accessor
  : chaser_validate
{
    validate_regress_accessor(full_node& node) NOEXCEPT
      : chaser_validate(node)
    {
    }

    bool chase(event_value value) NOEXCEPT
    {
        return handle_chase(node::error::success, value);
    }

    void do_regressed(height_t branch_point) NOEXCEPT override
    {
        regressed_.set_value(branch_point);
    }

    bool regressed(size_t branch_point) NOEXCEPT
    {
        using namespace std::chrono;
        auto future = regressed_.get_future();
        return future.wait_for(seconds(10)) == std::future_status::ready &&
            future.get() == branch_point;
    }

    std::promise<size_t> regressed_{};
};

BC_FIXTURE_TEST_CASE(chaser_validate__start__unvalidated_candidates__confirmable, validate_unvalidated_fixture)
{
    BC_REQUIRE(confirmed(2));
    BC_REQUIRE(stated(validate_a1(), database::is_confirmable));
    BC_REQUIRE(stated(validate_a2(), database::is_confirmable));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__current_candidates__confirmable, validate_current_fixture)
{
    BC_REQUIRE(confirmed(2));
    BC_REQUIRE(stated(validate_a1(), database::is_confirmable));
    BC_REQUIRE(stated(validate_a2(), database::is_confirmable));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__overspent_coinbase__unconfirmable, validate_overspent_fixture)
{
    BC_REQUIRE(stated(validate_overspent1(), database::is_unconfirmable));
    BC_REQUIRE_EQUAL(query_.get_top_confirmed(), zero);
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__missing_prevout__unconfirmable, validate_missing_fixture)
{
    BC_REQUIRE(stated(validate_missing2(), database::is_unconfirmable));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__checkpointed_missing_prevout__suspended_not_disorganized, validate_checkpointed_missing_fixture)
{
    BC_REQUIRE(await([&]() { return node_.suspended(); }));
    BC_REQUIRE(!database::is_unconfirmable(state(validate_missing2())));
    BC_REQUIRE_EQUAL(query_.get_top_candidate(), two);
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__checkpointed_candidates__organized, validate_checkpointed_fixture)
{
    BC_REQUIRE(confirmed(2));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__checkpointed_unfiltered_candidates__organized, validate_unfiltered_fixture)
{
    BC_REQUIRE(confirmed(2));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__prevalidated_candidates__valid_organized, validate_prevalidated_fixture)
{
    BC_REQUIRE(confirmed(1));
    BC_REQUIRE(stated(validate_a1(), database::is_confirmable));
    BC_REQUIRE(stated(validate_a2(), database::is_unconfirmable));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__maximum_height__confirmable, validate_maximum_fixture)
{
    BC_REQUIRE(stated(validate_a1(), database::is_confirmable));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__staged_prevalid__validated, validate_staged_fixture)
{
    BC_REQUIRE_EQUAL(query_.prevalid0_records(), zero);
    BC_REQUIRE(is_valid_only(state(validate_x1())));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__staged_second_bank__validated, validate_staged_second_fixture)
{
    BC_REQUIRE_EQUAL(query_.prevalid_records(true), zero);
    BC_REQUIRE(is_valid_only(state(validate_x1())));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__validated_unscanned__scanned, validate_unscanned_fixture)
{
    BC_REQUIRE(stated(validate_a1(), database::is_scanned));
    BC_REQUIRE_EQUAL(query_.presilent_records(false), zero);
    BC_REQUIRE_EQUAL(query_.presilent_records(true), zero);
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__valid_without_prevouts__confirmed, validate_uncached_fixture)
{
    BC_REQUIRE(confirmed(101));
    BC_REQUIRE(stated(validate_matured().back(), database::is_confirmable));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__silent_spend__scan_records, validate_silent_fixture)
{
    BC_REQUIRE(confirmed(101));
    BC_REQUIRE(!is_zero(query_.scan_records()));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__scanned_silent_spend__no_scan_records, validate_scanned_fixture)
{
    BC_REQUIRE(confirmed(101));
    BC_REQUIRE(is_zero(query_.scan_records()));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__confirmable_not_valid__validated_without_prevouts, validate_confirmable_fixture)
{
    BC_REQUIRE(confirmed(101));
    BC_REQUIRE(stated(validate_matured().back(), database::is_validated));
    BC_REQUIRE(!query_.is_cached_prevouts(query_.to_header(validate_matured().back().hash())));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__popped_confirmables__confirmed_without_prevouts, validate_popped_fixture)
{
    BC_REQUIRE(confirmed(101));
    BC_REQUIRE(stated(validate_matured().back(), database::is_validated));
    BC_REQUIRE(!query_.is_cached_prevouts(query_.to_header(validate_matured().back().hash())));
    BC_REQUIRE(!query_.is_cached_prevouts(query_.to_header(validate_matured().at(99).hash())));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__bip360_shrincs_spend__confirmed, validate_endorsed_fixture)
{
    BC_REQUIRE(confirmed(101));
    BC_REQUIRE(stated(validate_endorsed_chain().back(), database::is_confirmable));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__bip360_invalid_shrincs_spend__unconfirmable, validate_unendorsed_fixture)
{
    BC_REQUIRE(stated(validate_unendorsed_chain().back(), database::is_unconfirmable));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__bip360_inactive_invalid_shrincs_spend__confirmed, validate_inactive_fixture)
{
    BC_REQUIRE(confirmed(101));
    BC_REQUIRE(stated(validate_unendorsed_chain().back(), database::is_confirmable));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__bip360_hashcover_spend__confirmed, validate_hashcover_fixture)
{
    BC_REQUIRE(confirmed(101));
    BC_REQUIRE(stated(validate_hashcover_chain().back(), database::is_confirmable));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__bip360_invalid_hashcover_spend__unconfirmable, validate_hashcover_invalid_fixture)
{
    BC_REQUIRE(stated(validate_hashcover_invalid_chain().back(), database::is_unconfirmable));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__hashcover_inactive_invalid_hashcover_spend__confirmed, validate_hashcover_inactive_fixture)
{
    BC_REQUIRE(confirmed(101));
    BC_REQUIRE(stated(validate_hashcover_invalid_chain().back(), database::is_confirmable));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__bip360_p521_spend__confirmed, validate_p521_fixture)
{
    BC_REQUIRE(confirmed(101));
    BC_REQUIRE(stated(validate_p521_chain().back(), database::is_confirmable));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__bip360_invalid_p521_spend__unconfirmable, validate_p521_invalid_fixture)
{
    BC_REQUIRE(stated(validate_p521_invalid_chain().back(), database::is_unconfirmable));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__p521_inactive_invalid_p521_spend__confirmed, validate_p521_inactive_fixture)
{
    BC_REQUIRE(confirmed(101));
    BC_REQUIRE(stated(validate_p521_invalid_chain().back(), database::is_confirmable));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__bip360_p521_csmux_spend__confirmed, validate_p521_csmux_fixture)
{
    BC_REQUIRE(confirmed(101));
    BC_REQUIRE(stated(validate_p521_csmux_chain().back(), database::is_confirmable));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__bip360_invalid_p521_csmux_spend__unconfirmable, validate_p521_csmux_invalid_fixture)
{
    BC_REQUIRE(stated(validate_p521_csmux_invalid_chain().back(), database::is_unconfirmable));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__p521_inactive_invalid_p521_csmux_spend__confirmed, validate_p521_csmux_inactive_fixture)
{
    BC_REQUIRE(confirmed(101));
    BC_REQUIRE(stated(validate_p521_csmux_invalid_chain().back(), database::is_confirmable));
}

BC_FIXTURE_TEST_CASE(chaser_validate__process_batch__residual_commit_during_drain__drained, validate_noncandidates_fixture)
{
    const auto first = query_.to_header(validate_x1().hash());
    const auto second = query_.to_header(validate_a1().hash());
    BC_REQUIRE(query_.set_prevalid(first, false));

    validate_drain_accessor instance{ node_, second };
    instance.drain();
    BC_REQUIRE(instance.lost_);
    BC_REQUIRE(is_zero(query_.prevalid_records(false)));
    BC_REQUIRE(is_zero(query_.prevalid_records(true)));
    BC_REQUIRE(is_valid_only(state(validate_x1())));
    BC_REQUIRE(is_valid_only(state(validate_a1())));
}

BC_FIXTURE_TEST_CASE(chaser_validate__windowed__prevalid__valid, validate_windowed_fixture)
{
    BC_REQUIRE(query_.set_prevalid(query_.to_header(validate_x1().hash()), false));
    node_.notify(node::error::success, chases::windowed{ 1 });
    BC_REQUIRE(stated(validate_x1(), is_valid_only));
    BC_REQUIRE(await([&]() { return is_zero(query_.prevalid0_records()); }));
}

BC_FIXTURE_TEST_CASE(chaser_validate__windowed__invalid_ecdsa_signature__unconfirmable, validate_windowed_fixture)
{
    const auto link = query_.to_header(validate_x1().hash());
    chain::ecdsa_signatures signatures{};
    BC_REQUIRE(signatures.append(null_hash, validate_generator, ec_signature{}));
    BC_REQUIRE(query_.set_signatures(signatures, link, false));
    BC_REQUIRE(query_.set_prevalid(link, false));
    node_.notify(node::error::success, chases::windowed{ 1 });
    BC_REQUIRE(stated(validate_x1(), database::is_unconfirmable));
    BC_REQUIRE(await([&]() { return is_zero(query_.ecdsa0_records()) && is_zero(query_.prevalid0_records()); }));
}

BC_FIXTURE_TEST_CASE(chaser_validate__windowed__cpu_invalid_ecdsa_signature__unconfirmable, validate_windowed_cpu_fixture)
{
    const auto link = query_.to_header(validate_x1().hash());
    chain::ecdsa_signatures signatures{};
    BC_REQUIRE(signatures.append(null_hash, validate_generator, ec_signature{}));
    BC_REQUIRE(query_.set_signatures(signatures, link, false));
    BC_REQUIRE(query_.set_prevalid(link, false));
    node_.notify(node::error::success, chases::windowed{ 1 });
    BC_REQUIRE(stated(validate_x1(), database::is_unconfirmable));
    BC_REQUIRE(await([&]() { return is_zero(query_.ecdsa0_records()) && is_zero(query_.prevalid0_records()); }));
}

BC_FIXTURE_TEST_CASE(chaser_validate__windowed__invalid_schnorr_signature__unconfirmable, validate_windowed_fixture)
{
    const auto link = query_.to_header(validate_x1().hash());
    chain::schnorr_signatures signatures{};
    signatures.append(null_hash, validate_generator_xonly, ec_signature{});
    BC_REQUIRE(query_.set_signatures(signatures, link, false));
    BC_REQUIRE(query_.set_prevalid(link, false));
    node_.notify(node::error::success, chases::windowed{ 1 });
    BC_REQUIRE(stated(validate_x1(), database::is_unconfirmable));
    BC_REQUIRE(await([&]() { return is_zero(query_.schnorr0_records()) && is_zero(query_.prevalid0_records()); }));
}

////BC_FIXTURE_TEST_CASE(chaser_validate__regressed__confirmed_candidates__unchanged, validate_unvalidated_fixture)
////{
////    BC_REQUIRE(confirmed(2));
////    node_.notify(node::error::success, chases::unfull{});
////    node_.notify(node::error::success, chases::regressed{ 0 });
////    node_.notify(node::error::success, chases::disorganized{ 0 });
////    node_.notify(node::error::success, chases::bump{ 0 });
////    node_.notify(node::error::success, chases::checked{ 1 });
////    BC_REQUIRE(stated(validate_a2(), database::is_confirmable));
////    BC_REQUIRE_EQUAL(query_.get_top_confirmed(), 2u);
////}

BC_FIXTURE_TEST_CASE(chaser_validate__handle_chase__suspended_regressed__regressed, validate_windowed_fixture)
{
    validate_regress_accessor instance{ node_ };
    node_.suspend(node::error::store_trim);
    BC_REQUIRE(instance.chase(chases::regressed{ 1 }));
    BC_REQUIRE(instance.regressed(1));
}

BC_FIXTURE_TEST_CASE(chaser_validate__handle_chase__suspended_disorganized__regressed, validate_windowed_fixture)
{
    validate_regress_accessor instance{ node_ };
    node_.suspend(node::error::store_trim);
    BC_REQUIRE(instance.chase(chases::disorganized{ 1 }));
    BC_REQUIRE(instance.regressed(1));
}

BC_FIXTURE_TEST_CASE(chaser_validate__bump__unfull_new_candidate__confirmable, validate_unvalidated_fixture)
{
    BC_REQUIRE(confirmed(2));
    BC_REQUIRE(validate_candidate(query_, validate_a3(), 3));
    node_.notify(node::error::success, chases::unfull{});
    node_.notify(node::error::success, chases::bump{ 0 });
    BC_REQUIRE(stated(validate_a3(), database::is_confirmable));
    BC_REQUIRE(confirmed(3));
}


BC_FIXTURE_TEST_CASE(chaser_validate__start__immature_internal_spend__unconfirmable, validate_immature_fixture)
{
    BC_REQUIRE(stated(validate_immature1(), database::is_unconfirmable));
    BC_REQUIRE_EQUAL(query_.get_top_confirmed(), zero);
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__extra_coinbases__unconfirmable, validate_coinbases_fixture)
{
    BC_REQUIRE(stated(validate_coinbases1(), database::is_unconfirmable));
    BC_REQUIRE_EQUAL(query_.get_top_confirmed(), zero);
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__current_overspent_coinbase__unconfirmable, validate_current_overspent_fixture)
{
    BC_REQUIRE(stated(validate_overspent1(), database::is_unconfirmable));
    BC_REQUIRE_EQUAL(query_.get_top_confirmed(), zero);
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__captured_signatures_silent_spend__confirmable_scanned, validate_captured_fixture)
{
    BC_REQUIRE(confirmed(101));
    BC_REQUIRE(stated(validate_matured().back(), database::is_confirmable));
    BC_REQUIRE(stated(validate_matured().back(), database::is_scanned));
    BC_REQUIRE(await([&]() { return is_zero(query_.ecdsa_records(false)) && is_zero(query_.ecdsa_records(true)); }));
    BC_REQUIRE(await([&]() { return is_zero(query_.prevalid_records(false)) && is_zero(query_.prevalid_records(true)); }));
    BC_REQUIRE(await([&]() { return is_zero(query_.presilent_records(false)) && is_zero(query_.presilent_records(true)); }));
}

BC_FIXTURE_TEST_CASE(chaser_validate__start__silent_batched_bypass__scanned, validate_silent_bypass_fixture)
{
    BC_REQUIRE(stated(validate_a1(), database::is_scanned));
    BC_REQUIRE(stated(validate_a2(), database::is_scanned));
    BC_REQUIRE(await([&]() { return is_zero(query_.presilent_records(false)) && is_zero(query_.presilent_records(true)); }));
}


BC_AUTO_TEST_SUITE_END()
