# physics_recorder: O2 traces from the real 26.3 client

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

## Known limits

- elytra_start, elytra_firework, riptide and item_use_slowdown were recorded
  before the recorder wrote `#@ prediction-sequence` and `#@ setup-packet`.
  Those lines were added by hand: the inventory comes from the scenario setup
  (`clear`, then `item replace`) encoded with the 26.3 codecs (state id 0),
  and the sequence from the first recorded `use_item` (elytra_start uses no
  item and has none). Each trace says so in a comment.
- Packets sent while server packets are handled are only `#@ between`
  annotations. See the table above.
- Recording runs on real time: the client and server tick independently. The
  traces show what really happened, but re-recording can shift when server
  packets arrive (set_entity_data, block updates) by a tick.
- `tools/live/local_server.py` writes `eula=true` into its own work directory
  to run the vanilla server for tests.
