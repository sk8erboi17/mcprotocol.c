# MEDIUM inventory and light slot ownership

Companion to `2026-12-08-medium-inventory-light.md`. The inventory and light
code sits in `api.c` after the physics `PUBLIC` slot, split into slots
delimited by `/* ===== MEDIUM <SLOT> BEGIN ===== */` and
`/* ===== MEDIUM <SLOT> END ===== */`. Each task edits only its own slot and
files, so parallel worktrees merge without conflicts, with each other and
with `feat/medium-physics`.

| Slot (api.c order) | Task key | Files the task may edit |
|---|---|---|
| INV-PROTOTYPES | INV-SKEL, INV-INT | `api.c` INV-PROTOTYPES slot, `api.h`, `Makefile`, `tests/public_symbols.txt`, the public-symbol shadow lists in `tests/medium_blockdata_test.c` and `tests/medium_local_player_test.c` |
| GENERATED-777-ITEMS | ITEMDATA | GENERATED-777-ITEMS slot; `tools/inventory_extractor/*`, `tools/inventory_gen.py`, `schema/derived/777-items.json`, `tests/medium_itemdata_test.c` |
| GENERATED-777-LIGHT | LIGHTDATA | GENERATED-777-LIGHT slot; the light part of `tools/inventory_extractor/*` and `tools/inventory_gen.py`, `schema/derived/777-block-light.json`, the `light_data_checks` function of `tests/medium_light_test.c` |
| HASH | HASH | HASH slot, `tests/medium_hash_test.c` |
| INVENTORY | INVENTORY | INVENTORY slot, `tests/medium_inventory_test.c` |
| MENUS-A | MENUS-A | MENUS-A slot, the `menus_a_*` functions of `tests/medium_menus_test.c` |
| MENUS-B | MENUS-B | MENUS-B slot, the `menus_b_*` functions of `tests/medium_menus_test.c` |
| GAMEMODE | GAMEMODE | GAMEMODE slot, `tests/medium_gamemode_test.c` |
| LIGHT | LIGHT | LIGHT slot, `tests/medium_light_test.c` (except `light_data_checks`) |
| INV-PUBLIC | INV-SKEL, INV-INT | INV-PUBLIC slot (see below) |
| (no slot) | ORACLE | `tools/inventory_oracle/*`, `tests/fixtures/inventory/oracle/*.trace`, `tests/fixtures/light/oracle/*.trace` |
| (no slot) | CLIENT | `tools/physics_recorder/*` (extensions only, the physics scenarios keep working), `tools/live/local_server.py` (a work-directory option; port 25568 for this sub-project), `tests/fixtures/inventory/client/*.trace`, `tests/fixtures/light/client/*.trace` |
| all, plus physics hook call sites | INV-INT | everything above, `tests/medium_inventory_trace_test.c`, `tests/medium_light_trace_test.c`, the WORLD and LOCAL-PLAYER call sites listed in the plan |

Rules:

- Only INV-SKEL and INV-INT edit the INV-PROTOTYPES slot, `api.h`,
  `Makefile`, `tests/public_symbols.txt` and the shadow lists. A task that
  needs a cross-slot function, type, field or constant that INV-PROTOTYPES
  lacks keeps it `static` inside its own slot when only it uses it, and
  otherwise reports it as a missing prototype for INV-INT.
- Every cross-slot function is declared in INV-PROTOTYPES with a
  `[KEY SLOT] Mojang.method` comment naming its owner, and has a compiling
  stub in that slot. The owner replaces the stub body; it does not rename the
  function or change its signature.
- INV-PUBLIC holds thin wrappers that validate arguments, install the packet
  sink (`mc777_inv_action_begin`/`mc777_inv_action_end`) and call the
  internal `mc777_*` functions, so the tasks implement the public behaviour
  through their internals. Only INV-INT changes a wrapper.
- No task on this branch edits the physics slots (PROTOTYPES through
  PUBLIC), LOW code, another task's slot or another task's test file. The
  physics call sites are INV-INT's, after `feat/medium-physics` is merged.
- `make test-medium-inventory` runs the six unit tests;
  `make test-medium-inventory-traces` replays the fixtures (`MC_TRACE_FILTER`
  and `MC_TRACE_DIR` work as in the physics runner). INV-INT adds both to
  `make test`.
