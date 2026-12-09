"""O2 scenario catalog (docs/superpowers/plans/2026-12-08-medium-physics.md).

Every scenario has its own arena on the flat world: origin (ox, -60, oz) is
the first air block above the grass (the flat world is bedrock -64, dirt
-63..-62, grass -61). Arena commands and positions are written relative to
the origin and translated here. Yaw 0 faces +Z (south), 90 faces -X.

Scripts are lists of ticks; each tick holds keys (W S A D = movement,
J = jump, C = sneak, R = sprint, U = use) and the camera yaw/pitch applied
before the tick. The first seven keys are the trace "keys" field (FBLRJSP);
use is recorded as a "#@ use" annotation (McPlayerInput.use in the C replay)
because the v1 keys field has seven keys.
"""

from __future__ import annotations

import re
from dataclasses import dataclass, field
from typing import Callable

GROUND = -60
KEY_ORDER = "WSADJCRU"


@dataclass
class Tick:
    keys: str
    yaw: float
    pitch: float

    def key_string(self) -> str:
        return "".join("1" if key in self.keys else "0" for key in KEY_ORDER)


class Script:
    def __init__(self, yaw: float = 0.0, pitch: float = 0.0) -> None:
        self.ticks: list[Tick] = []
        self.yaw = yaw
        self.pitch = pitch

    def hold(self, count: int, keys: str = "", yaw: float | None = None,
             pitch: float | None = None, turn: float = 0.0,
             look: float = 0.0) -> "Script":
        if yaw is not None:
            self.yaw = yaw
        if pitch is not None:
            self.pitch = pitch
        for _ in range(count):
            self.yaw += turn
            self.pitch += look
            self.ticks.append(Tick(keys, self.yaw, self.pitch))
        return self

    def idle(self, count: int) -> "Script":
        return self.hold(count)


@dataclass
class Scenario:
    name: str
    description: str
    script: Script
    start: tuple[float, float, float] = (0.5, 0.0, 0.5)
    arena: list[str] = field(default_factory=list)
    setup: list[str] = field(default_factory=list)
    events: dict[int, list[str]] = field(default_factory=dict)
    options: dict[str, str] = field(default_factory=dict)
    region: tuple[int, int, int, int, int, int] = (-16, -4, -16, 16, 12, 16)
    require_on_ground: bool = True
    origin: tuple[int, int, int] = (0, GROUND, 0)

    @property
    def ticks(self) -> list[Tick]:
        return self.script.ticks

    def absolute(self, text: str) -> str:
        """Replaces {x+N} {y-N} {z} style placeholders with world coords."""
        ox, oy, oz = self.origin

        def repl(match: re.Match[str]) -> str:
            axis, offset = match.group(1), match.group(2)
            base = {"x": ox, "y": oy, "z": oz}[axis]
            value = base + (float(offset) if offset else 0.0)
            return str(int(value)) if value == int(value) else repr(value)
        return re.sub(r"\{([xyz])([+-][0-9.]+)?\}", repl, text)

    def setup_commands(self, bot: str) -> list[str]:
        sx, sy, sz = self.start
        ox, oy, oz = self.origin
        commands = [self.absolute(c) for c in self.arena]
        commands += [self.absolute(c).replace("@bot", bot) for c in self.setup]
        first = self.ticks[0]
        commands.append(f"tp {bot} {ox + sx!r} {oy + sy!r} {oz + sz!r} "
                        f"{first.yaw!r} {first.pitch!r}")
        return commands

    def request(self, out: str, float_bits: Callable[[float], str]) -> dict:
        ox, oy, oz = self.origin
        r = self.region
        options = {"autoJump": "false", "toggleCrouch": "false",
                   "toggleSprint": "false", "sprintWindow": "7"}
        options.update(self.options)
        notify = sorted(self.events)
        return {
            "name": self.name,
            "out": out,
            "start_yaw": float_bits(self.ticks[0].yaw),
            "start_pitch": float_bits(self.ticks[0].pitch),
            "slot": 0,
            "region": [ox + r[0], oy + r[1], oz + r[2], ox + r[3], oy + r[4],
                       oz + r[5]],
            "options": options,
            "require_on_ground": self.require_on_ground,
            "ticks": [{"keys": t.key_string(), "yaw": float_bits(t.yaw),
                       "pitch": float_bits(t.pitch)} for t in self.ticks],
            "notify": notify,
            "comments": [self.description]
                        + [f"console command sent after tick {n} "
                           f"(applied when the server handles it): "
                           f"{self.absolute(c).replace('@bot', 'PhysBot1')}"
                           for n in notify for c in self.events[n]],
        }

    def events_absolute(self) -> dict[int, list[str]]:
        return {n: [self.absolute(c) for c in commands]
                for n, commands in self.events.items()}


