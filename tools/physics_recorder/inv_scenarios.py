"""Inventory ("mcinv 1") and light ("mclight 1") client scenario catalog
(docs/superpowers/plans/2026-12-08-medium-inventory-light.md, Task CLIENT).

Every scenario has its own spot on the flat world, 512 blocks apart along x
so each one is reached through freshly sent chunks: origin (ox, -60, 0) is
the first air block above the grass (bedrock -64, dirt -63..-62, grass -61).
Positions in commands ({x+N} {y} {z-N}) and in steps ("pos", "to") are
relative to the origin. The player stands at origin + start, yaw 0 facing +Z.

Steps (run by the mod, one per client tick, each after "wait" ticks, default
8; mouse presses are kept at least 320 ms apart so no click reads as a
double click):

    {"do": "use_block", "pos": [dx, dy, dz], "face": "north"}
                                  Minecraft.startUseItem on that block (opens
                                  containers; written as a #@ client line)
    {"do": "use_entity", "type": "villager"}
    {"do": "use_item"}            startUseItem with nothing targeted
    {"do": "click", "slot": N, "button": "left|right|middle", "shift": true}
                                  a press/release on menu slot N
    {"do": "double", "slot": N}   two left presses in one tick
    {"do": "drag", "slots": [..], "button": "left|right"}
    {"do": "outside", "button": "left"}  a press left of the menu
    {"do": "hover", "slot": N}    mouse over a slot (for keys in menus)
    {"do": "key", "key": "hotbar1".."hotbar9"|"swapOffhand"|"drop"|"use"|
             "pickItem"|"inventory"|"sneak", "ctrl": true,
             "press": "down|up|both"}
    {"do": "escape"}              Escape (closes the screen)
    {"do": "at", "x": X, "y": Y}  a press at menu-relative GUI coordinates
    {"do": "widget", "cls": "TradeOfferButton", "index": 0}
    {"do": "type", "text": "abc"} characters into the focused text field
    {"do": "server", "cmd": "..."}  a console command (driver side)
    {"do": "inject", "menu": "generic_9x2", "id": 101,
             "items": {"0": "diamond 10"}}
                                  opens a menu no vanilla block opens: the
                                  mod builds the open_screen and
                                  container_set_content a server would send
                                  (container slots from "items", the
                                  player's own slots as the client has
                                  them, state id 1) and hands them to the
                                  client's packet listener; written as
                                  packet lines after a "#@ client inject"
                                  line. The server keeps its inventory menu
                                  and ignores the clicks for that id.
    {"do": "wait"}
    light only:
    {"do": "set", "pos": [..], "block": "torch"}       client block change
    {"do": "fill", "pos": [..], "to": [..], "block": "stone"}
    {"do": "expect", "note": "..."}  light at the probes
"""

from __future__ import annotations

import re
from dataclasses import dataclass, field

GROUND = -60
SPACING = 512
BOT = "PhysBot2"

# Menu slot of hotbar slot 0 for each menu layout (hotbar = this .. +8,
# main inventory row 1 starts 27 before it).
HOTBAR = {
    "chest": 54, "shulker": 54, "dispenser": 36, "hopper": 32, "furnace": 30,
    "brewing": 32, "beacon": 28, "anvil": 30, "enchanting": 29,
    "grindstone": 30, "stonecutter": 29, "loom": 31, "smithing": 31,
    "cartography": 30, "merchant": 30, "crafting": 37, "inventory": 36,
    "crafter": 36, "generic_9x2": 45, "generic_9x4": 63, "generic_9x5": 72,
    "horse": 29, "nautilus": 29, "donkey_chest": 44,
}


DEFAULT_START = (0.5, 0.0, 0.5, 0.0, 0.0)

# The server sends light_update only to players for whom the chunk is on the
# border of their tracked area (ChunkHolder.broadcastChanges ->
# ChunkMap.getPlayers(pos, true)); elsewhere the client computes the light
# itself. light_update_packet_apply therefore watches from this many chunks
# away along -z (view distance 10: chunks up to 11 away are tracked).
BORDER_CHUNKS = 11


