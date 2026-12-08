#!/usr/bin/env python3
"""O2 physics recorder driver: real 26.3 client + Fabric mod + local server.

    recorder.py fetch                 download Fabric loader 0.20.1 and its
                                      libraries, the 26.3 asset index and its
                                      non-sound objects (all sha1-checked)
                                      into .work/
    recorder.py build                 compile the mod into .work/physrec.jar
    recorder.py list                  list the scenarios
    recorder.py record [NAME ...]     record scenarios (default: all) into
                                      tests/fixtures/physics/o2/<name>.trace
        --keep-server                 reuse a running local server, leave it up
        --keep-client                 leave the client running afterwards
        --out DIR                     write traces elsewhere
    recorder.py quit                  stop a client left by --keep-client

record starts tools/live/local_server.py (fresh flat world), launches the
real client (it opens a window; real mouse/keyboard input is ignored and the
cursor is never grabbed) logged in offline as PhysBot1 with
--quickPlayMultiplayer, then for each scenario builds the arena through the
server console and asks the mod to record. Nothing outside
tools/physics_recorder/.work and tools/live/.work is written, except the
traces.

The Mojang client jar and libraries come from ../mcprotocol-ref/26.3
(classpath.txt, 26.3.json); override with MC_REF_DIR.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import socket
import struct
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
WORK = HERE / ".work"
sys.path.insert(0, str(ROOT / "tools" / "live"))
sys.path.insert(0, str(HERE))

import local_server  # noqa: E402
import scenarios as scenario_defs  # noqa: E402

MC_VERSION = "26.3"
LOADER_VERSION = "0.20.1"
PROFILE_URL = (f"https://meta.fabricmc.net/v2/versions/loader/{MC_VERSION}/"
               f"{LOADER_VERSION}/profile/json")
MAVEN = "https://maven.fabricmc.net/"
USERNAME = "PhysBot1"
CONTROL_PORT = int(os.environ.get("PHYSREC_PORT", "25599"))
FIXTURES = ROOT / "tests" / "fixtures" / "physics" / "o2"


def ref_dir() -> Path:
    env = os.environ.get("MC_REF_DIR")
    return Path(env) if env else local_server.find_reference("26.3")


def log(message: str) -> None:
    print(f"[recorder] {message}", flush=True)


def ensure_work() -> None:
    WORK.mkdir(parents=True, exist_ok=True)
    ignore = WORK / ".gitignore"
    if not ignore.exists():
        ignore.write_text("*\n")


# ---------------------------------------------------------------- fetch

def download(url: str, path: Path, sha1: str | None) -> None:
    if path.is_file() and sha1 is not None:
        if hashlib.sha1(path.read_bytes()).hexdigest() == sha1:
            return
    path.parent.mkdir(parents=True, exist_ok=True)
    with urllib.request.urlopen(url, timeout=60) as response:
        data = response.read()
    if sha1 is not None and hashlib.sha1(data).hexdigest() != sha1:
        raise RuntimeError(f"sha1 mismatch for {url}")
    path.write_bytes(data)


def maven_path(name: str) -> str:
    group, artifact, version = name.split(":")
    return (f"{group.replace('.', '/')}/{artifact}/{version}/"
            f"{artifact}-{version}.jar")


def fetch() -> None:
    ensure_work()
    with urllib.request.urlopen(PROFILE_URL, timeout=60) as response:
        profile = json.loads(response.read())
    (WORK / "fabric-profile.json").write_text(json.dumps(profile, indent=1))
    for library in profile["libraries"]:
        relative = maven_path(library["name"])
        base = library.get("url", MAVEN)
        sha1 = library.get("sha1")
        if sha1 is None:
            with urllib.request.urlopen(base + relative + ".sha1",
                                        timeout=60) as response:
                sha1 = response.read().decode().split()[0]
        download(base + relative, WORK / "libs" / relative, sha1)
        log(f"library {library['name']} ok")
    version = json.loads((ref_dir() / "26.3.json").read_text())
    index = version["assetIndex"]
    index_path = WORK / "assets" / "indexes" / f"{index['id']}.json"
    download(index["url"], index_path, index["sha1"])
    # The client needs the non-sound objects (panorama, icons, fonts, lang,
    # sounds.json) to start; sound files are left out (master volume is 0).
    objects = json.loads(index_path.read_text())["objects"]
    wanted = {name: entry for name, entry in objects.items()
              if not name.endswith(".ogg")}
    for name, entry in sorted(wanted.items()):
        digest = entry["hash"]
        download(f"https://resources.download.minecraft.net/{digest[:2]}/{digest}",
                 WORK / "assets" / "objects" / digest[:2] / digest, digest)
    log(f"asset index {index['id']} ok, {len(wanted)} non-sound objects ok")


def fabric_classpath() -> list[Path]:
    profile = json.loads((WORK / "fabric-profile.json").read_text())
    return [WORK / "libs" / maven_path(library["name"])
            for library in profile["libraries"]]


def game_classpath() -> list[Path]:
    text = (ref_dir() / "classpath.txt").read_text().strip()
    return [Path(entry) for entry in text.split(os.pathsep) if entry]


# ---------------------------------------------------------------- build

def build() -> Path:
    ensure_work()
    if not (WORK / "fabric-profile.json").is_file():
        fetch()
    classes = WORK / "build" / "classes"
    if classes.exists():
        shutil.rmtree(classes)
    classes.mkdir(parents=True)
    sources = sorted(str(p) for p in (HERE / "mod" / "src").rglob("*.java"))
    classpath = os.pathsep.join(str(p) for p in fabric_classpath()
                                + game_classpath())
    subprocess.run(["javac", "--release", "25", "-nowarn", "-encoding",
                    "UTF-8", "-proc:none", "-cp", classpath, "-d",
                    str(classes), *sources], check=True)
    for resource in ("fabric.mod.json", "physrec.mixins.json"):
        shutil.copy(HERE / "mod" / resource, classes / resource)
    jar = WORK / "physrec.jar"
    jar.unlink(missing_ok=True)
    subprocess.run(["jar", "--create", "--file", str(jar), "-C", str(classes),
                    "."], check=True)
    log(f"built {jar}")
    return jar


# ---------------------------------------------------------------- client

OPTIONS = """version:5023
onboardAccessibility:false
skipMultiplayerWarning:true
joinedFirstServer:true
tutorialStep:none
pauseOnLostFocus:false
renderDistance:10
simulationDistance:10
maxFps:60
enableVsync:false
inactivityFpsLimit:"minimized"
fullscreen:false
guiScale:2
narrator:0
realmsNotifications:false
autoJump:false
toggleCrouch:false
toggleSprint:false
sprintWindow:7
soundCategory_master:0.0
musicToast:"never"
"""


def launch_client(server_port: int) -> subprocess.Popen:
    ensure_work()
    jar = WORK / "physrec.jar"
    if not jar.is_file():
        build()
    game = WORK / "client"
    mods = game / "mods"
    mods.mkdir(parents=True, exist_ok=True)
    for old in mods.glob("*.jar"):
        old.unlink()
    shutil.copy(jar, mods / "physrec.jar")
    (game / "options.txt").write_text(OPTIONS)
    natives = WORK / "natives"
    for sub in ("java", "jna", "lwjgl", "netty"):
        (natives / sub).mkdir(parents=True, exist_ok=True)
    version = json.loads((ref_dir() / "26.3.json").read_text())
    classpath = os.pathsep.join(str(p) for p in fabric_classpath()
                                + game_classpath())
    uuid = local_server.offline_uuid(USERNAME).replace("-", "")
    command = [
        "java", "-XstartOnFirstThread", "-Xms1G", "-Xmx3G",
        "-XX:+UnlockDiagnosticVMOptions", "-XX:-UseBASE64Intrinsics",
        "--enable-native-access=ALL-UNNAMED",
        "--add-exports", "java.base/jdk.internal.misc=ALL-UNNAMED",
        f"-Djava.library.path={natives / 'java'}",
        f"-Djna.tmpdir={natives / 'jna'}",
        f"-Dorg.lwjgl.system.SharedLibraryExtractPath={natives / 'lwjgl'}",
        f"-Dio.netty.native.workdir={natives / 'netty'}",
        "-Dminecraft.launcher.brand=physrec",
        "-Dminecraft.launcher.version=1",
        "-DFabricMcEmu= net.minecraft.client.main.Main ",
        f"-Dphysrec.port={CONTROL_PORT}",
        "-cp", classpath,
        "net.fabricmc.loader.impl.launch.knot.KnotClient",
        "--username", USERNAME,
        "--version", MC_VERSION,
        "--gameDir", str(game),
        "--assetsDir", str(WORK / "assets"),
        "--assetIndex", version["assetIndex"]["id"],
        "--uuid", uuid,
        "--accessToken", "0",
        "--clientId", "0",
        "--xuid", "0",
        "--versionType", "release",
        "--width", "854",
        "--height", "480",
        "--quickPlayMultiplayer", f"127.0.0.1:{server_port}",
    ]
    log_file = open(WORK / "client.log", "ab")
    log("launching the 26.3 client (a window will open)")
    return subprocess.Popen(command, cwd=game, stdout=log_file,
                            stderr=subprocess.STDOUT, start_new_session=True)


class ModClient:
    """Line-delimited JSON client for the mod's control socket."""

    def __init__(self, port: int = CONTROL_PORT, timeout: float = 240.0) -> None:
        deadline = time.monotonic() + timeout
        while True:
            try:
                self.sock = socket.create_connection(("127.0.0.1", port), 2)
                break
            except OSError:
                if time.monotonic() > deadline:
                    raise
                time.sleep(1.0)
        self.sock.settimeout(None)
        self.buffer = b""
        self.events: list[dict] = []

    def _read(self, timeout: float) -> dict | None:
        while b"\n" not in self.buffer:
            self.sock.settimeout(timeout)
            try:
                chunk = self.sock.recv(1 << 16)
            except socket.timeout:
                return None
            if not chunk:
                raise ConnectionError("mod closed the control socket")
            self.buffer += chunk
        line, self.buffer = self.buffer.split(b"\n", 1)
        return json.loads(line)

    def request(self, op: str, timeout: float = 30.0, **fields) -> dict:
        message = {"op": op, **fields}
        self.sock.sendall(json.dumps(message).encode() + b"\n")
        deadline = time.monotonic() + timeout
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise TimeoutError(f"no reply to {op}")
            item = self._read(remaining)
            if item is None:
                continue
            if item.get("reply") == op:
                if "error" in item:
                    raise RuntimeError(f"{op}: {item['error']}")
                return item
            self.events.append(item)

    def event(self, timeout: float) -> dict | None:
        if self.events:
            return self.events.pop(0)
        return self._read(timeout)


