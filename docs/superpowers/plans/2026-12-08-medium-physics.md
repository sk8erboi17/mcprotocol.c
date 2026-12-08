# MEDIUM 26.3 Player Physics Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A MEDIUM API level in `api.c`/`api.h` that simulates the vanilla 26.3 (protocol 777) local player bit-for-bit, proven against Mojang's own code.

**Architecture:** A faithful C port of Mojang's movement code (`LocalPlayer` → `Player` → `LivingEntity` → `Entity`, `VoxelShape`, fluids) over an owned 26.3 world; block data extracted from the 26.3 jar into a generated region; correctness proven by replaying traces produced by Mojang code (O1, headless JVM) and by the real client (O2, Fabric recorder).

**Tech Stack:** C11 + zlib (product); Java 25 + the 26.3 client classpath and Python 3 (tooling only); Fabric loader 0.20.1 (O2 recorder only).

**Spec:** `docs/superpowers/specs/2026-12-08-medium-level-physics-design.md`

## Global Constraints

- Production code only in `api.c` and `api.h`; non-public symbols `static`; every new public function listed in `tests/public_symbols.txt`.
- MEDIUM supports only protocol 777; generated tables and functions carry `777` in their names.
- MEDIUM code is compiled with `#pragma STDC FP_CONTRACT OFF` and `#pragma clang fp contract(off)`; `#if FLT_EVAL_METHOD != 0` → `#error` for MEDIUM only (LOW must still build everywhere, including the CI 32-bit job: guard MEDIUM behind a macro so LOW compiles there).
- Same float/double types and operation order as the Mojang Java code; `Mth.sin/cos` via Mojang's 65536-entry table; no `-ffast-math`.
- Never commit decompiled Mojang code or Mojang jars. Reference source: `/Users/giuseppeperrotta/Documents/dev/mcprotocol-ref/26.3/src`; runnable classpath: `$(cat /Users/giuseppeperrotta/Documents/dev/mcprotocol-ref/26.3/classpath.txt)` (verified: `SharedConstants.tryDetectVersion(); Bootstrap.bootStrap();` works headless, 35723 block states).
- Consumers still build with only `api.c` + `api.h` + zlib; `make test-amalgamation` must stay green.
- Strict Makefile warning flags (`-Werror -Wconversion -Wshadow ...`) apply to MEDIUM code.
- Out of scope: moving pistons, shulker lid animation, vehicles, HIGH level, versions other than 777.

## Review Focus

1. Player inside a chunk that is not loaded, or a chunk unloaded under it: behave exactly as vanilla (no ticking / no packets where vanilla skips) — test in Task 10.
2. Falling below `min_y` and moving at the build-height ceiling — test in Task 7.
3. Coordinates near ±29,999,984 and the world border: collision and precision identical — test in Task 7.
4. Server `player_position` with relative flags arriving between ticks, plus the LOW automatic teleport confirm: exactly one confirm, state updated as vanilla — test in Task 10.
5. Hostile packets: unknown block state ids (≥ 35723) in chunk palettes, NaN/huge velocities or attribute values: rejected or clamped as vanilla, never undefined behavior — tests in Tasks 6 and 10.

## Shared contracts

### Public API (Task 1 writes it into `api.h`; later tasks only read it)

New `api.h` section `MEDIUM LEVEL — protocol 777 (26.3) only`, after a banner marking everything before it as `LOW LEVEL`, followed by an empty `HIGH LEVEL — reserved` banner. Task 1 may adapt error/parameter conventions to match LOW (e.g. `McError *`) but must keep these names:

