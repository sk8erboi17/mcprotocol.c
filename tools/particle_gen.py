#!/usr/bin/env python3
"""Generate the particle type table of render.m from schema/derived/777-particles.json.

The JSON is written by tools/particle_extractor/extract.py from the decompiled
ParticleTypes of 26.3 (the registry id of a type is its position in the register
calls). This script writes the enum of the ids and the table (name, override
limiter, option kind) between the markers

    /* PK_GENERATED_BEGIN */
    /* PK_GENERATED_END */

inside the PARTICLES region of render.m. With --check it compares instead of
writing and exits 1 when render.m is stale.
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_JSON = ROOT / "schema" / "derived" / "777-particles.json"
DEFAULT_SOURCE = ROOT / "render.m"
BEGIN = "/* PK_GENERATED_BEGIN */"
END = "/* PK_GENERATED_END */"


def fail(message: str) -> None:
    print(f"particle_gen.py: {message}", file=sys.stderr)
    raise SystemExit(1)


def generate(json_path: Path) -> str:
    data = json.loads(json_path.read_text())
    out = [BEGIN]
    out.append("enum {")
    for t in data:
        out.append(f"    PKP_{t['name'].upper()} = {t['id']},")
    out.append(f"    PKP_COUNT = {len(data)}")
    out.append("};")
    out.append("")
    out.append("static const struct { const char *name; uint8_t override_limiter; uint8_t options; } PK_TYPES[PKP_COUNT] = {")
    for t in data:
        out.append(f"    {{\"{t['name']}\", {1 if t['override_limiter'] else 0}, PKO_{t['options'].upper()}}},")
    out.append("};")
    out.append(END)
    return "\n".join(out)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--json", type=Path, default=DEFAULT_JSON)
    parser.add_argument("--source", type=Path, default=DEFAULT_SOURCE)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    text = args.source.read_text()
    begin = text.find(BEGIN)
    end = text.find(END)
    if begin < 0 or end < 0 or end < begin:
        fail(f"{args.source} has no {BEGIN} / {END} markers")
    new = text[:begin] + generate(args.json) + text[end + len(END):]
    if args.check:
        if new != text:
            fail(f"{args.source} is stale; run python3 tools/particle_gen.py")
        print("particle_gen.py: render.m is up to date")
        return
    if new != text:
        args.source.write_text(new)
        print(f"particle_gen.py: wrote {args.source}")
    else:
        print("particle_gen.py: render.m already up to date")


main()
