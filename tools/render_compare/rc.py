#!/usr/bin/env python3
"""Real 26.3 client vs the Metal renderer (build/high): capture and compare.

    rc.py fetch                       reuse or download the client libraries/assets
    rc.py build                       compile the capture mod into .work/rcap.jar
    rc.py list                        list the scenes
    rc.py run [SCENE ...]             capture both images and compare (default: all)
        --out DIR                     results (default tools/render_compare/out)
        --size WxH                    image size (default 1280x720)
        --graphics fancy|fast         real client graphics preset (default fancy)
        --keep-server / --keep-client leave them running (faster reruns)
        --no-ours / --no-real         only one of the two captures
        --max-mae N --min-ssim X --min-psnr DB   override the scene thresholds
        --amplify K                   difference image gain (default 4)
    rc.py quit                        stop a client left by --keep-client

For every scene the driver starts a vanilla 26.3 server on port 25580
(tools/live/.work/render-compare), launches the real client with the capture
mod (tools/render_compare/mod, window size = image size, FOV 70, render
distance 8, GUI scale auto, view bobbing off), applies the scene through the
server console and the mod, saves the real framebuffer, disconnects the real
client, then runs `build/high --connect 127.0.0.1:25580 --name RcBot` with the
same yaw/pitch: the server restores the player (position, game mode, health,
food, inventory) saved when the real client left, so both images show the same
world state. Needs a desktop session. Nothing from Mojang is committed: the
client is read from ../mcprotocol-ref/26.3 (MC_REF_DIR) and the downloaded
libraries/assets live in the git-ignored .work directories.

Scenes are JSON files (tools/render_compare/scenes/*.json, see README.md).
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
WORK = HERE / ".work"
SCENES = HERE / "scenes"
sys.path.insert(0, str(ROOT / "tools" / "live"))
sys.path.insert(0, str(ROOT / "tools" / "physics_recorder"))
sys.path.insert(0, str(HERE))

import compare  # noqa: E402
import local_server  # noqa: E402
import recorder  # noqa: E402  (fetch/classpath helpers; its WORK is redirected below)

recorder.WORK = WORK

PORT = int(os.environ.get("RC_SERVER_PORT", "25580"))
CONTROL_PORT = int(os.environ.get("RC_CONTROL_PORT", "25603"))
NAME = "RcBot"
SERVER_DIR = local_server.WORK / "render-compare"
FLOOR = -60          # feet level on the flat world (grass block at -61)


def find_assets() -> str:
    """The extracted client assets (git-ignored): this checkout, else the main one."""
    if os.environ.get("RC_ASSETS"):
        return os.environ["RC_ASSETS"]
    common = subprocess.run(["git", "rev-parse", "--git-common-dir"], cwd=ROOT,
                            capture_output=True, text=True).stdout.strip()
    for base in (ROOT, Path(common).resolve().parent if common else ROOT):
        if (base / "assets" / "reports" / "blocks.json").is_file():
            return str(base / "assets")
    return str(ROOT / "assets")


ASSETS = find_assets()
HIGH = os.environ.get("RC_HIGH") or str(ROOT / "build" / "high")
DEFAULT_THRESHOLDS = {"max_mae": 40.0, "min_ssim": 0.2, "min_psnr": None}


def log(message: str) -> None:
    print(f"[rc] {message}", flush=True)


# ---------------------------------------------------------------- setup

def shared_work() -> Path | None:
    """The physics_recorder .work of any checkout of this repository."""
    common = subprocess.run(["git", "rev-parse", "--git-common-dir"], cwd=ROOT,
                            capture_output=True, text=True).stdout.strip()
    candidates = [ROOT / "tools" / "physics_recorder" / ".work"]
    if common:
        candidates.append(Path(common).resolve().parent / "tools"
                          / "physics_recorder" / ".work")
    for c in candidates:
        if (c / "fabric-profile.json").is_file() and (c / "assets").is_dir() \
                and (c / "libs").is_dir():
            return c
    return None


def fetch() -> None:
    recorder.ensure_work()
    if (WORK / "fabric-profile.json").is_file() and (WORK / "assets").exists() \
            and (WORK / "libs").exists():
        log("fetch: already present")
        return
    shared = shared_work()
    if shared is not None:
        for name in ("fabric-profile.json", "assets", "libs"):
            target = WORK / name
            if not target.exists():
                target.symlink_to(shared / name)
        log(f"fetch: linked libraries and assets from {shared}")
        return
    recorder.fetch()


def build() -> Path:
    fetch()
    classes = WORK / "build" / "classes"
    if classes.exists():
        shutil.rmtree(classes)
    classes.mkdir(parents=True)
    sources = sorted(str(p) for p in (HERE / "mod" / "src").rglob("*.java"))
    classpath = os.pathsep.join(str(p) for p in recorder.fabric_classpath()
                                + recorder.game_classpath())
    result = subprocess.run(["javac", "--release", "25", "-nowarn", "-encoding", "UTF-8",
                             "-proc:none", "-cp", classpath, "-d", str(classes), *sources],
                            capture_output=True, text=True)
    if result.returncode != 0:
        raise SystemExit(f"mod build failed:\n{result.stderr[-3000:]}")
    for resource in ("fabric.mod.json", "rcap.mixins.json"):
        shutil.copy(HERE / "mod" / resource, classes / resource)
    jar = WORK / "rcap.jar"
    jar.unlink(missing_ok=True)
    subprocess.run(["jar", "--create", "--file", str(jar), "-C", str(classes), "."],
                   check=True)
    log(f"built {jar}")
    return jar


def options_txt(graphics: str) -> str:
    return f"""version:5023
