#!/usr/bin/env python3
"""Print a physics trace (format v1) with the hex float/double bits decoded.

    tools/physics_oracle/show_trace.py tests/fixtures/physics/o1/walk_flat.trace [first_tick [last_tick]]
"""
import struct
import sys

FLAGS = ["ground", "hcol", "vcol", "minor", "sprint", "crouch", "swim", "fly", "water", "lava", "under", "abil_fly"]
POSES = {0: "standing", 1: "fall_flying", 2: "sleeping", 3: "swimming", 4: "spin_attack", 5: "crouching", 7: "dying"}


def d(text):
    return struct.unpack(">d", bytes.fromhex(text))[0]


def f(text):
    return struct.unpack(">f", bytes.fromhex(text))[0]


def flags(text):
    value = int(text, 16)
    return ",".join(name for bit, name in enumerate(FLAGS) if value & (1 << bit)) or "-"


def main():
    if len(sys.argv) < 2:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    first = int(sys.argv[2]) if len(sys.argv) > 2 else 1
    last = int(sys.argv[3]) if len(sys.argv) > 3 else 1 << 30
    with open(sys.argv[1], encoding="ascii") as trace:
        for raw in trace:
            tokens = raw.split()
            if not tokens:
                continue
            word = tokens[0]
            if word == "start":
                values = [d(t) for t in tokens[1:7]]
                print("start pos=(%.17g, %.17g, %.17g) motion=(%.17g, %.17g, %.17g) yaw=%.9g pitch=%.9g ground=%s"
                      % (*values, f(tokens[7]), f(tokens[8]), tokens[9]))
            elif word in ("border",):
                print("border", " ".join("%.17g" % d(t) for t in tokens[1:]))
            elif word == "attribute":
                print("attribute", tokens[1], "%.17g" % d(tokens[2]))
            elif word == "abilities":
                print("abilities", tokens[1], "fly=%.9g walk=%.9g" % (f(tokens[2]), f(tokens[3])))
            elif word == "tick":
                n = int(tokens[1])
                if first <= n <= last:
                    print("tick %3d xxa=%.9g zza=%.9g jump=%s sprint=%s shift=%s yaw=%.9g pitch=%.9g"
                          % (n, f(tokens[3]), f(tokens[4]), tokens[5], tokens[6], tokens[7], f(tokens[8]), f(tokens[9])))
            elif word == "state":
                n = int(tokens[1])
                if first <= n <= last:
                    pos = [d(t) for t in tokens[2:5]]
                    mot = [d(t) for t in tokens[5:8]]
                    pose = int(tokens[11])
                    print("     pos=(%.10f, %.10f, %.10f) motion=(%.10f, %.10f, %.10f) yaw=%.6g pitch=%.6g fall=%.6g pose=%s %s"
                          % (*pos, *mot, f(tokens[8]), f(tokens[9]), d(tokens[10]), POSES.get(pose, pose), flags(tokens[12])))
            else:
                print(raw.rstrip("\n"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
