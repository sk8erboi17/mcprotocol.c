CC ?= cc
AR ?= ar
PYTHON ?= python3
CFLAGS ?= -O3
CPPFLAGS ?=
WARNINGS = -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
	-Wcast-align -Wstrict-prototypes -Wmissing-prototypes -Wformat=2 -Wundef \
	-Wdouble-promotion -Wnull-dereference
API_CFLAGS = $(CFLAGS) -std=c11 -DNDEBUG $(WARNINGS)
MINECRAFT_DATA_ROOT ?= ../minecraft-data
SCHEMA_PROTOCOL_JSON ?= $(MINECRAFT_DATA_ROOT)/data/pc/26.1/protocol.json
SCHEMA_PROTOCOL_OVERLAY ?= schema/overlays/776.json
GENERATED_PROTOCOL ?= 776
EMBEDDED_REPORT ?= generated/mc_protocol_$(GENERATED_PROTOCOL).json
COMPONENT_SCHEMA_ARGS = \
	--component-profile "766:$(MINECRAFT_DATA_ROOT)/data/pc/1.20.5/protocol.json" \
	--component-profile "767:$(MINECRAFT_DATA_ROOT)/data/pc/1.21.1/protocol.json" \
	--component-profile "768:$(MINECRAFT_DATA_ROOT)/data/pc/1.21.3/protocol.json" \
	--component-profile "769:$(MINECRAFT_DATA_ROOT)/data/pc/1.21.4/protocol.json" \
	--component-profile "770:$(MINECRAFT_DATA_ROOT)/data/pc/1.21.5/protocol.json" \
	--component-profile "771:$(MINECRAFT_DATA_ROOT)/data/pc/1.21.6/protocol.json" \
	--component-profile "772:$(MINECRAFT_DATA_ROOT)/data/pc/1.21.8/protocol.json" \
	--component-profile "773:$(MINECRAFT_DATA_ROOT)/data/pc/1.21.9/protocol.json" \
	--component-profile "774:$(MINECRAFT_DATA_ROOT)/data/pc/1.21.11/protocol.json" \
	--component-profile "775:$(MINECRAFT_DATA_ROOT)/data/pc/26.1/protocol.json" \
	--component-profile "776:$(MINECRAFT_DATA_ROOT)/data/pc/26.1/protocol.json"
FUZZ_CC ?= clang
FUZZ_TARGETS = varint nbt frame compressed_frame dispatcher movement inventory chunk
FUZZ_BINARIES = $(addprefix build/fuzz/,$(FUZZ_TARGETS))
FUZZ_FLAGS = -O1 -g -std=c11 $(WARNINGS) -UNDEBUG -fno-omit-frame-pointer \
	-fsanitize=fuzzer,address,undefined -DMC_FUZZ_LIBFUZZER
MEDIUM_TESTS = medium_math medium_world medium_move medium_travel \
	medium_fluid medium_local_player medium_blockdata medium_world_interaction \
	medium_entity medium_remote medium_vehicle \
	medium_place medium_state medium_188 medium_188_aim
MEDIUM_TEST_BINARIES = $(addprefix tests/,$(addsuffix _test,$(MEDIUM_TESTS)))
# These tests `#include "api.c"` to reach its static internals. Each one is a
# single translation unit: linking api.c again would define every public
# symbol twice.
MEDIUM_INTERNAL_TESTS = medium_math medium_world medium_move \
	medium_fluid medium_local_player medium_blockdata medium_world_interaction \
	medium_entity medium_remote medium_vehicle \
	medium_place medium_188_aim
MEDIUM_INTERNAL_BINARIES = \
	$(addprefix tests/,$(addsuffix _test,$(MEDIUM_INTERNAL_TESTS)))
# What the packets do, against traces of the vanilla 1.8.8 client.
MEDIUM_188_SESSION_BINARIES = tests/medium_188_chunk_test \
	tests/medium_188_player_test tests/medium_188_session_test
MEDIUM_LINKED_BINARIES = \
	$(filter-out $(MEDIUM_INTERNAL_BINARIES),$(MEDIUM_TEST_BINARIES)) \
	tests/medium_trace_test tests/medium_188_trace_test $(MEDIUM_188_SESSION_BINARIES) \
	tests/medium_188_piston_test \
	tests/medium_188_entity_test \
	tests/medium_188_inventory_test \
	tests/medium_fp_contract_test
# The inventory unit tests include api.c too (single translation units); the
# two trace runners use only api.h and link api.c.
MEDIUM_INVENTORY_TESTS = medium_itemdata medium_hash medium_inventory \
	medium_menus medium_menus_b medium_gamemode medium_light
MEDIUM_INVENTORY_TEST_BINARIES = \
	$(addprefix tests/,$(addsuffix _test,$(MEDIUM_INVENTORY_TESTS)))
MEDIUM_INVENTORY_TRACE_BINARIES = tests/medium_inventory_trace_test \
	tests/medium_light_trace_test

.PHONY: auth test-auth test-high-account test-high-render
.PHONY: all clean high-fonts shared benchmark benchmark-codec benchmark-network \
	benchmark-baseline coverage coverage-matrix generate generate-check \
	test test-unit test-codec test-stream test-generated test-schema test-amalgamation \
	test-packets test-item-components test-scoreboard test-player-projection test-envelope test-canonical test-golden test-replay test-property test-connect-profile test-session test-session-transfer test-session-wire session-oracle-check \
	test-differential test-exports test-asan test-ubsan test-sanitize \
	test-medium test-medium-traces test-medium-fp-contract live-physics live-equip render-compare \
	test-medium-inventory test-medium-inventory-traces live-inventory live-world world-oracle-check entity-oracle-check remote-oracle-check vehicle-oracle-check physics188-fuzz physics188-oracle-check aim188-fuzz aim188-oracle-check piston188-fuzz piston188-oracle-check render188-oracle-check live-entity live-remote live-place place-oracle-check live-state state-oracle-check live-join-remote session188-fuzz entity188-fuzz entity188-oracle-check inventory188-fuzz inventory188-oracle-check \
	fuzz-build fuzz-smoke check high high-data test-high

