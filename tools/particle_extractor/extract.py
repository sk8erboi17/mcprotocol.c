#!/usr/bin/env python3
"""Writes schema/derived/777-particles.json from the decompiled ParticleTypes.java of 26.3.

The registry id of a particle type is its position in the register() calls
(BuiltInRegistries.PARTICLE_TYPE is a defaulted registry filled in call order).
Run once against the reference sources (not part of the build):
    python3 tools/particle_extractor/extract.py /path/to/26.3/src
The option kind is the codec class named in the call; SimpleParticleType has none.
"""
import json
import re
import sys
from pathlib import Path

KIND = {
    "BlockParticleOption": "block", "DustParticleOptions": "dust", "DustColorTransitionOptions": "dust_transition",
    "SpellParticleOption": "spell", "ColorParticleOption": "color", "PowerParticleOption": "power",
    "SculkChargeParticleOptions": "sculk_charge", "ShriekParticleOption": "shriek", "ItemParticleOption": "item",
    "VibrationParticleOption": "vibration", "TrailParticleOption": "trail",
    "GeyserParticleOptions": "geyser", "GeyserBaseParticleOptions": "geyser_base",
}


def main():
    src = Path(sys.argv[1]) / "net/minecraft/core/particles/ParticleTypes.java"
    text = src.read_text()
    out = []
    pat = re.compile(r'register\(\s*"([a-z_]+)"\s*,\s*(true|false)\s*(?:,([^;]*?))?\);', re.S)
    for m in pat.finditer(text):
        name, limiter, rest = m.group(1), m.group(2), m.group(3) or ""
        kind = "none"
        for cls, k in KIND.items():
            if cls in rest:
                kind = k
                break
        out.append({"id": len(out), "name": name, "override_limiter": limiter == "true", "options": kind})
    root = Path(__file__).resolve().parent.parent.parent
    (root / "schema/derived/777-particles.json").write_text(json.dumps(out, indent=1) + "\n")
    print(len(out), "particle types")


main()
