###############################################################################
#  Copyright (c) 2014-2026 libbitcoin-node developers (see COPYING).
#
#         GENERATED SOURCE CODE, DO NOT EDIT EXCEPT EXPERIMENTALLY
#
###############################################################################

# Automake settings.
#==============================================================================
# Look for macros in the 'm4' subdirectory.
#------------------------------------------------------------------------------
ACLOCAL_AMFLAGS = -I m4

# Distribute data.
#==============================================================================
# files => ${pkgconfigdir}
#------------------------------------------------------------------------------
pkgconfig_DATA = \
    libbitcoin-node.pc

# files => ${docdir}
#------------------------------------------------------------------------------
doc_DATA = \
    AUTHORS \
    ../../COPYING \
    ChangeLog \
    INSTALL \
    NEWS \
    README

# Libraries.
#==============================================================================
# Target library 'src/libbitcoin-node.la'
#------------------------------------------------------------------------------
lib_LTLIBRARIES = src/libbitcoin-node.la

src_libbitcoin_node_la_LIBS = src/libbitcoin-node.la

src_libbitcoin_node_la_CPPFLAGS = \
    -I${top_builddir}/include \
    -I${srcdir}/../../include \
    ${libbitcoin_database_BUILD_CPPFLAGS} \
    ${libbitcoin_network_BUILD_CPPFLAGS}

src_libbitcoin_node_la_LDFLAGS = \
    ${libbitcoin_database_LDFLAGS} \
    ${libbitcoin_network_LDFLAGS}

src_libbitcoin_node_la_LIBADD = \
    ${libbitcoin_database_LIBS} \
    ${libbitcoin_network_LIBS}

src_libbitcoin_node_la_SOURCES = \
    ${srcdir}/../../src/configuration.cpp \
    ${srcdir}/../../src/define.cpp \
    ${srcdir}/../../src/error.cpp \
    ${srcdir}/../../src/events.cpp \
    ${srcdir}/../../src/full_node.cpp \
    ${srcdir}/../../src/settings.cpp \
    ${srcdir}/../../src/channels/channel_peer.cpp \
    ${srcdir}/../../src/chasers/chaser.cpp \
    ${srcdir}/../../src/chasers/chaser_confirm.cpp \
    ${srcdir}/../../src/chasers/chaser_download.cpp \
    ${srcdir}/../../src/chasers/chaser_header.cpp \
    ${srcdir}/../../src/chasers/chaser_metrics.cpp \
    ${srcdir}/../../src/chasers/chaser_snapshot.cpp \
    ${srcdir}/../../src/chasers/chaser_storage.cpp \
    ${srcdir}/../../src/chasers/chaser_template.cpp \
    ${srcdir}/../../src/chasers/chaser_transaction.cpp \
    ${srcdir}/../../src/chasers/chaser_transaction_compact.cpp \
    ${srcdir}/../../src/chasers/chaser_transaction_context.cpp \
    ${srcdir}/../../src/chasers/chaser_transaction_query.cpp \
    ${srcdir}/../../src/chasers/chaser_transaction_relay.cpp \
    ${srcdir}/../../src/chasers/chaser_transaction_submit.cpp \
    ${srcdir}/../../src/chasers/chaser_validate.cpp \
    ${srcdir}/../../src/chasers/chaser_validate_batch.cpp \
    ${srcdir}/../../src/chasers/chaser_validate_capture.cpp \
    ${srcdir}/../../src/chasers/chaser_validate_parallel.cpp \
    ${srcdir}/../../src/protocols/protocol.cpp \
    ${srcdir}/../../src/protocols/protocol_block_in_31800.cpp \
    ${srcdir}/../../src/protocols/protocol_block_out_106.cpp \
    ${srcdir}/../../src/protocols/protocol_block_out_70001.cpp \
    ${srcdir}/../../src/protocols/protocol_block_out_70012.cpp \
    ${srcdir}/../../src/protocols/protocol_block_out_70014.cpp \
    ${srcdir}/../../src/protocols/protocol_filter_out_70015.cpp \
    ${srcdir}/../../src/protocols/protocol_header_in_31800.cpp \
    ${srcdir}/../../src/protocols/protocol_header_in_70012.cpp \
    ${srcdir}/../../src/protocols/protocol_header_in_70014.cpp \
    ${srcdir}/../../src/protocols/protocol_header_out_31800.cpp \
    ${srcdir}/../../src/protocols/protocol_header_out_70012.cpp \
    ${srcdir}/../../src/protocols/protocol_header_out_70014.cpp \
    ${srcdir}/../../src/protocols/protocol_observer.cpp \
    ${srcdir}/../../src/protocols/protocol_peer.cpp \
    ${srcdir}/../../src/protocols/protocol_performer.cpp \
    ${srcdir}/../../src/protocols/protocol_transaction_in_106.cpp \
    ${srcdir}/../../src/protocols/protocol_transaction_in_70001.cpp \
    ${srcdir}/../../src/protocols/protocol_transaction_in_70013.cpp \
    ${srcdir}/../../src/protocols/protocol_transaction_in_70016.cpp \
    ${srcdir}/../../src/protocols/protocol_transaction_out_106.cpp \
    ${srcdir}/../../src/protocols/protocol_transaction_out_60002.cpp \
    ${srcdir}/../../src/protocols/protocol_transaction_out_70001.cpp \
    ${srcdir}/../../src/protocols/protocol_transaction_out_70013.cpp \
    ${srcdir}/../../src/protocols/protocol_transaction_out_70016.cpp \
    ${srcdir}/../../src/sessions/session.cpp \
    ${srcdir}/../../src/sessions/session_inbound.cpp \
    ${srcdir}/../../src/sessions/session_manual.cpp \
    ${srcdir}/../../src/sessions/session_outbound.cpp \
    ${srcdir}/../../src/types/meters.cpp \
    ${srcdir}/../../src/types/metric.cpp \
    ${srcdir}/../../src/types/mining_event.cpp \
    ${srcdir}/../../src/types/rolling_bloom_filter.cpp \
    ${srcdir}/../../src/types/solo_spans.cpp

