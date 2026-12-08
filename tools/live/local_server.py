#!/usr/bin/env python3
"""Local vanilla 26.3 test server for the MEDIUM physics work.

Runs the vanilla 26.3 dedicated server on this machine with its console on
stdin, so scripts can build arenas and drive players through console
commands and read the log. Everything lives in tools/live/.work/server (the
.work directory ignores itself in git).

    local_server.py start [--fresh]     start (fresh = delete the world first)
    local_server.py stop                stop and wait for the process to exit
    local_server.py status              print running/stopped
    local_server.py cmd "<command>" [--wait REGEX] [--timeout S]
                                        send one console command; print the
                                        log lines it produced
    local_server.py log [-n N]          print the last N log lines
    local_server.py check-low           build a tiny C client on api.c and
                                        verify mc_client_connect reaches PLAY
                                        on protocol 777

The same operations are available to other scripts through LocalServer:

    from local_server import LocalServer, ServerError
    server = LocalServer()
    server.start(fresh=True)
    server.run("forceload add 0 0")    # chunks only load near players
    server.run("fill 0 -60 0 4 -60 4 stone")
    server.stop()

run() sends the command followed by a unique `say` marker, waits for the
marker, returns the log lines in between and raises ServerError when they
contain a command error ("Unknown or incomplete command", "No player was
found", "That position is not loaded", ...). cmd() is the lower-level form:
it sends a command and optionally waits for a regex in the log.

Defaults: port 25567, offline mode, flat world, peaceful, no mobs, no
daylight/weather cycle, fall and drowning damage off, test names opped
(CClient, PhysBot1, PhysBot2, PhysBot3). Starting the server writes
eula.txt with eula=true: running the vanilla server requires accepting the
Minecraft EULA (https://aka.ms/MinecraftEULA).

The server jar defaults to ../mcprotocol-ref/26.3/server.jar next to the
repository; override it with MC_SERVER_JAR. Java comes from PATH or
MC_JAVA. The port can be overridden with MC_LOCAL_SERVER_PORT or --port,
the work directory (world, logs, console FIFO) with MC_LOCAL_SERVER_DIR or
--dir, so two servers can run side by side:

    local_server.py --port 25568 --dir tools/live/.work/server-25568 start
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / "tools" / "live" / ".work"
SERVER_DIR = WORK / "server"


def find_reference(*parts: str) -> Path:
    """Finds ../mcprotocol-ref/<parts> next to the checkout or an ancestor
    (git worktrees live below the main checkout)."""
    for base in (ROOT, *ROOT.parents):
        candidate = base.parent / "mcprotocol-ref" / Path(*parts)
        if candidate.exists():
            return candidate
    return ROOT.parent / "mcprotocol-ref" / Path(*parts)


DEFAULT_JAR = find_reference("26.3", "server.jar")
DEFAULT_PORT = 25567
PROTOCOL = 777
TEST_NAMES = ("CClient", "PhysBot1", "PhysBot2", "PhysBot3")

# Game rules (26.3 names) that keep the world still and the bots alive.
GAME_RULES = (
    ("advance_time", "false"),
    ("advance_weather", "false"),
    ("spawn_mobs", "false"),
    ("spawn_monsters", "false"),
    ("spawn_patrols", "false"),
    ("spawn_phantoms", "false"),
    ("spawn_wandering_traders", "false"),
    ("random_tick_speed", "0"),
    ("fall_damage", "false"),
    ("drowning_damage", "false"),
    ("fire_damage", "false"),
    ("freeze_damage", "false"),
    ("log_admin_commands", "false"),
    ("send_command_feedback", "true"),
    ("show_advancement_messages", "false"),
    ("immediate_respawn", "true"),
)


def _properties(port: int) -> str:
    values = {
        "server-port": str(port),
        "server-ip": "127.0.0.1",
        "online-mode": "false",
        "enforce-secure-profile": "false",
        "level-name": "world",
        "level-seed": "777",
        "level-type": "minecraft\\:flat",
        "generate-structures": "false",
        "difficulty": "peaceful",
        "gamemode": "survival",
        "force-gamemode": "false",
        "spawn-protection": "0",
        "max-players": "8",
        "view-distance": "10",
        "simulation-distance": "10",
        "pause-when-empty-seconds": "0",
        "player-idle-timeout": "0",
        "allow-flight": "false",
        "white-list": "false",
        "enable-rcon": "false",
        "enable-query": "false",
        "sync-chunk-writes": "false",
        "network-compression-threshold": "256",
        "motd": "mcprotocol.c local physics server",
        "enable-code-of-conduct": "false",
        "management-server-enabled": "false",
        "log-ips": "false",
    }
    return "".join(f"{key}={value}\n" for key, value in values.items())


class ServerError(RuntimeError):
    pass


def offline_uuid(name: str) -> str:
    """UUIDUtil.createOfflinePlayerUUID: name-based (v3) UUID of
    "OfflinePlayer:<name>", case-sensitive."""
    digest = bytearray(hashlib.md5(f"OfflinePlayer:{name}".encode()).digest())
    digest[6] = (digest[6] & 0x0F) | 0x30
    digest[8] = (digest[8] & 0x3F) | 0x80
    return str(uuid.UUID(bytes=bytes(digest)))


class LocalServer:
    """Owns one vanilla server process whose stdin is a FIFO."""

    def __init__(self, directory: Path | None = None, port: int | None = None,
                 jar: Path | None = None, java: str | None = None) -> None:
        self.directory = Path(directory or os.environ.get("MC_LOCAL_SERVER_DIR")
                              or SERVER_DIR)
        self.port = port or int(os.environ.get("MC_LOCAL_SERVER_PORT",
                                               DEFAULT_PORT))
        self.jar = Path(jar or os.environ.get("MC_SERVER_JAR", DEFAULT_JAR))
        self.java = java or os.environ.get("MC_JAVA") or shutil.which("java")
        self.fifo = self.directory / "console.fifo"
        self.log_path = self.directory / "console.log"
        self.pid_path = self.directory / "server.pid"

    # ---- process state ----

    def pid(self) -> int | None:
        try:
            pid = int(self.pid_path.read_text().strip())
        except (OSError, ValueError):
            return None
        try:
            os.kill(pid, 0)
        except ProcessLookupError:
            return None
        except PermissionError:
            return pid
        # A recycled pid must still be our java process.
        try:
            command = subprocess.run(["ps", "-o", "command=", "-p", str(pid)],
                                     capture_output=True, text=True,
                                     check=False).stdout
        except OSError:
            return pid
        return pid if "server.jar" in command or "nogui" in command else None

    def running(self) -> bool:
        return self.pid() is not None

    # ---- log ----

    def log_size(self) -> int:
        try:
            return self.log_path.stat().st_size
        except OSError:
            return 0

    def read_log(self, offset: int = 0) -> str:
        try:
            with open(self.log_path, "rb") as handle:
                handle.seek(offset)
                return handle.read().decode("utf-8", "replace")
        except OSError:
            return ""

    def wait_for(self, pattern: str, offset: int = 0,
                 timeout: float = 30.0) -> re.Match[str]:
        """Waits until the log after offset matches pattern."""
        regex = re.compile(pattern, re.MULTILINE)
        deadline = time.monotonic() + timeout
        while True:
            text = self.read_log(offset)
            match = regex.search(text)
            if match is not None:
                return match
            if not self.running():
                raise ServerError(f"server exited while waiting for {pattern!r}")
            if time.monotonic() >= deadline:
                raise ServerError(f"timeout waiting for {pattern!r}")
            time.sleep(0.05)

    # ---- lifecycle ----

    def _prepare(self, fresh: bool) -> None:
        WORK.mkdir(parents=True, exist_ok=True)
        ignore = WORK / ".gitignore"
        if not ignore.exists():
            ignore.write_text("*\n")
        self.directory.mkdir(parents=True, exist_ok=True)
        if fresh:
            for name in ("world", "logs", "usercache.json"):
                path = self.directory / name
                if path.is_dir():
                    shutil.rmtree(path)
                elif path.exists():
                    path.unlink()
        (self.directory / "eula.txt").write_text(
            "# Accepted by tools/live/local_server.py for local testing\n"
            "eula=true\n")
        (self.directory / "server.properties").write_text(
            _properties(self.port))
        # Written before startup: the console "op" command looks names up
        # online and lowercases unknown ones, which gives the wrong offline
        # UUID.
        ops = [{"uuid": offline_uuid(name), "name": name, "level": 4,
                "bypassesPlayerLimit": False} for name in TEST_NAMES]
        (self.directory / "ops.json").write_text(json.dumps(ops, indent=2)
                                                  + "\n")
        if self.fifo.exists() and not self.fifo.is_fifo():
            self.fifo.unlink()
        if not self.fifo.exists():
            os.mkfifo(self.fifo)

    def start(self, fresh: bool = False, timeout: float = 180.0) -> None:
        if self.running():
            if fresh:
                self.stop()
            else:
                return
        if self.java is None:
            raise ServerError("java not found (set MC_JAVA)")
        if not self.jar.is_file():
            raise ServerError(f"server jar not found: {self.jar}")
        self._prepare(fresh)
        offset = self.log_size()
        # Opening the FIFO read-write keeps it open forever on our side, so
        # the server never sees EOF when a cmd writer closes its end.
        console = os.open(self.fifo, os.O_RDWR)
        log = open(self.log_path, "ab")
        try:
            process = subprocess.Popen(
                [self.java, "-Xms1G", "-Xmx2G", "-jar", str(self.jar),
                 "nogui"],
                cwd=self.directory, stdin=console, stdout=log,
                stderr=subprocess.STDOUT, start_new_session=True)
        finally:
            os.close(console)
            log.close()
        self.pid_path.write_text(f"{process.pid}\n")
        try:
            self.wait_for(r"Done \([0-9.]+s\)! For help", offset, timeout)
        except ServerError:
            self.kill()
            raise
        for name, value in GAME_RULES:
            self.cmd(f"gamerule {name} {value}",
                     wait=rf"Game ?rule {re.escape(name)} is (now|already) set to")
        self.cmd("time set 1000", wait=r"Set .* to 1000 tick")
        self.cmd("weather clear 1000000", wait=r"Set the weather to clear")

    def write_console(self, command: str) -> None:
        if not self.running():
            raise ServerError("server is not running")
        line = command.strip().lstrip("/")
        if "\n" in line or "\r" in line:
            raise ServerError("console commands are single lines")
        fd = os.open(self.fifo, os.O_WRONLY | os.O_NONBLOCK)
        try:
            os.write(fd, (line + "\n").encode("utf-8"))
        finally:
            os.close(fd)

    def cmd(self, command: str, wait: str | None = None,
            timeout: float = 30.0) -> str:
        """Sends one console command and returns the log text it produced.

        With wait, returns once the new log text matches the regex (raises on
        timeout); without, waits briefly for output to settle."""
        offset = self.log_size()
        self.write_console(command)
        if wait is not None:
            self.wait_for(wait, offset, timeout)
        else:
            time.sleep(0.25)
        return self.read_log(offset)

    # Console replies that mean a command did not do what was asked.
    COMMAND_ERRORS = (
        "Unknown or incomplete command", "Incorrect argument", "<--[HERE]",
        "No player was found", "No entity was found", "That position is not loaded",
        "Could not set the block", "Expected ", "Invalid ", "Unknown ",
        "Can't ", "cannot ", "is not ", "Too many blocks",
    )

    def run(self, command: str, timeout: float = 30.0,
            check: bool = True) -> str:
        """Runs one console command to completion and returns its output.

        A 'say' marker sent after the command is echoed only once the server
        has executed both, so this works for commands without feedback too.
        With check, known error replies raise ServerError."""
        self._marker = getattr(self, "_marker", 0) + 1
        marker = f"local-server-mark-{os.getpid()}-{self._marker}"
        offset = self.log_size()
        self.write_console(command)
        self.write_console(f"say {marker}")
        match = self.wait_for(re.escape(marker), offset, timeout)
        output = self.read_log(offset)[:match.start()]
        output = output[:output.rfind("\n") + 1] if "\n" in output else ""
        if check:
            # Command feedback is logged as "System chat: ..."; other lines
            # (e.g. "Can't keep up!") are not replies to this command.
            feedback = [line for line in output.splitlines()
                        if "System chat: " in line]
            for error in self.COMMAND_ERRORS:
                if any(error in line for line in feedback):
                    raise ServerError(f"{command!r}: {output.strip()}")
        return output

    def stop(self, timeout: float = 60.0) -> None:
        pid = self.pid()
        if pid is None:
            self.pid_path.unlink(missing_ok=True)
            return
        try:
            self.write_console("stop")
        except (OSError, ServerError):
            pass
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if self.pid() is None:
                self.pid_path.unlink(missing_ok=True)
                return
            time.sleep(0.2)
        self.kill()

    def kill(self) -> None:
        pid = self.pid()
        if pid is not None:
            for sig in (signal.SIGTERM, signal.SIGKILL):
                try:
                    os.killpg(pid, sig)
                except (ProcessLookupError, PermissionError):
                    pass
                for _ in range(50):
                    if self.pid() is None:
                        break
                    time.sleep(0.1)
                if self.pid() is None:
                    break
        self.pid_path.unlink(missing_ok=True)


# ---- LOW check ----

CHECK_SOURCE = r"""
#include "api.h"
#include <stdio.h>
#include <string.h>

