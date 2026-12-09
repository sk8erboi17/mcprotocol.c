#!/usr/bin/env python3
"""Temporal stability of the renderer against the real client: frame sequences.

    flicker.py capture [--out DIR] [--only NAME ...] [--no-real] [--no-ours]
                       [--keep-server]
    flicker.py analyze DIR            (see flicker_metrics.py)

Builds a flat world with a field of plants (short_grass, tall_grass, fern, poppy,
dandelion, cornflower, oak_leaves, sweet_berry_bush, wheat in stripes) on a vanilla
26.3 server on port 25601 (own directory), captures the same camera path with the
real client (capture mod op `seq`: every frame is rendered with the pinned view and
read back) and with `build/high --record`, and leaves the PNG sequences in
DIR/<seq>/{vanilla,ours}_NNN.png. Time is day, weather clear, FOV 70, render
distance 8, graphics fancy, HUD hidden. Never uses ports 25565/25575.
"""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import rc  # noqa: E402

rc.PORT = int(os.environ.get("FL_PORT", "25601"))
rc.SERVER_DIR = rc.local_server.WORK / "flicker-server"
assert rc.PORT not in (25565, 25575)

ORIGIN = (800, -60, 8)
SIZE = (960, 540)
PITCH = 8.0
YAW0 = -20.0

# name: dict(count, yaw, pitch, dyaw, dx, dz)
SEQUENCES = {
    "pan02": dict(count=60, yaw=YAW0, pitch=PITCH, dyaw=0.2),
    "pan005": dict(count=60, yaw=YAW0, pitch=PITCH, dyaw=0.05),
    "static": dict(count=20, yaw=0.0, pitch=PITCH, dyaw=0.0),
    "walk": dict(count=60, yaw=0.0, pitch=PITCH, dyaw=0.0, dx=0.0, dz=0.05),
    "walkside": dict(count=60, yaw=-10.0, pitch=PITCH, dyaw=0.0, dx=0.04, dz=0.03),
}

PLANTS = ["short_grass", "tall_grass", "fern", "poppy", "dandelion", "cornflower",
          "oak_leaves[persistent=true]", "sweet_berry_bush[age=3]", "wheat[age=7]"]


