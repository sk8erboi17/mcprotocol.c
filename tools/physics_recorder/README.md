# physics_recorder: O2, inventory and light traces from the real 26.3 client

This tool records the `source o2` physics traces in `tests/fixtures/physics/o2/`.
The traces come from the unmodified Minecraft 26.3 client, with a small Fabric
mod that drives the controls and records what the client does. The trace
format (v1) is defined in `tests/medium_trace_test.c` and in the MEDIUM design.
`make test-medium-traces` replays the traces against `mc_local_player_*`.

## What you need

- JDK 25 (`java` and `javac` on PATH).
- The 26.3 reference tree at `../mcprotocol-ref/26.3`, found by walking up from
  this checkout (worktrees work too). Set `MC_REF_DIR` to point elsewhere. The
  tree holds `client.jar`, `server.jar`, `26.3.json`, `classpath.txt` and
  `libs/`. Nothing from it is copied into the repository.
- Network access, for `fetch` only. It downloads into `.work/` (gitignored),
  and every file is checked against its sha1:
  - Fabric loader 0.20.1 and its libraries, from meta/maven.fabricmc.net;
  - the 26.3 asset index and its non-sound objects (about 107 MB).
- A desktop session, because the client opens a real window. Mouse and
  keyboard input to that window is ignored, and the cursor is never grabbed.

## Usage

    python3 tools/physics_recorder/recorder.py fetch
    python3 tools/physics_recorder/recorder.py build
    python3 tools/physics_recorder/recorder.py list
    python3 tools/physics_recorder/recorder.py record              # all scenarios
    python3 tools/physics_recorder/recorder.py record sprint_key --keep-server --keep-client
    python3 tools/physics_recorder/recorder.py quit                # stop a kept client

`record` does the following:
1. Starts `tools/live/local_server.py` with a fresh flat world on port 25567
   (offline mode, peaceful, game rules frozen). Pass `--keep-server` to reuse
   a running server.
2. Launches the client from `.work/client`, logged in offline as `PhysBot1`,
   with `--quickPlayMultiplayer`.
3. For each scenario:
   1. teleports the bot next to the arena;
   2. builds the arena through the server console;
   3. asks the mod to record;
   4. writes `<name>.trace`.

At the end it prints any server-log lines that say "moved wrongly", "moved too
quickly" or "lost connection". The bot is opped through `ops.json` (offline
UUIDs), so console commands like `gamemode` and `item replace` work.

## How the mod records

The mod (`mod/`) is built with plain `javac` against the unobfuscated 26.3 jar
and the Fabric jars. There is no Loom. The mixins target the real names.

- **Phases.** For each scenario the mod first settles. It waits until the
  player is in the canonical start state that `mc_local_player_reset()`
  assumes:
  - on the ground, or flying for spectator;
  - motion x and z are 0;
  - standing pose, no transient flags, fallDistance 0;
  - every region chunk is loaded;
  - no whitelisted server packets for 10 ticks;
  - the hidden LocalPlayer state is canonical: positionReminder 0,
    xLast/yLast/zLast equal to the position, yRotLast/xRotLast equal to the
    rotation, lastOnGround equal to onGround, lastHorizontalCollision false,
    wasSprinting false, lastSentInput and the current input equal to
    `Input.EMPTY`, sprintTriggerTime, autoJumpTime, jumpTriggerTime and
    noJumpDelay all 0.

  When settled, it writes the header and the setup, then runs the script one
  client tick at a time.
- **Input.** At the head of `Minecraft.tick()` the mod sets the camera yaw and
  pitch for the tick. Only key edges are injected, the way `KeyboardHandler`
  does it: a press is `KeyMapping.set(key, true)` plus `KeyMapping.click(key)`,
  a release is `set(key, false)`. The trace keys are FBLRJSP (forward, back,
  left, right, jump, sneak, sprint). The use key is recorded as `#@ use N 1`.
- **State.** At the tail of `Minecraft.tick()` the mod writes `state N`, with
  position, motion, rotation, fallDistance, pose and the McPlayerState flags.
- **Sends.** Every serverbound packet sent on the main thread during the tick
  becomes `send N id hex`, in send order and including `client_tick_end`. The
  bytes come from the connection's own `PacketEncoder` codec, so they are the
  exact wire payload. Packet ids are decimal.
- **Server packets.** Clientbound packets from the whitelist in `Recorder.java`
  are recorded when the client handles them. `runTick` handles packets before
  `Minecraft.tick()`, so a packet handled before tick N is written as
  `server N id hex`. The bytes are the decoded frame, captured in
  `PacketDecoder`.
- **Setup.** The snapshot writes:
  - the region as `fill` boxes with block-state ids, with air left out;
  - gamemode and abilities;
  - attributes whose base value differs from the player defaults;
  - effects, options, the world border and `start`;
  - the level's block-state prediction sequence (`#@ prediction-sequence`)
    and the player's inventory as the server's `container_set_content`
    (`#@ setup-packet 18`), just before `start`.