nodist_src_libbitcoin_node_la_SOURCES = \
    src/version.cpp

src/version.cpp: FORCE
	@${MKDIR_P} src
	@commit=`git -C ${srcdir} rev-parse HEAD 2>/dev/null || echo unknown`; \
	height=`git -C ${srcdir} rev-list --count HEAD 2>/dev/null || echo 0`; \
	if git -C ${srcdir} status --porcelain 2>/dev/null | grep -q . ; then dirty=1; else dirty=0; fi; \
	sed -e "s|[@]LIBBITCOIN_VERSION_MAJOR[@]|${LIBBITCOIN_VERSION_MAJOR}|g" \
	    -e "s|[@]LIBBITCOIN_VERSION_MINOR[@]|${LIBBITCOIN_VERSION_MINOR}|g" \
	    -e "s|[@]LIBBITCOIN_VERSION_PATCH[@]|$$height|g" \
	    -e "s|[@]GIT_COMMIT_HASH[@]|$$commit|g" \
	    -e "s|[@]GIT_DIRTY[@]|$$dirty|g" \
	    ${srcdir}/../../src/version.cpp.in > $@.tmp; \
	if cmp -s $@.tmp $@; then rm -f $@.tmp; else mv -f $@.tmp $@; fi

FORCE:

include_bitcoindir = \
    ${includedir}/bitcoin

include_bitcoin_HEADERS = \
    ${srcdir}/../../include/bitcoin/node.hpp

include_bitcoin_nodedir = \
    ${includedir}/bitcoin/node