```c
#define MC_MEDIUM_PROTOCOL 777
typedef struct McWorld McWorld;
typedef struct McLocalPlayer McLocalPlayer;
typedef struct McSession McSession;

typedef struct { bool forward, backward, left, right, jump, shift, sprint; float yaw, pitch; } McPlayerInput;      /* LocalPlayer level */
typedef struct { float xxa, zza; bool jumping, sprinting, shift_key_down; float yaw, pitch; } McPlayerMoveInput; /* Player level (O1) */
typedef struct {
    double x, y, z, motion_x, motion_y, motion_z, fall_distance;
    float yaw, pitch;
    int32_t pose;          /* Mojang Pose ordinal */
    uint32_t flags;        /* MC_PLAYER_FLAG_* below */
} McPlayerState;
/* flags: ON_GROUND 1<<0, HORIZONTAL_COLLISION 1<<1, VERTICAL_COLLISION 1<<2, MINOR_HORIZONTAL_COLLISION 1<<3,
   SPRINTING 1<<4, CROUCHING 1<<5, SWIMMING 1<<6, FALL_FLYING 1<<7, IN_WATER 1<<8, IN_LAVA 1<<9,
   UNDER_WATER 1<<10, FLYING 1<<11 */
typedef void (*McPacketOutFn)(void *userdata, int32_t packet_id, const unsigned char *payload, size_t size);

McWorld *mc_world_create(int32_t min_y, int32_t height, McError *error);
void mc_world_destroy(McWorld *world);
bool mc_world_set_block(McWorld *world, int32_t x, int32_t y, int32_t z, int32_t state_id, McError *error);
int32_t mc_world_get_block(const McWorld *world, int32_t x, int32_t y, int32_t z);          /* -1 = not loaded */
bool mc_world_apply_packet(McWorld *world, int32_t packet_id, const unsigned char *payload, size_t size, McError *error);
void mc_world_set_border(McWorld *world, double center_x, double center_z, double size);

McLocalPlayer *mc_local_player_create(McWorld *world, McError *error);
void mc_local_player_destroy(McLocalPlayer *player);
void mc_local_player_reset(McLocalPlayer *player, const McPlayerState *state);
bool mc_local_player_apply_packet(McLocalPlayer *player, int32_t packet_id, const unsigned char *payload, size_t size, McError *error);
bool mc_local_player_set_attribute_base(McLocalPlayer *player, const char *attribute_id, double base);
bool mc_local_player_add_effect(McLocalPlayer *player, const char *effect_id, int32_t amplifier, int32_t duration);
void mc_local_player_set_abilities(McLocalPlayer *player, uint8_t flags, float fly_speed, float walk_speed);
void mc_local_player_set_game_mode(McLocalPlayer *player, int32_t game_mode);
bool mc_local_player_tick(McLocalPlayer *player, const McPlayerInput *input, McPacketOutFn out, void *userdata, McError *error);
bool mc_local_player_tick_move(McLocalPlayer *player, const McPlayerMoveInput *input, McError *error);
void mc_local_player_state(const McLocalPlayer *player, McPlayerState *state);

McSession *mc_session_create(char *error, size_t error_size);
int mc_session_connect(McSession *session, const char *host, uint16_t port, const char *username, char *error, size_t error_size);
int mc_session_poll(McSession *session, uint32_t timeout_ms, char *error, size_t error_size);
int mc_session_tick(McSession *session, const McPlayerInput *input, char *error, size_t error_size);
McClient *mc_session_client(McSession *session);
McWorld *mc_session_world(McSession *session);
McLocalPlayer *mc_session_player(McSession *session);
void mc_session_destroy(McSession *session);
```

### `api.c` slots (Task 1 creates them; each later task edits only its own slot)

After the existing code, in this order, each delimited by `/* ===== MEDIUM <SLOT> BEGIN ===== */` / `END` with a distinct comment line between slots: `PROTOTYPES` (Task 1: every cross-slot `static` prototype and the internal structs), `GENERATED-777` (Task 2), `MATH` (Task 5), `WORLD` (Task 6), `MOVE` (Task 7), `TRAVEL` (Task 8), `FLUID` (Task 9), `LOCAL-PLAYER` (Task 10), `PUBLIC` (Task 1 stubs, filled by Tasks 6/10). A task that needs a cross-slot function missing from `PROTOTYPES` declares it inside its own slot and reports it; Task 11 reconciles.

Task 1 also fixes the internal block-data contract: a `static const` struct `Mc777BlockPhys` and accessor `static const Mc777BlockPhys *mc777_block_phys(int32_t state_id)`, whose fields are **every per-state value the physics entry points query** (found by reading the Mojang code paths: collision shape id + context kind, friction, speed/jump factors, fluid type/amount/falling, `climbable` and other tags, sturdy-face/`blocksMotion`/`isSolid`-style predicates, etc.), and the shape storage in Mojang's internal `VoxelShape` form (per-axis coordinate arrays + discrete bitset) so `Shapes.collide` can be ported exactly.

### Trace format v1 (`tests/fixtures/physics/{o1,o2}/<scenario>.trace`, text)

