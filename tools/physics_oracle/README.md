# O1 physics oracle

Generates the O1 reference traces in `tests/fixtures/physics/o1/*.trace`
(trace format v1, `source o1`). It runs Mojang's own 26.3
`Player`/`LivingEntity`/`Entity` code headless. MEDIUM's
`mc_local_player_tick_move` must reproduce these traces bit for bit
(`make test-medium-traces`).

Nothing from Minecraft is in this directory. The Java sources only call
into the client jar at run time. No decompiled code and no jar is copied
into the repository.

## Running

```
tools/physics_oracle/run.sh                  # regenerate every fixture
tools/physics_oracle/run.sh walk_flat ice    # regenerate the named ones
tools/physics_oracle/run.sh --check          # determinism + fixtures up to date
tools/physics_oracle/show_trace.py tests/fixtures/physics/o1/ice.trace [first [last]]
```

The oracle needs:

- Java 25;
- the 26.3 client classpath: `$MCPHYS_REF/classpath.txt`, a colon-separated
  list of `client.jar` and its libraries.

`MCPHYS_REF` defaults to `../mcprotocol-ref/26.3` next to the repository.
From a worktree, it falls back to the same place next to the main checkout.
Builds go to `tools/physics_oracle/build/`, which is ignored by git.

`--check` generates every scenario twice, into `build/check-1` and
`build/check-2`. It fails in any of these cases:

- the two runs differ;
- a generated trace is not byte-identical to its committed fixture;
- a fixture has no scenario.

`show_trace.py` decodes the hex float and double bits so a trace can be read.

## Design

### Minimal client Level (the GameTest fallback was not needed)

The plan asked for a minimal client-side `Level` first, with the GameTest
server as the fallback. The minimal level works, so the fallback was not used.

`OracleLevel` extends `net.minecraft.world.level.Level` with
`isClientSide == true`, so every client branch is taken exactly as in
`ClientLevel`:

- the effect attribute modifiers are skipped;
- `isLocalInstanceAuthoritative()` comes from `isLocalPlayer()`;
- no fall damage is applied, and so on.

It has:

- real `LevelChunk` columns, created on demand. Every column is loaded and
  starts as air, and `hasChunk` is always true, like `ClientLevel` and like
  a standalone `McWorld`. Blocks are written with
  `setBlock(..., UPDATE_KNOWN_SHAPE)`, which does not call `onPlace`, as on
  the client. Each write is read back and checked.
- a `WorldBorder` (default: the static ±29999984 border);
- the vanilla registries, tags and item components. They are loaded with
  `WorldLoader`, the same pipeline the dedicated and GameTest servers use,
  after `Bootstrap.bootStrap()`. The run checks that the block state registry
  has the 26.3 size (35723 states), so the ids in the traces are 26.3
  `Block.BLOCK_STATE_REGISTRY` ids.
- a plains biome everywhere, sea level 63 and an empty scoreboard;
- `getPushableEntities` returning nothing, as `ClientLevel` does for the
  local player.

Every other `Level` service is stubbed: sounds, particles, game events,
maps, recipes and clocks.

`OraclePlayer` is a plain `Player`, built like
`GameTestHelper.makeMockPlayer`. The difference is that
`isLocalPlayer() == true`, so it is the local, client-authoritative player
that the MEDIUM `MC777_SIM_PLAYER` mirrors. There is no `LocalPlayer` layer:

- no `KeyboardInput` and no sneak or item-use input scaling;
- no auto-jump and no sprint start/stop rules;
- no `goDownInWater`/`goUpInWater` and no `moveTowardsClosestSpace`.

That layer is the O2 traces' job.

### Order of operations

The order follows `ClientPacketListener` and the `mc_local_player_*` API:

1. `fill`/`block` lines, in file order.
2. `border`: `setCenter`, then `setSize`.
3. `gamemode` (always written): `GameType.updatePlayerAbilities`.
4. `abilities` (always written): as `handlePlayerAbilities`. When the
   scenario gives none, the line repeats what the game mode produced.
5. `attribute`: `AttributeInstance.setBaseValue`.
6. `effect`: `forceAddEffect(new MobEffectInstance(effect, duration,
   amplifier, ambient=false, visible=true, icon=true))`, as
   `handleUpdateMobEffect`. On a client level this adds **no attribute
   modifiers**: `LivingEntity.onEffectAdded` applies them only on the server.
   Speed, slowness and the like therefore change nothing unless an
   `update_attributes` packet comes. Effects that are read directly do work:
   jump boost, slow falling, levitation and dolphin's grace.