include_bitcoin_node_HEADERS = \
    ${srcdir}/../../include/bitcoin/node/chase.hpp \
    ${srcdir}/../../include/bitcoin/node/configuration.hpp \
    ${srcdir}/../../include/bitcoin/node/define.hpp \
    ${srcdir}/../../include/bitcoin/node/error.hpp \
    ${srcdir}/../../include/bitcoin/node/events.hpp \
    ${srcdir}/../../include/bitcoin/node/full_node.hpp \
    ${srcdir}/../../include/bitcoin/node/preprocessor.hpp \
    ${srcdir}/../../include/bitcoin/node/settings.hpp \
    include/bitcoin/node/version.hpp

include_bitcoin_node_channelsdir = \
    ${includedir}/bitcoin/node/channels

include_bitcoin_node_channels_HEADERS = \
    ${srcdir}/../../include/bitcoin/node/channels/channel.hpp \
    ${srcdir}/../../include/bitcoin/node/channels/channel_peer.hpp \
    ${srcdir}/../../include/bitcoin/node/channels/channels.hpp

include_bitcoin_node_chasersdir = \
    ${includedir}/bitcoin/node/chasers

include_bitcoin_node_chasers_HEADERS = \
    ${srcdir}/../../include/bitcoin/node/chasers/chaser.hpp \
    ${srcdir}/../../include/bitcoin/node/chasers/chaser_confirm.hpp \
    ${srcdir}/../../include/bitcoin/node/chasers/chaser_download.hpp \
    ${srcdir}/../../include/bitcoin/node/chasers/chaser_header.hpp \
    ${srcdir}/../../include/bitcoin/node/chasers/chaser_metrics.hpp \
    ${srcdir}/../../include/bitcoin/node/chasers/chaser_snapshot.hpp \
    ${srcdir}/../../include/bitcoin/node/chasers/chaser_storage.hpp \
    ${srcdir}/../../include/bitcoin/node/chasers/chaser_template.hpp \
    ${srcdir}/../../include/bitcoin/node/chasers/chaser_transaction.hpp \
    ${srcdir}/../../include/bitcoin/node/chasers/chaser_validate.hpp \
    ${srcdir}/../../include/bitcoin/node/chasers/chasers.hpp

include_bitcoin_node_impl_sessionsdir = \
    ${includedir}/bitcoin/node/impl/sessions

include_bitcoin_node_impl_sessions_HEADERS = \
    ${srcdir}/../../include/bitcoin/node/impl/sessions/session_peer.ipp

include_bitcoin_node_protocolsdir = \
    ${includedir}/bitcoin/node/protocols

include_bitcoin_node_protocols_HEADERS = \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_block_in_31800.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_block_out_106.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_block_out_70001.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_block_out_70012.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_block_out_70014.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_filter_out_70015.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_header_in_31800.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_header_in_70012.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_header_in_70014.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_header_out_31800.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_header_out_70012.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_header_out_70014.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_observer.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_peer.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_performer.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_transaction_in_106.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_transaction_in_70001.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_transaction_in_70013.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_transaction_in_70016.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_transaction_out_106.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_transaction_out_60002.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_transaction_out_70001.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_transaction_out_70013.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocol_transaction_out_70016.hpp \
    ${srcdir}/../../include/bitcoin/node/protocols/protocols.hpp

include_bitcoin_node_sessionsdir = \
    ${includedir}/bitcoin/node/sessions

include_bitcoin_node_sessions_HEADERS = \
    ${srcdir}/../../include/bitcoin/node/sessions/session.hpp \
    ${srcdir}/../../include/bitcoin/node/sessions/session_inbound.hpp \
    ${srcdir}/../../include/bitcoin/node/sessions/session_manual.hpp \
    ${srcdir}/../../include/bitcoin/node/sessions/session_outbound.hpp \
    ${srcdir}/../../include/bitcoin/node/sessions/session_peer.hpp \
    ${srcdir}/../../include/bitcoin/node/sessions/sessions.hpp

include_bitcoin_node_typesdir = \
    ${includedir}/bitcoin/node/types