```
mcphys 1
scenario <name>
source o1|o2
protocol 777
world <min_y> <height>
fill <x1> <y1> <z1> <x2> <y2> <z2> <state_id>      # inclusive, applied in order
block <x> <y> <z> <state_id>
border <center_x:d> <center_z:d> <size:d>
gamemode <0..3>
abilities <flags> <fly_speed:f> <walk_speed:f>
attribute <namespaced_id> <base:d>
effect <namespaced_id> <amplifier> <duration>
option <name> <value>                               # o2: client options (autoJump, toggleSprint, ...)
start <x:d> <y:d> <z:d> <mx:d> <my:d> <mz:d> <yaw:f> <pitch:f> <on_ground 0|1>
tick <n> move <xxa:f> <zza:f> <jumping> <sprinting> <shift> <yaw:f> <pitch:f>   # o1
tick <n> keys <FBLRJSP as 7 chars 0/1> <yaw:f> <pitch:f>                       # o2
server <n> <packet_id> <payload_hex>                # o2: clientbound packet applied before tick n
state <n> <x:d> <y:d> <z:d> <mx:d> <my:d> <mz:d> <yaw:f> <pitch:f> <fall:d> <pose> <flags:hex>
send <n> <packet_id> <payload_hex>                  # o2: serverbound packets of tick n, in order
end
```
`:d` = 16 lowercase hex digits of the IEEE-754 double bits, `:f` = 8 hex digits of the float bits; ticks start at 1; `state <n>` is the state after tick n; flags use the `McPlayerState` bits. The C replay compares every field exactly and reports the first mismatching tick and field.

### Scenario catalog (Tasks 3 and 4 must cover all; names are fixture file names)

- O1 ground: `idle_fall`, `walk_flat`, `walk_diagonal`, `sprint_jump_flat`, `sneak_edge_stop`, `step_slab`, `step_stairs`, `wall_slide`, `jump_onto_block`, `fall_10`, `ceiling_bonk`, `ice`, `blue_ice_sprint`, `soul_sand`, `honey_walk_jump`, `slime_bounce`, `effect_speed_jump`, `slow_falling`, `levitation`, `knockback_velocity`, `void_fall`, `far_coordinates`, `world_border`.
- O1 fluids: `swim_surface`, `dive_shift`, `sprint_swim`, `water_flow_push`, `lava_walk_jump`, `bubble_up`, `bubble_down`, `waterlogged_slab`, `water_exit_ledge`, `depth_strider_attr`, `dolphins_grace`.
- O1 special/flight: `ladder_up_down_sneak`, `vine_climb`, `scaffolding_climb_descend`, `cobweb`, `sweet_berry`, `powder_snow`, `bed_bounce`, `honey_wall_slide`, `boat_collision`, `elytra_glide`, `elytra_dive`.
- O2 client layer: `idle_packets`, `walk_packets`, `sprint_key`, `sprint_double_tap`, `sneak_toggle`, `auto_jump`, `move_towards_closest_space`, `swim_toggle`, `creative_double_jump_fly`, `elytra_start`, `elytra_firework`, `riptide`, `spectator_fly`, `item_use_slowdown`, `server_teleport`, `wall_stop_sprint`.

---

### Task 1: Skeleton and contracts

**Files:**
- Modify: `api.h` (banners + MEDIUM public API), `api.c` (MEDIUM slots, prototypes, internal structs, compiling stubs), `Makefile` (targets below), `tests/public_symbols.txt`
- Create: `tests/medium_trace_test.c` (v1 parser + replay runner), placeholder `tests/medium_{math,world,move,travel,fluid,local_player}_test.c` (each `int main(void){puts("PASS <area> (placeholder)");return 0;}`), `tests/fixtures/physics/{o1,o2}/.gitkeep`

**Interfaces:** Produces everything in "Shared contracts" above.

- [ ] **Step 1:** Read the Mojang entry points (`LocalPlayer.tick/aiStep`, `Player.tick/aiStep/travel`, `LivingEntity.aiStep/travel*`, `Entity.move/collide/checkInsideBlocks/updateFluidHeightAndDoFluidPushing/baseTick`) and list every field and per-block query they use.
- [ ] **Step 2:** Write `tests/medium_trace_test.c`: parses v1, replays `o1` traces via `mc_local_player_tick_move` and `o2` traces via `mc_local_player_tick` (capturing `send` lines through `McPacketOutFn`), exact comparison; a built-in self-test of the parser on an inline trace; with no fixtures it prints `PASS physics traces (0)`; env `MC_TRACE_FILTER=<substring>` limits scenarios.
- [ ] **Step 3:** Add `api.h` banners/API, `api.c` slots, `Mc777BlockPhys`, internal player/world structs mirroring the Mojang fields, stubs returning failure/zero; FP pragmas and the `FLT_EVAL_METHOD` guard.
- [ ] **Step 4:** Makefile: `test-medium` (runs the six per-area tests), `test-medium-traces` (not yet in `test`), all with the same flags as existing tests; `tests/public_symbols.txt` updated.
- [ ] **Step 5:** Run `make clean all test test-medium test-medium-traces test-exports test-amalgamation test-sanitize`; expected all PASS (traces: 0 scenarios).
- [ ] **Step 6:** Commit `feat(medium): skeleton, public API and physics trace contract`.

