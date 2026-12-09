# MEDIUM 26.3 Inventory, Containers, Offhand and Light Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The client side of the 26.3 (protocol 777) inventory and light, bit-for-bit like the vanilla client: player Inventory with offhand and armor, the InventoryMenu and all 25 server menus (dispenser included), clicks with the same local result and the same `container_click` bytes, the hand keys (hotbar, swap offhand, drop, use, pick), and the client light engine.

**Architecture:** A faithful C port of `Inventory`, `AbstractContainerMenu` and every menu/`Slot` subclass, `MultiPlayerGameMode`, the `HashOps` component hashing and `LevelLightEngine`, in new `api.c` slots after the physics `PUBLIC` slot. Item and light data come from a Java extractor run on the 26.3 jar. Correctness is proven by replaying `mcinv 1` / `mclight 1` traces produced by Mojang code run headless (oracle) and by the real client (client recorder).

**Tech Stack:** C11 + zlib (product); Java 25 + the 26.3 classpath and Python 3 (tooling only); Fabric loader 0.20.1 (client recorder only).

**Spec:** `docs/superpowers/specs/2026-12-08-medium-inventory-light-design.md` (Italian). Physics plan: `2026-12-08-medium-physics.md`. Slot owners: `medium-inventory-slot-ownership.md`.

## Global Constraints

- Production code only in `api.c` and `api.h`; non-public symbols `static`; every new public function listed in `tests/public_symbols.txt` (and shadowed in `tests/medium_blockdata_test.c` and `tests/medium_local_player_test.c`, which include and link `api.c`).
- MEDIUM rules apply unchanged: protocol 777 only, Java float/double types and operation order, no libm, FP contraction off, strict Makefile warnings, `make test-amalgamation` green.
- Each C function ported from Mojang carries a one-line comment naming the Mojang `Class.method`. Write the C yourself; never copy decompiled code or Mojang jars into the repository. Reference source: `/Users/giuseppeperrotta/Documents/dev/mcprotocol-ref/26.3/src`; classpath: `$(cat /Users/giuseppeperrotta/Documents/dev/mcprotocol-ref/26.3/classpath.txt)`; server jar: `/Users/giuseppeperrotta/Documents/dev/mcprotocol-ref/26.3/server.jar`.
- This sub-project uses the local server on **port 25568** with its own work directory; another workflow uses 25567 at the same time. Never touch the remote server 45.138.200.200.
- `feat/medium-physics` lives in the main checkout and is worked on concurrently: never edit that checkout, never switch branches there. On `feat/medium-inventory-light` no physics slot is edited (see "Integration with the physics slots").
- Reuse and extend `tools/physics_recorder` for client recordings instead of starting a new recorder.
- Out of scope (proposed sub-project 4): block breaking and placing with prediction (`use_item_on`, destroy progress), attacks and attack cooldown, entity tracking (mount menu slot rules that need the entity are limited to what `mount_screen_open` carries), health and food, the recipe book (`place_recipe`), bundle scroll selection (`bundle_item_selected`), the creative inventory screen (`ItemPickerMenu` tabs; `mc_inventory_creative_set_slot` is the primitive), rendering.

## Review Focus

1. `container_click` bytes: changed slots in `Int2ObjectOpenHashMap` order (including rehash past 12 entries), HashedStack hashes for every component type, carried stack, state id — tests in GAMEMODE and HASH, traces `chest_drag_many_slots` and `hash_*`.
2. Client-side results that change slots during a click (anvil, grindstone, loom, cartography, merchant `updateSellItem`): the changed-slot set must include exactly the slots vanilla changes — traces of MENUS-B.
3. Hostile packets: container ids and slot indices out of range, oversized patches, unknown component ids, malformed tags and recipes: rejected without changing state, never undefined behaviour — tests in INVENTORY.
4. Respawn and login: a new LocalPlayer gets a new Inventory and InventoryMenu, MultiPlayerGameMode survives respawn (carriedIndex) — test in INVENTORY and GAMEMODE.
5. Light: block changes across a chunk border, sections becoming empty or non-empty, columns unloaded with queued light data, `pollLightUpdates` batching — tests in LIGHT.

## Shared contracts

### Public API (INV-SKEL wrote it into `api.h`; later tasks only read it)