all: libmcprotocol.a

api.o: api.c api.h
	$(CC) $(CPPFLAGS) $(API_CFLAGS) -c api.c -o $@

libmcprotocol.a: api.o
	$(AR) rcs $@ $^

shared: api.c api.h
	@if [ "$$(uname -s)" = Darwin ]; then \
		$(CC) $(CPPFLAGS) $(API_CFLAGS) -fPIC -dynamiclib api.c -lz -o libmcprotocol.dylib; \
	else \
		$(CC) $(CPPFLAGS) $(API_CFLAGS) -fPIC -shared api.c -lz -o libmcprotocol.so; \
	fi

benchmark: benchmark-codec benchmark-network

benchmark-codec:
	CC="$(CC)" $(PYTHON) benchmark/codec_run.py

benchmark-baseline:
	CC="$(CC)" $(PYTHON) benchmark/codec_run.py --write-baseline

benchmark-network:
	CC="$(CC)" $(PYTHON) benchmark/run.py

coverage-matrix:
	CC="$(CC)" $(PYTHON) tests/coverage_matrix.py

coverage: coverage-matrix
	COVERAGE_CC="$(FUZZ_CC)" $(PYTHON) tests/coverage_test.py

generate:
	$(PYTHON) tools/schema_compiler.py \
		--protocol-json "$(SCHEMA_PROTOCOL_JSON)" \
		--protocol-number "$(GENERATED_PROTOCOL)" \
		--overlay "$(SCHEMA_PROTOCOL_OVERLAY)" \
		--packet play:serverbound:use_item \
		--packet play:serverbound:block_dig \
		$(COMPONENT_SCHEMA_ARGS) \
		--embed --api-header api.h --api-source api.c \
		--embedded-report "$(EMBEDDED_REPORT)"
	$(PYTHON) tools/inventory_gen.py --api-source api.c
	$(PYTHON) tools/world_gen.py --api-source api.c
	$(PYTHON) tools/entity_gen.py --api-source api.c
	$(PYTHON) tools/place_gen.py --api-source api.c
	$(PYTHON) tools/physics188_gen.py --api-source api.c
	$(PYTHON) tools/render188_gen.py --source render.m
	$(PYTHON) tools/light188_gen.py --api-source api.c
	$(PYTHON) tools/items188_gen.py --api-source api.c

generate-check:
	$(PYTHON) tools/schema_compiler.py \
		--protocol-number "$(GENERATED_PROTOCOL)" \
		--overlay "$(SCHEMA_PROTOCOL_OVERLAY)" \
		--api-header api.h --api-source api.c \
		--embedded-report "$(EMBEDDED_REPORT)" \
		--verify-embedded
	$(PYTHON) tools/inventory_gen.py --api-source api.c --check
	$(PYTHON) tools/world_gen.py --api-source api.c --check
	$(PYTHON) tools/entity_gen.py --api-source api.c --check
	$(PYTHON) tools/place_gen.py --api-source api.c --check
	$(PYTHON) tools/physics188_gen.py --api-source api.c --check
	$(PYTHON) tools/render188_gen.py --source render.m --check
	$(PYTHON) tools/light188_gen.py --api-source api.c --check
	$(PYTHON) tools/items188_gen.py --api-source api.c --check
	@if [ -f "$(SCHEMA_PROTOCOL_JSON)" ]; then \
		$(PYTHON) tools/schema_compiler.py \
			--protocol-json "$(SCHEMA_PROTOCOL_JSON)" \
			--protocol-number "$(GENERATED_PROTOCOL)" \
			--overlay "$(SCHEMA_PROTOCOL_OVERLAY)" \
			--packet play:serverbound:use_item \
			--packet play:serverbound:block_dig \
			$(COMPONENT_SCHEMA_ARGS) \
			--embed --api-header api.h --api-source api.c \
			--embedded-report "$(EMBEDDED_REPORT)" \
			--check; \
	else \
		printf '%s\n' "minecraft-data unavailable: embedded-region integrity checked; full regeneration skipped"; \
	fi

test: test-unit test-codec test-packets test-item-components test-scoreboard test-player-projection test-envelope test-canonical test-golden test-replay test-property test-connect-profile test-session test-session-transfer test-session-wire test-stream test-generated test-schema test-medium test-medium-traces test-medium-fp-contract test-medium-inventory test-medium-inventory-traces

test-unit: tests/api_test
	./tests/api_test

test-codec: tests/codec_test
	./tests/codec_test

test-packets: tests/typed_packet_test
	./tests/typed_packet_test

test-item-components: tests/item_component_test
	./tests/item_component_test

test-scoreboard: tests/scoreboard_test
	./tests/scoreboard_test

test-player-projection: tests/player_projection_test
	./tests/player_projection_test

test-envelope: tests/envelope_test
	./tests/envelope_test

test-canonical: tests/canonical_test
	./tests/canonical_test

test-golden:
	CC="$(CC)" $(PYTHON) tests/golden_test.py

test-differential: test-golden
	$(PYTHON) tests/differential_test.py

test-replay: tests/replay_test
	./tests/replay_test

test-property: tests/property_test
	./tests/property_test

test-connect-profile: tests/connect_profile_test
	./tests/connect_profile_test

test-session: tests/session_test
	./tests/session_test

test-session-transfer: tests/session_transfer_test
	./tests/session_transfer_test

test-session-wire: tests/session_wire_test
	./tests/session_wire_test

test-stream: tests/stream_test
	./tests/stream_test
	CC="$(CC)" $(PYTHON) tests/stream_network_test.py

test-generated: tests/generated_test
	./tests/generated_test

test-schema:
	$(PYTHON) tests/schema_compiler_test.py

# MEDIUM (protocol 777 and 47 physics): per-area unit tests and the trace
# replays. Both are part of `test`. Every slot is implemented, so a probe
# that finds a stub fails instead of printing SKIP.
MEDIUM_REQUIRE_PHYSICS = MC_WORLD_REQUIRE_PHYSICS=1 MC_MOVE_REQUIRE_PHYSICS=1 \
	MC_TRAVEL_REQUIRE_PHYSICS=1 MC_FLUID_REQUIRE_PHYSICS=1 \
	MC_LOCAL_PLAYER_REQUIRE_PHYSICS=1

