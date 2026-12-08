# MEDIUM slot ownership

Companion to `2026-12-08-medium-physics.md`. The MEDIUM section of `api.c` is
split into slots delimited by `/* ===== MEDIUM <SLOT> BEGIN ===== */` and
`/* ===== MEDIUM <SLOT> END ===== */`. Each task edits only its own slot and
files, so parallel worktrees merge without conflicts.

| Slot (api.c order) | Task | Files the task may edit |
|---|---|---|
| PROTOTYPES | 1, 11 | `api.c` PROTOTYPES slot, `api.h`, `Makefile`, `tests/public_symbols.txt` |
| GENERATED-777 | 2 | GENERATED-777 slot; `tools/physics_extractor/*`, `tools/physics_gen.py` or `tools/schema_compiler.py`, `schema/derived/777-block-physics.json`, `tests/medium_blockdata_test.c` |
| (no slot) | 3 | `tools/physics_oracle/*`, `tests/fixtures/physics/o1/*.trace` |
| (no slot) | 4 | `tools/live/local_server.py`, `tools/physics_recorder/*`, `tests/fixtures/physics/o2/*.trace` |
| MATH | 5 | MATH slot, `tests/medium_math_test.c` |
| WORLD | 6 | WORLD slot, `tests/medium_world_test.c` |
| MOVE | 7 | MOVE slot, `tests/medium_move_test.c` |
| TRAVEL | 8 | TRAVEL slot, `tests/medium_travel_test.c` |
| FLUID | 9 | FLUID slot, `tests/medium_fluid_test.c` |
| LOCAL-PLAYER | 10 | LOCAL-PLAYER slot (including `struct McSession`), `tests/medium_local_player_test.c` |
| PUBLIC | 1, 11 | PUBLIC slot (see below) |
| all | 11 | everything above, `tests/medium_trace_test.c` |

Rules:

- Only Task 1 and Task 11 edit the PROTOTYPES slot, `api.h`, `Makefile` and
  `tests/public_symbols.txt`. A task that needs a cross-slot function, type or
  field that PROTOTYPES lacks keeps it `static` inside its own slot when only
  it uses it, and otherwise reports it as a missing prototype for Task 11.
- Every cross-slot function is declared in PROTOTYPES with a
  `[T<n> <SLOT>]` comment naming its owner, and has a compiling stub in that
  slot. The owner replaces the stub body; it does not rename the function or
  change its signature.
- PUBLIC holds thin wrappers that validate arguments and call the internal
  `mc777_*` functions, so Tasks 6, 8 and 10 implement the public behaviour
  through their internals. If a wrapper really must change, Task 6 may edit
  only the `mc_world_*` wrappers and Task 10 only the `mc_local_player_tick`,
  `mc_local_player_apply_packet` and `mc_session_*` wrappers.
- Do not edit LOW code, other slots, or another task's test file.
- `make test-medium` runs every `tests/medium_*_test` placeholder or test;
  `make test-medium-traces` replays the fixtures. Task 11 adds both to
  `make test`.
