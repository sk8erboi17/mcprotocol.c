#!/usr/bin/env python3
"""Compare api.o global definitions with the reviewed public API allowlist.

Also refuse an api.o that imports a math-library function: the library is
linked with zlib only, so a call such as fmodf() links on macOS (libSystem
carries libm) and fails on Linux.
"""

from __future__ import annotations

import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parent.parent
ALLOWLIST = ROOT / "tests" / "public_symbols.txt"


def defined_symbols(object_path: Path) -> set[str]:
    nm = shlex.split(os.environ.get("NM", "nm"))
    if not nm:
        raise AssertionError("NM resolves to an empty command")
    output = subprocess.run(
        [*nm, "-g", str(object_path)],
        check=True,
        text=True,
        stdout=subprocess.PIPE,
    ).stdout
    symbols: set[str] = set()
    for line in output.splitlines():
        columns = line.split()
        if len(columns) < 2:
            continue
        symbol_type = columns[-2]
        if len(symbol_type) != 1 or not symbol_type.isupper() or symbol_type == "U":
            continue
        name = columns[-1]
        if name.startswith("_mc"):
            name = name[1:]
        symbols.add(name)
    return symbols


# Every C11 <math.h> function, with its f and l variants where they exist.
MATH_LIBRARY = {
    base + suffix
    for base in (
        "acos", "acosh", "asin", "asinh", "atan", "atan2", "atanh", "cbrt", "ceil",
        "copysign", "cos", "cosh", "erf", "erfc", "exp", "exp2", "expm1", "fabs",
        "fdim", "floor", "fma", "fmax", "fmin", "fmod", "frexp", "hypot", "ilogb",
        "ldexp", "lgamma", "llrint", "llround", "log", "log10", "log1p", "log2",
        "logb", "lrint", "lround", "modf", "nan", "nearbyint", "nextafter",
        "nexttoward", "pow", "remainder", "remquo", "rint", "round", "scalbln",
        "scalbn", "sin", "sinh", "sqrt", "tan", "tanh", "tgamma", "trunc",
    )
    for suffix in ("", "f", "l")
}


def imported_symbols(object_path: Path) -> set[str]:
    nm = shlex.split(os.environ.get("NM", "nm"))
    output = subprocess.run(
        [*nm, "-u", str(object_path)],
        check=True,
        text=True,
        stdout=subprocess.PIPE,
    ).stdout
    symbols: set[str] = set()
    for line in output.splitlines():
        columns = line.split()
        if not columns:
            continue
        name = columns[-1]
        symbols.add(name)
        # Mach-O prefixes C names with one underscore.
        if name.startswith("_"):
            symbols.add(name[1:])
    return symbols


def main() -> None:
    expected = {
        line.strip()
        for line in ALLOWLIST.read_text(encoding="utf-8").splitlines()
        if line.strip() and not line.startswith("#")
    }
    compiler = shlex.split(os.environ.get("CC", "cc"))
    if not compiler:
        raise AssertionError("CC resolves to an empty command")
    with tempfile.TemporaryDirectory(prefix="mcprotocol-exports-") as directory:
        object_path = Path(directory) / "api.o"
        subprocess.run(
            [
                *compiler,
                "-std=c11",
                "-O2",
                "-DNDEBUG",
                "-Wall",
                "-Wextra",
                "-Wpedantic",
                "-Wconversion",
                "-Wshadow",
                "-Werror",
                "-c",
                str(ROOT / "api.c"),
                "-o",
                str(object_path),
            ],
            cwd=ROOT,
            check=True,
        )
        actual = defined_symbols(object_path)
        math_imports = sorted(imported_symbols(object_path) & MATH_LIBRARY)

    unexpected = sorted(actual - expected)
    missing = sorted(expected - actual)
    if unexpected or missing:
        if unexpected:
            print("unexpected global definitions:", *unexpected, sep="\n  ", file=sys.stderr)
        if missing:
            print("allowlisted symbols not defined:", *missing, sep="\n  ", file=sys.stderr)
        raise SystemExit(1)
    if math_imports:
        print(
            "api.o imports math-library functions (the library links zlib only):",
            *math_imports,
            sep="\n  ",
            file=sys.stderr,
        )
        raise SystemExit(1)
    print(f"PASS public export allowlist ({len(expected)} symbols, no math-library imports)")


if __name__ == "__main__":
    main()