test-medium: $(MEDIUM_TEST_BINARIES)
	@for test in $(MEDIUM_TEST_BINARIES); do \
		$(MEDIUM_REQUIRE_PHYSICS) ./$$test || exit 1; \
	done

# The committed trace counts. A trace runner fails when a fixture directory
# is missing or empty, and MC_TRACE_EXPECT makes it fail unless it replayed
# exactly this many traces: a trace that disappears, or one added without
# updating its count here, fails the suite.
MEDIUM_PHYSICS_TRACES = 61
MEDIUM_188_CASES = 40
PISTON_188_CASES = 40
MEDIUM_188_CHUNK_CASES = 4
MEDIUM_188_PLAYER_CASES = 20
MEDIUM_188_SESSION_CASES = 10
MEDIUM_188_ENTITY_CASES = 40
MEDIUM_188_INVENTORY_CASES = 230
MEDIUM_INVENTORY_TRACES = 112
MEDIUM_LIGHT_TRACES = 20
# The runners read MC_TRACE_DIR and MC_TRACE_FILTER; empty means unset.
MEDIUM_TRACE_ENV = MC_TRACE_DIR= MC_TRACE_FILTER=

test-medium-traces: tests/medium_trace_test tests/medium_188_trace_test \
		tests/medium_188_piston_test $(MEDIUM_188_SESSION_BINARIES) \
		tests/medium_188_entity_test \
		tests/medium_188_inventory_test
	$(MEDIUM_TRACE_ENV) MC_TRACE_EXPECT=$(MEDIUM_PHYSICS_TRACES) \
		./tests/medium_trace_test
	$(MEDIUM_TRACE_ENV) MC_TRACE_EXPECT=$(MEDIUM_188_CASES) \
		./tests/medium_188_trace_test
	$(MEDIUM_TRACE_ENV) MC_TRACE_EXPECT=$(PISTON_188_CASES) \
		./tests/medium_188_piston_test
	$(MEDIUM_TRACE_ENV) MC_TRACE_EXPECT=$(MEDIUM_188_CHUNK_CASES) \
		./tests/medium_188_chunk_test
	$(MEDIUM_TRACE_ENV) MC_TRACE_EXPECT=$(MEDIUM_188_PLAYER_CASES) \
		./tests/medium_188_player_test
	$(MEDIUM_TRACE_ENV) MC_TRACE_EXPECT=$(MEDIUM_188_SESSION_CASES) \
		./tests/medium_188_session_test
	$(MEDIUM_TRACE_ENV) MC_TRACE_EXPECT=$(MEDIUM_188_ENTITY_CASES) \
		./tests/medium_188_entity_test
	$(MEDIUM_TRACE_ENV) MC_TRACE_EXPECT=$(MEDIUM_188_INVENTORY_CASES) \
		./tests/medium_188_inventory_test

# MEDIUM inventory, containers, offhand and light: the per-slot unit tests
# and the mcinv/mclight trace replay. Every slot is implemented, so a test
# that finds one still a stub fails instead of printing SKIP.
MEDIUM_REQUIRE_INVENTORY = MC_MENUS_REQUIRE_INVENTORY=1 MC_MENUS_B_REQUIRE=1 \
	MC_INVENTORY_REQUIRE_SLOTS=1 MC_GAMEMODE_REQUIRE_SLOTS=1 \
	MC_LIGHT_REQUIRE_DATA=1

test-medium-inventory: $(MEDIUM_INVENTORY_TEST_BINARIES)
	@for test in $(MEDIUM_INVENTORY_TEST_BINARIES); do \
		$(MEDIUM_REQUIRE_INVENTORY) ./$$test || exit 1; \
	done

test-medium-inventory-traces: $(MEDIUM_INVENTORY_TRACE_BINARIES)
	$(MEDIUM_TRACE_ENV) MC_TRACE_EXPECT=$(MEDIUM_INVENTORY_TRACES) \
		./tests/medium_inventory_trace_test
	$(MEDIUM_TRACE_ENV) MC_TRACE_EXPECT=$(MEDIUM_LIGHT_TRACES) \
		./tests/medium_light_trace_test

# The contraction guard: built as usual, MEDIUM runs; built with
# -ffp-contract=fast (clang then ignores the pragmas in api.c), every MEDIUM
# constructor must refuse with MC_ERROR_FP_CONTRACTION on targets that have
# fused multiply-add instructions. The second build forces -O2: at -O0
# nothing is fused, so there is nothing to refuse.
test-medium-fp-contract: tests/medium_fp_contract_test \
		tests/medium_fp_contract_fast_test
	./tests/medium_fp_contract_test
	./tests/medium_fp_contract_fast_test

tests/medium_fp_contract_fast_test: tests/medium_fp_contract_test.c api.c api.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -O2 -std=c11 $(WARNINGS) -UNDEBUG \
		-ffp-contract=fast -DMC_TEST_FP_CONTRACT_FAST \
		-I. $< api.c -lz -o $@

# Live MEDIUM check: a bot on McSession plays the physics scenarios on a
# fresh local vanilla 26.3 server (tools/live/local_server.py: Java 25 and
# ../mcprotocol-ref/26.3/server.jar). Needs no network beyond loopback but
# takes minutes, so it is not part of `test`. LIVE_ARGS="--only a,b" runs a
# subset.
LIVE_ARGS ?=

build/physics_live: tools/live/physics_live.c api.c api.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -I. \
		tools/live/physics_live.c api.c -lz -lm -o $@

live-physics: build/physics_live
	$(PYTHON) tools/live/local_server.py start --fresh
	@./build/physics_live $(LIVE_ARGS); status=$$?; \
		$(PYTHON) tools/live/local_server.py stop; exit $$status