def fill(con, x1, y1, z1, x2, y2, z2, block) -> None:
    """fill in slices of at most 30000 blocks (the command limit is 32768)."""
    per_z = (x2 - x1 + 1) * (y2 - y1 + 1)
    step = max(1, 30000 // per_z)
    for za in range(z1, z2 + 1, step):
        con.run(f"fill {x1} {y1} {za} {x2} {y2} {min(z2, za + step - 1)} {block}")


def build_field(con) -> None:
    x, y, z = ORIGIN
    con.run("forceload remove all", check=False)
    con.run(f"forceload add {x - 64} {z - 32} {x + 64} {z + 64}")
    deadline = time.monotonic() + 90
    while "not loaded" in con.run(f"setblock {x} {y - 3} {z} dirt", check=False):
        if time.monotonic() > deadline:
            raise TimeoutError("forced chunks never loaded")
        time.sleep(0.5)
    r = 56
    fill(con, x - r, -62, z - 24, x + r, y - 2, z + 56, "dirt")
    fill(con, x - r, y - 1, z - 24, x + r, y - 1, z + 56, "grass_block")
    fill(con, x - r, y, z - 24, x + r, y + 6, z + 56, "air")
    z1, z2 = z + 3, z + 44
    stripe = 3
    for i, x1 in enumerate(range(x - r, x + r - stripe + 1, stripe)):
        block = PLANTS[i % len(PLANTS)]
        x2 = x1 + stripe - 1
        if block.startswith("tall_grass"):
            con.run(f"fill {x1} {y} {z1} {x2} {y} {z2} tall_grass[half=lower]")
            con.run(f"fill {x1} {y + 1} {z1} {x2} {y + 1} {z2} tall_grass[half=upper]")
        elif block.startswith("wheat"):
            con.run(f"fill {x1} {y - 1} {z1} {x2} {y - 1} {z2} farmland")
            con.run(f"fill {x1} {y} {z1} {x2} {y} {z2} {block}")
        else:
            con.run(f"fill {x1} {y} {z1} {x2} {y} {z2} {block}")
    con.run("kill @e[type=!player]", check=False)
    con.run("time set 6000")
    con.run("weather clear 1000000")
    con.run("gamerule advance_time false", check=False)


def tp_start(con, mod, yaw: float, pitch: float) -> None:
    x, y, z = ORIGIN
    con.run(f"tp {rc.NAME} {x + 0.5} {y} {z + 0.5} {yaw} {pitch}")
    deadline = time.monotonic() + 30
    while time.monotonic() < deadline:
        st = mod.request("ping")
        if abs(st.get("x", 1e9) - (x + 0.5)) < 0.3 and abs(st.get("z", 1e9) - (z + 0.5)) < 0.3:
            return
        time.sleep(0.2)
    raise TimeoutError("player did not arrive")


def capture_vanilla(ctx, names, outdir: Path) -> None:
    mod = rc.ensure_client(ctx)
    con = ctx["con"]
    build_field(con)
    con.run(f"gamemode survival {rc.NAME}")
    time.sleep(2)
    for name in names:
        spec = SEQUENCES[name]
        d = outdir / name
        d.mkdir(parents=True, exist_ok=True)
        for old in d.glob("vanilla_*.png"):
            old.unlink()
        tp_start(con, mod, spec["yaw"], spec["pitch"])
        mod.request("look", yaw=spec["yaw"], pitch=spec["pitch"])
        time.sleep(8)       # chunks, light
        rc.log(f"vanilla sequence {name}")
        reply = mod.request("seq", timeout=300, prefix=str(d / "vanilla_"), count=spec["count"],
                            yaw=spec["yaw"], pitch=spec["pitch"], dyaw=spec.get("dyaw", 0.0),
                            dx=spec.get("dx", 0.0), dz=spec.get("dz", 0.0), hold=3, warm=20,
                            width=SIZE[0], height=SIZE[1])
        rc.log(f"  -> {reply}")
        if reply.get("errors") or "error" in reply:
            raise RuntimeError(f"vanilla sequence {name}: {reply}")
    first = SEQUENCES[names[0]]
    tp_start(con, mod, first["yaw"], first["pitch"])     # the server saves this pose
    time.sleep(1)


def capture_ours(names, outdir: Path) -> None:
    for name in names:
        spec = SEQUENCES[name]
        d = outdir / name
        d.mkdir(parents=True, exist_ok=True)
        for old in d.glob("ours_*.png"):
            old.unlink()
        cmd = [rc.HIGH, "--connect", f"127.0.0.1:{rc.PORT}", "--name", rc.NAME, "--assets", rc.ASSETS,
               "--screenshot", str(d / "ours_last.png"), "--size", f"{SIZE[0]}x{SIZE[1]}",
               "--yaw", str(spec["yaw"]), "--pitch", str(spec["pitch"]), "--no-hud", "--wait", "6",
               "--record", str(d / "ours_"), "--record-step", str(spec.get("dyaw", 0.0)),
               "--record-count", str(spec["count"])]
        if spec.get("dx") or spec.get("dz"):
            cmd += ["--record-walk", f"{spec.get('dx', 0.0)},{spec.get('dz', 0.0)}"]
        rc.log(f"ours sequence {name}")
        res = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
        if res.returncode != 0:
            raise RuntimeError(f"build/high failed: {res.stderr[-400:]}")
        (d / "ours_last.png").unlink(missing_ok=True)


def capture(args) -> int:
    names = args.only or list(SEQUENCES)
    outdir = Path(args.out).resolve()
    outdir.mkdir(parents=True, exist_ok=True)
    server, con = rc.start_server(args.keep_server)
    ctx = {"server": server, "con": con, "size": SIZE, "win": SIZE, "graphics": "fancy",
           "mod": None, "client": None}
    try:
        rc.build()
        if not args.no_real:
            capture_vanilla(ctx, names, outdir)
            rc.leave_real(ctx)
        if not args.no_ours:
            if args.no_real:
                build_field(con)
            capture_ours(names, outdir)
    finally:
        mod = ctx.get("mod")
        if ctx.get("client") is not None:
            try:
                if mod is not None:
                    mod.request("quit", timeout=5)
                ctx["client"].wait(timeout=60)
            except Exception:
                ctx["client"].kill()
        if not args.keep_server:
            server.stop()
    return 0


def main(argv) -> int:
    p = argparse.ArgumentParser()
    sub = p.add_subparsers(dest="action", required=True)
    c = sub.add_parser("capture")
    c.add_argument("--out", default=str(HERE / "out" / "flicker"))
    c.add_argument("--only", nargs="*")
    c.add_argument("--no-real", action="store_true")
    c.add_argument("--no-ours", action="store_true")
    c.add_argument("--keep-server", action="store_true")
    args = p.parse_args(argv)
    return capture(args)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
