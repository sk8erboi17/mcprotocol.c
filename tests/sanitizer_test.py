#!/usr/bin/env python3
"""Build and run the public API tests under the requested sanitizers."""

from __future__ import annotations

import os
from pathlib import Path
import platform
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parent.parent
LINKED_TESTS = (
    "api_test",
    "codec_test",
    "stream_test",
    "typed_packet_test",
    "scoreboard_test",
    "item_component_test",
    "player_projection_test",
    "envelope_test",
    "canonical_test",
    "replay_test",
    "property_test",
    "generated_test",
    "connect_profile_test",
    "medium_travel_test",
    "medium_trace_test",
    "medium_inventory_trace_test",
    "medium_light_trace_test",
    "medium_188_test",
    "medium_188_trace_test",
    "medium_188_piston_test",
    "medium_188_chunk_test",
    "medium_188_player_test",
    "medium_188_session_test",
    "medium_188_entity_test",
    "medium_188_inventory_test",
)
# MEDIUM tests that `#include "api.c"` for its static internals: each is one
# translation unit, so api.c is not linked again.
INTERNAL_TESTS = (
    "medium_188_aim_test",
    "medium_math_test",
    "medium_world_test",
    "medium_move_test",
    "medium_fluid_test",
    "medium_local_player_test",
    "medium_blockdata_test",
    "medium_itemdata_test",
    "medium_hash_test",
    "medium_inventory_test",
    "medium_menus_test",
    "medium_menus_b_test",
    "medium_gamemode_test",
    "medium_light_test",
)
# As in `make test-medium` and `make test-medium-inventory`: a MEDIUM slot
# probe that finds a stub fails.
REQUIRE_SLOTS = {
    "MC_WORLD_REQUIRE_PHYSICS": "1",
    "MC_MOVE_REQUIRE_PHYSICS": "1",
    "MC_TRAVEL_REQUIRE_PHYSICS": "1",
    "MC_FLUID_REQUIRE_PHYSICS": "1",
    "MC_LOCAL_PLAYER_REQUIRE_PHYSICS": "1",
    "MC_MENUS_REQUIRE_INVENTORY": "1",
    "MC_MENUS_B_REQUIRE": "1",
    "MC_INVENTORY_REQUIRE_SLOTS": "1",
    "MC_GAMEMODE_REQUIRE_SLOTS": "1",
    "MC_LIGHT_REQUIRE_DATA": "1",
}
FIXTURES = ROOT / "tests" / "fixtures"
# Trace runner -> (name in its PASS line, fixture root, source directories).
TRACE_RUNNERS = {
    "medium_trace_test": ("physics", FIXTURES / "physics", ("o1", "o2")),
    "medium_inventory_trace_test": (
        "inventory",
        FIXTURES / "inventory",
        ("oracle", "client"),
    ),
    "medium_light_trace_test": ("light", FIXTURES / "light", ("oracle", "client")),
}


def main() -> None:
    sanitizers = os.environ.get("SANITIZERS", "address,undefined")
    compiler = shlex.split(os.environ.get("CC", "cc"))
    if not compiler:
        raise AssertionError("CC resolves to an empty command")
    flags = [
        "-std=c11",
        "-O1",
        "-g",
        "-fno-omit-frame-pointer",
        "-Wall",
        "-Wextra",
        "-Wpedantic",
        "-Wconversion",
        "-Wshadow",
        "-Werror",
        "-UNDEBUG",
        f"-fsanitize={sanitizers}",
        f"-I{ROOT}",
        f"-I{ROOT / 'tests'}",
    ]
    environment = os.environ.copy()
    leak_detection = "0" if platform.system() == "Darwin" else "1"
    environment.setdefault(
        "ASAN_OPTIONS", f"detect_leaks={leak_detection}:halt_on_error=1"
    )
    environment.setdefault("UBSAN_OPTIONS", "halt_on_error=1:print_stacktrace=1")
    environment.update(REQUIRE_SLOTS)
    environment.pop("MC_TRACE_FILTER", None)
    environment.pop("MC_TRACE_DIR", None)
    environment.pop("MC_TRACE_EXPECT", None)
    with tempfile.TemporaryDirectory(prefix="mcprotocol-sanitize-") as directory:
        build = Path(directory)
        for name in (*LINKED_TESTS, *INTERNAL_TESTS):
            executable = build / name
            sources = [str(ROOT / "tests" / f"{name}.c")]
            if name in LINKED_TESTS:
                sources.append(str(ROOT / "api.c"))
            subprocess.run(
                [*compiler, *flags, *sources, "-lz", "-o", str(executable)],
                cwd=ROOT,
                check=True,
            )
            test_environment = environment
            expected = None
            if name in TRACE_RUNNERS:
                kind, trace_root, source_dirs = TRACE_RUNNERS[name]
                traces = sum(
                    1
                    for source in source_dirs
                    for _ in (trace_root / source).glob("*.trace")
                )
                if traces == 0:
                    raise AssertionError(f"{name}: no fixture traces under {trace_root}")
                test_environment = dict(environment)
                test_environment["MC_TRACE_DIR"] = str(trace_root)
                test_environment["MC_TRACE_EXPECT"] = str(traces)
                expected = f"PASS {kind} traces ({traces})"
            run = subprocess.run(
                [str(executable)],
                cwd=ROOT,
                env=test_environment,
                check=True,
                stdout=subprocess.PIPE,
                text=True,
            )
            print(run.stdout, end="", flush=True)
            if name.startswith("medium_") and "SKIP" in run.stdout:
                raise AssertionError(f"{name} skipped checks under the sanitizers")
            # every fixture file must have been replayed
            if expected is not None and expected not in run.stdout:
                raise AssertionError(f"{name}: expected '{expected}'")
    print(f"PASS sanitizer suite ({sanitizers})")


if __name__ == "__main__":
    main()