@dataclass
class InvScenario:
    name: str
    description: str
    kind: str = "inv"                       # "inv" or "light"
    arena: list[str] = field(default_factory=list)
    items: list[str] = field(default_factory=list)
    start: tuple[float, float, float, float, float] = DEFAULT_START
    gamemode: str = "survival"
    prep: list[dict] = field(default_factory=list)
    steps: list[dict] = field(default_factory=list)
    blocks: list[tuple[int, int, int]] = field(default_factory=list)
    probes: list[tuple[int, int, int]] = field(default_factory=list)
    region: tuple[int, int, int, int, int, int] | None = None
    min_settle: int = 30
    tail: int = 20
    index: int = 0

    @property
    def origin(self) -> tuple[int, int, int]:
        return (SPACING * (self.index + 1), GROUND, 0)

    def box(self) -> tuple[int, int, int, int, int, int]:
        if self.region is not None:
            return self.region
        if self.kind == "light":
            return (-14, -4, -14, 14, 20, 14)
        return (-5, -1, -5, 5, 5, 5)

    def absolute(self, text: str) -> str:
        ox, oy, oz = self.origin

        def repl(match: re.Match[str]) -> str:
            axis, offset = match.group(1), match.group(2)
            base = {"x": ox, "y": oy, "z": oz}[axis]
            value = base + (float(offset) if offset else 0.0)
            return str(int(value)) if value == int(value) else repr(value)
        return re.sub(r"\{([xyz])([+-][0-9.]+)?\}", repl, text).replace(
            "@bot", BOT)

    def pos(self, rel) -> list[int]:
        ox, oy, oz = self.origin
        return [ox + int(rel[0]), oy + int(rel[1]), oz + int(rel[2])]

    def region_abs(self) -> list[int]:
        b = self.box()
        ox, oy, oz = self.origin
        if self.kind == "light":
            return [ox + b[0], -64, oz + b[2], ox + b[3], oy + b[4], oz + b[5]]
        return [ox + b[0], oy + b[1], oz + b[2], ox + b[3], oy + b[4],
                oz + b[5]]

    def clear_commands(self) -> list[str]:
        """Empties the scenario's spot (re-recording on a kept server)."""
        r = self.region_abs()
        ox, oy, oz = self.origin
        commands = []
        for y0 in range(oy, r[4] + 1, 8):
            y1 = min(y0 + 7, r[4])
            commands.append(f"fill {r[0]} {y0} {r[2]} {r[3]} {y1} {r[5]} air")
        # restore the flat ground the light scenarios may change
        commands.append(f"fill {r[0]} -61 {r[2]} {r[3]} -61 {r[5]} grass_block")
        commands.append(f"fill {r[0]} -63 {r[2]} {r[3]} -62 {r[5]} dirt")
        return commands

    def setup_commands(self) -> list[str]:
        return [self.absolute(c) for c in self.arena]

    def item_commands(self) -> list[str]:
        return [self.absolute(c) for c in self.items]

    def start_command(self) -> str:
        sx, sy, sz, yaw, pitch = self.start
        ox, oy, oz = self.origin
        return f"tp {BOT} {ox + sx!r} {oy + sy!r} {oz + sz!r} {yaw!r} {pitch!r}"

    def _step(self, step: dict) -> dict:
        s = dict(step)
        for key in ("pos", "to"):
            if key in s:
                s[key] = self.pos(s[key])
        if "cmd" in s:
            s["cmd"] = self.absolute(s["cmd"])
        return s

    def request(self, out: str) -> dict:
        comments = [self.description]
        comments += [f"console: {self.absolute(c)}" for c in self.arena]
        comments += [f"console: {self.absolute(c)}" for c in self.items]
        if self.gamemode != "survival":
            comments.append(f"console: gamemode {self.gamemode} {BOT}")
        return {
            "kind": self.kind,
            "name": self.name,
            "out": out,
            "region": self.region_abs(),
            "prep": [self._step(s) for s in self.prep],
            "steps": [self._step(s) for s in self.steps],
            "blocks": [self.pos(b) for b in self.blocks],
            "probes": [self.pos(p) for p in self.probes],
            "min_settle": self.min_settle,
            "tail": self.tail,
            "comments": comments,
        }


def reset_commands() -> list[str]:
    return [f"gamemode survival {BOT}", f"effect clear {BOT}", f"clear {BOT}",
            f"xp set {BOT} 0 levels", f"xp set {BOT} 0 points",
            "kill @e[type=!minecraft:player]", "weather clear 1000000",
            "time set 1000"]


# ---------------------------------------------------------------- helpers

def use(pos=(0, 0, 2), face="north", wait=8) -> dict:
    return {"do": "use_block", "pos": list(pos), "face": face, "wait": wait}


def click(slot: int, button: str = "left", shift: bool = False,
          wait: int = 8) -> dict:
    step = {"do": "click", "slot": slot, "button": button, "wait": wait}
    if shift:
        step["shift"] = True
    return step


def key(name: str, wait: int = 8, **extra) -> dict:
    return {"do": "key", "key": name, "wait": wait, **extra}


def hover(slot: int, wait: int = 8) -> dict:
    return {"do": "hover", "slot": slot, "wait": wait}


def esc(wait: int = 10) -> dict:
    return {"do": "escape", "wait": wait}


def wait(ticks: int) -> dict:
    return {"do": "wait", "wait": ticks}


def hot(n: int) -> str:
    return f"item replace entity @bot hotbar.{n} with"


def inv(n: int) -> str:
    return f"item replace entity @bot inventory.{n} with"


def box(n: int, pos: str = "{x} {y} {z+2}") -> str:
    return f"item replace block {pos} container.{n} with"


def lset(pos, block: str, wait: int = 2) -> dict:
    return {"do": "set", "pos": list(pos), "block": block, "wait": wait}


def lfill(pos, to, block: str, wait: int = 2) -> dict:
    return {"do": "fill", "pos": list(pos), "to": list(to), "block": block,
            "wait": wait}


def expect(note: str, wait: int = 10) -> dict:
    return {"do": "expect", "note": note, "wait": wait}


def column(x: int, z: int, y0: int, y1: int) -> list[tuple[int, int, int]]:
    return [(x, y, z) for y in range(y0, y1 + 1)]


# ---------------------------------------------------------------- catalog