The `api.h` sub-section "MEDIUM: inventory, containers, offhand, light" (inside `#if MC_MEDIUM_AVAILABLE`, after the session API) declares:

- `McItemStack` (owned: `item_id`, `count`, `components`/`components_size` = the 777 DataComponentPatch stream bytes, counts included, NULL/0 when empty) and `mc_item_stack_{init,set,copy,clear,is_empty,read,write,max_stack_size,same_item_same_components,matches}`.
- Slot constants (`MC_INVENTORY_*`, `MC_INVENTORY_MENU_*`), `MC_CONTAINER_INPUT_*`, `MC_SLOT_CLICKED_OUTSIDE`, `MC_SWAP_BUTTON_OFFHAND`, `MC_MENU_*` (registry ids 0-24, plus `MC_MENU_INVENTORY` -1, `MC_MENU_HORSE` -2, `MC_MENU_NAUTILUS` -3), `McMenuInfo`.
- `McInventory`: `mc_inventory_create(McLocalPlayer *, McError *)`, `_destroy`, `_apply_packet` (PLAY), `_apply_configuration_packet` (CONFIGURATION), getters `_item`, `_selected_slot`, `_menu`, `_slot`, `_carried`, `_data`.
- Actions, each with `McPacketOutFn out, void *userdata, McError *error`: `_click` (MultiPlayerGameMode.handleContainerInput), `_click_button`, `_close`, `_select_trade`, `_rename_item`, `_set_beacon`, `_set_slot_state`, `_tick` (MultiPlayerGameMode.tick), `_swap_offhand`, `_drop`, `_use_item`, `_release_use_item`, `_pick_block`, `_pick_entity`, `_creative_set_slot`; `_select_hotbar` sends nothing (the next tick does).
- `mc_inventory_component_hash` (the HashOps CRC32C of one component value).
- Light: `mc_world_light(world, x, y, z, &sky, &block)`, `mc_world_light_update(world, error)` (ClientLevel.update light part), `mc_world_set_sky_light(world, has_sky_light, error)`.
- `mc_session_inventory(session)`.

Call order per client tick, as `Minecraft.tick`: `mc_inventory_tick` (gameMode.tick), then the hand keys (`select_hotbar`, `swap_offhand`, `drop`, `use_item`, `release_use_item`, `pick_*`), then `mc_local_player_tick`, then `mc_world_light_update` (the client runs it every frame; once per tick at least). Feed every PLAY packet to both `mc_local_player_apply_packet` and `mc_inventory_apply_packet`.

### `api.c` slots (INV-SKEL created them; each later task edits only its own slot)

After the physics `PUBLIC` slot, in this order, each delimited by `/* ===== MEDIUM <SLOT> BEGIN ===== */` / `END` with a `/* ----- MEDIUM slot boundary: A | B ----- */` line between slots: `INV-PROTOTYPES`, `GENERATED-777-ITEMS`, `GENERATED-777-LIGHT`, `HASH`, `INVENTORY`, `MENUS-A`, `MENUS-B`, `GAMEMODE`, `LIGHT`, `INV-PUBLIC`.

`INV-PROTOTYPES` holds the constants (packet ids with the `MC777_INV_` prefix, `MC777_DC_*` component ids, ContainerInput, player action ordinals, feature bits), the internal structs (`struct McInventory`, `Mc777Menu`, `Mc777MenuSlot`, `Mc777Container`, `Mc777MerchantOffer`, `Mc777Registry`/`Mc777Tag`, `Mc777Cooldown`, `Mc777Ingredient`, `Mc777ItemSet`, `Mc777EnchantmentDef`, `Mc777BlockLight`, `Mc777LightChunkGetter`, opaque `Mc777LightEngine`) and a `static ... MC777_UNUSED` prototype for every cross-slot function, each with a `[KEY SLOT] Mojang.method` comment. Every slot has compiling stubs for its functions; the owner replaces stub bodies without renaming or changing signatures.

Contracts every slot relies on (also written at the top of `INV-PROTOTYPES`):