### Task 2: Block data extractor and generated 777 table

**Files:** Create `tools/physics_extractor/Extract777.java`, `tools/physics_extractor/run.sh`, `schema/derived/777-block-physics.json`; generator in `tools/schema_compiler.py` (or `tools/physics_gen.py`); fill `GENERATED-777` slot; Makefile `generate`/`generate-check` coverage; `tests/medium_world_test.c` is Task 6's — add a dedicated `tests/medium_blockdata_test.c` + target in `test-medium`.

**Interfaces:** Consumes `Mc777BlockPhys`. Produces the table behind `mc777_block_phys` and shape data in VoxelShape form.

- [ ] **Step 1:** Test: for 30 sampled states (air, stone, oak_stairs id 5474 = boxes `[0,0,0→1,0.5,1]`,`[0,0.5,0→1,1,0.5]`, ice friction `0.98f`, soul_sand speed `0.4f`, water levels, ladder climbable, scaffolding context kind, honey jump factor) assert the C accessor returns the values Mojang returns (expected values produced by running Mojang code, embedded in the test).
- [ ] **Step 2:** Implement the extractor (bootstrap, iterate `Block.BLOCK_STATE_REGISTRY`, detect context-dependent shapes by comparing several `CollisionContext`s), JSON output, generator into the slot with deduplicated shapes; `make generate-check` verifies slot vs JSON.
- [ ] **Step 3:** Run `make test-medium generate-check test-amalgamation`; PASS. Commit.

### Task 3: O1 oracle harness and O1 traces

**Files:** Create `tools/physics_oracle/` (Java sources, `run.sh`, scenario definitions), `tests/fixtures/physics/o1/*.trace` (all O1 catalog scenarios).

**Interfaces:** Produces v1 traces with `source o1` and `tick … move` lines.

- [ ] **Step 1:** Spike a minimal Mojang `Level` subclass with **`isClientSide() == true`**, a block map/chunk source, world border, registries from bootstrap; drive a `Player` subclass like `GameTestHelper.makeMockPlayer` (local/client authoritative) by setting `xxa/zza/jumping`, sprint/shift, rotations, then `tick()`. If the minimal Level proves infeasible, fall back to `net.minecraft.gametest.Main` and record why in `tools/physics_oracle/README.md`.
- [ ] **Step 2:** Self-check: running the same scenario twice gives byte-identical traces; `idle_fall` ends on ground at the block top.
- [ ] **Step 3:** Generate every O1 catalog trace; commit harness + fixtures.

### Task 4: Local test server, O2 recorder and O2 traces

**Files:** Create `tools/live/local_server.py` (start/stop vanilla 26.3 from `…/mcprotocol-ref/26.3/server.jar` in a temp dir: port 25567, offline, flat, peaceful, op for test names, console via stdin, log access), `tools/physics_recorder/` (Fabric 0.20.1 mod for 26.3 + scenario scripts), `tests/fixtures/physics/o2/*.trace`.

**Interfaces:** Produces v1 traces with `source o2`, `keys`, `server`, `send` lines; `local_server.py` API reused by Task 12.

- [ ] **Step 1:** `local_server.py start|stop|cmd "<command>"|log`; verify the existing `mc_client_connect` reaches PLAY on it.
- [ ] **Step 2:** Recorder mod: scripted `ClientInput` per tick, records state after `LocalPlayer.tick`, serverbound packets in send order (incl. `client_tick_end`), clientbound player packets, and the non-air blocks of the arena; arenas built through the console before each run.
- [ ] **Step 3:** Record every O2 catalog scenario on this Mac (the client window may take focus); commit tools + fixtures.

### Task 5: Math and VoxelShape core

**Files:** `MATH` slot; `tests/medium_math_test.c`.
**Interfaces:** Produces `Mth` (sin table, floor, clamp, lerp…), `Vec3`, `AABB`, `VoxelShape` ops used by collision (`collide` per axis, `move`, `toAabbs`-equivalents, `Shapes.collide`/`joinIsNotEmpty` as used by movement), with the names fixed in `PROTOTYPES`.

- [ ] **Step 1:** Tests with expected bits computed by running the Mojang classes (`Mth.sin(1.0f)`, `Mth.sin` at 1000 sampled angles, `Shapes.collide` cases incl. stairs/slabs/fences, epsilon `1.0E-7` edges, offset shapes).
- [ ] **Step 2:** Implement; `make test-medium`; commit.

### Task 6: World model