7. `start`: `snapTo(x, y, z, yaw, pitch)`, then `setDeltaMovement`, then
   `setOnGround`. This is `mc_local_player_reset`: pose STANDING, only the
   ON_GROUND flag. Grounded starts use motion y = -0.0784000015258789, the
   steady value of a player standing on a block, so tick 1 is not a special
   case.
8. The o1 extension packets, as `server 1 ...` lines (see below).
9. For each tick `n`:
   - `tick n move xxa zza jump sprint shift yaw pitch`;
   - then the input is applied: `setYRot`, `setXRot`, `xxa`, `zza`,
     `setJumping`, `setShiftKeyDown`, and `setSprinting`, which is always
     called;
   - then `ClientLevel.tickNonPassenger` runs: `commonTick()`, then `tick()`;
   - then `state n ...` is written.

   `xxa`/`zza` are the values before `LivingEntity.applyInput` multiplies them
   by 0.98F. A sneaking or diagonal scenario writes the already-scaled input:
   0.3 for sneak-forward, 0.70710677 for a normalized diagonal.

### Determinism

Each scenario gets a fresh level and player. The level random and the
player random are seeded with 0. They only feed particles and sounds on a
client, but seeding them keeps the runs reproducible.

`--check` proves the output is byte-identical across runs. The elytra
traces go through `Math.cos` (`LivingEntity.updateFallFlyingMovement`). For
the pitches they use, `Math.cos` equals `StrictMath.cos` (fdlibm), which was
checked on this machine.

## Scenario files (`scenarios/o1/<name>.scn`)

One directive per line. `#` starts a comment, and numbers are decimal.

```
name <name>                                   must equal the file name
ticks <n>                                     at least 40
world <min_y> <height>                        optional; only -64 384 (overworld)
fill <x1> <y1> <z1> <x2> <y2> <z2> <state>    state as in /setblock: minecraft:oak_stairs[facing=south]
block <x> <y> <z> <state>
border <center_x> <center_z> <size>
gamemode survival|creative|adventure|spectator
abilities <flags> <fly_speed> <walk_speed>
attribute <attribute_id> <base>
effect <effect_id> <amplifier> <duration>
equip head|chest|legs|feet <item_id>          o1 extension
fall_flying                                   o1 extension
entity <entity_type> <x> <y> <z> <yaw>        o1 extension
start <x> <y> <z> <mx> <my> <mz> <yaw> <pitch> <on_ground 0|1>
input <first> <last> <xxa> <zza> <jump> <sprint> <shift> <yaw> <pitch>
```

The `input` ranges must cover ticks 1..n in order.

## o1 extensions: `server 1` lines

Three catalog scenarios need state that v1 setup directives cannot express:
`boat_collision`, `elytra_glide` and `elytra_dive`. That state is sent the
way the server sends it, as real protocol 777 clientbound PLAY packets
applied before tick 1. Each one is written as
`server 1 <packet_id> <payload_hex>`. The packet is encoded with the 26.3
codec, decoded back, and the decoded copy is applied as
`ClientPacketListener` would:

| directive | packet (id) | applied as |
|---|---|---|
| `equip <slot> <item>` | `container_set_slot` (20), container 0, state id 0, slots head 5, chest 6, legs 7, feet 8 | `inventoryMenu.setItem` |
| `fall_flying` | `set_entity_data` (101), entity id 1, shared flags \| 0x80 | `entityData.assignValues` |
| `entity <type> ...` | `add_entity` (1), ids from 100, UUID `6d637068-7973-0000-` + the id as 16 hex digits | `EntityType.create` + `recreateFromPacket`, never ticked |

The simulated player's entity id is **1**. `Entity.getId()` rejects 0, the
id a client level hands out, so the oracle sets 1 itself.

Added entities are static obstacles. They take part in `Entity.collide`, and
the boat is never ticked or pushed. The other 42 traces contain no `server`
line.

## Catalog notes

Every O1 scenario of the plan's catalog has a fixture: 45 traces of 40 to 90
ticks. Points worth knowing when a replay mismatches:

- `world_border`, `far_coordinates`: the border collision shape is
  floor/ceil-rounded (`WorldBorder.getCollisionShape`). A border at x = 5.5
  stops the player's centre at 5.7.
- `effect_speed_jump`: only jump boost has an effect (see the client effect
  semantics above).
- `dive_shift`: shift only crouches at the `Player` level. The player sinks
  by water gravity and drag alone.
- `powder_snow`: no leather boots, so the player sinks to the bottom and
  cannot jump out.
- `water_flow_push`: static water levels 0..7. No fluid ticks run.