- **Stacks** own their patch bytes. Copy with `mc777_stack_copy`, release with `mc777_stack_clear`; count <= 0 or item 0 is `ItemStack.EMPTY`.
- **Component equality** is Java `equals` (`mc777_component_equals`), never raw bytes. Server patches are normalized against the Item prototype; local edits go through `mc777_patch_set`/`mc777_patch_remove`, which keep that invariant and `Reference2ObjectArrayMap` insertion order (so locally rebuilt patches, e.g. `bundle_contents`, encode like Java).
- **container_click**: `changedSlots` in `Int2ObjectOpenHashMap` iteration order (`mc777_gm_changed_slot_order`: fastutil `HashCommon.mix` placement, backward table walk, growth at load factor 0.75), only slots where `!ItemStack.matches(before, after)`; HashedPatchMap added entries and removed types in ascending type id (vanilla iterates identity collections, so any order is valid and traces compare them sorted). Transient component types have no codec: vanilla throws, `mc777_component_hash` fails.
- **Synced data starts empty**: tags (`update_tags`, all registries), recipe property sets and stonecutter inputs (`update_recipes`), enabled features (`update_enabled_features`), dynamic registry keys (`registry_data`). Only static registries, Item prototypes and the vanilla known-pack enchantment definitions are generated.
- **Packet sink**: every serverbound packet leaves through `mc777_inv_send` (the action's `out`, else the session sender set with `mc777_inv_set_default_out`). INV-PUBLIC refuses an action with neither (MC_ERROR_INVALID_ARGUMENT); an encoder failure is MC_ERROR_INTERNAL.
- **Equipment view**: every public entry point that may change Inventory items ends with `mc777_inv_sync_equipment`, which writes `player->living.equipment[]` (MAINHAND from the selected hotbar slot, OFFHAND from slot 40, FEET..SADDLE from 36-42) through `mc777_inv_project_stack`, so the physics (elytra, riptide, use speed) sees what the inventory holds. Use-item state goes into `player->local.started_using_item`, `using_item_hand` and `player->living.use_item` as `LocalPlayer.startUsingItem` does.
- **Light engine** belongs to a world (`mc777_light_world`, the `McWorld.light` field set by `mc777_world_init`). Block access goes through `Mc777LightChunkGetter` so LIGHT can be unit-tested without the WORLD slot. `LightEngine.getState` reads an unloaded column as bedrock.

### Integration with the physics slots (INV-INT)

The hooks are declared in the physics PROTOTYPES slot (WORLD, TRAVEL and LOCAL-PLAYER call them and come before INV-PROTOTYPES) and implemented in our slots. INV-INT wired them after `feat/medium-physics` was merged:

- WORLD `mc777_world_init`/`mc777_world_free` call `mc777_light_world_init`/`mc777_light_world_free`; the session recreates the engine with `DimensionType.hasSkyLight` (`has_skylight` in its dimension table, vanilla nether and end without).
- WORLD `mc777_world_chunk_set` (LevelChunk.setBlockState) calls `mc777_light_on_block_changed(world, pos, old_state, new_state, section_was_empty, section_is_empty)`, except for an unchanged state and the early return of air into an empty section.
- WORLD `mc777_world_apply_packet` also passes `level_chunk_with_light` (after the column is replaced), `light_update` and `forget_level_chunk` (before the column is dropped) to `mc777_light_apply_packet`. The light part reads the chunk sections with WORLD's `LevelChunkSection.read` (`mc777_world_read_section`), so it accepts exactly the sections WORLD stores (a global biome container is as wide as the server's biome registry, 7 bits for the 65 vanilla biomes).
- One owner for inventory state: `McLocalPlayer.inventory` is set by `mc_inventory_create` (one per player). The physics LOCAL-PLAYER no longer reads inventory packets or keeps an inventory, a carried index or a riptide registry id; it reads `living.equipment` (written by `mc777_inv_sync_equipment` through `mc777_inv_project_stack`, which now carries every field the physics reads: blocks_attacks, kinetic_weapon, use_can_sprint, riptide strength). `mc_local_player_tick` runs `MultiPlayerGameMode.tick` (`mc777_inv_tick_game_mode`) and the use key (`mc777_inv_tick_use_keys`: the GAMEMODE `startUseItem`/`releaseUsingItem` paths, Minecraft.rightClickDelay included) with the tick's sink; without an inventory the hands are empty. `LocalPlayer.onSyncedDataUpdated` takes the use duration from `mc777_gm_use_duration`.
- One prediction sequence: `McWorld.prediction_sequence` (the ClientLevel's BlockStatePredictionHandler); `mc777_gm_start_predicting` advances it, a session's world restarts it at login and dimension changes.
- LOCAL-PLAYER `McSession` owns an `McInventory` (created after the player with the session sender as default sink, destroyed before it; `mc777_inv_session_inventory` returns it), passes every CONFIGURATION packet (the inventory reads 7/13/14) and every PLAY packet (after `mc777_lp_apply`) to the inventory, and calls `mc777_light_update` after each client tick.
- Player.tick calls `mc777_inv_player_tick` at the `ItemCooldowns.tick` step.
- `make test` gains `test-medium-inventory` and `test-medium-inventory-traces`.

### Trace format `mcinv 1` (`tests/fixtures/inventory/{oracle,client}/<scenario>.trace`, text)

```
mcinv 1
scenario <name>                       # equals the file stem
source oracle|client                  # equals the directory
# setup (before begin), in file order
world <min_y> <height>                # optional, first setup line; default -64 384
player <x:d> <y:d> <z:d> <yaw:f> <pitch:f>   # mc_local_player_reset (standing, on ground)
gamemode <0..3>                       # mc_local_player_set_game_mode
abilities <flags> <fly_speed:f> <walk_speed:f>
block <x> <y> <z> <state_id>          # mc_world_set_block
# setup or steps: clientbound packets (player and inventory both get PLAY packets)
packet <id> <hex|->                   # PLAY clientbound packet
cpacket <id> <hex|->                  # CONFIGURATION clientbound packet (inventory only)
inv <slot> <stack>                    # = set_player_inventory (110)
open <container_id> <menu_type>       # = open_screen (60), empty literal title
slot <container_id> <state_id> <slot> <stack>   # = container_set_slot (20)
cursor <stack>                        # = set_cursor_item (98)
data <container_id> <index> <value>   # = container_set_data (19)
held <slot>                           # = set_held_slot (107)
begin
# actions (steps)
tick                                  # mc_inventory_tick
click <container_id> <slot> <button> <input>
button <container_id> <button>
close
trade <index>
rename <utf8 hex|->
beacon <primary|-1> <secondary|-1>
slot_state <slot> <0|1>
hotbar <0..8>
swap_offhand
drop <0|1>                            # 1 = whole stack (DROP_ALL_ITEMS)
use
release
pick_block <x> <y> <z> <0|1>
pick_entity <entity_id> <0|1>
creative <slot|-1> <stack>
# expectations after an action (steps)
send <id> <hex|->                     # next serverbound packet of the last action, in order
result <0|1>                          # return value of the last action (default 1)
expect_item <inventory_slot> <stack>
expect_slot <container_id> <slot> <stack>
expect_carried <stack>
expect_menu <container_id> <menu_type> <state_id>
expect_selected <slot>
expect_data <index> <value>
expect_hash <component_type> <value hex> <int32>
end
```

`<stack>` is three tokens: `<item_id> <count> <patch hex|->`, the patch in the 777 stream form with its counts; the empty stack is `0 0 -` and an empty patch is `-` (never `0000`). `:d` is 16 lowercase hex digits of the double bits, `:f` 8 of the float bits. Comments start with `#`. Client recordings carry `#@` annotations (see `tools/physics_recorder/README.md`); `#@ prediction-sequence <n>` in the setup is the client level's `BlockStatePredictionHandler.currentSequence()` (the next `use_item`/`use_item_on` carries n + 1): the runner applies it with `mc_world_set_prediction_sequence` right after `mc_world_create` (at most one per trace, before `begin`; the world owns the sequence, so `use`, `use_item_on` and the use key of `mc_local_player_tick` all advance it). Every packet an action sends must be matched, in order, by the `send` lines after it; an action that returns false fails the trace unless `result 0` follows. Stacks compare item, count and patch bytes exactly. `container_click` (id 18) compares with HashedPatchMap entries sorted by type id; everything else byte for byte. `tests/medium_inventory_trace_test.c` is the reference parser (with a self-test of accepted and rejected traces).

### Trace format `mclight 1` (`tests/fixtures/light/{oracle,client}/<scenario>.trace`, text)

```
mclight 1
scenario <name>
source oracle|client
world <min_y> <height> <sky 0|1>      # mc_world_create + mc_world_set_sky_light (all-air arena, lit)
# setup
fill <x0> <y0> <z0> <x1> <y1> <z1> <state_id>   # inclusive box, x fastest, then z, then y
set <x> <y> <z> <state_id>
packet <id> <hex|->                   # PLAY clientbound world packet (chunks, light_update, forget, block updates)
begin                                 # one mc_world_light_update
# steps
set / fill / packet                   # client block changes and packets
update                                # one mc_world_light_update (ClientLevel.update light part)
expect <x> <y> <z> <sky 0-15> <block 0-15>
end
```

The oracle builds the same arena with Mojang's `LevelLightEngine` (all columns of the arena loaded and lit as all-air, then the setup changes through `checkBlock`, then `runLightUpdates`); only positions inside the columns the scenario touches, at least two columns from the arena edge, are listed. Client traces come from `ClientLevel` light reads in the real client after the recorder's frames.

### Scenario catalog (names are fixture file names)

Every scenario has an oracle trace; those marked (c) also have a client recording.

- Inventory and menus: `chest_pickup_place` (c), `chest_right_click_split`, `chest_shift_click` (c), `chest_drag_left` (c), `chest_drag_right`, `chest_drag_many_slots` (13+ changed slots: map rehash), `chest_double_click_collect` (c), `hotbar_number_swap` (c), `offhand_swap_in_menu` (SWAP button 40) (c), `offhand_swap_key` (player_action outside menus) (c), `throw_q` (c), `throw_ctrl_q`, `creative_clone` (c), `armor_shift_equip` (c), `shield_shift_to_offhand` (c), `dispenser_shift_click` (c), `dropper_place`, `hopper_shift`, `shulker_rejects_shulker`, `crafting_table_grid_place` (c), `furnace_shift_fuel_vs_smeltable` (c), `smoker_blast_furnace_filters`, `brewing_stand_slots`, `beacon_payment`, `anvil_place` (c), `enchanting_lapis_and_button` (c), `grindstone`, `stonecutter_button` (c), `loom_slots`, `smithing_template`, `cartography`, `lectern_buttons`, `merchant_select_trade` (c), `max_stack_size_component`, `container_set_data_furnace_progress` (c).
- Menus no catalog block covered at first: `generic_9x2_rows`, `generic_9x4_rows`, `generic_9x5_rows` (oracle), `generic_9x2_injected`, `generic_9x4_injected`, `generic_9x5_injected` (client only: no vanilla block opens these menus, so the recorder injects `open_screen` and `container_set_content` into the real client and the server ignores the clicks), `crafter_slot_state` (oracle), `crafter_slot_toggle` (client: a real crafter, `container_slot_state_changed`, the server's result slot, a redstone trigger).
- Mount menus (the C side tracks the mount entity through `add_entity`, `set_entity_data` and `remove_entities`): oracle `horse_mount_menu` (and a `mount_screen_open` for an entity the level does not hold), `donkey_chest_mount_menu`, `llama_mount_menu`, `nautilus_mount_menu`; client `horse_mount_inventory`, `donkey_chest_mount_inventory`, `nautilus_mount_inventory` (sneak + use on a tamed adult; the recorder writes the mount's `add_entity` and `set_entity_data` into the setup and keeps the mounts' entity packets).
- Hand keys and game mode: `hotbar_select_tick` (set_carried_item on the next tick) (c), `use_item_hand_order` (MAIN_HAND then OFF_HAND) (c), `release_use_item` (c), `drop_key` (c), `pick_block_packet` (c), `creative_set_slot` (c), `respawn_resets_inventory`.
- HASH (oracle only, `expect_hash` lines plus one click carrying the stack), one per component family: `hash_enchantments`, `hash_custom_name`, `hash_lore`, `hash_damage`, `hash_potion_contents`, `hash_fireworks`, `hash_written_book_content`, `hash_banner_patterns`, `hash_dyed_color`, `hash_trim`, `hash_bundle_contents`, `hash_container`, `hash_attribute_modifiers`, and `hash_all_components` with at least one value of every other non-transient 26.3 component: custom_data, max_stack_size, max_damage, unbreakable, use_effects, minimum_attack_charge, damage_type, item_name, item_model, rarity, can_place_on, can_break, custom_model_data, tooltip_display, repair_cost, enchantment_glint_override, intangible_projectile, food, consumable, use_remainder, use_cooldown, damage_resistant, tool, weapon, attack_range, enchantable, equippable, repairable, glider, tooltip_style, death_protection, blocks_attacks, piercing_weapon, kinetic_weapon, attack_animation, interact_animation, block_transformer, villager_food, stored_enchantments, dye, map_id, map_decorations, charged_projectiles, potion_duration_scale, suspicious_stew_effects, writable_book_content, debug_stick_state, entity_data, bucket_entity_data, block_entity_data, instrument, provides_trim_material, ominous_bottle_amplifier, jukebox_playable, provides_banner_patterns, recipes, lodestone_tracker, firework_explosion, profile, note_block_sound, base_color, pot_decorations, block_state, bees, sulfur_cube_content, lock, container_loot, break_sound, compostable, cooking_fuel, brewing_fuel, mob_visibility, every entity variant component (villager/variant through cushion/color, ids 88-116 and 121), provides_pottery_pattern, sign_text_front, sign_text_back, waxed. The transient types (creative_slot_lock, additional_trade_cost, map_post_processing) have no codec and are covered by a HASH unit test instead.
- Light: `torch_place_remove` (c), `glowstone_cluster`, `roof_open_close` (c), `cave_sky_dark`, `water_attenuation`, `leaves_glass`, `slab_stairs_occlusion`, `lava_light`, `cross_chunk_update` (c), `light_update_packet_apply` (c).

---

### Task INV-SKEL: Skeleton and contracts (done)

**Files:** `api.h` (sub-section), `api.c` (`INV-PROTOTYPES` … `INV-PUBLIC` with stubs), `Makefile` (`test-medium-inventory`, `test-medium-inventory-traces`, not yet in `test`), `tests/public_symbols.txt` and the two shadow lists, `tests/medium_inventory_trace_test.c`, `tests/medium_light_trace_test.c`, placeholders `tests/medium_{itemdata,hash,inventory,menus,gamemode,light}_test.c` (they include `api.c` and are not linked with a second copy), `tests/fixtures/{inventory,light}/{oracle,client}/.gitkeep`, this plan and the ownership table.

- [x] Public API, slots, prototypes, stubs, trace runners with self-tests, Makefile targets, docs.
- [x] `make clean all test test-medium test-medium-inventory test-medium-inventory-traces test-exports test-amalgamation test-sanitize` passes (traces: 0 scenarios).

### Task ITEMDATA: item extractor and GENERATED-777-ITEMS

**Files:** `tools/inventory_extractor/` (Java + `run.sh`), `tools/inventory_gen.py`, `schema/derived/777-items.json`, the `GENERATED-777-ITEMS` slot, `tests/medium_itemdata_test.c`.

- [x] **Step 1:** Test first: sampled items (stone, diamond_sword, shield, elytra, potion, written_book, shulker_box, bundle, lapis_lazuli) against values printed by Mojang code: key, prototype bytes of max_stack_size/max_damage/equippable/cooking_fuel/brewing_fuel, required features; component type keys and transient flags; static registry keys (item, block, entity_type, mob_effect, potion, sound_event, attribute, …); vanilla enchantment definitions.
- [x] **Step 2:** Extractor: bootstrap, iterate `BuiltInRegistries.ITEM` (prototype components encoded with each type's 777 stream codec), `DATA_COMPONENT_TYPE`, every static registry a component codec references, the vanilla pack enchantments; generator into the slot; `make generate-check` coverage.
- [x] **Step 3:** `make test-medium-inventory generate-check test-amalgamation`; commit.

### Task LIGHTDATA: light properties and GENERATED-777-LIGHT

**Files:** extractor additions in `tools/inventory_extractor/`, `schema/derived/777-block-light.json`, the `GENERATED-777-LIGHT` slot, light-data cases in `tests/medium_light_test.c` (shared with LIGHT: LIGHTDATA adds a separate `light_data_checks` function; LIGHT owns the rest).

- [x] **Step 1:** Test first: torch, glowstone, water levels, leaves, glass, slabs (top/bottom/double), stairs, lava, snow layers, dirt_path: emission, dampening, flags and face shape ids; `faceShapeOccludes` over sampled pairs — values printed by Mojang code.
- [x] **Step 2:** For each of the 35723 states: `getLightEmission`, `getLightDampening`, `canOcclude`, `useShapeForLightOcclusion`, `propagatesSkylightDown`, `getFaceOcclusionShape(dir)` deduplicated into face shape ids (0 = empty, 1 = block); the full `Shapes.faceShapeOccludes` matrix over the ids, computed by Mojang code.
- [x] **Step 3:** Run the tests; commit.

### Task HASH: patches, component values, HashOps

**Files:** the `HASH` slot, `tests/medium_hash_test.c`.

- [x] **Step 1:** Tests first: patch find/set/remove keep insertion order and prototype normalization; `mc777_component_equals` for map- and set-valued components in different orders; CRC32C HashOps encodings (empty, maps sorted by key hash then value hash, lists, every primitive tag) against hashes printed by Mojang code for each component family; HashedStack bytes; transient types fail.
- [x] **Step 2:** Implement the 777 value codec walk per component type (reuse the LOW component validators where they already cover 777), equality, the HashOps encoder with RegistryOps (holders by key via `mc777_inv_registry_key`, inline holders encoded in full).
- [x] **Step 3:** `make test-medium-inventory`; the `hash_*` traces pass once ORACLE produced them; commit.

### Task INVENTORY: ItemStack, Inventory, McInventory, packets

**Files:** the `INVENTORY` slot, `tests/medium_inventory_test.c`.

- [x] **Step 1:** Tests first: ItemStack operations (split, copyWithCount, isSameItemSameComponents, getMaxStackSize with max_stack_size patches), `Inventory.setItem/removeFromSelected`, every clientbound packet (good and malformed), tags/recipes/registries/features, cooldowns, login/respawn reset, equipment projection.
- [x] **Step 2:** Implement; `ClientPacketListener.handleContainerContent/handleContainerSetSlot/handleContainerSetData/handleOpenScreen/handleHorseScreenOpen/handleContainerClose/handleSetCursorItem/handleSetPlayerInventory/handleSetHeldSlot/handleItemCooldown/handleMerchantOffers/handleUpdateRecipes/handleUpdateTags` and the configuration listener, dispatching to MENUS-A/GAMEMODE through the prototypes.
- [x] **Step 3:** `make test-medium-inventory`; commit.

### Task MENUS-A: AbstractContainerMenu and the storage menus

**Files:** the `MENUS-A` slot, `tests/medium_menus_test.c` (MENUS-A writes `menus_a_*` cases; MENUS-B adds `menus_b_*` cases in separate functions).

- [x] **Step 1:** Tests first: every ContainerInput on a chest (PICKUP left/right, outside, QUICK_MOVE, SWAP 0-8 and 40, CLONE with and without infinite materials, THROW, QUICK_CRAFT all three types, PICKUP_ALL), moveItemStackTo, InventoryMenu armor/offhand rules, dispenser/dropper, hopper, shulker box, crafting grid, crafter slot states, furnace fuel/input/result rules.
- [x] **Step 2:** Implement `AbstractContainerMenu.clicked/doClick`, `Slot` and the A subclasses, constructors and `quickMoveStack` of the A menus, `setItem`/`initializeContents`/`setData`/`setCarried`/`removed`, and the dispatchers to MENUS-B.
- [x] **Step 3:** `make test-medium-inventory`; A-menu traces pass once ORACLE produced them; commit.

### Task MENUS-B: workstation menus

**Files:** the `MENUS-B` slot, the `menus_b_*` cases in `tests/medium_menus_test.c`.

- [x] **Step 1:** Tests first: slot rules and quickMoveStack of anvil, beacon, brewing_stand, cartography_table, enchantment, grindstone, lectern, loom, merchant, smithing, stonecutter; client-side results (AnvilMenu.createResult, GrindstoneMenu.createResult, LoomMenu.setupResultSlot, CartographyTableMenu.setupResultSlot, MerchantContainer.updateSellItem, StonecutterMenu.setupResultSlot); menu buttons; select_trade (tryMoveItems); rename.
- [x] **Step 2:** Implement; anvil and grindstone need the enchantment definitions (ITEMDATA) and tags (INVENTORY).
- [x] **Step 3:** `make test-medium-inventory`; B-menu traces pass; commit.

### Task GAMEMODE: MultiPlayerGameMode, screens, hand keys

**Files:** the `GAMEMODE` slot, `tests/medium_gamemode_test.c`.

- [x] **Step 1:** Tests first: `mc777_gm_changed_slot_order` against orders printed by fastutil for random slot sets (sizes 0-128, so several rehashes); container_click bytes for a pickup, a drag, a shift-click; set_carried_item only on change; drop/swap/release/use packets (player_action ordinals of 26.3); use order MAIN_HAND then OFF_HAND with `ItemStack.use` for the modelled items (food, potions, shields, bows, crossbows, tridents, spyglass, goat horn, buckets without a target are PASS/CONSUME as vanilla; document every item class not modelled); creative set slot (needs infinite materials and enabled features); screen actions.
- [x] **Step 2:** Implement, including `BlockStatePredictionHandler` sequence numbers for use_item.
- [x] **Step 3:** `make test-medium-inventory`; commit.

### Task LIGHT: client light engine

**Files:** the `LIGHT` slot, `tests/medium_light_test.c` (except LIGHTDATA's function).

- [x] **Step 1:** Tests first with a fake `Mc777LightChunkGetter`: torch placement and removal, sky under a roof, occlusion by slabs and stairs, attenuation in water and leaves, a change across a chunk border, section emptiness changes, light data from packets (`queueSectionData`, trust edges), `pollLightUpdates` batching, unloading.
- [x] **Step 2:** Implement `LevelLightEngine`, `BlockLightEngine`, `SkyLightEngine`, `LayerLightSectionStorage`/`BlockLightSectionStorage`/`SkyLightSectionStorage`, `DataLayer`, `ChunkSkyLightSources`, the ClientLevel queue and the packet light parts; the per-world side registry until INV-INT.
- [x] **Step 3:** `make test-medium-inventory`; light traces pass once ORACLE produced them; commit.

### Task ORACLE: headless Mojang traces

**Files:** `tools/inventory_oracle/` (Java + `run.sh` + scenario definitions), `tests/fixtures/inventory/oracle/*.trace`, `tests/fixtures/light/oracle/*.trace`.

- [x] **Step 1:** Build menus with a real `Inventory` on a client-side `Player` (`isClientSide() == true` level, registries from bootstrap plus the vanilla pack), apply the setup through the Mojang packet handlers' menu calls, run the click through `AbstractContainerMenu.clicked` and build `container_click` exactly as `MultiPlayerGameMode.handleContainerInput` (copy, `ItemStack.matches`, `Int2ObjectOpenHashMap`, `HashedStack.create` with `RegistryOps(HashOps.CRC32C_INSTANCE)`), encode with the packet's `STREAM_CODEC`.
- [x] **Step 2:** Light: `LevelLightEngine` over a `LightChunkGetter` of the arena; HASH: `expect_hash` values from `TypedDataComponent.encodeValue`.
- [x] **Step 3:** Determinism self-check (two runs, identical bytes); generate every catalog trace; commit.

### Task CLIENT: real client recordings

**Files:** `tools/physics_recorder/` (extended, not forked), `tools/live/local_server.py` (a work-directory option next to the existing port override; this workflow runs on port 25568), `tests/fixtures/inventory/client/*.trace`, `tests/fixtures/light/client/*.trace`.

- [x] **Step 1:** Recorder: open containers placed through the console, drive slot clicks, keys and screen buttons through the screen code paths, record clientbound packets and every serverbound packet, read light from `ClientLevel` after frames.
- [x] **Step 2:** Record every (c) scenario; commit tools and fixtures.

### Task INV-INT: integration, convergence and live check

**Files:** everything above, the physics hook call sites listed under "Integration with the physics slots", `Makefile` (`test` gains both targets).

- [x] **Step 1:** After `feat/medium-physics` is merged: wire the hooks, give McSession its inventory, move the light engine into `struct McWorld`, reconcile missing prototypes reported by the tasks.
- [x] **Step 2:** All traces pass; fix divergences in the owning slots.
- [x] **Step 3:** Live: a session on the local server (port 25568) opens a chest, a dispenser and a furnace, clicks, swaps offhand, drops and uses items, and the server sends no corrective `container_set_content`/`container_set_slot` (the server resyncs only when the client prediction is wrong); light read back matches the server after block changes. Done by `make live-inventory` (`tools/live/inventory_live.c`): 41/41 client recordings with 0 corrections, 8/8 light checks equal; results in the design doc's "Stato" section.