**Files:** `WORLD` slot + world part of `PUBLIC`; `tests/medium_world_test.c`.
**Interfaces:** Consumes Task 5 shapes, `mc777_block_phys`. Produces `mc_world_*`, internal block/shape lookup (`BlockCollisions` iteration), world border, and minimal tracking of collidable entities (boats, chest boats, shulkers: spawn/move/teleport/remove packets) for `level.getEntityCollisions`.

- [ ] **Step 1:** Tests: set/get blocks across section and chunk borders and negative coordinates; apply real 777 `map_chunk`/`block_change`/`multi_block_change`/`unload_chunk`/border packets (build payloads with LOW writers); palette state id ≥ 35723 → error, no crash; memory freed under ASan.
- [ ] **Step 2:** Implement with compact palette storage; `make test-medium test-sanitize`; commit.

### Task 7: Entity movement and block interactions

**Files:** `MOVE` slot; `tests/medium_move_test.c`.
**Interfaces:** Produces ports of `Entity.move`, `collide`, step-up, `maybeBackOffFromEdge` (Entity+Player), `checkInsideBlocks` + per-block `entityInside`/`stepOn`/`fallOn`/`updateEntityMovementAfterFallOn` effects in scope, `getBlockSpeedFactor/JumpFactor`, fall distance, world-border collision.

- [ ] **Step 1:** Tests vs Mojang-computed values: single `move` calls against stairs, slabs, walls, border, below `min_y`, at build ceiling, at x=29999984.
- [ ] **Step 2:** Implement; commit.

### Task 8: Living/Player travel

**Files:** `TRAVEL` slot; `tests/medium_travel_test.c`.
**Interfaces:** Ports `LivingEntity.aiStep/travel/travelInAir/travelFallFlying/jumpFromGround/handleRelativeFrictionAndCalculateMovement/handleOnClimbable/getFrictionInfluencedSpeed`, `Player.aiStep/travel/tryToStartFallFlying/makeStuckInBlock`, attributes (+modifiers), effects; implements `mc_local_player_tick_move` and the attribute/effect/ability setters.

- [ ] **Step 1:** Tests vs Mojang-computed single-tick results (air, ground friction, jump with jump boost, climbable, cobweb stuck, glide).
- [ ] **Step 2:** Implement; commit.

### Task 9: Fluids and swimming

**Files:** `FLUID` slot; `tests/medium_fluid_test.c`.
**Interfaces:** Ports fluid height/flow (`FluidState.getHeight/getFlow`, `FlowingFluid`), `updateFluidHeightAndDoFluidPushing`, `travelInWater/travelInLava/travelInFluid`, `updateSwimming`, eye-in-fluid, bubble columns.

- [ ] **Step 1:** Tests vs Mojang-computed flow vectors and single-tick fluid travel.
- [ ] **Step 2:** Implement; commit.

### Task 10: LocalPlayer layer and session

**Files:** `LOCAL-PLAYER` slot + session part of `PUBLIC`; `tests/medium_local_player_test.c`.
**Interfaces:** Ports `LocalPlayer.tick/aiStep/applyInput/modifyInput/move` (auto-jump)/`moveTowardsClosestSpace`/`sendChanges/sendPosition/sendIsSprintingIfNeeded`, creative flight, client options with vanilla defaults, `client_tick_end` per `Minecraft.tick` order; `mc_local_player_tick`, `mc_local_player_apply_packet`, `McSession` (wraps `McClient`, feeds world/player, coordinates LOW automatic teleport confirm), firework rockets attached to the player boosting it as in `FireworkRocketEntity.tick`, riptide spin, spectator no-clip flight.

- [ ] **Step 1:** Tests: exact serverbound packet bytes for idle/move/rotate/status-only/position-reminder at tick 20; teleport with relative flags → one confirm; NaN/huge velocity packet; player in unloaded chunk; session against a mock server built on the LOW stream helpers.
- [ ] **Step 2:** Implement; commit.

### Task 11: Integration and bit-exact convergence

- [ ] Merge Tasks 2–10, add `test-medium` and `test-medium-traces` to `make test`, run every O1/O2 trace; for each mismatch fix the responsible slot until all traces pass; then `make check` minus `test-differential` (pre-existing failure) and `test-sanitize` green. Commit per fix.

### Task 12: Live verification and documentation

- [ ] `tools/live/physics_live.c` (C bot on `McSession`) runs every catalog scenario on the local server via `local_server.py`: zero unsolicited `player_position`, no "moved wrongly"/"moved too quickly" in the log, final states equal to the O2 traces where the scenario exists. README section for the MEDIUM level (API, guarantees, how to regenerate data/traces), coverage note in the design doc. Commit.