# Real 26.3 client vs the Metal renderer: for every scene in
# tools/render_compare/scenes the real client (Fabric capture mod, window at
# the image size) and build/high save a screenshot of the same server state,
# then tools/render_compare/compare.py reports MAE, PSNR and SSIM per region
# and writes side-by-side PNGs to tools/render_compare/out. macOS only (Metal
# and a desktop session, because the real client opens a window); not part of
# `test`. Examples: make render-compare RC_ARGS="night daylight"
#                   make render-compare RC_ARGS="--keep-client --max-mae 25"
RC_ARGS ?=

render-compare: build/high
	@if [ "$$(uname -s)" != Darwin ]; then \
		echo "make render-compare needs macOS (Metal and a desktop session)" >&2; exit 1; fi
	$(PYTHON) tools/render_compare/rc.py run $(RC_ARGS)

# Live MEDIUM inventory check: a bot on McSession replays the client
# recordings of the inventory catalog (chests, dispenser, furnace, villager,
# offhand, drop, use) through the MEDIUM API and checks that the server never
# corrects the predicted state; then compares mc_world_light with the
# server's light data after torches are placed and broken. Own port and
# work directory, so it can run next to live-physics. Not part of `test`.
INV_LIVE_PORT ?= 25568
INV_LIVE_DIR ?= tools/live/.work/inventory-live

build/inventory_live: tools/live/inventory_live.c api.c api.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -I. \
		tools/live/inventory_live.c api.c -lz -lm -o $@

live-inventory: build/inventory_live
	$(PYTHON) tools/live/local_server.py --port $(INV_LIVE_PORT) --dir $(INV_LIVE_DIR) start --fresh
	@./build/inventory_live --port $(INV_LIVE_PORT) --server-dir $(INV_LIVE_DIR) $(LIVE_ARGS); \
		status=$$?; \
		$(PYTHON) tools/live/local_server.py --port $(INV_LIVE_PORT) --dir $(INV_LIVE_DIR) stop; \
		exit $$status

# Live check of aim and block breaking against a local vanilla 26.3 server
# (tools/live/world_live.c). Own port and work directory. Not part of `test`.
WORLD_LIVE_PORT ?= 25569
WORLD_LIVE_DIR ?= tools/live/.work/world-live

build/world_live: tools/live/world_live.c api.c api.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -I. \
		tools/live/world_live.c api.c -lz -lm -o $@

live-world: build/world_live
	$(PYTHON) tools/live/local_server.py --port $(WORLD_LIVE_PORT) --dir $(WORLD_LIVE_DIR) start --fresh
	@./build/world_live --port $(WORLD_LIVE_PORT) --server-dir $(WORLD_LIVE_DIR) $(LIVE_ARGS); \
		status=$$?; \
		$(PYTHON) tools/live/local_server.py --port $(WORLD_LIVE_PORT) --dir $(WORLD_LIVE_DIR) stop; \
		exit $$status

# Live check of the entity layer against a local vanilla 26.3 server
# (tools/live/entity_live.c). Own port and work directory. Not part of `test`.
ENTITY_LIVE_PORT ?= 25571
ENTITY_LIVE_DIR ?= tools/live/.work/entity-live

build/entity_live: tools/live/entity_live.c api.c api.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -I. \
		tools/live/entity_live.c api.c -lz -lm -o $@

live-entity: build/entity_live
	$(PYTHON) tools/live/local_server.py --port $(ENTITY_LIVE_PORT) --dir $(ENTITY_LIVE_DIR) start --fresh
	@./build/entity_live --port $(ENTITY_LIVE_PORT) --server-dir $(ENTITY_LIVE_DIR) $(LIVE_ARGS); \
		status=$$?; \
		$(PYTHON) tools/live/local_server.py --port $(ENTITY_LIVE_PORT) --dir $(ENTITY_LIVE_DIR) stop; \
		exit $$status

# Live check that a player holding items with data components (filled map,
# damaged or enchanted gear) does not disconnect the players who see it
# (tools/live/equip_live.c, two bots). Own port and work directory. Not part
# of `test`.
EQUIP_LIVE_PORT ?= 25576
EQUIP_LIVE_DIR ?= tools/live/.work/equip-live

build/equip_live: tools/live/equip_live.c api.c api.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -I. \
		tools/live/equip_live.c api.c -lz -lm -o $@

live-equip: build/equip_live
	$(PYTHON) tools/live/local_server.py --port $(EQUIP_LIVE_PORT) --dir $(EQUIP_LIVE_DIR) start --fresh
	@./build/equip_live --port $(EQUIP_LIVE_PORT) --server-dir $(EQUIP_LIVE_DIR) $(LIVE_ARGS); \
		status=$$?; \
		$(PYTHON) tools/live/local_server.py --port $(EQUIP_LIVE_PORT) --dir $(EQUIP_LIVE_DIR) stop; \
		exit $$status

# Regenerates the block-breaking oracle fixture from Mojang's code and compares
# it with the committed one (needs Java and the 26.3 classpath; not in `test`).
world-oracle-check:
	sh tools/world_oracle/run.sh --check

# Same for the entity oracle (tests/fixtures/world/entity.trace).
entity-oracle-check:
	sh tools/entity_oracle/run.sh --check

# Same for the remote entity oracle (tests/fixtures/world/remote.trace).
remote-oracle-check:
	sh tools/remote_oracle/run.sh --check

# Same for the vehicle oracle (tests/fixtures/world/vehicle.trace).
vehicle-oracle-check:
	sh tools/vehicle_oracle/run.sh --check

# The vanilla 1.8.8 client against api.c on random cases, and its committed
# fixture (tests/fixtures/physics188). Needs Java and the 1.8.8 reference that
# tools/physics188_ref/setup.sh prepares; not in `test`.
PHYSICS188_FUZZ ?= 1 20000 200 4
physics188-fuzz: tests/medium_188_trace_test
	sh tools/physics188_oracle/fuzz.sh $(PHYSICS188_FUZZ)

