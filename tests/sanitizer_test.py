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
    "player_projection_test",
    "envelope_test",
    "canonical_test",
    "replay_test",
    "property_test",
    "generated_test",
    "connect_profile_test",
    "medium_travel_test",
    "medium_trace_test",
)
# MEDIUM tests that `#include "api.c"` for its static internals: each is one
# translation unit, so api.c is not linked again.
INTERNAL_TESTS = (
    "medium_math_test",
    "medium_world_test",
    "medium_move_test",
    "medium_fluid_test",
    "medium_local_player_test",
    "medium_blockdata_test",
)
# As in `make test-medium`: a MEDIUM slot probe that finds a stub fails.
REQUIRE_PHYSICS = {
    "MC_WORLD_REQUIRE_PHYSICS": "1",
    "MC_MOVE_REQUIRE_PHYSICS": "1",
    "MC_TRAVEL_REQUIRE_PHYSICS": "1",
    "MC_FLUID_REQUIRE_PHYSICS": "1",
    "MC_LOCAL_PLAYER_REQUIRE_PHYSICS": "1",
}
TRACE_ROOT = ROOT / "tests" / "fixtures" / "physics"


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
    environment.update(REQUIRE_PHYSICS)
    environment["MC_TRACE_DIR"] = str(TRACE_ROOT)
    environment.pop("MC_TRACE_FILTER", None)
    traces = sum(
        1 for source in ("o1", "o2") for _ in (TRACE_ROOT / source).glob("*.trace")
    )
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
            run = subprocess.run(
                [str(executable)],
                cwd=ROOT,
                env=environment,
                check=True,
                stdout=subprocess.PIPE,
                text=True,
            )
            print(run.stdout, end="", flush=True)
            if name.startswith("medium_") and "SKIP" in run.stdout:
                raise AssertionError(f"{name} skipped checks under the sanitizers")
            if name == "medium_trace_test":
                expected = f"PASS physics traces ({traces})"
                if expected not in run.stdout:
                    raise AssertionError(f"{name}: expected '{expected}'")
    print(f"PASS sanitizer suite ({sanitizers})")


if __name__ == "__main__":
    main()
