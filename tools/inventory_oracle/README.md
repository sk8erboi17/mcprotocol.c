# inventory_oracle

Headless Mojang 26.3 code that writes the oracle traces of the MEDIUM
inventory, menu, hash and light tests:

- `tests/fixtures/inventory/oracle/*.trace` (`mcinv 1`), replayed by
  `tests/medium_inventory_trace_test.c`;
- `tests/fixtures/light/oracle/*.trace` (`mclight 1`), replayed by
  `tests/medium_light_trace_test.c`.

The trace formats and the scenario catalog are in
`docs/superpowers/plans/2026-12-08-medium-inventory-light.md`.

The Java files drive the classes of the 26.3 client jar and restate in a
few lines the client paths that need a running game (`MultiPlayerGameMode`,
the packet handlers, the screens); no Mojang code or jar is part of the
repository.

## Running

```
tools/inventory_oracle/run.sh [fixtures root]
```

Needs Java 25+ and the 26.3 client classpath (client.jar and its
libraries). `MC_REF_CLASSPATH` is the classpath itself or a file holding
it; by default `../mcprotocol-ref/26.3/classpath.txt` next to the repository
(or next to the main checkout when this is a git worktree).

run.sh compiles the oracles into a temporary directory and runs
`InventoryOracle` and `LightOracle` twice, each run in a new JVM and a new,
empty working directory. Only when both runs agree byte for byte does it
replace the `*.trace` files in `<root>/inventory/oracle` and
`<root>/light/oracle` (the root defaults to `tests/fixtures`). A full run
takes about a minute.

## Files

- `OracleEnv.java`: loads the vanilla data pack as a dedicated server does
  (`WorldLoader`, default world configuration), builds the server's setup
  packets, and provides the client `Level` (`isClientSide() == true`, the
  received recipes as a `ClientRecipeContainer`) and `LocalPlayerStandIn`, a
  `Player` with the `LocalPlayer` behaviour the inventory needs (game mode,
  drop throttling, creative drops, its own using-item state).
- `InventoryOracle.java`: the `mcinv 1` writer (`Trace`), the client
  handlers and the actions.
- `InventoryScenarios.java`: the inventory, menu, hand-key and game-mode
  scenarios.
- `HashScenarios.java`: the `hash_*` scenarios.
- `LightOracle.java`: the `mclight 1` writer and the light scenarios.

## Inventory traces

Each trace starts with the configuration packets a vanilla server sends:
`update_enabled_features`, the `registry_data` of every synchronized
registry the trace uses (entries without data, the vanilla pack being
known), and, for menu traces, `update_tags` for the item, enchantment and
banner_pattern registries. Menu traces also carry `update_recipes` (the
property sets the furnace, smoker, blast furnace, smithing and brewing slots
test against) as a setup `packet`.

Server lines (`inv`, `open`, `slot`, `cursor`, `data`, `held` and raw
`packet` lines) are built as Mojang packets, encoded and decoded with the
26.3 codec, and applied as `ClientPacketListener` applies them. A screen
opened by `open_screen` is modelled where its code matters: the anvil name
box (`AnvilScreen` sends `rename_item("")` when the first item is put in),
the listeners of the smithing, beacon and lectern screens, and
`AbstractContainerScreen.removed` on close.

Actions follow the client code:

| trace action | Mojang code |
| --- | --- |
| `click` | `MultiPlayerGameMode.handleContainerInput` (copies, `ItemStack.matches`, `Int2ObjectOpenHashMap`, `HashedStack.create` over `RegistryOps(HashOps.CRC32C_INSTANCE)`) |
| `button` | `clickMenuButton` then `container_button_click` (enchantment, stonecutter, loom); the lectern screen only sends |
| `close` | `LocalPlayer.closeContainer` |
| `trade`, `rename`, `beacon`, `slot_state` | `MerchantScreen.postButtonClick`, the anvil name box, `BeaconScreen` confirm (then `closeContainer`), `CrafterScreen` slot toggle |
| `tick` | `MultiPlayerGameMode.tick` (`ensureHasSentCarriedItem`) |
| `hotbar`, `swap_offhand`, `drop` | `Minecraft.handleKeybinds`, `MultiPlayerGameMode.dropItem` |
| `use` | `Minecraft.startUseItem` with nothing targeted: `MultiPlayerGameMode.useItem` for MAIN_HAND, then OFF_HAND, the prediction sequence counting from 1 |
| `release` | the use key released: `releaseUsingItem` while an item is in use, nothing otherwise |
| `pick_block`, `pick_entity` | the pick key packets (no local prediction) |
| `creative` | the creative inventory screen: `inventoryMenu.getSlot(slot).set`, then `handleCreativeModeItemAdd` (every screen path changes the slot locally before sending it); slot -1 `handleCreativeModeItemDrop` |