# The same for the packets: chunks and light, the local player, a connection.
SESSION188_JOBS ?= 4
session188-fuzz: $(MEDIUM_188_SESSION_BINARIES)
	sh tools/physics188_oracle/session.sh fuzz chunk 1 2000 100 $(SESSION188_JOBS)
	sh tools/physics188_oracle/session.sh fuzz player 1 20000 60 $(SESSION188_JOBS)
	sh tools/physics188_oracle/session.sh fuzz session 1 2000 25 $(SESSION188_JOBS)

physics188-oracle-check:
	sh tools/physics188_oracle/fixture.sh --check
	sh tools/physics188_oracle/session.sh fixture --check

# The same client's ray traces and Minecraft.objectMouseOver.
AIM188_FUZZ ?= 1 3000 3
aim188-fuzz: tests/medium_188_aim_test
	sh tools/physics188_oracle/aim.sh fuzz states $(AIM188_FUZZ)
	sh tools/physics188_oracle/aim.sh fuzz worlds $(AIM188_FUZZ)
	sh tools/physics188_oracle/aim.sh fuzz pick $(AIM188_FUZZ)

aim188-oracle-check:
	sh tools/physics188_oracle/aim.sh fixture --check

# The same for pistons (tests/fixtures/piston188).
PISTON188_FUZZ ?= 1 20000 200 4
piston188-fuzz:
	sh tools/physics188_oracle/pistons.sh fuzz $(PISTON188_FUZZ)

piston188-oracle-check:
	sh tools/physics188_oracle/pistons.sh fixture --check

# render.m as 1.8.8 against the vanilla renderer: block models, sections, entities, held items. Needs Java,
# the 1.8.8 reference and assets188/ (see tools/render188_gen/oracle.sh); not in `test`.
RENDER188_ORACLE ?= 7 440 20
render188-oracle-check: tests/high_188_oracle_test tests/high_188_frame_test
	sh tools/render188_gen/oracle.sh $(RENDER188_ORACLE)

# The same for entities, riding and beds (tests/fixtures/entity188).
ENTITY188_FUZZ ?= 1 20000 100 3
entity188-fuzz: tests/medium_188_entity_test
	sh tools/physics188_oracle/entity_fuzz.sh $(ENTITY188_FUZZ)

entity188-oracle-check:
	sh tools/physics188_oracle/entity_fixture.sh --check

# Same for the windows and the hands (tests/fixtures/inventory188).
INVENTORY188_FUZZ ?= 1 20000 60 3
inventory188-fuzz: tests/medium_188_inventory_test
	sh tools/physics188_oracle/inventory.sh fuzz window $(INVENTORY188_FUZZ)
	sh tools/physics188_oracle/inventory.sh fuzz dig $(INVENTORY188_FUZZ)
	sh tools/physics188_oracle/inventory.sh fuzz place $(INVENTORY188_FUZZ)
	sh tools/physics188_oracle/inventory.sh fuzz use $(INVENTORY188_FUZZ)
	sh tools/physics188_oracle/inventory.sh fuzz touch $(INVENTORY188_FUZZ)

inventory188-oracle-check:
	sh tools/physics188_oracle/inventory.sh fixture --check

# Live check of block placement and use on a block against a local vanilla
# 26.3 server (tools/live/place_live.c). Own port and work directory. Not part
# of `test`.
PLACE_LIVE_PORT ?= 25570
PLACE_LIVE_DIR ?= tools/live/.work/place-live

build/place_live: tools/live/place_live.c api.c api.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -I. \
		tools/live/place_live.c api.c -lz -lm -o $@

live-place: build/place_live
	$(PYTHON) tools/live/local_server.py --port $(PLACE_LIVE_PORT) --dir $(PLACE_LIVE_DIR) start --fresh
	@./build/place_live --port $(PLACE_LIVE_PORT) --server-dir $(PLACE_LIVE_DIR) $(LIVE_ARGS); \
		status=$$?; \
		$(PYTHON) tools/live/local_server.py --port $(PLACE_LIVE_PORT) --dir $(PLACE_LIVE_DIR) stop; \
		exit $$status

# Live check of the client side prediction of remote entities (dropped items,
# thrown projectiles, arrows) against a local vanilla 26.3 server
# (tools/live/remote_live.c). Own port and work directory. Not part of `test`.
REMOTE_LIVE_PORT ?= 25651
REMOTE_LIVE_DIR ?= tools/live/.work/remote-live

build/remote_live: tools/live/remote_live.c api.c api.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -I. \
		tools/live/remote_live.c api.c -lz -lm -o $@

live-remote: build/remote_live
	$(PYTHON) tools/live/local_server.py --port $(REMOTE_LIVE_PORT) --dir $(REMOTE_LIVE_DIR) start --fresh
	@./build/remote_live --port $(REMOTE_LIVE_PORT) --server-dir $(REMOTE_LIVE_DIR) $(LIVE_ARGS); \
		status=$$?; \
		$(PYTHON) tools/live/local_server.py --port $(REMOTE_LIVE_PORT) --dir $(REMOTE_LIVE_DIR) stop; \
		exit $$status

# Optional session join and chat smoke test. Override JOIN_HOST for a remote server.
#   make live-join-remote JOIN_ARGS="--host localhost --user JoinTest --send /list"
JOIN_HOST ?= localhost
JOIN_PORT ?= 25565
JOIN_ARGS ?= --host $(JOIN_HOST) --port $(JOIN_PORT)

build/remote_join_live: tools/live/remote_join_live.c api.c api.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -I. \
		tools/live/remote_join_live.c api.c -lz -lm -o $@

live-join-remote: build/remote_join_live
	@./build/remote_join_live $(JOIN_ARGS)

# Regenerates the block placement oracle fixture from Mojang's code and
# compares it with the committed one (needs Java and the 26.3 classpath; not
# in `test`).
place-oracle-check:
	sh tools/place_oracle/run.sh --check

# Live check of the client state (chat, commands, tab list, scoreboard, teams,
# boss bars, titles, advancements, statistics, maps) against a local vanilla
# 26.3 server with two bots (tools/live/state_live.c). Own port and work
# directory. Not part of `test`.
STATE_LIVE_PORT ?= 25572
STATE_LIVE_DIR ?= tools/live/.work/state-live