# ---------------------------------------------------------------- record

def float_bits(value: float) -> str:
    return struct.pack(">f", value).hex()


def wait_in_game(mod: ModClient, timeout: float = 300.0) -> dict:
    deadline = time.monotonic() + timeout
    while True:
        status = mod.request("ping")
        if status.get("inGame") and status.get("loaded"):
            return status
        if time.monotonic() > deadline:
            raise TimeoutError(f"client never joined: {status}")
        time.sleep(1.0)


def record_one(server: local_server.LocalServer, mod: ModClient,
               scenario: scenario_defs.Scenario, out_dir: Path) -> Path:
    log(f"scenario {scenario.name}: building arena at {scenario.origin}")
    for command in scenario_defs.reset_commands(USERNAME):
        server.run(command, check=False)
    # Stand next to the arena (outside its region) so the server loads the
    # chunks before the arena commands run.
    ox, oy, oz = scenario.origin
    stage_x, stage_z = ox + 0.5, oz + scenario.region[2] - 6.5
    server.run(f"tp {USERNAME} {stage_x} {oy} {stage_z} 0 0")
    deadline = time.monotonic() + 60
    while True:
        status = mod.request("ping")
        if abs(status.get("x", 1e9) - stage_x) < 1 and \
                abs(status.get("z", 1e9) - stage_z) < 1:
            break
        if time.monotonic() > deadline:
            raise TimeoutError("player did not reach the arena")
        time.sleep(0.2)
    time.sleep(1.0)
    for command in scenario.setup_commands(USERNAME):
        server.run(command)
    out = out_dir / f"{scenario.name}.trace"
    request = scenario.request(str(out), float_bits)
    reply = mod.request("run", scenario=request)
    if not reply.get("accepted"):
        raise RuntimeError(f"mod refused the scenario: {reply}")
    log(f"scenario {scenario.name}: settling")
    events = scenario.events_absolute()
    deadline = time.monotonic() + 180
    while True:
        item = mod.event(1.0)
        if item is None:
            if time.monotonic() > deadline:
                mod.request("abort")
                raise TimeoutError(f"{scenario.name}: no result")
            continue
        kind = item.get("event")
        if kind == "settled":
            log(f"scenario {scenario.name}: settled after "
                f"{item.get('settle_ticks')} ticks, running "
                f"{len(scenario.ticks)} ticks")
        elif kind == "tick":
            for command in events.get(item["n"], []):
                command = command.replace("@bot", USERNAME)
                log(f"scenario {scenario.name}: after tick {item['n']}: "
                    f"{command}")
                server.write_console(command)
        elif kind == "done":
            log(f"scenario {scenario.name}: wrote {item['path']} "
                f"({item['bytes']} bytes)")
            return out
        elif kind == "error":
            raise RuntimeError(f"{scenario.name}: {item.get('message')}")