`respawn_resets_inventory` sends `respawn` packets; the client side follows
`ClientPacketListener.handleRespawn` in the same dimension: a new player with
an empty inventory and a new `InventoryMenu`, while `MultiPlayerGameMode`
keeps the slot it last sent.

After every action and every server line in the steps, the trace states
the open menu, all of its slots, the carried stack, the data slots, the
inventory slots the menu does not show and the selected slot.

The HASH traces carry each value on a stack (two `container_click` packets
with its `HashedStack`) and list `expect_hash` lines: the value in its 777
stream form and `TypedDataComponent.encodeValue` over
`RegistryOps(HashOps.CRC32C_INSTANCE)`. `hash_all_components` stops the
oracle if a non-transient component type has no value in any HASH trace.

## Light traces

A trace's world is an arena of real `LevelChunk`s (chunk columns -4..3 in x
and z, overworld height) under Mojang's `LevelLightEngine`. Every column is
first lit as the server lights a new chunk (`setLightEnabled`,
`retainData(false)`, `propagateLightSources`, then `runLightUpdates`).
`fill` and `set` go through `LevelChunk.setBlockState`; `packet` lines
(`block_update`, `level_chunk_with_light`, `light_update`) are applied as
`ClientPacketListener` applies them, light data through the client's light
update queue; `begin` and `update` are the light part of
`ClientLevel.update` (poll the queue, then `runLightUpdates`). Expectations
are listed only for blocks within x and z -32..31, at least two columns from
the arena edge. Packets come from a second arena that stands for the
server.

## Determinism

The traces are the same on every run with the same jar, JVM and machine.
Several things in Mojang's output follow hash orders and are pinned here:

- The data pack loads on the main thread (no background executor), so the
  identity hash codes of registry holders, and the order of the maps keyed
  by them, repeat from run to run. They depend on what the main thread did
  before, which is why every run starts in a new, empty working directory.
- `update_tags` lists the tags of each registry sorted by tag id, and
  `update_recipes` lists the property sets sorted by key and their items by
  item id (the server takes both from hash-ordered maps and sets).
- The component hashes of a `HashedStack` in `container_click` come from an
  `IdentityHashMap`; the trace sorts them by component type id, and the C
  runner compares them sorted.
- `ItemEnchantments` is an `Object2IntOpenHashMap` keyed by
  identity-hashed holders: the server writes it in its hash-table order,
  and two entries in one bucket of the client's table swap places on every
  decode. Stacks in clientbound packets are therefore given as the client
  re-encodes them, and the oracle stops on any stack that does not decode
  back to the same bytes, so the order the client holds is always the order
  on the wire. Scenarios that need several enchantments on one item take the
  first of a list of candidate sets that passes this check, so on another
  machine or JVM they may pick other enchantments and write them in another
  order.
- `level_chunk_with_light` is encoded, decoded and encoded again, so its
  heightmaps are written in `EnumMap` order.

## Limits

- Only what the client does locally is modelled: results the server
  computes (crafting, stonecutter, smithing and cartography outputs, the
  enchantments of the enchanting table) arrive as `slot` lines.
- The player is not ticked: item cooldowns and use durations do not run
  down between actions.
- `respawn` stays in the trace's dimension and needs no container open
  (closing one would send `container_close`, which a packet line cannot
  carry).