Lines starting with `#@` are annotations. The v1 parser ignores them; the C
replay (`tests/medium_trace_test.c`) uses `#@ use`, `#@ between`,
`#@ setup-packet` and `#@ prediction-sequence`, and the others are kept for
debugging:

| annotation | meaning |
|---|---|
| `#@ region` | the box captured for the `fill` lines |
| `#@ hidden` | the hidden LocalPlayer state at start, already checked as canonical |
| `#@ inventory` | the selected slot, the main-hand and chest items, and food |
| `#@ start-state` | the full state at start, in the same format as a `state` line |
| `#@ prediction-sequence N` | `BlockStatePredictionHandler.currentSequence()` of the client level at start: the next `use_item` carries N + 1 (`mc_world_set_prediction_sequence`) |
| `#@ setup-packet 18 hex` | the inventory menu at start, encoded as `container_set_content` with the connection's registries; the replay applies it before `start` |
| `#@ use N 1` | the use key is held on tick N (`McPlayerInput.use`); written right after `tick N` |
| `#@ between N send ...` | a packet sent while handling server packets before tick N. For example `accept_teleportation` plus the `move_player_pos_rot` that answer a teleport. The C replay expects them first among tick N's sends. |
| `#@ skipped N ...` | a chunk packet for a column outside the region. These are view-distance streaming that never touches the player. |
| `#@ modifier` | an attribute modifier present at start |

## Scenarios

`scenarios.py` holds the O2 catalog from the MEDIUM plan. Each scenario has its
own arena at x = 256·(i+1)+8, z = 8 on the flat world:

- bedrock at y = -64, dirt at -63..-62, grass at -61, so the player stands
  at -60;
- arena commands use `{x+N}`/`{y}`/`{z}` placeholders relative to that
  origin;
- scripts use `Script().hold(ticks, "WSADJCRU", yaw=, pitch=, turn=, look=)`;
- console `events` are sent after tick N, and the server applies them a tick
  or two later, which is recorded as the `server` lines where they land;
- relative teleports must use `execute as @bot at @s`, because console `~`
  resolves at the world spawn.

| scenario | what it exercises |
|---|---|
| idle_packets | standing still, the 20-tick position reminder, client_tick_end |
| walk_packets | Pos, PosRot, Rot and StatusOnly; player_input; pushing into a wall |
| sprint_key | sprint key, START/STOP_SPRINTING, the sprint speed modifier |
| sprint_double_tap | double-tap forward inside sprintWindow 7 |
| sneak_toggle | toggleCrouch on: crouch pose, crouched speed, toggle back |
| auto_jump | autoJump on, climbing a one-block step |
| move_towards_closest_space | a block placed in the player box pushes the player out |
| swim_toggle | sneak at a pool edge, sprint-swim (SWIMMING pose), fluid flags |
| creative_double_jump_fly | double-tap jump to fly, rise, descend, stop flying, land |
| elytra_start | START_FALL_FLYING in the air, glide, land |
| elytra_firework | firework use while gliding (rocket entity boost), land |
| riptide | Riptide III trident in water: charge, release, SPIN_ATTACK |
| spectator_fly | spectator flight through a wall, vertical moves, sprint-fly |
| item_use_slowdown | shield raised: input scaled by 0.2, no sprint while using |
| server_teleport | relative player_position packets while walking |
| wall_stop_sprint | a horizontal collision stops sprinting |

## Inventory and light traces (`mcinv 1`, `mclight 1`)

The same mod also records the client traces of the MEDIUM inventory/light
plan (`docs/superpowers/plans/2026-12-08-medium-inventory-light.md`, Task
CLIENT) into `tests/fixtures/inventory/client/` and
`tests/fixtures/light/client/`. The parsers are
`tests/medium_inventory_trace_test.c` and `tests/medium_light_trace_test.c`.

    python3 tools/physics_recorder/recorder.py inv-list
    python3 tools/physics_recorder/recorder.py inv-record              # all
    python3 tools/physics_recorder/recorder.py inv-record anvil_place torch_place_remove --keep-server --keep-client
    python3 tools/physics_recorder/recorder.py inv-quit                # stop a kept client

`inv-record` runs next to a physics recording without sharing anything: its
own server (`local_server.py --port 25568 --dir tools/live/.work/server-25568`,
override with `MC_INV_SERVER_PORT`), its own game directory
(`.work/client-inv`), the offline name `PhysBot2` and control port 25602
(`PHYSREC_INV_PORT`). Before launching it waits until no other recorder
client (a `KnotClient` with another `-Dphysrec.port`) is running.

For each scenario of `inv_scenarios.py` the driver resets the bot (clear,
survival, no xp, no other entities), force-loads the scenario spot (512
blocks apart along x, so the client receives fresh chunks), builds it through
the console (blocks, container contents with `item replace block`, a villager
with fixed offers), gives the items with `item replace entity`, teleports the
bot and sends the scenario to the mod (`{"op":"inv"}`). The mod settles
(region chunks loaded, no screen, nothing carried, on the ground, no kept
server packet for 10 ticks; for light also no pending light work), writes the
setup and runs the steps, one per client tick.