static int packets;

static void on_packet(void *userdata, McState state, int32_t packet_id,
    const unsigned char *payload, size_t payload_size)
{
    (void)userdata; (void)state; (void)packet_id; (void)payload;
    (void)payload_size;
    packets++;
}

int main(int argc, char **argv)
{
    char error[512] = {0};
    if (argc != 4) return 2;
    McCallbacks callbacks;
    memset(&callbacks, 0, sizeof(callbacks));
    callbacks.on_packet = on_packet;
    McClient *client = mc_client_create(777, &callbacks, NULL, error,
        sizeof(error));
    if (client == NULL) {
        printf("FAIL create: %s\n", error);
        return 1;
    }
    unsigned port = 0;
    sscanf(argv[2], "%u", &port);
    if (mc_client_connect(client, argv[1], (uint16_t)port, argv[3], error,
            sizeof(error)) != 0) {
        printf("FAIL connect: %s\n", error);
        mc_client_destroy(client);
        return 1;
    }
    const McState state = mc_client_state(client);
    for (int i = 0; i < 400; i++) {
        const int polled = mc_client_poll(client, 10, error, sizeof(error));
        if (polled < 0) {
            printf("FAIL poll: %s\n", error);
            mc_client_destroy(client);
            return 1;
        }
    }
    printf("%s protocol %d state %d packets %d\n",
        state == MC_STATE_PLAY ? "PASS" : "FAIL",
        mc_client_protocol(client), (int)state, packets);
    mc_client_disconnect(client);
    mc_client_destroy(client);
    return state == MC_STATE_PLAY ? 0 : 1;
}
"""


def check_low(server: LocalServer, username: str = "CClient") -> int:
    compiler = os.environ.get("CC", "cc")
    with tempfile.TemporaryDirectory(prefix="mc_check_low_") as temporary:
        source = Path(temporary) / "check_low.c"
        binary = Path(temporary) / "check_low"
        source.write_text(CHECK_SOURCE)
        subprocess.run([compiler, "-std=c11", "-O1", f"-I{ROOT}",
                        str(source), str(ROOT / "api.c"), "-lz", "-o",
                        str(binary)], check=True)
        offset = server.log_size()
        result = subprocess.run([str(binary), "127.0.0.1", str(server.port),
                                 username], capture_output=True, text=True,
                                timeout=120, check=False)
        sys.stdout.write(result.stdout)
        sys.stderr.write(result.stderr)
        joined = re.search(rf"{username}\[.*\] logged in", server.read_log(offset))
        print(f"server log: {username} logged in: {'yes' if joined else 'no'}")
        return 0 if result.returncode == 0 and joined else 1


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--port", type=int, default=None,
                        help="server port (default MC_LOCAL_SERVER_PORT or "
                             f"{DEFAULT_PORT})")
    parser.add_argument("--dir", type=Path, default=None,
                        help="work directory (default MC_LOCAL_SERVER_DIR or "
                             "tools/live/.work/server)")
    sub = parser.add_subparsers(dest="action", required=True)
    start = sub.add_parser("start")
    start.add_argument("--fresh", action="store_true",
                       help="delete the world before starting")
    sub.add_parser("stop")
    sub.add_parser("status")
    command = sub.add_parser("cmd")
    command.add_argument("command")
    command.add_argument("--wait", help="regex to wait for in the new log")
    command.add_argument("--timeout", type=float, default=30.0)
    log = sub.add_parser("log")
    log.add_argument("-n", type=int, default=40)
    check = sub.add_parser("check-low")
    check.add_argument("--username", default="CClient")
    args = parser.parse_args(argv)

    server = LocalServer(directory=args.dir, port=args.port)
    try:
        if args.action == "start":
            server.start(fresh=args.fresh)
            print(f"running pid {server.pid()} port {server.port}")
        elif args.action == "stop":
            server.stop()
            print("stopped")
        elif args.action == "status":
            pid = server.pid()
            print(f"running pid {pid} port {server.port}" if pid else "stopped")
            return 0 if pid else 1
        elif args.action == "cmd":
            sys.stdout.write(server.cmd(args.command, wait=args.wait,
                                        timeout=args.timeout))
        elif args.action == "log":
            lines = server.read_log().splitlines()
            print("\n".join(lines[-args.n:]))
        elif args.action == "check-low":
            if not server.running():
                raise ServerError("server is not running (local_server.py start)")
            return check_low(server, args.username)
    except ServerError as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