build/state_live: tools/live/state_live.c api.c api.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -I. \
		tools/live/state_live.c api.c -lz -lm -o $@

live-state: build/state_live
	$(PYTHON) tools/live/local_server.py --port $(STATE_LIVE_PORT) --dir $(STATE_LIVE_DIR) start --fresh
	@./build/state_live --port $(STATE_LIVE_PORT) --server-dir $(STATE_LIVE_DIR) $(LIVE_ARGS); \
		status=$$?; \
		$(PYTHON) tools/live/local_server.py --port $(STATE_LIVE_PORT) --dir $(STATE_LIVE_DIR) stop; \
		exit $$status

# Regenerates the state fixtures (tests/fixtures/state) from Mojang's code and
# compares them with the committed ones (needs Java and the 26.3 classpath;
# not in `test`).
state-oracle-check:
	sh tools/state_oracle/run.sh --check

# Regenerates the session-management wire fixture (handshake, cookies, custom
# query, transfer, known packs, registry data) from Mojang's 26.3 codecs and
# compares it with the committed file the session wire test reads.
session-oracle-check:
	sh tools/session_oracle/run.sh --check

test-amalgamation:
	CC="$(CC)" $(PYTHON) tests/amalgamation_test.py

test-exports:
	CC="$(CC)" $(PYTHON) tests/export_symbols_test.py

test-asan:
	CC="$(CC)" SANITIZERS=address $(PYTHON) tests/sanitizer_test.py

test-ubsan:
	CC="$(CC)" SANITIZERS=undefined $(PYTHON) tests/sanitizer_test.py

test-sanitize:
	CC="$(CC)" SANITIZERS=address,undefined $(PYTHON) tests/sanitizer_test.py

fuzz-build: $(FUZZ_BINARIES)

fuzz-smoke: fuzz-build
	@temporary=$$(mktemp -d); \
	trap 'rm -rf "$$temporary"' EXIT HUP INT TERM; \
	for target in $(FUZZ_TARGETS); do \
		mkdir -p "$$temporary/$$target"; \
		cp tests/corpus/$$target/seed "$$temporary/$$target/seed"; \
		build/fuzz/$$target -runs=128 -max_len=65536 \
			"$$temporary/$$target" >/dev/null 2>&1; \
	done
	@printf '%s\n' "PASS fuzz smoke ($(FUZZ_TARGETS))"

check: all generate-check test test-amalgamation test-exports test-sanitize

tests/api_test: tests/api_test.c api.c api.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -UNDEBUG \
		-I. tests/api_test.c api.c -lz -o $@

tests/codec_test: tests/codec_test.c api.c api.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -UNDEBUG \
		-I. tests/codec_test.c api.c -lz -o $@

tests/stream_test: tests/stream_test.c api.c api.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -UNDEBUG \
		-I. tests/stream_test.c api.c -lz -o $@

tests/typed_packet_test: tests/typed_packet_test.c api.c api.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -UNDEBUG \
		-I. tests/typed_packet_test.c api.c -lz -o $@

tests/item_component_test: tests/item_component_test.c api.c api.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -UNDEBUG \
		-I. tests/item_component_test.c api.c -lz -o $@

tests/scoreboard_test: tests/scoreboard_test.c api.c api.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -UNDEBUG \
		-I. tests/scoreboard_test.c api.c -lz -o $@

tests/player_projection_test: tests/player_projection_test.c api.c api.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -UNDEBUG \
		-I. tests/player_projection_test.c api.c -lz -o $@

tests/envelope_test: tests/envelope_test.c api.c api.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -UNDEBUG \
		-I. tests/envelope_test.c api.c -lz -o $@

tests/canonical_test: tests/canonical_test.c api.c api.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -UNDEBUG \
		-I. tests/canonical_test.c api.c -lz -o $@

tests/replay_test: tests/replay_test.c api.c api.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -UNDEBUG \
		-I. tests/replay_test.c api.c -lz -o $@

tests/property_test: tests/property_test.c api.c api.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -UNDEBUG \
		-I. tests/property_test.c api.c -lz -o $@

tests/generated_test: tests/generated_test.c api.c api.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -UNDEBUG \
		-I. tests/generated_test.c api.c -lz -o $@

tests/connect_profile_test: tests/connect_profile_test.c api.c api.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -UNDEBUG \
		-I. tests/connect_profile_test.c api.c -lz -o $@

# Online-mode accounts (auth/mc_auth.c): an optional module on OpenSSL 3
# (libcrypto) and libcurl, outside `all` and `test` so the two-file library
# keeps building with zlib alone. AUTH_CPPFLAGS/AUTH_LIBS default to
# pkg-config; on macOS without it, point them at Homebrew's openssl@3.
AUTH_PKG_CFLAGS := $(shell pkg-config --cflags libcrypto libcurl 2>/dev/null)
AUTH_PKG_LIBS := $(shell pkg-config --libs libcrypto libcurl 2>/dev/null)
AUTH_BREW_OPENSSL := $(shell brew --prefix openssl@3 2>/dev/null)
AUTH_CPPFLAGS ?= $(if $(AUTH_PKG_LIBS),$(AUTH_PKG_CFLAGS),$(if $(AUTH_BREW_OPENSSL),-I$(AUTH_BREW_OPENSSL)/include))
AUTH_LIBS ?= $(if $(AUTH_PKG_LIBS),$(AUTH_PKG_LIBS),$(if $(AUTH_BREW_OPENSSL),-L$(AUTH_BREW_OPENSSL)/lib) -lcrypto -lcurl)