**Inventory.** Steps drive the real screens: synthetic
`MouseHandler.onMove/onButton` (slot centres from `leftPos`/`topPos`, presses
at least 320 ms apart, a double click is two presses in one tick) and
`KeyboardHandler.keyPress/charTyped`; in-world keys go through `KeyMapping`
and `Minecraft.handleKeybinds`; containers and villagers are opened with
`Minecraft.startUseItem` on a set `hitResult`. Real mouse and keyboard input
stays blocked. The trace actions come from hooks, never from the script:

| action | hook |
|---|---|
| `click c s b input` | `MultiPlayerGameMode.handleContainerInput` |
| `button c b` | `MultiPlayerGameMode.handleInventoryButtonClick` (the screen already called `clickMenuButton`) |
| `slot_state s 0/1` | `MultiPlayerGameMode.handleSlotStateChanged` |
| `tick` | `MultiPlayerGameMode.tick` (every client tick) |
| `close` | `LocalPlayer.closeContainer` |
| `trade i` | `MerchantScreen.postButtonClick` |
| `rename hex` | `AnvilScreen.onNameChanged` (the name passed to `setItemName`) |
| `hotbar n`, `swap_offhand`, `drop 0/1`, `use`, `release` | the key handled in `Minecraft.handleKeybinds` |
| `beacon p s` | `BeaconScreen.BeaconConfirmButton.onPress`, opened by its `set_beacon`: the `closeContainer` it calls next is a `#@ nested close` of the same action |
| `pick_block`, `pick_entity`, `creative`, ... | the serverbound packet, when it is sent outside the hooks above |

Every serverbound packet sent inside an action is a `send` line (exact wire
bytes from the connection's encoder); movement/keep-alive packets and packets
of client operations that are not inventory actions (`use_item_on`,
`interact`) are `#@ client-send` annotations. After every action except
`tick` the whole state follows: `expect_menu`, every `expect_slot`,
`expect_carried`, `expect_selected`, `expect_data` for every data slot and
`expect_item` 36..42. Under the creative inventory screen the state is the
`InventoryMenu` (the screen's item list is client-only): each
`set_creative_mode_slot` it sends is its own `creative slot item` action, and
the screen's carried stack, picked from the list without a packet, is only a
`#@ creative screen carried` annotation. Kept clientbound packets (menu, slot, cursor, held
slot, merchant offers, cooldowns, recipes, tags, game events, experience,
block updates inside the region) are `packet` lines in the order handled; the
changed expectations follow at the next tick (or before the next action).
The setup holds `world`, `player`, `gamemode`, `abilities`, the
configuration packets the client received at login (`cpacket`
update_enabled_features, every registry_data, update_tags), the latest PLAY
update_recipes (and update_tags), then `set_experience` and the player
inventory as `container_set_content` built from the client state (marked as
such), `#@ prediction-sequence N` (the client level's
`BlockStatePredictionHandler.currentSequence()`: the next `use_item` or
`use_item_on` carries N + 1), `held` and `block` lines for the scenario
blocks. Stacks are
`item count patch`, the patch encoded with `DataComponentPatch.STREAM_CODEC`.

Enchantments (`enchantments`, `stored_enchantments`) are the exception to
"the client's own bytes": `ItemEnchantments` keeps an `Object2IntOpenHashMap`
keyed by `Holder.Reference`, which has no `hashCode` of its own, so the
client re-encodes it in identity-hash order. That order follows the JVM's
identity-hash sequence, not the packet: decoding the same bytes
`02 08 01 28 01` with Mojang's codec re-encodes them as `0208012801` or
`0228010801` depending only on how many identity hashes the thread took
before the game loaded. Nothing in a trace determines it, and the C client
keeps the order it received. So `ItemEnchantmentsMixin` decodes into a
`WireOrderMap` (an `Object2IntOpenHashMap` with the same size and behaviour
that also remembers the wire order), and the recorder's own encodings of
client state (expectation stacks and the synthesized start packets) write
decoded enchantments in the order the server sent them. Packets the client
sends keep the client's own order.

**Light.** The setup is the region (29x29 columns, y -64 up to 20 blocks
above the ground) as `fill`/`set` lines read from the client, then `begin`
and the light at the probes (`expect x y z sky block`, from
`ClientLevel.getBrightness`). Client block changes go through
`ClientLevel.setServerVerifiedBlockState` (the `block_update` path) and are
written as `set`/`fill`; server block and light packets for the region
(`block_update`, `section_blocks_update`, `light_update`, chunks, forget)
are `packet` lines; every `ClientLevel.update` with pending light work is an
`update` line.

## Known limits

- Packets sent while server packets are handled are only `#@ between`
  annotations. See the table above.
- Recording runs on real time: the client and server tick independently. The
  traces show what really happened, but re-recording can shift when server
  packets arrive (set_entity_data, block updates) by a tick.
- A `send` carrying a whole stack with two or more enchantments (for
  example `set_creative_mode_slot`) would hold the client's identity-hash
  order (see above); no scenario sends one.
- `tools/live/local_server.py` writes `eula=true` into its own work directory
  to run the vanilla server for tests.
