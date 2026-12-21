# Handoff: Minecraft 1.8.8 port

Written 2026-12-17, branch `port-1.8.8`. Work stopped on request in the middle of
the mob rendering in `render.m`.

## Goal

Reproduce the vanilla 1.8.8 client (protocol 47) 1:1 beside 26.3 (protocol 777):

- All library code in `api.c` / `api.h`. No separate library files.
- One renderer, `render.m`, that picks the version at run time.
- Proof is an oracle that runs Mojang's own classes against the C code on random
  cases. Reading the source is not enough.

## State of the branch

| Commit | Content | Checked |
| --- | --- | --- |
| `1beeaef` | 1.8.8 library and renderer, up to the sign editor | All 8 suites passed on this tree |
| `3851807` | Pistons push every entity | Its own oracle |
| `1eeecfe` | Moving blocks, falling blocks | Frame oracle |
| `2517963` | Leashes, names, entity light and shadow, carts on rails | Frame oracle |
| `63a2ca3` | What mobs animate on the client; rain wets and puts out fires | Entity oracle, 14,000 random cases |
| `d364744` | Drawing those animations (work in progress) | Frame oracle, see below |
| `a632249` | Fix: placing a boat or an item frame read past a stand-in entity | Inventory traces with ASan and UBSan, 230 of 230 |

The bug fixed in `a632249` came in with `3851807`, so the commits between the two
crash in `make test-medium-traces`. Do not bisect across them without the fix.

**Suites on `a632249`:** six of eight pass. The other two were not run to the end;
see the last section.

The long fuzz runs (pistons, inventory, session, aim, physics) have **not** been
repeated on the commits after `1beeaef`.

`main` is untouched.

## Where I stopped

`d364744` connects the mob states of the library (`mc188_world_entity_pose`,
`mc188_world_dragon_trail`, `mc188_world_entity_target`) to `render.m`:

- wings, tails, slime squish, creeper fuse and charge, wolf shaking, horse head
  and tail, squid, guardian spikes, wither side heads, sheep eating, golem arms
  and flower, rabbit hop;
- the dragon's neck, tail and death, and the ray of its healing crystal;
- the guardian beam;
- horse markings and armour, composed into one texture (`r1_layered`);
- arrows stuck in players, Deadmau5 ears, spectators (head only), cape sway.

Last frame oracle results, 25 cases per kind:

| Seed | Quads compared | Cases that differ |
| --- | --- | --- |
| 51 | 283,559 | 1 |
| 53 | 279,690 | 0 |
| 56 | 282,420 | 0 |
| 71 | 277,362 | 0 |

### The one open difference

Seed 51, `Giant in the world`: one shadow quad, alpha 0.18 in vanilla and 0.44
here. Probable cause, not confirmed: a block that takes its light from its
neighbours at the edge of the chunk. Vanilla's `World.getLight` returns 0 in an
unloaded chunk, while `r188_light` returns sky 15 outside the test scene. Look at
`r1_light_at` and `r1e_shadow`.

### Next steps for this part

1. Settle the shadow case above.
2. Compare more render state. The oracle now records cull face, alpha reference
   and depth mask, but `tests/high_188_frame_test.c` does not check them yet. The
   dragon needs them (dissolve cutoff, front-face culling of the second wing).
3. Do a mutation check: break a line on purpose and make sure the oracle sees it.
4. Look at it on screen. These changes were only compared as geometry, no
   screenshot was taken.

## What is missing

### `render.m`

- **Entities:** fishing line; mobs inside spawners (block and cart); the
  `entityShadows` option is ignored in 1.8.8. A bow drawn by another player always
  uses `bow_pulling_2` (vanilla has three steps). Arrow shake and the starting
  angle of item hover are not exported by the library.
- **Screens:** creative inventory tabs; buttons of the anvil, enchanting table,
  villager and beacon; book and command block (`mc188_player_screen_request`);
  player figure in the inventory.
- **World:** all particles except digging; lightning; world border; maps; banner
  patterns; sorting of translucent blocks; the enchanting table book needs a check.
- **Other:** view through another entity (`view_entity`); premium sign-in is
  refused with 1.8.8; `-[High188 scan]` is slow.

### Checks

- Live tests on a vanilla 1.8.8 server: default terrain, windows and items, mobs,
  pistons, sleeping in third person.
- Oracle coverage: pistons with light, S36 in `SessionOracle`, boats across a chunk
  border in the aim fixture, Thorns on another player's armour, spectator menu.
- GCC on Linux for the new code.
- On-screen FPS of the 1.8.8 renderer.

## Setup

The 1.8.8 tools need a reference tree next to this repository, at
`../mcprotocol-ref/1.8.8/`. `tools/physics188_ref/setup.sh` builds it from Mojang's
`client.jar`. Never use a modded jar as reference, and never commit Mojang code,
jars or assets (`assets188/` is ignored).

```sh
make build/high
./build/high --jar188 ../mcprotocol-ref/1.8.8/client.jar --version 1.8.8 \
    --connect 127.0.0.1:25565 --name Player
```

## How to verify

The eight suites, in order:

```sh
make generate-check test-exports test-medium-traces test test-high \
    test-high-render test-sanitize render188-oracle-check
```

Random cases against vanilla: `make physics188-fuzz`, `session188-fuzz`,
`aim188-fuzz`, `piston188-fuzz`, `entity188-fuzz`, `inventory188-fuzz`.

Frame oracle with a chosen seed (seed, sections, cases per kind):

```sh
make render188-oracle-check RENDER188_ORACLE="51 440 25"
```

It prints one line per kind of entity. To list every quad that differs, run the
`FrameOracle188` command of `tools/render188_gen/oracle.sh` by hand so that
`frame.bin` is kept, then:

```sh
./tests/high_188_frame_test assets188/assets CLIENT.JAR frame.bin "Player" 2
```

The last two arguments are a label filter (`""` for everything) and the verbosity.

The work was done in a sibling copy, `../mcprotocol-188-inventory` (its own git,
branch `unione`), whose tracked sources equal this branch. Its `.lavoro/` folder has
local helpers that are not in this repository: `freeze.sh`, `fuzzall.sh` (zsh) and
`frame.sh SEED CASES LABEL [VERBOSE]`.

## Pitfalls

- Fuzz a frozen copy of the tree. Changing an oracle or a test during a run gives
  false failures.
- The record layout is written in `FrameOracle188.java` and read twice in
  `tests/high_188_frame_test.c`: in `entity()` and in `skip()`. Change all of them
  together, or the test crashes.
- After a change to the stub `GL11.java`, delete the compiled classes.
- Vanilla shares one model between all players, so state leaks from one to the next
  (position of the ears, sneaking under a spectator). The oracle clears it in
  `forget()`; the C code does not imitate it.
- Some leaks inside one entity are visible and **are** imitated: lights set again
  after stuck arrows, the glint colour on the ears, full light on a burning
  guardian after its beam.
- `EntityGuardian` restarts its beam timer when DataWatcher 17 changes. In the
  oracle, set the timer after the target.
- The client seeds `Math.random` from the clock. Streams across events cannot be
  compared. The start angle of an ender crystal is derived from its entity id
  (`r1e_spin`).
- Running the Java oracles writes into `logs/`. Do not commit it.

## Last full run of the suites

On `a632249`. Passed: `generate-check`, `test-exports`, `test-medium-traces`, `test`,
`test-high`, `test-high-render`. Stopped on request during `test-sanitize`, with no
failure up to there. `render188-oracle-check` was not started. Run both first:

```sh
make test-sanitize render188-oracle-check
```