tests/auth_test: tests/auth_test.c auth/mc_auth.c auth/mc_auth.h api.c api.h
	$(CC) $(CPPFLAGS) $(AUTH_CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -UNDEBUG \
		-I. tests/auth_test.c auth/mc_auth.c api.c -lz -lm $(AUTH_LIBS) -o $@

test-auth: tests/auth_test
	./tests/auth_test

# Signs a Microsoft account in (device code) and joins an online-mode server
# headless: tools/auth/mc_login.c.
build/mc_login: tools/auth/mc_login.c auth/mc_auth.c auth/mc_auth.h api.c api.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(AUTH_CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) \
		-I. tools/auth/mc_login.c auth/mc_auth.c api.c -lz -lm $(AUTH_LIBS) -o $@

auth: build/mc_login

tests/session_test: tests/session_test.c api.c api.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -UNDEBUG \
		-I. tests/session_test.c api.c -lz -o $@

tests/session_transfer_test: tests/session_transfer_test.c api.c api.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -UNDEBUG \
		-I. tests/session_transfer_test.c -lz -o $@

tests/session_wire_test: tests/session_wire_test.c api.c api.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -UNDEBUG \
		-I. tests/session_wire_test.c -lz -o $@

$(MEDIUM_LINKED_BINARIES) $(MEDIUM_INVENTORY_TRACE_BINARIES): \
		tests/%: tests/%.c api.c api.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -UNDEBUG \
		-I. $< api.c -lz -o $@

tests/medium_188_session_test: CFLAGS += -pthread

$(MEDIUM_INTERNAL_BINARIES) $(MEDIUM_INVENTORY_TEST_BINARIES): \
		tests/%: tests/%.c api.c api.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -UNDEBUG \
		-I. $< -lz -o $@

build/fuzz/%: tests/fuzz/%_fuzz.c tests/fuzz/fuzz_common.h api.c api.h
	@mkdir -p build/fuzz
	$(FUZZ_CC) $(CPPFLAGS) $(FUZZ_FLAGS) -I. $< api.c -lz -o $@

# HIGH: the Metal renderer (macOS only, one file: render.m). Not part of
# `test`, which stays free of graphics: `make test-high` runs the mesher unit
# tests (render.m with RENDER_NO_METAL, so no Metal or AppKit is involved).
# Mojang assets are read at run time from HIGH_ASSETS (git-ignored); the
# block state table comes from the server data generator (`make high-data`).
HIGH_ASSETS ?= assets
MC_SERVER_JAR ?= ../mcprotocol-ref/26.3/server.jar
HIGH_FRAMEWORKS = -framework Metal -framework MetalKit -framework AppKit \
	-framework QuartzCore -framework Foundation -framework CoreGraphics

build/api_high.o: api.c api.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(API_CFLAGS) -c api.c -o $@

high: build/high

build/mc_auth_high.o: auth/mc_auth.c auth/mc_auth.h api.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(AUTH_CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -I. -c auth/mc_auth.c -o $@

build/high: render.m api.h auth/mc_auth.h build/api_high.o build/mc_auth_high.o
	@if [ "$$(uname -s)" != Darwin ]; then \
		echo "make high needs macOS (Metal)" >&2; exit 1; fi
	$(CC) $(CPPFLAGS) $(AUTH_CPPFLAGS) $(CFLAGS) -std=gnu11 -fobjc-arc -x objective-c \
		-Wall -Wextra -Wshadow -I. render.m -x none build/api_high.o build/mc_auth_high.o \
		$(HIGH_FRAMEWORKS) $(AUTH_LIBS) -lz -o $@

# The AppKit account sheet with simulated HTTPS and an encrypted loopback server.
build/high_account_test: tests/high_account_test.m tests/auth_test.c render.m api.h auth/mc_auth.h build/api_high.o build/mc_auth_high.o
	$(CC) $(CPPFLAGS) $(AUTH_CPPFLAGS) -O0 -UNDEBUG -std=gnu11 -fobjc-arc -Wall -Wextra -I. \
		tests/high_account_test.m build/api_high.o build/mc_auth_high.o $(HIGH_FRAMEWORKS) $(AUTH_LIBS) -lz -o $@

test-high-account: build/high_account_test
	./build/high_account_test

# Offscreen Metal regression scenes. No window, network or account required.
build/high_render_test: tests/high_render_test.m render.m api.h auth/mc_auth.h build/api_high.o build/mc_auth_high.o
	$(CC) $(CPPFLAGS) $(AUTH_CPPFLAGS) -O1 -UNDEBUG -std=gnu11 -fobjc-arc -Wall -Wextra -I. \
		tests/high_render_test.m build/api_high.o build/mc_auth_high.o $(HIGH_FRAMEWORKS) $(AUTH_LIBS) -lz -o $@

test-high-render: build/high_render_test
	HIGH_ASSETS="$(HIGH_ASSETS)" ./build/high_render_test

# The Unifont data is not in client.jar: copy it from the local launcher asset store.
high-fonts:
	tools/fetch_unifont_assets.sh "$(HIGH_ASSETS)"

high-data:
	@mkdir -p "$(HIGH_ASSETS)/reports" build/high-data
	java -DbundlerMainClass=net.minecraft.data.Main \
		-jar "$(MC_SERVER_JAR)" --reports --output build/high-data
	cp build/high-data/reports/blocks.json "$(HIGH_ASSETS)/reports/blocks.json"

tests/high_mesh_test: tests/high_mesh_test.c render.m api.h build/api_high.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -DRENDER_NO_METAL -I. \
		tests/high_mesh_test.c build/api_high.o -lz -lm -o $@

tests/high_text_test: tests/high_text_test.c render.m api.h build/api_high.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -DRENDER_NO_METAL -I. \
		tests/high_text_test.c build/api_high.o -lz -lm -o $@

tests/high_188_test: tests/high_188_test.c render.m api.h build/api_high.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Wshadow -I. -x c \
		tests/high_188_test.c -x none build/api_high.o -lz -lm -o $@

tests/high_188_oracle_test: tests/high_188_oracle_test.c render.m api.h build/api_high.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Wshadow -I. -x c \
		tests/high_188_oracle_test.c -x none build/api_high.o -lz -lm -o $@

tests/high_188_frame_test: tests/high_188_frame_test.c render.m api.h build/api_high.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Wshadow -I. -x c \
		tests/high_188_frame_test.c -x none build/api_high.o -lz -lm -o $@

tests/high_font_test: tests/high_font_test.c render.m api.h build/api_high.o tests/fixtures/font/unihex.txt
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -DRENDER_NO_METAL -I. \
		tests/high_font_test.c build/api_high.o -lz -lm -o $@

tests/high_hud_test: tests/high_hud_test.c render.m api.h build/api_high.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -DRENDER_NO_METAL -I. \
		tests/high_hud_test.c build/api_high.o -lz -lm -o $@

tests/high_menu_test: tests/high_menu_test.c render.m api.h build/api_high.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -DRENDER_NO_METAL -I. \
		tests/high_menu_test.c build/api_high.o -lz -lm -o $@

tests/high_chat_test: tests/high_chat_test.c render.m api.h build/api_high.o tests/fixtures/chat/chat.txt
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -DRENDER_NO_METAL -I. \
		tests/high_chat_test.c build/api_high.o -lz -lm -o $@

tests/high_model_test: tests/high_model_test.c render.m api.h build/api_high.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -ffp-contract=off -DRENDER_NO_METAL -I. \
		tests/high_model_test.c build/api_high.o -lz -lm -o $@

tests/high_item_test: tests/high_item_test.c render.m api.h build/api_high.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -DRENDER_NO_METAL -I. \
		tests/high_item_test.c build/api_high.o -lz -lm -o $@

tests/high_entity_test: tests/high_entity_test.c render.m api.h build/api_high.o tests/fixtures/entitymodel/entitymodel.trace
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -ffp-contract=off -DRENDER_NO_METAL -I. \
		tests/high_entity_test.c build/api_high.o -lz -lm -o $@

tests/high_projectile_test: tests/high_projectile_test.c render.m api.h build/api_high.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -DRENDER_NO_METAL -I. \
		tests/high_projectile_test.c build/api_high.o -lz -lm -o $@

tests/high_falling_test: tests/high_falling_test.c render.m api.h build/api_high.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -DRENDER_NO_METAL -I. \
		tests/high_falling_test.c build/api_high.o -lz -lm -o $@

tests/high_anim_test: tests/high_anim_test.c render.m api.h build/api_high.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -DRENDER_NO_METAL -I. \
		tests/high_anim_test.c build/api_high.o -lz -lm -o $@

tests/high_particle_test: tests/high_particle_test.c render.m api.h build/api_high.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -ffp-contract=off -DRENDER_NO_METAL -I. \
		tests/high_particle_test.c build/api_high.o -lz -lm -o $@

tests/high_sky_test: tests/high_sky_test.c render.m api.h build/api_high.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -DRENDER_NO_METAL -I. \
		tests/high_sky_test.c build/api_high.o -lz -lm -o $@

tests/high_feedback_test: tests/high_feedback_test.c render.m api.h build/api_high.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -DRENDER_NO_METAL -I. \
		tests/high_feedback_test.c build/api_high.o -lz -lm -o $@


tests/high_weather_test: tests/high_weather_test.c render.m api.h build/api_high.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 $(WARNINGS) -DRENDER_NO_METAL -I. \
		tests/high_weather_test.c build/api_high.o -lz -lm -o $@


test-high: tests/high_font_test tests/high_feedback_test tests/high_weather_test tests/high_particle_test tests/high_mesh_test tests/high_text_test tests/high_hud_test tests/high_chat_test tests/high_menu_test tests/high_model_test tests/high_item_test tests/high_entity_test tests/high_projectile_test tests/high_falling_test tests/high_sky_test tests/high_anim_test tests/high_188_test
	@if [ "$$(uname -s)" != Darwin ]; then echo "SKIP test-high (macOS only)"; exit 0; fi
	HIGH_ASSETS="$(HIGH_ASSETS)" ./tests/high_mesh_test
	HIGH_ASSETS="$(HIGH_ASSETS)" ./tests/high_text_test
	HIGH_ASSETS="$(HIGH_ASSETS)" ./tests/high_font_test
	HIGH_ASSETS="$(HIGH_ASSETS)" ./tests/high_hud_test
	HIGH_ASSETS="$(HIGH_ASSETS)" ./tests/high_chat_test
	HIGH_ASSETS="$(HIGH_ASSETS)" ./tests/high_menu_test
	./tests/high_model_test
	HIGH_ASSETS="$(HIGH_ASSETS)" ./tests/high_item_test
	./tests/high_entity_test
	./tests/high_projectile_test
	HIGH_ASSETS="$(HIGH_ASSETS)" ./tests/high_falling_test
	python3 tools/entity_model_gen.py --check
	./tests/high_sky_test
	./tests/high_feedback_test
	./tests/high_weather_test
	HIGH_ASSETS="$(HIGH_ASSETS)" ./tests/high_anim_test
	python3 tools/particle_gen.py --check
	./tests/high_particle_test
	./tests/high_188_test

clean:
	rm -f build/high build/high_account_test build/high_render_test build/api_high.o build/mc_auth_high.o tests/high_mesh_test tests/high_hud_test tests/high_chat_test tests/high_menu_test tests/high_text_test tests/high_font_test tests/high_model_test tests/high_item_test tests/high_entity_test tests/high_projectile_test tests/high_falling_test tests/high_sky_test tests/high_anim_test tests/high_feedback_test tests/high_weather_test tests/high_particle_test tests/high_188_test tests/high_188_oracle_test tests/high_188_frame_test api.o libmcprotocol.a libmcprotocol.so libmcprotocol.dylib \
		tests/api_test tests/codec_test tests/stream_test tests/typed_packet_test \
		tests/scoreboard_test tests/item_component_test tests/player_projection_test tests/envelope_test tests/canonical_test tests/replay_test tests/property_test \
		tests/generated_test tests/connect_profile_test tests/session_test \
		tests/auth_test build/mc_login \
		tests/session_transfer_test tests/session_wire_test \
		$(MEDIUM_TEST_BINARIES) tests/medium_trace_test \
		tests/medium_188_trace_test tests/medium_188_piston_test tests/medium_188_entity_test tests/medium_188_inventory_test $(MEDIUM_188_SESSION_BINARIES) \
		tests/medium_fp_contract_test tests/medium_fp_contract_fast_test \
		$(MEDIUM_INVENTORY_TEST_BINARIES) $(MEDIUM_INVENTORY_TRACE_BINARIES)
	rm -rf build