def reset_commands(bot: str) -> list[str]:
    return [f"gamemode survival {bot}", f"effect clear {bot}", f"clear {bot}",
            "weather clear 1000000", "time set 1000"]


# ---------------------------------------------------------------- catalog

def _catalog() -> list[Scenario]:
    s: list[Scenario] = []

    s.append(Scenario(
        "idle_packets",
        "Standing still: status packets, position reminder every 20 ticks, client_tick_end.",
        Script().idle(45)))

    s.append(Scenario(
        "walk_packets",
        "Walk, turn, look, strafe, back up and push into a wall: Pos/PosRot/Rot/StatusOnly and player_input.",
        Script().idle(3).hold(12, "W").hold(10, "W", turn=4.5).idle(14)
        .hold(6, "", look=2.5).hold(6, "A").hold(6, "D").hold(4, "S").idle(14)
        .hold(4, "", turn=-11.25).hold(30, "W", pitch=0.0).idle(6),
        arena=["fill {x-3} {y} {z+9} {x+4} {y+2} {z+9} stone"],
        region=(-16, -4, -12, 16, 8, 20)))

    s.append(Scenario(
        "sprint_key",
        "Hold the sprint key while walking forward, release it, then stop.",
        Script().idle(3).hold(20, "WR").hold(10, "W").idle(10),
        region=(-12, -4, -4, 12, 8, 40)))

    s.append(Scenario(
        "sprint_double_tap",
        "Double-tap forward inside the sprint window (default 7 ticks) to sprint.",
        Script().idle(3).hold(2, "W").idle(2).hold(20, "W").idle(10),
        region=(-12, -4, -4, 12, 8, 40)))

    s.append(Scenario(
        "sneak_toggle",
        "toggleCrouch on: tap sneak to crouch, walk crouched, tap again to stand, walk.",
        Script().idle(3).hold(1, "C").idle(5).hold(15, "W").idle(3).hold(1, "C")
        .idle(3).hold(10, "W").idle(5),
        options={"toggleCrouch": "true"},
        region=(-12, -4, -4, 12, 8, 24)))

    s.append(Scenario(
        "auto_jump",
        "autoJump on: walk into a one-block step and climb it automatically.",
        Script().idle(3).hold(30, "W").idle(10),
        arena=["fill {x-3} {y} {z+3} {x+3} {y} {z+12} stone"],
        options={"autoJump": "true"},
        region=(-12, -4, -4, 12, 8, 20)))

    s.append(Scenario(
        "move_towards_closest_space",
        "A block appears inside the player's box (setblock before tick 6): LocalPlayer.moveTowardsClosestSpace pushes it out.",
        Script().idle(40),
        start=(1.1, 0.0, 0.5),
        events={5: ["setblock {x} {y} {z} stone"]}))

    s.append(Scenario(
        "swim_toggle",
        "Walk into a 3-deep pool, dive, sprint to swim (swimming pose), release sprint and forward.",
        Script().idle(3).hold(8, "W").hold(8, "WC").hold(30, "WR", pitch=20.0)
        .hold(10, "W").idle(15),
        arena=["fill {x-3} {y-3} {z+2} {x+3} {y-1} {z+16} water"],
        region=(-12, -4, -4, 12, 8, 24)))

    s.append(Scenario(
        "creative_double_jump_fly",
        "Creative: double-tap jump to fly, rise, hover, sneak down, fly forward, double-tap to stop, fall and land.",
        Script().idle(5).hold(1, "J").idle(2).hold(1, "J").hold(10, "J").idle(10)
        .hold(5, "C").hold(10, "W").hold(1, "J").idle(2).hold(1, "J").idle(35),
        setup=["gamemode creative @bot"],
        region=(-12, -4, -4, 12, 24, 20)))

    tower = ["fill {x-1} {y} {z-1} {x+1} {y+19} {z+1} stone"]
    s.append(Scenario(
        "elytra_start",
        "Elytra: walk off a 20-block tower, press jump in the air to start gliding (START_FALL_FLYING), glide down and land.",
        Script().idle(3).hold(14, "W").idle(4).hold(1, "J").hold(20, "").hold(80, "", pitch=25.0),
        start=(0.5, 20.0, 0.5),
        arena=tower,
        setup=["item replace entity @bot armor.chest with elytra"],
        region=(-12, -4, -6, 12, 24, 140)))

    s.append(Scenario(
        "elytra_firework",
        "Elytra glide from a tower, then use a firework rocket (attached rocket boosts the player).",
        Script().idle(3).hold(14, "W").idle(4).hold(1, "J").hold(6, "").hold(1, "U")
        .hold(40, "").hold(60, "", pitch=35.0),
        start=(0.5, 20.0, 0.5),
        arena=tower,
        setup=["item replace entity @bot armor.chest with elytra",
               "item replace entity @bot hotbar.0 with firework_rocket 16"],
        region=(-12, -4, -6, 12, 28, 150)))

    s.append(Scenario(
        "riptide",
        "Walk into one-deep water, charge a Riptide III trident (use held 15 ticks), release: spin attack launch.",
        Script(pitch=-30.0).idle(3).hold(10, "W").idle(5).hold(15, "U").idle(50),
        arena=["fill {x-3} {y-1} {z+2} {x+3} {y-1} {z+8} water"],
        setup=['item replace entity @bot hotbar.0 with trident[enchantments={"minecraft:riptide":3}]'],
        region=(-16, -4, -6, 16, 40, 40)))

    s.append(Scenario(
        "spectator_fly",
        "Spectator: fly forward through a wall, up, down, sprint-fly, stop.",
        Script().idle(3).hold(20, "W").hold(10, "J").hold(10, "C").hold(10, "WR").idle(15),
        start=(0.5, 5.0, 0.5),
        arena=["fill {x-2} {y} {z+3} {x+2} {y+8} {z+4} stone"],
        setup=["gamemode spectator @bot"],
        require_on_ground=False,
        region=(-12, -4, -4, 12, 20, 48)))

    s.append(Scenario(
        "item_use_slowdown",
        "Walk, raise a shield (use held: input scaled by the item's use speed), try to sprint while blocking, lower it.",
        Script().idle(3).hold(10, "W").hold(20, "WU").hold(10, "WUR").hold(10, "W").idle(5),
        setup=["item replace entity @bot hotbar.0 with shield"],
        region=(-12, -4, -4, 12, 8, 24)))

    s.append(Scenario(
        "server_teleport",
        "Walking while the server teleports the player with relative coordinates and rotation.",
        Script().idle(3).hold(40, "W").idle(10),
        events={10: ["execute as @bot at @s run tp @s ~ ~ ~3"],
                25: ["execute as @bot at @s run tp @s ~1 ~ ~ ~15 ~"]},
        region=(-12, -4, -4, 12, 8, 28)))

    s.append(Scenario(
        "wall_stop_sprint",
        "Sprint into a wall: horizontal collision stops sprinting (STOP_SPRINTING), StatusOnly while pushing.",
        Script().idle(3).hold(25, "WR").idle(5),
        arena=["fill {x-2} {y} {z+4} {x+2} {y+2} {z+4} stone"],
        region=(-12, -4, -4, 12, 8, 12)))

    for index, scenario in enumerate(s):
        scenario.origin = (256 * (index + 1) + 8, GROUND, 8)
    return s


SCENARIOS = _catalog()


def select(names: list[str]) -> list[Scenario]:
    if not names:
        return list(SCENARIOS)
    by_name = {scenario.name: scenario for scenario in SCENARIOS}
    missing = [name for name in names if name not in by_name]
    if missing:
        raise SystemExit(f"unknown scenarios: {', '.join(missing)}")
    return [by_name[name] for name in names]