include_bitcoin_node_types_HEADERS = \
    ${srcdir}/../../include/bitcoin/node/types/block_template.hpp \
    ${srcdir}/../../include/bitcoin/node/types/constants.hpp \
    ${srcdir}/../../include/bitcoin/node/types/estimate_mode.hpp \
    ${srcdir}/../../include/bitcoin/node/types/meters.hpp \
    ${srcdir}/../../include/bitcoin/node/types/metric.hpp \
    ${srcdir}/../../include/bitcoin/node/types/mining_event.hpp \
    ${srcdir}/../../include/bitcoin/node/types/mining_pool.hpp \
    ${srcdir}/../../include/bitcoin/node/types/pool_event.hpp \
    ${srcdir}/../../include/bitcoin/node/types/pool_scan.hpp \
    ${srcdir}/../../include/bitcoin/node/types/relay_tier.hpp \
    ${srcdir}/../../include/bitcoin/node/types/rolling_bloom_filter.hpp \
    ${srcdir}/../../include/bitcoin/node/types/solo_spans.hpp \
    ${srcdir}/../../include/bitcoin/node/types/type.hpp \
    ${srcdir}/../../include/bitcoin/node/types/types.hpp

# Tests.
#==============================================================================
# Target test 'test/libbitcoin-node-test'
#------------------------------------------------------------------------------
if WITH_TESTS

check_PROGRAMS = test/libbitcoin-node-test

test_libbitcoin_node_test_CPPFLAGS = \
    ${src_libbitcoin_node_la_CPPFLAGS}

test_libbitcoin_node_test_LDFLAGS = \
    ${mingw_program_LDFLAGS} \
    ${src_libbitcoin_node_la_LDFLAGS}

test_libbitcoin_node_test_LDADD = \
    ${src_libbitcoin_node_la_LIBS} \
    ${src_libbitcoin_node_la_LIBADD}

test_libbitcoin_node_test_SOURCES = \
    ${srcdir}/../../test/channel_peer.cpp \
    ${srcdir}/../../test/configuration.cpp \
    ${srcdir}/../../test/error.cpp \
    ${srcdir}/../../test/full_node.cpp \
    ${srcdir}/../../test/main.cpp \
    ${srcdir}/../../test/settings.cpp \
    ${srcdir}/../../test/test.cpp \
    ${srcdir}/../../test/chasers/chaser.cpp \
    ${srcdir}/../../test/chasers/chaser_confirm.cpp \
    ${srcdir}/../../test/chasers/chaser_download.cpp \
    ${srcdir}/../../test/chasers/chaser_header.cpp \
    ${srcdir}/../../test/chasers/chaser_template.cpp \
    ${srcdir}/../../test/chasers/chaser_transaction.cpp \
    ${srcdir}/../../test/chasers/chaser_transaction_compact.cpp \
    ${srcdir}/../../test/chasers/chaser_transaction_query.cpp \
    ${srcdir}/../../test/chasers/chaser_transaction_relay.cpp \
    ${srcdir}/../../test/chasers/chaser_transaction_submit.cpp \
    ${srcdir}/../../test/chasers/chaser_validate.cpp \
    ${srcdir}/../../test/functional/p2p.cpp \
    ${srcdir}/../../test/functional/p2p_compact.cpp \
    ${srcdir}/../../test/functional/p2p_setup_fixture.cpp \
    ${srcdir}/../../test/functional/p2p_witness.cpp \
    ${srcdir}/../../test/protocols/protocol.cpp \
    ${srcdir}/../../test/protocols/protocol_transaction.cpp \
    ${srcdir}/../../test/sessions/session.cpp \
    ${srcdir}/../../test/types/meters.cpp \
    ${srcdir}/../../test/types/metric.cpp \
    ${srcdir}/../../test/types/mining_event.cpp \
    ${srcdir}/../../test/types/rolling_bloom_filter.cpp \
    ${srcdir}/../../test/types/solo_spans.cpp

TESTS = test_runner.sh

endif WITH_TESTS