def check_server_log(server: local_server.LocalServer, offset: int) -> list[str]:
    text = server.read_log(offset)
    return [line for line in text.splitlines()
            if "moved wrongly" in line or "moved too quickly" in line
            or "lost connection" in line]


def record(names: list[str], keep_server: bool, keep_client: bool,
           out_dir: Path) -> int:
    selected = scenario_defs.select(names)
    out_dir.mkdir(parents=True, exist_ok=True)
    server = local_server.LocalServer()
    if not (keep_server and server.running()):
        log("starting a fresh local server")
        server.start(fresh=True)
    build()
    client = None
    mod = None
    try:
        try:
            mod = ModClient(timeout=2.0)
            log("reusing the running client")
        except OSError:
            client = launch_client(server.port)
            mod = ModClient()
        status = wait_in_game(mod)
        log(f"in game as {status.get('name')} at "
            f"{status.get('x'):.2f} {status.get('y'):.2f} {status.get('z'):.2f}")
        failures = 0
        for scenario in selected:
            offset = server.log_size()
            try:
                record_one(server, mod, scenario, out_dir)
            except (RuntimeError, TimeoutError) as error:
                failures += 1
                log(f"FAILED {scenario.name}: {error}")
                continue
            for line in check_server_log(server, offset):
                log(f"server log during {scenario.name}: {line}")
        log(f"recorded {len(selected) - failures}/{len(selected)} scenarios")
        return 1 if failures else 0
    finally:
        if mod is not None and not keep_client and client is not None:
            try:
                mod.request("quit", timeout=5)
            except (OSError, RuntimeError, TimeoutError):
                pass
        if client is not None and not keep_client:
            try:
                client.wait(timeout=60)
            except subprocess.TimeoutExpired:
                client.kill()
        if not keep_server:
            server.stop()


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = parser.add_subparsers(dest="action", required=True)
    sub.add_parser("fetch")
    sub.add_parser("build")
    sub.add_parser("list")
    rec = sub.add_parser("record")
    rec.add_argument("names", nargs="*")
    rec.add_argument("--keep-server", action="store_true")
    rec.add_argument("--keep-client", action="store_true")
    rec.add_argument("--out", type=Path, default=FIXTURES)
    sub.add_parser("quit", help="stop a client left running by --keep-client")
    args = parser.parse_args(argv)
    if args.action == "fetch":
        fetch()
    elif args.action == "build":
        build()
    elif args.action == "quit":
        try:
            ModClient(timeout=2.0).request("quit", timeout=5)
            log("client asked to quit")
        except OSError:
            log("no client running")
    elif args.action == "list":
        for scenario in scenario_defs.SCENARIOS:
            print(f"{scenario.name:28s} {len(scenario.ticks):4d} ticks  "
                  f"{scenario.description}")
    elif args.action == "record":
        return record(args.names, args.keep_server, args.keep_client,
                      args.out)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