def _inventory() -> list[InvScenario]:
    s: list[InvScenario] = []
    chest = HOTBAR["chest"]

    def chest_arena(*fill: str) -> list[str]:
        return ["setblock {x} {y} {z+2} chest[facing=north]", *fill]

    s.append(InvScenario(
        "chest_pickup_place",
        "Chest: pick up a stack and put it down, place single items with "
        "right clicks, swap stacks, close while carrying a stack (the "
        "server puts it back into the inventory).",
        arena=chest_arena(f"{box(0)} diamond 10", f"{box(4)} oak_log 3"),
        items=[f"{hot(0)} stone 32", f"{hot(2)} diamond 60"],
        steps=[use(), click(0), click(8), click(chest), click(9, "right"),
               click(10, "right"), click(chest), click(8), click(4),
               click(chest + 2), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "chest_right_click_split",
        "Chest: right click halves a stack (odd count), right click places "
        "one, left click on the same item merges.",
        arena=chest_arena(f"{box(0)} cobblestone 33", f"{box(1)} cobblestone 64"),
        items=[f"{hot(0)} cobblestone 20"],
        steps=[use(), click(0, "right"), click(2, "right"), click(2, "right"),
               click(3), click(0, "right"), click(1), click(1, "right"),
               click(chest, "right"), click(chest), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "chest_shift_click",
        "Chest: shift clicks from the hotbar into the chest (merging into a "
        "partial stack) and back.",
        arena=chest_arena(f"{box(0)} stone 50", f"{box(5)} iron_ingot 7"),
        items=[f"{hot(0)} stone 40", f"{hot(1)} oak_planks 64",
               f"{inv(0)} stone 64"],
        steps=[use(), click(chest, shift=True), click(chest + 1, shift=True),
               click(5, shift=True), click(0, shift=True), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "chest_drag_left",
        "Chest: left drag splits the carried stack evenly over four slots.",
        arena=chest_arena(),
        items=[f"{hot(0)} gold_ingot 30"],
        steps=[use(), click(chest), {"do": "drag", "slots": [0, 1, 2, 3]},
               click(4), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "chest_drag_right",
        "Chest: right drag puts one item in each of five slots, one of them "
        "already holding the same item.",
        arena=chest_arena(f"{box(2)} gold_ingot 5"),
        items=[f"{hot(0)} gold_ingot 30"],
        steps=[use(), click(chest),
               {"do": "drag", "slots": [0, 1, 2, 9, 10], "button": "right"},
               click(chest), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "chest_drag_many_slots",
        "Chest: left drag over 16 slots (container_click with more than 12 "
        "changed slots).",
        arena=chest_arena(),
        items=[f"{hot(0)} redstone 64"],
        steps=[use(), click(chest),
               {"do": "drag", "slots": list(range(0, 16))}, esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "chest_double_click_collect",
        "Chest: pick up one stack and double click to collect the same item "
        "from chest and inventory (PICKUP_ALL).",
        arena=chest_arena(f"{box(0)} wheat 5", f"{box(3)} wheat 20",
                          f"{box(7)} wheat_seeds 4"),
        items=[f"{hot(1)} wheat 11", f"{inv(4)} wheat 9"],
        steps=[use(), click(0), click(1), {"do": "double", "slot": 1},
               click(1), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "hotbar_number_swap",
        "Chest: number keys over chest slots swap with hotbar slots (filled "
        "and empty).",
        arena=chest_arena(f"{box(3)} emerald 12", f"{box(4)} apple 2"),
        items=[f"{hot(0)} bread 5", f"{hot(4)} iron_ingot 9"],
        steps=[use(), hover(3), key("hotbar1"), hover(4), key("hotbar3"),
               hover(5), key("hotbar5"), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "offhand_swap_in_menu",
        "Chest: the swap-offhand key over a slot (SWAP with button 40).",
        arena=chest_arena(f"{box(2)} torch 16"),
        items=[f"{hot(0)} stone 8", "item replace entity @bot weapon.offhand "
               "with shield"],
        steps=[use(), hover(2), key("swapOffhand"), hover(chest),
               key("swapOffhand"), hover(6), key("swapOffhand"), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "offhand_swap_key",
        "No menu: the swap-offhand key sends player_action "
        "SWAP_ITEM_WITH_OFFHAND; the server sends the swapped slots.",
        items=[f"{hot(0)} iron_sword", "item replace entity @bot "
               "weapon.offhand with torch 20"],
        steps=[key("swapOffhand", wait=10), wait(10), key("swapOffhand"),
               wait(10)]))

    s.append(InvScenario(
        "throw_q",
        "Chest: Q over a slot throws one item (THROW button 0), over the "
        "hotbar too.",
        arena=chest_arena(f"{box(0)} arrow 12"),
        items=[f"{hot(0)} snowball 5"],
        steps=[use(), hover(0), key("drop"), hover(0), key("drop"),
               hover(chest), key("drop"), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "throw_ctrl_q",
        "Chest: ctrl+Q over a slot throws the whole stack (THROW button 1).",
        arena=chest_arena(f"{box(0)} arrow 12"),
        items=[f"{hot(0)} snowball 5"],
        steps=[use(), hover(0), key("drop", ctrl=True), hover(chest),
               key("drop", ctrl=True), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "creative_clone",
        "Creative: middle click clones a full stack onto the cursor (CLONE), "
        "placed into an empty slot.",
        gamemode="creative",
        arena=chest_arena(f"{box(0)} oak_log 3",
                          f"{box(1)} diamond_sword[damage=5]"),
        steps=[use(), click(0, "middle"), click(9), click(1, "middle"),
               click(10), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "armor_shift_equip",
        "Player inventory screen: shift clicks equip armor from the hotbar "
        "and unequip it again.",
        items=[f"{hot(0)} iron_helmet", f"{hot(1)} diamond_chestplate",
               f"{hot(2)} leather_boots", f"{hot(3)} elytra"],
        steps=[key("inventory"), click(36, shift=True), click(37, shift=True),
               click(38, shift=True), click(39, shift=True),
               click(5, shift=True), esc()]))

    s.append(InvScenario(
        "shield_shift_to_offhand",
        "Player inventory screen: shift click moves a shield to the empty "
        "offhand, a second one stays in the inventory.",
        items=[f"{hot(0)} shield", f"{hot(1)} shield", f"{hot(2)} totem_of_undying"],
        steps=[key("inventory"), click(36, shift=True), click(37, shift=True),
               click(45, shift=True), click(38, shift=True), esc()]))

    s.append(InvScenario(
        "dispenser_shift_click",
        "Dispenser: shift clicks into the 3x3 grid and back out.",
        arena=["setblock {x} {y} {z+2} dispenser[facing=up]",
               f"{box(4)} arrow 5"],
        items=[f"{hot(0)} arrow 64", f"{hot(1)} fire_charge 3",
               f"{inv(0)} arrow 64"],
        steps=[use(), click(HOTBAR['dispenser'], shift=True),
               click(HOTBAR['dispenser'] + 1, shift=True),
               click(9, shift=True), click(0, shift=True), click(4, shift=True),
               esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "dropper_place",
        "Dropper: pick up from the hotbar, place a stack and single items.",
        arena=["setblock {x} {y} {z+2} dropper[facing=up]"],
        items=[f"{hot(0)} bone 20"],
        steps=[use(), click(HOTBAR['dispenser']), click(0, "right"),
               click(8, "right"), click(4), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "hopper_shift",
        "Hopper: shift clicks into the five slots and back.",
        arena=["setblock {x} {y} {z+2} hopper[enabled=false]",
               f"{box(1)} sand 10"],
        items=[f"{hot(0)} sand 64", f"{hot(1)} glass 64",
               f"{hot(2)} redstone 64"],
        steps=[use(), click(HOTBAR['hopper'], shift=True),
               click(HOTBAR['hopper'] + 1, shift=True),
               click(HOTBAR['hopper'] + 2, shift=True), click(1, shift=True),
               esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "shulker_rejects_shulker",
        "Shulker box: a shulker box item can neither be shift clicked nor "
        "placed into it; other items can.",
        arena=["setblock {x} {y} {z+2} shulker_box[facing=up]"],
        items=[f"{hot(0)} red_shulker_box", f"{hot(1)} flint 7"],
        steps=[use(wait=12), click(HOTBAR['shulker'], shift=True),
               click(HOTBAR['shulker']), click(0), click(HOTBAR['shulker']),
               click(HOTBAR['shulker'] + 1, shift=True), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "crafting_table_grid_place",
        "Crafting table: logs into the grid (result from the server), "
        "shift click the result.",
        arena=["setblock {x} {y} {z+2} crafting_table"],
        items=[f"{hot(0)} oak_log 3", f"{hot(1)} stick 4"],
        steps=[use(), click(HOTBAR['crafting']), click(1, "right"),
               click(HOTBAR['crafting']), wait(10), click(0, shift=True),
               wait(10), click(HOTBAR['crafting'] + 1), click(5),
               click(8, "right"), click(5), click(HOTBAR['crafting'] + 1),
               esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "furnace_shift_fuel_vs_smeltable",
        "Furnace: shift click routes coal to the fuel slot and raw iron to "
        "the input slot, a stick (fuel) to the fuel slot when it is free.",
        arena=["setblock {x} {y} {z+2} furnace[facing=north]"],
        items=[f"{hot(0)} coal 5", f"{hot(1)} raw_iron 3",
               f"{hot(2)} dirt 10", f"{hot(3)} stick 6"],
        steps=[use(), click(HOTBAR['furnace'], shift=True),
               click(HOTBAR['furnace'] + 1, shift=True),
               click(HOTBAR['furnace'] + 2, shift=True),
               click(HOTBAR['furnace'] + 3, shift=True), wait(20),
               click(0, shift=True), click(1, shift=True), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "smoker_blast_furnace_filters",
        "Smoker and blast furnace: shift click accepts only their inputs "
        "(food / ores).",
        arena=["setblock {x} {y} {z+2} smoker[facing=north]",
               "setblock {x+1} {y} {z+2} blast_furnace[facing=north]"],
        items=[f"{hot(0)} beef 2", f"{hot(1)} raw_iron 2",
               f"{hot(2)} charcoal 2"],
        steps=[use(), click(HOTBAR['furnace'], shift=True),
               click(HOTBAR['furnace'] + 1, shift=True), esc(),
               use((1, 0, 2)), click(HOTBAR['furnace'] + 1, shift=True),
               click(HOTBAR['furnace'] + 2, shift=True), esc()],
        blocks=[(0, 0, 2), (1, 0, 2)]))

    s.append(InvScenario(
        "brewing_stand_slots",
        "Brewing stand: shift click routes blaze powder (fuel), nether wart "
        "(ingredient) and water bottles (bottle slots).",
        arena=["setblock {x} {y} {z+2} brewing_stand"],
        items=[f"{hot(0)} blaze_powder 2", f"{hot(1)} nether_wart 3",
               f"{hot(2)} potion[potion_contents={{potion:\"minecraft:water\"}}]",
               f"{hot(3)} potion[potion_contents={{potion:\"minecraft:water\"}}]",
               f"{hot(4)} stone 1"],
        steps=[use(), click(HOTBAR['brewing'], shift=True),
               click(HOTBAR['brewing'] + 1, shift=True),
               click(HOTBAR['brewing'] + 2, shift=True),
               click(HOTBAR['brewing'] + 3, shift=True),
               click(HOTBAR['brewing'] + 4, shift=True), wait(10), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "beacon_payment",
        "Beacon (level 1 pyramid): one iron ingot into the payment slot, "
        "pick Speed (released over the button with ingots still on the "
        "cursor: vanilla clicks slot -1), confirm (set_beacon, then close).",
        arena=["fill {x-1} {y} {z+1} {x+1} {y} {z+3} iron_block",
               "setblock {x} {y+1} {z+2} beacon"],
        start=(0.5, 0.0, -0.5, 0.0, 0.0),
        items=[f"{hot(0)} iron_ingot 3"],
        min_settle=120,
        steps=[use((0, 1, 2)), wait(10), click(HOTBAR['beacon']), click(0, "right"),
               wait(10), {"do": "widget", "cls": "$BeaconPowerButton",
                          "index": 0},
               wait(5), {"do": "widget", "cls": "$BeaconConfirmButton"},
               wait(10)],
        blocks=[(0, 1, 2)]))

    s.append(InvScenario(
        "anvil_place",
        "Anvil: a sword and a book into the inputs, rename by typing, take "
        "the result (server sends the result and the cost).",
        arena=["setblock {x} {y} {z+2} anvil[facing=east]"],
        items=[f"{hot(0)} iron_sword[damage=40]", f"{hot(1)} iron_ingot 2",
               "xp set @bot 10 levels"],
        steps=[use(), click(HOTBAR['anvil']), click(0), wait(10),
               {"do": "type", "text": "Ab"}, wait(10),
               click(HOTBAR['anvil'] + 1, shift=True), wait(10),
               click(2, shift=True), wait(10), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "enchanting_lapis_and_button",
        "Enchanting table: shift click routes lapis to its slot, an iron "
        "pickaxe in, the first enchant button (container_button_click).",
        arena=["setblock {x} {y} {z+2} enchanting_table"],
        items=[f"{hot(0)} iron_pickaxe", f"{hot(1)} lapis_lazuli 5",
               "xp set @bot 30 levels"],
        steps=[use(), click(HOTBAR['enchanting'] + 1, shift=True),
               click(HOTBAR['enchanting'], shift=True), wait(15),
               {"do": "at", "x": 60 + 54, "y": 14 + 9}, wait(10),
               click(0, shift=True), click(1, shift=True), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "grindstone",
        "Grindstone: an enchanted sword in, take the disenchanted result.",
        arena=["setblock {x} {y} {z+2} grindstone[face=floor,facing=north]"],
        items=[f"{hot(0)} iron_sword[enchantments={{\"minecraft:sharpness\":2}}]",
               f"{hot(1)} iron_sword[damage=100]"],
        steps=[use(), click(HOTBAR['grindstone'], shift=True), wait(10),
               click(HOTBAR['grindstone'] + 1, shift=True), wait(10),
               click(2, shift=True), wait(10), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "stonecutter_button",
        "Stonecutter: stone in, pick the second recipe (button), take the "
        "result with a shift click.",
        arena=["setblock {x} {y} {z+2} stonecutter[facing=north]"],
        items=[f"{hot(0)} stone 4"],
        steps=[use(), click(HOTBAR['stonecutter'], shift=True), wait(5),
               {"do": "at", "x": 52 + 16 + 8, "y": 14 + 9}, wait(5),
               click(1), click(HOTBAR['stonecutter'] + 2), wait(5),
               click(1, shift=True), wait(5), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "loom_slots",
        "Loom: banner and dye by shift click, select a pattern (button), "
        "take the result.",
        arena=["setblock {x} {y} {z+2} loom[facing=north]"],
        items=[f"{hot(0)} white_banner", f"{hot(1)} red_dye 2"],
        steps=[use(), click(HOTBAR['loom'], shift=True),
               click(HOTBAR['loom'] + 1, shift=True), wait(5),
               {"do": "at", "x": 60 + 14 + 7, "y": 13 + 7}, wait(5),
               click(3, shift=True), wait(5), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "smithing_template",
        "Smithing table: template, diamond sword and netherite ingot by "
        "shift click; take the netherite sword.",
        arena=["setblock {x} {y} {z+2} smithing_table"],
        items=[f"{hot(0)} netherite_upgrade_smithing_template",
               f"{hot(1)} diamond_sword", f"{hot(2)} netherite_ingot",
               f"{hot(3)} stick"],
        steps=[use(), click(HOTBAR['smithing'], shift=True),
               click(HOTBAR['smithing'] + 1, shift=True),
               click(HOTBAR['smithing'] + 3, shift=True),
               click(HOTBAR['smithing'] + 2, shift=True), wait(10),
               click(3, shift=True), wait(5), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "cartography",
        "Cartography table: a filled map (made by using an empty map) and "
        "paper; take the zoomed map.",
        arena=["setblock {x} {y} {z+2} cartography_table"],
        items=[f"{hot(0)} map", f"{hot(1)} paper 3"],
        prep=[{"do": "use_item", "wait": 10}, wait(20)],
        steps=[use(), click(HOTBAR['cartography'], shift=True),
               click(HOTBAR['cartography'] + 1, shift=True), wait(10),
               click(2, shift=True), wait(5), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "lectern_buttons",
        "Lectern with a written book: next page, previous page, take the "
        "book (container_button_click 2, 1, 3).",
        arena=["setblock {x} {y} {z+2} lectern[facing=north,has_book=true]"
               "{Book:{id:\"minecraft:written_book\",count:1,components:{"
               "\"minecraft:written_book_content\":{title:\"t\",author:\"a\","
               "pages:[\"one\",\"two\",\"three\"]}}}}"],
        steps=[use(wait=12), {"do": "widget", "cls": "PageButton", "index": 0},
               {"do": "widget", "cls": "PageButton", "index": 0},
               {"do": "widget", "cls": "PageButton", "index": 1},
               {"do": "widget", "cls": "Button", "index": 1, "exact": True},
               wait(10)],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "merchant_select_trade",
        "Villager: open trading, select the second offer (moves the payment "
        "into the trade slots), take the result.",
        arena=["summon villager {x+0.5} {y} {z+2.5} {NoAI:1b,Invulnerable:1b,"
               "Silent:1b,Rotation:[180f,0f],VillagerData:{profession:"
               "\"minecraft:farmer\",level:2,type:\"minecraft:plains\"},"
               "Offers:{Recipes:[{buy:{id:\"minecraft:wheat\",count:20},"
               "sell:{id:\"minecraft:emerald\",count:1},maxUses:16,xp:2,"
               "priceMultiplier:0.05f},{buy:{id:\"minecraft:emerald\",count:1},"
               "sell:{id:\"minecraft:bread\",count:6},maxUses:16,xp:1,"
               "priceMultiplier:0.05f}]}}"],
        items=[f"{hot(0)} emerald 5", f"{hot(1)} wheat 30"],
        steps=[{"do": "use_entity", "type": "villager", "wait": 10}, wait(10),
               {"do": "widget", "cls": "TradeOfferButton", "index": 1},
               wait(10), click(2, shift=True), wait(10),
               {"do": "widget", "cls": "TradeOfferButton", "index": 0},
               wait(10), click(2), click(HOTBAR['merchant'] + 2), wait(10),
               esc()]))

    s.append(InvScenario(
        "max_stack_size_component",
        "Chest: stacks with a max_stack_size component merge only up to it.",
        arena=chest_arena(f"{box(0)} stone[max_stack_size=8] 5",
                          f"{box(1)} ender_pearl 10"),
        items=[f"{hot(0)} stone[max_stack_size=8] 8",
               f"{hot(1)} ender_pearl[max_stack_size=64] 30"],
        steps=[use(), click(chest), click(0), click(2), click(chest + 1),
               click(1), click(3), click(chest + 1, shift=True), esc()],
        blocks=[(0, 0, 2)]))

    s.append(InvScenario(
        "container_set_data_furnace_progress",
        "Furnace smelting raw iron with coal: container_set_data updates of "
        "burn time and progress while the menu is open.",
        arena=["setblock {x} {y} {z+2} furnace[facing=north]",
               f"{box(0)} raw_iron 3", f"{box(1)} coal 1"],
        steps=[use(), wait(100), wait(100), click(2, shift=True), wait(40),
               esc()],
        blocks=[(0, 0, 2)]))

    # hand keys
    s.append(InvScenario(
        "hotbar_select_tick",
        "No menu: number keys select hotbar slots; set_carried_item goes "
        "out on the next tick.",
        items=[f"{hot(0)} stone 1", f"{hot(3)} dirt 1"],
        steps=[key("hotbar4"), wait(5), key("hotbar9"), key("hotbar1", wait=1),
               wait(5)]))

    s.append(InvScenario(
        "use_item_hand_order",
        "No menu, nothing targeted: the use key tries MAIN_HAND (a stick) "
        "then OFF_HAND (snowballs, thrown).",
        start=(0.5, 0.0, 0.5, 0.0, -60.0),
        items=[f"{hot(0)} stick", "item replace entity @bot weapon.offhand "
               "with snowball 4"],
        steps=[key("use", wait=10), wait(10)]))

    s.append(InvScenario(
        "release_use_item",
        "No menu: hold use with a shield (use_item), release it "
        "(player_action RELEASE_USE_ITEM).",
        start=(0.5, 0.0, 0.5, 0.0, -60.0),
        items=[f"{hot(0)} shield"],
        steps=[key("use", press="down", wait=10), wait(15),
               key("use", press="up", wait=1), wait(10)]))

    s.append(InvScenario(
        "drop_key",
        "No menu: the drop key drops one item (DROP_ITEM), ctrl+drop the "
        "stack (DROP_ALL_ITEMS).",
        items=[f"{hot(0)} cobblestone 16", f"{hot(1)} dirt 5"],
        steps=[key("drop", wait=10), wait(5), key("hotbar2"), wait(3),
               key("drop", ctrl=True), wait(10)]))

    s.append(InvScenario(
        "pick_block_packet",
        "No menu: the pick key on a block held in the inventory "
        "(pick_item_from_block); the server moves it to the hotbar.",
        arena=["setblock {x} {y+1} {z+2} bookshelf"],
        items=[f"{hot(0)} stick", f"{inv(5)} bookshelf 7"],
        steps=[key("pickItem", wait=10), wait(15)],
        blocks=[(0, 1, 2)]))

    s.append(InvScenario(
        "creative_set_slot",
        "Creative inventory screen (first tab): items from the item list onto "
        "hotbar slots (set_creative_mode_slot per changed slot), one taken "
        "back and dropped outside the window (slot -1), half a stack moved. "
        "The screen's carried stack is client-only (annotated, not expected).",
        gamemode="creative",
        items=[f"{hot(4)} apple 3"],
        steps=[key("inventory", wait=10), wait(10), click(0), click(45),
               click(1, shift=True), click(46), click(45), {"do": "outside"},
               click(49, "right"), click(50), esc()]))

    return s


def _light() -> list[InvScenario]:
    s: list[InvScenario] = []
    near = [(0, 0, 0), (1, 0, 0), (3, 0, 0), (0, 1, 0), (0, 0, 5), (-6, 0, 0),
            (0, 4, 2), (2, 0, -3), (7, 0, 7), (0, -1, 0)]

    s.append(InvScenario(
        "torch_place_remove", "Client places a torch on the grass and "
        "removes it again.", kind="light",
        probes=near,
        steps=[lset((0, 0, 0), "torch", wait=10), expect("torch placed"),
               lset((0, 0, 0), "air"), expect("torch removed")]))

    s.append(InvScenario(
        "glowstone_cluster", "Client places glowstone blocks in a cluster "
        "and removes one.", kind="light",
        probes=near + [(2, 2, 2), (-2, 1, -2)],
        steps=[lset((0, 0, 0), "glowstone", wait=10), lset((1, 1, 0), "glowstone"),
               lset((-1, 2, 1), "glowstone"), expect("cluster"),
               lset((1, 1, 0), "air"), expect("one removed")]))

    roof = [(x, y, z) for x in (-2, 0, 2) for z in (-2, 0, 2) for y in (0, 2)]
    s.append(InvScenario(
        "roof_open_close", "A 7x7 stone roof three blocks up (server built); "
        "the client opens a hole in the middle, widens it and closes it.", kind="light",
        arena=["fill {x-3} {y+3} {z-3} {x+3} {y+3} {z+3} stone"],
        probes=roof + [(0, 4, 0), (4, 0, 0)],
        steps=[lset((0, 3, 0), "air", wait=10), expect("hole open"),
               lfill((-1, 3, -1), (1, 3, 1), "air"), expect("3x3 open"),
               lfill((-1, 3, -1), (1, 3, 1), "stone"), expect("closed")]))

    s.append(InvScenario(
        "cave_sky_dark", "A closed stone box (server built): no sky light "
        "inside; client opens one wall block, then a torch inside.",
        kind="light",
        arena=["fill {x-3} {y} {z-3} {x+3} {y+4} {z+3} stone",
               "fill {x-2} {y} {z-2} {x+2} {y+3} {z+2} air"],
        probes=[(0, 0, 0), (2, 3, 2), (-2, 0, -2), (0, 2, 0), (2, 0, 0),
                (3, 1, 0), (4, 1, 0)],
        steps=[expect("closed box", wait=5), lset((3, 1, 0), "air", wait=5),
               expect("wall opened"), lset((-2, 0, -2), "torch"),
               expect("torch inside"), lset((3, 1, 0), "stone"),
               expect("closed again")]))

    s.append(InvScenario(
        "water_attenuation", "A 3-deep water pool (server built): sky and "
        "torch light through water; client adds a water column.",
        kind="light",
        arena=["fill {x-3} {y-3} {z-3} {x+3} {y-1} {z+3} stone",
               "fill {x-2} {y-3} {z-2} {x+2} {y-1} {z+2} water"],
        probes=[(0, -1, 0), (0, -2, 0), (0, -3, 0), (2, -3, 2), (0, 0, 0),
                (0, 3, 0), (0, 2, 0), (0, 1, 0)],
        steps=[expect("pool", wait=5), lfill((0, 0, 0), (0, 3, 0), "water"),
               expect("water column"), lset((1, -3, 1), "sea_lantern"),
               expect("sea lantern under water"),
               lfill((0, 0, 0), (0, 3, 0), "air"), expect("column removed")]))

    s.append(InvScenario(
        "leaves_glass", "Leaves and glass roofs (server built): leaves "
        "dampen sky light, glass does not; client swaps them.",
        kind="light",
        arena=["fill {x-3} {y+3} {z-3} {x-1} {y+3} {z+3} oak_leaves[persistent=true]",
               "fill {x+1} {y+3} {z-3} {x+3} {y+3} {z+3} glass"],
        probes=[(-2, 2, 0), (-2, 0, 0), (2, 2, 0), (2, 0, 0), (0, 0, 0),
                (-2, 2, -2)],
        steps=[expect("leaves left, glass right", wait=5),
               lfill((-3, 3, -3), (-1, 3, 3), "glass"), expect("all glass"),
               lfill((1, 3, -3), (3, 3, 3), "oak_leaves[persistent=true]"),
               expect("swapped")]))

    s.append(InvScenario(
        "slab_stairs_occlusion", "Slabs and stairs as roofs over a torch "
        "(face occlusion by shape).",
        kind="light",
        arena=["fill {x-3} {y+2} {z-3} {x+3} {y+2} {z+3} stone_slab[type=bottom]",
               "fill {x-3} {y+2} {z+4} {x+3} {y+2} {z+6} oak_stairs[facing=north]"],
        probes=[(0, 1, 0), (0, 0, 0), (0, 3, 0), (0, 2, 0), (0, 1, 5),
                (0, 2, 5), (0, 3, 5)],
        steps=[expect("bottom slab roof", wait=5),
               lset((0, 1, 0), "torch"), expect("torch under slab"),
               lfill((-3, 2, -3), (3, 2, 3), "stone_slab[type=top]"),
               expect("top slab roof"),
               lfill((-3, 2, -3), (3, 2, 3), "stone_slab[type=double]"),
               expect("double slab roof"),
               lset((0, 1, 5), "torch"), expect("torch under stairs")]))

    s.append(InvScenario(
        "lava_light", "Client places lava (emission 15) in a stone basin "
        "and removes it.",
        kind="light",
        arena=["fill {x-1} {y-1} {z-1} {x+1} {y-1} {z+1} stone"],
        probes=near,
        steps=[lset((0, 0, 0), "lava", wait=10), expect("lava"),
               lset((0, 0, 0), "air"), expect("lava removed")]))

    s.append(InvScenario(
        "cross_chunk_update", "Glowstone at x=15 of a chunk lights the "
        "neighbouring chunk; a wall across the border blocks it.",
        kind="light",
        probes=[(-1, 0, 0), (0, 0, 0), (1, 0, 0), (-5, 0, 0), (5, 0, 0),
                (-1, 0, 3), (2, 2, 0)],
        steps=[lset((-1, 0, 0), "glowstone", wait=10), expect("glowstone at x=15 of chunk"),
               lfill((0, 0, -3), (0, 3, 3), "stone"), expect("wall in the next chunk"),
               lfill((0, 0, -3), (0, 3, 3), "air"), expect("wall removed"),
               lset((-1, 0, 0), "air"), expect("glowstone removed")]))

    s.append(InvScenario(
        "light_update_packet_apply", "The server places and removes glowstone "
        "(console) in a chunk on the border of the player's tracked area: "
        "the client applies block_update and light_update packets.",
        kind="light",
        start=(0.5, 0.0, -16.0 * BORDER_CHUNKS + 8.5, 0.0, 0.0),
        probes=near,
        steps=[{"do": "server", "cmd": "setblock {x} {y} {z} glowstone",
                "wait": 10}, expect("after server glowstone", wait=40),
               {"do": "server", "cmd": "setblock {x} {y} {z} air", "wait": 5},
               expect("after server removal", wait=40)]))
    return s


def _inventory_late() -> list[InvScenario]:
    """Inventory scenarios added after the light ones: a scenario's spot
    follows its index in the catalog, so new ones go last."""
    s: list[InvScenario] = []
    crafter = HOTBAR["crafter"]
    s.append(InvScenario(
        "crafter_slot_toggle",
        "Crafter: clicks on empty grid slots disable and enable them "
        "(container_slot_state_changed before the container_click), a "
        "carried stack enables a disabled slot and is placed, a number key "
        "enables one only with a hotbar item; the server shows the recipe "
        "result (sticks) in the result slot, a shift click skips disabled "
        "slots, a redstone block triggers the crafter (no recipe left).",
        arena=["setblock {x} {y} {z+2} crafter[orientation=north_up]",
               f"{box(8)} cobblestone 3"],
        items=[f"{hot(0)} oak_planks 16", f"{hot(1)} cobblestone 8",
               f"{hot(3)} stone 3"],
        steps=[use(), click(0), click(2), click(0), click(crafter), click(2),
               click(2), click(8, shift=True), click(1, "right"),
               click(4, "right"), wait(10), click(45), click(crafter),
               click(6), hover(6), key("hotbar3"), hover(6), key("hotbar2"),
               click(6, shift=True), click(5), click(crafter + 3, shift=True),
               wait(10),
               {"do": "server", "cmd": "setblock {x+1} {y} {z+2} redstone_block",
                "wait": 8},
               wait(20), click(2), esc()],
        blocks=[(0, 0, 2), (1, 0, 2)]))

    for rows in (2, 4, 5):
        menu = f"generic_9x{rows}"
        hotbar = HOTBAR[menu]
        last = rows * 9 - 1
        drag = [1 + 9 * r for r in range(rows)]
        s.append(InvScenario(
            f"{menu}_injected",
            f"Chest-like menu with {rows} rows (no vanilla block opens one; "
            "the recorder injects open_screen and container_set_content, the "
            "server ignores the clicks): shift clicks both ways, a drag down "
            "a column over every row, number key and offhand swaps, Q and "
            "ctrl+Q, a double click that gathers into the cursor, a drop "
            "outside the window.",
            items=[f"{hot(0)} diamond 20", f"{hot(1)} stone 64",
                   f"{hot(2)} oak_log 5", f"{hot(4)} apple 3",
                   f"{inv(0)} stone 30", f"{inv(5)} apple 2"],
            steps=[{"do": "inject", "menu": menu, "id": 101,
                    "items": {"0": "diamond 10", "4": "stone 40",
                              str(last): "oak_log 3", "9": "apple 5"}},
                   click(hotbar, shift=True), click(4, shift=True),
                   click(last), click(hotbar + 2), click(hotbar + 1),
                   {"do": "drag", "slots": drag}, click(hotbar + 1),
                   hover(1), key("hotbar1"), hover(2), key("swapOffhand"),
                   hover(10), key("drop"), hover(10), key("drop", ctrl=True),
                   click(9), click(12), {"do": "double", "slot": 12},
                   click(12), click(hotbar + 2), {"do": "outside"}, esc()]))

    # mounts: sneak + use on a tamed adult opens its inventory
    # (AbstractHorse/AbstractNautilus.mobInteract, usingSecondaryAction)
    mount = ",NoAI:1b,Invulnerable:1b,Silent:1b,Rotation:[180f,0f]}"
    horse = HOTBAR["horse"]
    s.append(InvScenario(
        "horse_mount_inventory",
        "Tamed horse, sneak + use: mount_screen_open (0 columns); shift "
        "clicks put a saddle and iron horse armor on, a diamond armor swaps "
        "with the iron one, stone is refused by both armor slots, the saddle "
        "comes back with a shift click and the armor with a number key.",
        arena=["summon horse {x+0.5} {y} {z+2.5} {Tame:1b" + mount],
        items=[f"{hot(0)} saddle", f"{hot(1)} iron_horse_armor",
               f"{hot(2)} diamond_horse_armor", f"{hot(3)} stone 10"],
        steps=[key("sneak", press="down", wait=8), wait(5),
               {"do": "use_entity", "type": "horse", "wait": 10}, wait(10),
               click(horse, shift=True), click(horse + 1, shift=True),
               click(horse + 2), click(1), click(horse + 2), click(horse + 3),
               click(0), click(1), click(horse + 3), click(0, shift=True),
               hover(1), key("hotbar5"), esc(),
               key("sneak", press="up", wait=5)]))

    donkey = HOTBAR["donkey_chest"]
    s.append(InvScenario(
        "donkey_chest_mount_inventory",
        "Tamed donkey with a chest, sneak + use: mount_screen_open with 5 "
        "columns; the saddle goes on, horse armor (a donkey cannot wear it) "
        "and stone go into the chest, back out again, the body slot refuses "
        "the armor.",
        arena=["summon donkey {x+0.5} {y} {z+2.5} {Tame:1b,ChestedHorse:1b"
               + mount],
        items=[f"{hot(0)} saddle", f"{hot(1)} iron_horse_armor",
               f"{hot(2)} diamond_horse_armor", f"{hot(3)} stone 10"],
        steps=[key("sneak", press="down", wait=8), wait(5),
               {"do": "use_entity", "type": "donkey", "wait": 10}, wait(10),
               click(donkey, shift=True), click(donkey + 1, shift=True),
               click(donkey + 3, shift=True), click(2, shift=True),
               click(donkey + 2), click(1), click(donkey + 2),
               click(0, shift=True), esc(),
               key("sneak", press="up", wait=5)]))

    nautilus = HOTBAR["nautilus"]
    s.append(InvScenario(
        "nautilus_mount_inventory",
        "Tamed nautilus (an owner UUID makes it tame), sneak + use: the "
        "NautilusInventoryMenu; saddle and iron nautilus armor go on with "
        "shift clicks, horse armor is refused by the body slot, both come "
        "back off.",
        arena=["summon nautilus {x+0.5} {y} {z+2.5} {Owner:[I;1,2,3,4]"
               + mount],
        items=[f"{hot(0)} saddle", f"{hot(1)} iron_nautilus_armor",
               f"{hot(2)} iron_horse_armor", f"{hot(3)} stone 10"],
        steps=[key("sneak", press="down", wait=8), wait(5),
               {"do": "use_entity", "type": "nautilus", "wait": 10},
               wait(10), click(nautilus, shift=True),
               click(nautilus + 1, shift=True), click(nautilus + 2), click(1),
               click(nautilus + 2), click(1, shift=True), click(0, shift=True),
               esc(), key("sneak", press="up", wait=5)]))

    return s


def _catalog() -> list[InvScenario]:
    scenarios = _inventory() + _light() + _inventory_late()
    for index, scenario in enumerate(scenarios):
        scenario.index = index
        if scenario.kind == "light" and scenario.start == DEFAULT_START:
            # the player waits away from the blocks the scenario changes
            scenario.start = (0.5, 0.0, -10.5, 0.0, 0.0)
    return scenarios


SCENARIOS = _catalog()


def select(names: list[str]) -> list[InvScenario]:
    if not names:
        return list(SCENARIOS)
    by_name = {s.name: s for s in SCENARIOS}
    unknown = [n for n in names if n not in by_name]
    if unknown:
        raise SystemExit(f"unknown scenarios: {', '.join(unknown)}")
    return [by_name[n] for n in names]