onboardAccessibility:false
skipMultiplayerWarning:true
joinedFirstServer:true
tutorialStep:none
pauseOnLostFocus:false
renderDistance:8
simulationDistance:8
maxFps:60
enableVsync:false
inactivityFpsLimit:"minimized"
fullscreen:false
guiScale:0
fov:70
bobView:false
graphicsPreset:"{graphics}"
narrator:0
realmsNotifications:false
autoJump:false
toggleCrouch:false
toggleSprint:false
soundCategory_master:0.0
musicToast:"never"
"""


def launch_client(win_w: int, win_h: int, graphics: str) -> subprocess.Popen:
    jar = WORK / "rcap.jar"
    if not jar.is_file():
        build()
    game = WORK / "client"
    mods = game / "mods"
    mods.mkdir(parents=True, exist_ok=True)
    for old in mods.glob("*.jar"):
        old.unlink()
    shutil.copy(jar, mods / "rcap.jar")
    (game / "options.txt").write_text(options_txt(graphics))
    natives = WORK / "natives"
    for sub in ("java", "jna", "lwjgl", "netty"):
        (natives / sub).mkdir(parents=True, exist_ok=True)
    version = json.loads((recorder.ref_dir() / "26.3.json").read_text())
    classpath = os.pathsep.join(str(p) for p in recorder.fabric_classpath()
                                + recorder.game_classpath())
    uuid = local_server.offline_uuid(NAME).replace("-", "")
    command = [
        "java", "-XstartOnFirstThread", "-Xms1G", "-Xmx3G",
        "-XX:+UnlockDiagnosticVMOptions", "-XX:-UseBASE64Intrinsics",
        "--enable-native-access=ALL-UNNAMED",
        "--add-exports", "java.base/jdk.internal.misc=ALL-UNNAMED",
        f"-Djava.library.path={natives / 'java'}",
        f"-Djna.tmpdir={natives / 'jna'}",
        f"-Dorg.lwjgl.system.SharedLibraryExtractPath={natives / 'lwjgl'}",
        f"-Dio.netty.native.workdir={natives / 'netty'}",
        "-Dminecraft.launcher.brand=rcap", "-Dminecraft.launcher.version=1",
        "-DFabricMcEmu= net.minecraft.client.main.Main ",
        f"-Drcap.port={CONTROL_PORT}",
        "-cp", classpath, "net.fabricmc.loader.impl.launch.knot.KnotClient",
        "--username", NAME, "--version", recorder.MC_VERSION,
        "--gameDir", str(game), "--assetsDir", str(WORK / "assets"),
        "--assetIndex", version["assetIndex"]["id"], "--uuid", uuid,
        "--accessToken", "0", "--clientId", "0", "--xuid", "0",
        "--versionType", "release", "--width", str(win_w), "--height", str(win_h),
        "--quickPlayMultiplayer", f"127.0.0.1:{PORT}",
    ]
    logfile = open(WORK / "client.log", "ab")
    log(f"launching the 26.3 client, window {win_w}x{win_h} (a window will open)")
    return subprocess.Popen(command, cwd=game, stdout=logfile,
                            stderr=subprocess.STDOUT, start_new_session=True)


# ---------------------------------------------------------------- scenes

def load_scenes(names: list[str]) -> list[dict]:
    scenes = []
    for path in sorted(SCENES.glob("*.json")):
        scene = json.loads(path.read_text())
        scene.setdefault("name", path.stem)
        scenes.append(scene)
    for path in sorted(SCENES.glob("*.py")):
        scope: dict = {}
        exec(compile(path.read_text(), str(path), "exec"), scope)
        scene = dict(scope["SCENE"])
        scene.setdefault("name", path.stem)
        scenes.append(scene)
    if names:
        by_name = {s["name"]: s for s in scenes}
        missing = [n for n in names if n not in by_name]
        if missing:
            raise SystemExit(f"unknown scene(s): {' '.join(missing)}; try `rc.py list`")
        scenes = [by_name[n] for n in names]
    return scenes


def origin_of(scene: dict, index: int) -> tuple[int, int, int]:
    return 600 * (index + 1), scene.get("floor", FLOOR), 8


def expand(command: str, origin: tuple[int, int, int]) -> str:
    def sub(match: re.Match) -> str:
        axis, off = match.group(1), match.group(2)
        base = origin["xyz".index(axis)]
        return str(base + (int(off.replace(" ", "")) if off else 0))
    return re.sub(r"\{([xyz])\s*([+-]\s*\d+)?\}", sub, command)


# ---------------------------------------------------------------- server

class Console:
    """Console commands without chat markers (a `say` would show in the real HUD)."""

    def __init__(self, server: local_server.LocalServer) -> None:
        self.server = server
        self.counter = 0

    def run(self, command: str, check: bool = True, timeout: float = 30.0) -> str:
        self.counter += 1
        mark = f"rcm{os.getpid()}x{self.counter}"
        offset = self.server.log_size()
        self.server.write_console(command)
        self.server.write_console(f"scoreboard objectives add {mark} dummy")
        match = self.server.wait_for(rf"Created new objective \[{mark}\]", offset, timeout)
        text = self.server.read_log(offset)[:match.start()]
        text = text[:text.rfind("\n") + 1] if "\n" in text else ""
        if check:
            for error in local_server.LocalServer.COMMAND_ERRORS + ("out of this world",):
                if any(error in line for line in text.splitlines()):
                    raise local_server.ServerError(f"{command!r}: {text.strip()}")
        return text

    def query_int(self, command: str, pattern: str) -> int | None:
        match = re.search(pattern, self.run(command, check=False))
        return int(float(match.group(1))) if match else None


def start_server(keep: bool) -> tuple[local_server.LocalServer, Console]:
    local_server.TEST_NAMES = tuple(local_server.TEST_NAMES) + (NAME,)
    server = local_server.LocalServer(directory=SERVER_DIR, port=PORT)
    if not (keep and server.running()):
        log(f"starting a fresh vanilla server on port {PORT} ({SERVER_DIR})")
        server.start(fresh=True)
    con = Console(server)
    for rule, value in (("send_command_feedback", "false"),
                        ("natural_health_regeneration", "false"),
                        ("show_death_messages", "false")):
        con.run(f"gamerule {rule} {value}", check=False)
    return server, con


def wait_player_gone(server: local_server.LocalServer, offset: int) -> None:
    server.wait_for(rf"{NAME} left the game", offset, 30.0)


def prepare_world(con: Console, scene: dict, origin: tuple[int, int, int]) -> None:
    x, y, z = origin
    r = 15
    con.run("forceload remove all", check=False)
    con.run(f"forceload add {x - 32} {z - 32} {x + 32} {z + 32}")
    deadline = time.monotonic() + 60
    while "not loaded" in con.run(f"setblock {x} {y - 3} {z} dirt", check=False):
        if time.monotonic() > deadline:
            raise TimeoutError("forced chunks never loaded")
        time.sleep(0.5)
    con.run(f"fill {x - r} -62 {z - r} {x + r} {y - 2} {z + r} dirt")
    con.run(f"fill {x - r} {y - 1} {z - r} {x + r} {y - 1} {z + r} grass_block")
    con.run(f"fill {x - r} {y} {z - r} {x + r} {y + 12} {z + r} air")
    con.run(f"kill @e[type=!player,x={x},y={y},z={z},distance=..64]", check=False)
    con.run(f"difficulty {scene.get('difficulty', 'peaceful')}")
    con.run(f"time set {scene.get('time', 6000)}")
    con.run(f"weather {scene.get('weather', 'clear')} 1000000")
    for command in scene.get("setup", []):
        con.run(expand(command, origin))


def prepare_player(con: Console, scene: dict, origin: tuple[int, int, int]) -> None:
    p = scene.get("player", {})
    x, y, z = origin
    dx, dy, dz = p.get("pos", [0, 0, 0])
    con.run(f"gamemode survival {NAME}")
    con.run(f"clear {NAME}", check=False)
    con.run(f"effect clear {NAME}", check=False)
    con.run(f"xp set {NAME} 0 levels", check=False)
    con.run(f"xp set {NAME} 0 points", check=False)
    con.run(f"attribute {NAME} minecraft:max_health base set 20", check=False)
    con.run(f"effect give {NAME} minecraft:instant_health 1 10 true", check=False)
    con.run(f"effect give {NAME} minecraft:saturation 1 10 true", check=False)
    con.run(f"tp {NAME} {x + dx + 0.5} {y + dy} {z + dz + 0.5} "
            f"{p.get('yaw', 0)} {p.get('pitch', 0)}")
    for slot, item in scene.get("items", {}).items():
        con.run(f"item replace entity {NAME} {slot} with minecraft:{item}")
    if p.get("xp_level"):
        con.run(f"xp set {NAME} {p['xp_level']} levels")
    if p.get("gamemode", "survival") != "survival":
        con.run(f"gamemode {p['gamemode']} {NAME}")
    for command in scene.get("commands", []):
        con.run(expand(command, origin).replace("@bot", NAME))
    if "health" in p and p["health"] < 20:
        con.run(f"damage {NAME} {20 - p['health']} minecraft:generic", check=False)
    if "food" in p and p["food"] < 20:
        lower_food(con, int(p["food"]))


def lower_food(con: Console, target: int) -> None:
    con.run(f"effect give {NAME} minecraft:hunger 600 80 true")
    deadline = time.monotonic() + 40
    while time.monotonic() < deadline:
        food = con.query_int(f"data get entity {NAME} foodLevel", r"(-?\d+(?:\.\d+)?)\s*$")
        if food is not None and food <= target:
            break
        time.sleep(0.05)
    con.run(f"effect clear {NAME} minecraft:hunger")
    con.run(f"effect give {NAME} minecraft:saturation 1 0 true", check=False)   # no-op safety


# ---------------------------------------------------------------- real client

wait_port_closed = recorder.wait_port_closed


def ensure_client(ctx: dict) -> "recorder.ModClient":
    """Starts the client when needed; waits for the control socket and the world."""
    if ctx.get("mod") is None:
        try:
            ctx["mod"] = recorder.ModClient(port=CONTROL_PORT, timeout=2.0)
            log("reusing the running client")
        except OSError:
            w, h = ctx["win"]
            ctx["client"] = launch_client(w, h, ctx["graphics"])
            ctx["mod"] = recorder.ModClient(port=CONTROL_PORT, timeout=300.0)
    mod = ctx["mod"]
    status = mod.request("ping")
    if not status.get("inGame"):
        if status.get("screen") in ("TitleScreen", "JoinMultiplayerScreen"):
            mod.request("connect", host="127.0.0.1", port=PORT)
    deadline = time.monotonic() + 240
    while True:
        status = mod.request("ping")
        if status.get("inGame") and status.get("loaded"):
            break
        if time.monotonic() > deadline:
            raise TimeoutError(f"client never joined: {status}")
        time.sleep(0.5)
    size = ctx["size"]
    if (status["fbWidth"], status["fbHeight"]) != size and not ctx.get("resized"):
        fw, fh = status["fbWidth"], status["fbHeight"]
        log(f"framebuffer is {fw}x{fh}, wanted {size[0]}x{size[1]}")
        # the window is sized in points and a Retina display doubles it: relaunch
        # once with the window that gives a 1:1 framebuffer (GUI scale then
        # matches the renderer); the mod downscales by an integer factor if the
        # window manager still does not give the exact size
        scale = fw / ctx["win"][0]
        ctx["win"] = (round(size[0] / scale), round(size[1] / scale))
        ctx["resized"] = True
        log(f"content scale {scale:g}: relaunching with window {ctx['win']}")
        mod.request("quit", timeout=5)
        if ctx.get("client") is not None:
            ctx["client"].wait(timeout=60)
        else:
            wait_port_closed(CONTROL_PORT)
        ctx["mod"] = None
        return ensure_client(ctx)
    return mod


def capture_real(ctx: dict, scene: dict, origin: tuple[int, int, int],
                 out: Path) -> dict:
    mod = ensure_client(ctx)
    con: Console = ctx["con"]
    p = scene.get("player", {})
    prepare_world(con, scene, origin)
    prepare_player(con, scene, origin)
    x, y, z = origin
    dx, dy, dz = p.get("pos", [0, 0, 0])
    deadline = time.monotonic() + 60
    while True:
        status = mod.request("ping")
        if abs(status.get("x", 1e9) - (x + dx + 0.5)) < 1 and abs(status.get("z", 1e9) - (z + dz + 0.5)) < 1:
            break
        if time.monotonic() > deadline:
            raise TimeoutError(f"player did not reach the scene: {status}")
        time.sleep(0.2)
    mod.request("look", yaw=p.get("yaw", 0), pitch=p.get("pitch", 0))
    time.sleep(scene.get("settle_s", 5))        # chunks, light updates, entities
    screen = scene.get("screen")
    if screen == "inventory":
        mod.request("inventory")
    elif screen == "chest":
        bx, by, bz = scene["chest"]
        mod.request("use_block", x=x + bx, y=y + by, z=z + bz)
        time.sleep(1.0)
    if "break" in scene:
        b = scene["break"]
        mod.request("break", x=x + b["pos"][0], y=y + b["pos"][1], z=z + b["pos"][2],
                    face=b.get("face", "up"))
        time.sleep(b.get("ticks", 20) / 20.0)
    after = scene.get("wait_ticks", 0)
    if scene.get("swing"):
        mod.request("swing")
        after = scene["swing"].get("after_ticks", 2)
    reply = mod.request("shot", timeout=90, path=str(out), after_ticks=after,
                        width=ctx["size"][0], height=ctx["size"][1])
    if "error" in reply:
        raise RuntimeError(reply["error"])
    status = mod.request("ping")
    mod.request("stopbreak")
    mod.request("close")
    state = {"real_status": {k: status[k] for k in ("x", "y", "z", "yaw", "pitch", "health",
                                                      "guiScale", "fov", "renderDistance",
                                                      "fbWidth", "fbHeight") if k in status},
             "shot": reply}
    return state


def leave_real(ctx: dict) -> None:
    mod = ctx["mod"]
    offset = ctx["server"].log_size()
    mod.request("disconnect")
    wait_player_gone(ctx["server"], offset)
    time.sleep(1.0)


# ---------------------------------------------------------------- ours

def capture_ours(scene: dict, out: Path, size: tuple[int, int]) -> dict:
    p = scene.get("player", {})
    command = [HIGH, "--connect", f"127.0.0.1:{PORT}", "--name", NAME, "--assets", ASSETS,
               "--screenshot", str(out), "--frames", str(scene.get("ours_frames", 3)),
               "--size", f"{size[0]}x{size[1]}", "--yaw", str(p.get("yaw", 0)),
               "--pitch", str(p.get("pitch", 0))]
    if scene.get("ours_hold"):
        command += ["--hold", scene["ours_hold"]]
    started = time.monotonic()
    result = subprocess.run(command, capture_output=True, text=True, timeout=240)
    info = {"seconds": round(time.monotonic() - started, 1), "returncode": result.returncode,
            "stderr_tail": result.stderr.strip().splitlines()[-3:]}
    if result.returncode != 0 or not out.is_file():
        raise RuntimeError(f"build/high failed ({result.returncode}): "
                           f"{' | '.join(info['stderr_tail'])}")
    return info


# ---------------------------------------------------------------- run

def print_table(rows: list[dict]) -> None:
    header = f"{'scene':26s} {'result':8s} {'mae':>7s} {'psnr':>6s} {'ssim':>6s}   world mae/ssim   hand mae/ssim    hud mae/ssim"
    print(header)
    print("-" * len(header))
    for r in rows:
        if "error" in r:
            print(f"{r['name']:26s} {'FAILED':8s} {r['error'][:90]}")
            continue
        g = r["regions"]
        print(f"{r['name']:26s} {'ok' if not r['failed'] else 'THRESH':8s} {r['mae']:7.2f} "
              f"{r['psnr']:6.2f} {r['ssim']:6.3f}   "
              f"{g['world']['mae']:6.2f}/{g['world']['ssim']:5.3f}   "
              f"{g['hand']['mae']:6.2f}/{g['hand']['ssim']:5.3f}   "
              f"{g['hud']['mae']:6.2f}/{g['hud']['ssim']:5.3f}")


def run(args: argparse.Namespace) -> int:
    scenes = load_scenes(args.names)
    size = tuple(int(v) for v in args.size.split("x"))
    out_dir = Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)
    ours_ok = Path(HIGH).is_file() or args.no_ours
    if not ours_ok:
        raise SystemExit(f"{HIGH} not found: run `make high` first")
    server, con = start_server(args.keep_server)
    build()
    ctx = {"server": server, "con": con, "size": size, "win": size,
           "graphics": args.graphics, "mod": None, "client": None}
    rows = []
    try:
        for index, scene in enumerate(scenes):
            name = scene["name"]
            origin = origin_of(scene, index)
            log(f"scene {name}: origin {origin}")
            row: dict = {"name": name}
            vanilla = out_dir / f"{name}.vanilla.png"
            ours = out_dir / f"{name}.ours.png"
            try:
                if not args.no_real:
                    row["real"] = capture_real(ctx, scene, origin, vanilla)
                    leave_real(ctx)
                if not args.no_ours:
                    if args.no_real:
                        prepare_world(con, scene, origin)
                    row["ours_run"] = capture_ours(scene, ours, size)
                if vanilla.is_file() and ours.is_file():
                    thresholds = dict(DEFAULT_THRESHOLDS)
                    thresholds.update(scene.get("thresholds", {}))
                    for key, value in (("max_mae", args.max_mae), ("min_ssim", args.min_ssim),
                                       ("min_psnr", args.min_psnr)):
                        if value is not None:
                            thresholds[key] = value
                    report = compare.compare_files(vanilla, ours, out_dir, name,
                                                   thresholds, args.amplify)
                    report["description"] = scene.get("description", "")
                    row.update(report)
                    (out_dir / f"{name}.json").write_text(json.dumps(row, indent=2, default=str) + "\n")
            except (RuntimeError, TimeoutError, ValueError, OSError,
                    local_server.ServerError, subprocess.TimeoutExpired) as error:
                log(f"FAILED {name}: {error}")
                row["error"] = str(error)
                (out_dir / f"{name}.json").write_text(json.dumps(row, indent=2, default=str) + "\n")
            rows.append(row)
    finally:
        mod = ctx.get("mod")
        if not args.keep_client and ctx.get("client") is not None:
            try:
                if mod is not None:
                    mod.request("quit", timeout=5)
                ctx["client"].wait(timeout=60)
            except Exception:
                ctx["client"].kill()
        if not args.keep_server:
            server.stop()
    print_table([r for r in rows])
    (out_dir / "summary.json").write_text(json.dumps(rows, indent=2, default=str) + "\n")
    bad = [r for r in rows if "error" in r or r.get("failed")]
    return 1 if bad else 0


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = parser.add_subparsers(dest="action", required=True)
    sub.add_parser("fetch")
    sub.add_parser("build")
    sub.add_parser("list")
    sub.add_parser("quit")
    r = sub.add_parser("run")
    r.add_argument("names", nargs="*")
    r.add_argument("--out", default=str(HERE / "out"))
    r.add_argument("--size", default="1280x720")
    r.add_argument("--graphics", default="fancy", choices=("fast", "fancy"))
    r.add_argument("--keep-server", action="store_true")
    r.add_argument("--keep-client", action="store_true")
    r.add_argument("--no-ours", action="store_true")
    r.add_argument("--no-real", action="store_true")
    r.add_argument("--max-mae", type=float)
    r.add_argument("--min-ssim", type=float)
    r.add_argument("--min-psnr", type=float)
    r.add_argument("--amplify", type=int, default=4)
    args = parser.parse_args(argv)
    if args.action == "fetch":
        fetch()
    elif args.action == "build":
        build()
    elif args.action == "list":
        for scene in load_scenes([]):
            print(f"{scene['name']:26s} {scene.get('description', '')}")
    elif args.action == "quit":
        try:
            recorder.ModClient(port=CONTROL_PORT, timeout=2.0).request("quit", timeout=5)
            log("client asked to quit")
        except OSError:
            log("no client running")
    else:
        return run(args)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
