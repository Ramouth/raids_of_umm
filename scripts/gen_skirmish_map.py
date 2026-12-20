#!/usr/bin/env python3
"""
gen_skirmish_map.py — the mirrored skirmish map "Wide River", at HoMM3 distances.

The map has two mirror lines, so first-move fairness holds by construction:

  * the RIVER line (the middle column, q = 0) swaps the two sides: the west half's
    ground is the east half's ground reflected, so every cell on the river (the
    centre isle, the two fords) is exactly as far from one start as from the other;
  * the ROAD line (screen row Y = 0, through both homes and the centre) swaps north
    and south inside each half, so the north ford is exactly as far from a home as
    the south ford.

The generator builds the NORTH-WEST QUARTER, reflects it across the road line into
the west half, and turns the west half half a circle, (q, r) -> (-q, -r), into the
east half; with both reflections that also reflects it across the river. The GROUND
has all four symmetries; the OBJECTS only the half-turn (each side's north holds a
neutral town where its south holds an obsidian vent, so the two sides are equal but
north and south are not). Writes

    data/maps/skirmish_wide_river.json              (version-1 map + root "skirmish")
    data/maps/skirmish_wide_river.encounters.json   (the neutral guards, by object name)

and then CHECKS what it wrote (see check()); any failure exits non-zero.

The shape (west half; the east half is the same turned half a circle):

    The home town sits on the road line, five columns from the west rim, in a yard.
    Behind it: a free sawmill (north) and a lightly guarded quarry (south).
    Two lanes (north and south) leave the yard eastward and meet again before the
    centre: a ring of road round a rock, a camp on each lane, a gold mine off each.
    Where they meet stands the GATE, the side's own heavy guard on the way to the
    centre isle (the shared crystal mine). Past the isle stands the enemy's gate.
    Two side roads leave the yard north and south. Each passes a fork with a neutral
    town (north) or an obsidian vent (south), a dead-end camp, a second sawmill
    (north) or quarry (south), then the side road's guard, then the river bank. The
    ford is an isle in the river with a contested obsidian vent and its own guard.

The seed bends the roads (so path lengths change with it, equally for both sides,
and equally north and south) and picks the blocked terrain; the sites and the
guards are authored below.

Coordinates: axial (q, r), flat-top hexes. Screen x grows with q; screen row is
Y = r + q/2. Sites are written as (q, Y) and converted, as in gen_north_map.py.

Usage:  python3 scripts/gen_skirmish_map.py [--seed N] [--out DIR] [--data DIR] [--check] [--sim [PATH]] [--sketch]
        --check   verify the files already in --out against this generator, write nothing
        --sim     also fight every guard tier in battle_sim and check it sits in its tier
        --sketch  print the map as text
"""
import argparse
import heapq
import json
import re
import subprocess
import sys
from collections import Counter, deque
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NAME = "Wide River"
STEM = "skirmish_wide_river"
RADIUS = 25
DEFAULT_SEED = 1
WOBBLE = 0.6          # how far the seed may bend a road off the straight line
MOVES_PER_DAY = 10.0  # Side::DEFAULT_MOVES (src/adventure/Side.h)

# (passable, moveCost): mirrors terrainDefaultMoveCost() in src/world/MapTile.h.
TERRAIN = {
    "grass":    (True,  1.0),
    "forest":   (False, 1.5),
    "mountain": (False, 2.0),
    "lake":     (False, 0.0),
    "river":    (False, 0.0),
}
DIRS = [(1, 0), (1, -1), (0, -1), (-1, 0), (-1, 1), (0, 1)]

# The sides, in turn order. factionId 1 is the first side, 3 the second (2 is the war-bands').
WEST = {"faction": 1, "roster": "cruths"}
EAST = {"faction": 3, "roster": "symmachy"}
SWAP_FACTION = {1: 3, 3: 1}
SWAP_KIND = {WEST["roster"]: EAST["roster"], EAST["roster"]: WEST["roster"]}

RIVER_HALF_WIDTH = 1  # the river covers columns q = -1, 0, 1
FORD_Y = -21          # the north ford isle is centred on (0, Y=-21); the south one on (0, +21)

# ── The north-west quarter ───────────────────────────────────────────────────
# Nodes: name -> (q, Y), Y <= 0. Roads are routed between them over cells with
# q <= -2 and Y <= -1 (the road line itself is kept clear except at the ends, so
# a road never runs beside its own reflection).
NODES = {
    "home":       (-22,   0.0),   # on the road line
    "wood":       (-24,  -4.0),   # slot A: sawmill (north) / quarry (south)
    "lane_bend":  (-16,  -5.0),
    "lane_mid":   (-10,  -5.0),
    "gate_way":   (-7,   -0.5),   # in the gate's zone
    "gold":       (-14,  -2.0),   # slot B: a gold mine off each lane, inside the ring
    "side_out":   (-22,  -7.0),
    "fork":       (-16, -11.0),
    "site":       (-20, -14.0),   # slot T: neutral town (north) / obsidian vent (south)
    "camp":       (-11, -10.5),   # slot X: a dead-end camp
    "outer_fork": (-9,  -14.5),
    "outer":      (-13, -17.5),   # slot D: second sawmill (north) / second quarry (south)
    "bank_way":   (-3,  -20.5),
}
# Small clearings round sites (radius in hexes), carved before the roads.
CLEARINGS = {"home": 2, "site": 1, "outer": 1, "camp": 1,
             "lane_mid": 1, "fork": 1, "outer_fork": 1, "side_out": 1, "bank_way": 1}
# Roads in carving order: (from, to, guard key or None). A guard key names a slot
# whose guard stands on this road: on the last hex before the target's clearing.
ROADS = [
    ("home",       "lane_bend",  "lane"),
    ("lane_bend",  "gold",       "gold"),
    ("lane_bend",  "lane_mid",   None),
    ("lane_mid",   "gate_way",   None),
    ("lane_mid",   "camp",       None),          # the camp stands at the dead end itself
    ("home",       "side_out",   None),
    ("side_out",   "fork",       None),
    ("fork",       "site",       "site"),
    ("fork",       "outer_fork", None),
    ("outer_fork", "outer",      "outer"),
    ("outer_fork", "bank_way",   "side"),
    ("home",       "wood",       "wood"),
]
# Hand-placed cells (q, Y): the way from the gate to the centre isle and the
# bank before the ford. Their reflections are carved with them.
BRIDGE = [(-6, 0.0), (-5, -0.5), (-4, 0.0), (-3, -0.5), (-2, 0.0), (-2, FORD_Y)]
GATE = (-6, 0.0)                 # the side's own gate, on the road line

# What each quarter slot holds: slot -> (north holder, south holder). A holder is
# (site type or None, west name, east name, guard key or None). Guard keys index
# GUARDS below; None = no guard.
SLOTS = {
    "wood":  (("sawmill",       "West Sawmill",        "East Sawmill",        None),
              ("quarry",        "West Quarry",         "East Quarry",         "light")),
    "lane":  ((None,            "West North Lane",     "East South Lane",     "lane"),
              (None,            "West South Lane",     "East North Lane",     "lane")),
    "gold":  (("gold_mine",     "West Hill Gold Mine", "East Hill Gold Mine", "moderate"),
              ("gold_mine",     "West Vale Gold Mine", "East Vale Gold Mine", "moderate")),
    "site":  (("town",          "Westmoor Town",       "Eastmoor Town",       "town"),
              ("obsidian_vent", "West Vent",           "East Vent",           "obsidian")),
    "camp":  ((None,            "West Hill Barrow",    "East Hill Barrow",    "barrow"),
              (None,            "West Vale Barrow",    "East Vale Barrow",    "barrow")),
    "outer": (("sawmill",       "West Far Sawmill",    "East Far Sawmill",    "outer"),
              ("quarry",        "West Far Quarry",     "East Far Quarry",     "outer")),
    "side":  ((None,            "West North Road",     "East South Road",     "side"),
              (None,            "West South Road",     "East North Road",     "side")),
}
# Guard names by slot and north/south: the site's guard is "<guard name>".
GUARD_NAMES = {
    ("wood", 1):  ("West Quarry Wolves",     "East Quarry Wolves"),
    ("lane", 0):  ("West North Lane Wolves", "East South Lane Wolves"),
    ("lane", 1):  ("West South Lane Wolves", "East North Lane Wolves"),
    ("gold", 0):  ("West Hill Brigands",     "East Hill Brigands"),
    ("gold", 1):  ("West Vale Brigands",     "East Vale Brigands"),
    ("site", 0):  ("Westmoor Trolls",        "Eastmoor Trolls"),
    ("site", 1):  ("West Vent Wights",       "East Vent Wights"),
    ("camp", 0):  ("West Hill Barrow Dead",  "East Hill Barrow Dead"),
    ("camp", 1):  ("West Vale Barrow Dead",  "East Vale Barrow Dead"),
    ("outer", 0): ("West Far Sawmill Bears", "East Far Sawmill Bears"),
    ("outer", 1): ("West Far Quarry Bears",  "East Far Quarry Bears"),
    ("side", 0):  ("West North Road Trolls", "East South Road Trolls"),
    ("side", 1):  ("West South Road Trolls", "East North Road Trolls"),
}
GATE_NAMES = ("West Gate Treants", "East Gate Treants")
CENTRE = ("crystal_mine", "Isle Crystal Mine")
# The fords sit on the river line: north ford objects mirror into south ford objects.
FORD_OBJECTS = [   # (type, (q, Y) on the north ford, north name, south name, guard key)
    ("obsidian_vent", (0, FORD_Y - 1), "North Ford Vent",   "South Ford Vent",   None),
    ("guard",         (0, FORD_Y),     "North Ford Wights", "South Ford Wights", "ford"),
]

# Guard tiers, weak near home and strong at the centre. All of it is a proposal for
# the designer. `edge` is the army that only just wins reliably (>= 95 of 100 battles,
# both rosters), as (unit, k):
#   ("start", k)  k starting armies (one week's growth of each STARTING dwelling:
#                 what a side rides out with; 2 = that plus day 1's recruits)
#   ("week", k)   k weeks of growth of ALL FIVE dwellings at base rate (no Hillfort
#                 / Acropolis). A fully built town (High Seat / Long Walls, growth
#                 +100%: AdventureSession::growthBonus takes the best, not the sum)
#                 grows 2 of these a week.
# The counts were found with godot/native/build/battle_sim (CombatAI on both sides,
# 200 battles, field layout): the largest camp of each mix that BOTH rosters beat at
# least 95 times in 100 with the edge army. `--sim` measures it again and fails if a
# camp has drifted out of its tier.
TIERS = {
    "light":    {"edge": ("start", 0.5),  "guards": [("grey_wolf", 8)],                               "reward": {"Gold": 200}},
    "lane":     {"edge": ("start", 0.5),  "guards": [("grey_wolf", 8)],                               "reward": {"Gold": 200}},
    "moderate": {"edge": ("start", 1.0),  "guards": [("brigand", 6), ("grey_wolf", 6)],               "reward": {"Gold": 400}},
    "town":     {"edge": ("start", 2.0),  "guards": [("forest_troll", 4), ("brigand", 8)],            "reward": {"Gold": 600}},
    "obsidian": {"edge": ("start", 2.0),  "guards": [("barrow_wight", 9), ("skeleton_warrior", 27)],  "reward": {"Gold": 600}},
    "barrow":   {"edge": ("week", 0.75),  "guards": [("barrow_wight", 10), ("skeleton_warrior", 30)], "reward": {"Gold": 1500}},
    "outer":    {"edge": ("week", 0.75),  "guards": [("highland_bear", 14)],                          "reward": {"Gold": 800}},
    "side":     {"edge": ("week", 1.25),  "guards": [("forest_troll", 9), ("highland_bear", 9)],      "reward": {"Gold": 1500}},
    "ford":     {"edge": ("week", 1.25),  "guards": [("forest_troll", 7), ("barrow_wight", 14)],      "reward": {"Gold": 1500}},
    "gate":     {"edge": ("week", 4.0),   "guards": [("ancient_treant", 7), ("forest_troll", 21)],    "reward": {"Gold": 3000}},
}
TIER_ORDER = ["light", "lane", "moderate", "town", "obsidian", "barrow", "outer", "side", "ford", "gate"]
SIM_RUNS = 200
SIM_WINS_AT_EDGE = 95.0      # percent: both rosters must win this often at the edge ...
SIM_WINS_AT_HALF = 50.0      # ... and at most one of them this often with half of it
CLEAR_MARGIN = 1.5           # Rivals.cpp: the AI attacks a camp only when this much stronger
# What a guard must stand in front of: the site is out of reach unless you enter its zone.
GATED_SLOTS = ["wood", "gold", "site", "outer"]
ROUTE_KEYS = ["side", "gate"]   # the guards on the three ways across: two side roads and the gate
# Rush levels for the "how soon at the enemy town" check: the strongest tier an army beats.
RUSH = [("a starting army with day 1's recruits (2 starting armies)", "obsidian"),
        ("an army that beats the side roads and fords (1.25 weeks of base growth)", "ford"),
        ("an army that beats the gates", "gate")]
EARLIEST_ENEMY_DAY = 8       # no route may reach the enemy town before this day with the first level
RUSH_MAX_WIN = 5.0           # percent: the day-1 army may win at most this often against a camp on a way across
ROUTE_TIERS = ["side", "ford", "gate"]   # the camps that stand on the three ways across


# ── Hex helpers ──────────────────────────────────────────────────────────────
def ring(c):
    return max(abs(c[0]), abs(c[1]), abs(c[0] + c[1]))


def at(q, y):
    """(q, screen-row Y) -> axial (q, r)."""
    return (q, round(y - q / 2))


def row(c):
    return c[1] + c[0] / 2


def mirror(c):
    """Half a turn about the centre: swaps the sides."""
    return (-c[0], -c[1])


def tau(c):
    """Reflection across the road line (Y -> -Y): swaps north and south in a half."""
    return (c[0], -c[1] - c[0])


def sigma(c):
    """Reflection across the river (q -> -q): swaps the sides, keeps north north."""
    return (-c[0], c[1] + c[0])


def dist(a, b):
    dq, dr = a[0] - b[0], a[1] - b[1]
    return max(abs(dq), abs(dr), abs(dq + dr))


def neighbours(c):
    return [(c[0] + dq, c[1] + dr) for dq, dr in DIRS]


def disc(c, radius):
    return {(c[0] + dq, c[1] + dr) for dq in range(-radius, radius + 1)
            for dr in range(-radius, radius + 1) if dist((0, 0), (dq, dr)) <= radius}


def noise(q, r, seed):
    """Deterministic 0..1 hash noise (no external deps), as in gen_north_map.py."""
    h = (q * 374761393 + r * 668265263 + seed * 1442695040888963407) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFF) / 0xFFFF


def smooth(q, r, seed, scale=3):
    total = 0.0
    for dq in range(-1, 2):
        for dr in range(-1, 2):
            total += noise((q + dq * scale) // scale, (r + dr * scale) // scale, seed)
    return total / 9


class Fail(Exception):
    pass


# ── Build ────────────────────────────────────────────────────────────────────
def route(a, b, carved, seed, slack_a, slack_b):
    """Cheapest road a -> b over the north-west quarter's interior.
    A new hex may not touch an older road except close to its own two ends, so
    roads stay one hex wide and never join where no fork was authored."""
    def allowed(c):
        if c == b:
            return True
        near = dist(c, a) <= slack_a or dist(c, b) <= slack_b
        if c[0] > -RIVER_HALF_WIDTH - 1 or ring(c) >= RADIUS:
            return False
        if row(c) > 0 or (row(c) > -1 and not near):
            return False
        if near:
            return True
        return c not in carved and not any(n in carved for n in neighbours(c))
    best, prev, pq = {a: 0.0}, {}, [(0.0, a)]
    while pq:
        cost, cell = heapq.heappop(pq)
        if cell == b:
            path = [cell]
            while cell in prev:
                cell = prev[cell]
                path.append(cell)
            return path[::-1]
        if cost > best[cell]:
            continue
        for nxt in neighbours(cell):
            if not allowed(nxt):
                continue
            nc = cost + 1.0 + WOBBLE * noise(nxt[0], nxt[1], seed + 3)
            if nc < best.get(nxt, 1e9):
                best[nxt], prev[nxt] = nc, cell
                heapq.heappush(pq, (nc, nxt))
    raise Fail(f"seed {seed}: no room for the road {a} -> {b}; try another seed")


def build_quarter(seed):
    """The north-west quarter: its carved cells (with their reflections across the
    road line where the cell is on or next to it) and its guard cells by slot."""
    node = {k: at(*v) for k, v in NODES.items()}
    for k, c in node.items():
        if c[0] >= -RIVER_HALF_WIDTH or ring(c) >= RADIUS or row(c) > 0:
            raise Fail(f"node {k} at {c} is not inside the north-west quarter")
    carved = set()
    for k, rad in CLEARINGS.items():
        for c in disc(node[k], rad):
            if row(c) <= 0 or k == "home":
                carved.add(c)
    guard_at = {}
    for a, b, key in ROADS:
        ra, rb = CLEARINGS.get(a, 0), CLEARINGS.get(b, 0)
        path = route(node[a], node[b], carved, seed, ra + 1, rb + 1)
        carved.update(path)
        if key:
            outside = [c for c in path if dist(c, node[b]) > rb and dist(c, node[a]) > ra]
            if len(outside) < 2:
                raise Fail(f"road {a} -> {b} is too short to hold a guard")
            guard_at[key] = outside[-1]
    guard_at["camp"] = node["camp"]
    for q, y in BRIDGE:
        carved.add(at(q, y))
    return carved, guard_at, node


def build(seed):
    carved_q, guard_at, node = build_quarter(seed)
    carved_w = carved_q | {tau(c) for c in carved_q}           # the west half's roads

    # Ground of the west half (q < 0); cells south of the road line copy their reflection.
    tiles = {}
    for q in range(-RADIUS, 0):
        for r in range(-RADIUS, RADIUS + 1):
            c = (q, r)
            if ring(c) > RADIUS:
                continue
            src = c if row(c) <= 0 else tau(c)
            sq, sr = src
            if src in carved_w:
                t = "grass"
            elif q >= -RIVER_HALF_WIDTH:
                t = "river"
            elif ring(src) == RADIUS:
                t = "mountain"
            elif smooth(sq, sr, seed + 11) > 0.60:
                t = "mountain"
            elif noise(sq, sr, seed + 21) > 0.93:
                t = "lake"
            else:
                t = "forest"
            tiles[c] = t
    # The river column q = 0 (north half; the south half is its turn).
    for r in range(-RADIUS, RADIUS + 1):
        if ring((0, r)) <= RADIUS:
            tiles[(0, r)] = "river"
    # The east half: the west half turned.
    for c in list(tiles):
        if c[0] < 0:
            tiles[mirror(c)] = tiles[c]
    # The isles: the centre and the two fords, all on the river line.
    centre_isle = disc((0, 0), 1)
    ford_isle = disc(at(0, FORD_Y), 1)
    for c in centre_isle | ford_isle | {mirror(c) for c in ford_isle}:
        tiles[c] = "grass"

    # Objects.
    objects = []

    def add(o, east_name):
        objects.append(o)
        e = dict(o)
        e["q"], e["r"] = -o["q"], -o["r"]
        e["name"] = east_name
        if "factionId" in o:
            e["factionId"] = SWAP_FACTION[o["factionId"]]
        if o["type"] == "town":
            e["kind"] = SWAP_KIND[o["kind"]]
        objects.append(e)

    home = node["home"]
    add({"q": home[0], "r": home[1], "type": "town", "name": "West Hold", "factionId": WEST["faction"],
         "kind": WEST["roster"], "_slot": "home"}, "East Hold")
    for slot, holders in SLOTS.items():
        for ns, (typ, west_name, east_name, gkey) in enumerate(holders):
            flip = (lambda c: c) if ns == 0 else tau
            if typ:
                c = flip(node[slot])
                o = {"q": c[0], "r": c[1], "type": typ, "name": west_name, "_slot": slot}
                if typ == "town":
                    o["kind"] = WEST["roster"]
                add(o, east_name)
            if gkey:
                c = flip(guard_at[slot])
                gw, ge = GUARD_NAMES[(slot, ns)]
                add({"q": c[0], "r": c[1], "type": "guard", "name": gw, "_tier": gkey, "_slot": slot,
                     "_ns": ns}, ge)
    g = at(*GATE)
    add({"q": g[0], "r": g[1], "type": "guard", "name": GATE_NAMES[0], "_tier": "gate", "_slot": "gate"},
        GATE_NAMES[1])
    for typ, (q, y), north, south, gkey in FORD_OBJECTS:
        c = at(q, y)
        o = {"q": c[0], "r": c[1], "type": typ, "name": north, "_slot": "ford"}
        if gkey:
            o["_tier"] = gkey
        add(o, south)
    objects.append({"q": 0, "r": 0, "type": CENTRE[0], "name": CENTRE[1], "_slot": "centre"})

    for o in objects:
        if (o["q"], o["r"]) not in tiles or tiles[(o["q"], o["r"])] != "grass":
            raise Fail(f"{o['name']} at {(o['q'], o['r'])} is not on carved ground")

    encounters = {}
    for o in objects:
        if o["type"] == "guard":
            tier = TIERS[o["_tier"]]
            encounters[o["name"]] = {"guards": [{"id": u, "count": n} for u, n in tier["guards"]],
                                     "reward": dict(tier["reward"])}

    out_tiles = []
    for (q, r), t in sorted(tiles.items()):
        ok, cost = TERRAIN[t]
        out_tiles.append({"q": q, "r": r, "terrain": t, "passable": ok, "moveCost": cost, "variant": 0})

    map_json = {
        "_comment": f"Generated by scripts/gen_skirmish_map.py --seed {seed}. Do not hand-edit: the ground is "
                    "symmetric across the river and across the road line, the objects under a half turn, "
                    "and the generator checks it.",
        "version": 1, "name": NAME, "radius": RADIUS, "ground": "grass",
        "skirmish": {"sides": [{"start": list(home), "roster": WEST["roster"]},
                               {"start": list(mirror(home)), "roster": EAST["roster"]}]},
        "objects": [{k: v for k, v in o.items() if not k.startswith("_")} for o in objects],
        "tiles": out_tiles,
    }
    enc_json = {
        "_comment": f"Neutral guards for {STEM}.json, by object name. Generated by scripts/gen_skirmish_map.py: "
                    "every guard has a twin across the centre with the same army and reward.",
        "objects": encounters,
    }
    # What the checks need to know about intent (not written to the files).
    west = {o["name"]: o for o in objects[0::2] if o["type"] != CENTRE[0]}   # add() appends west, east
    east_of = {objects[i]["name"]: objects[i + 1]["name"] for i in range(0, len(objects) - 1, 2)}
    gates = []
    for slot in GATED_SLOTS:
        for ns, (typ, west_name, east_name, gkey) in enumerate(SLOTS[slot]):
            if typ and gkey:
                gw, ge = GUARD_NAMES[(slot, ns)]
                gates += [(gw, west_name), (ge, east_name)]
    gates += [("North Ford Wights", "North Ford Vent"), ("South Ford Wights", "South Ford Vent")]
    route_guards = [[], []]
    for slot in ("side",):
        for ns in (0, 1):
            gw, ge = GUARD_NAMES[(slot, ns)]
            route_guards[0].append(gw)
            route_guards[1].append(ge)
    route_guards[0].append(GATE_NAMES[0])
    route_guards[1].append(GATE_NAMES[1])
    intent = {
        "gates": gates,
        "route_guards": route_guards,
        "tier_of": {o["name"]: o["_tier"] for o in objects if o["type"] == "guard"},
        "east_of": east_of,
        "west": west,
    }
    return map_json, enc_json, intent


# ── Check ────────────────────────────────────────────────────────────────────
def power(guards, units):
    """AdventureSession::power() (src/adventure/Rivals.cpp), from data/units.json."""
    total = 0.0
    for g in guards:
        u = units[g["id"]]
        hits = (u["minDamage"] + u["maxDamage"]) * 0.5 + 1.0
        big = 0.35 if u["hitPoints"] >= 100 else 1.0
        total += (g["count"] * u["hitPoints"] * (u["attack"] + u["defense"] + 5) * hits
                  * (1.3 if u.get("shots", 0) > 0 else 1.0) * big)
    return total / 100.0


def starting_army(roster, units, buildings):
    """AdventureSession::startingArmy(): one week's growth of each unit whose dwelling
    is a starting building (or that has no dwelling)."""
    dwelling = {b["unlocks"]: b for b in buildings if b.get("unlocks")}
    out = []
    for u in sorted(units.values(), key=lambda u: u.get("tier", 0)):
        if u.get("faction") != roster or u.get("weeklyGrowth", 0) <= 0:
            continue
        d = dwelling.get(u["id"])
        if d is None or d.get("starting"):
            out.append({"id": u["id"], "count": u["weeklyGrowth"]})
    return out


def week_army(roster, units):
    """One week's growth of every dwelling of the roster, at base rate."""
    return [{"id": u["id"], "count": u["weeklyGrowth"]}
            for u in sorted(units.values(), key=lambda u: u.get("tier", 0))
            if u.get("faction") == roster and u.get("weeklyGrowth", 0) > 0]


def full_growth(roster, buildings):
    """The growth multiplier of a fully built town: 1 + the best growth bonus
    (AdventureSession::growthBonus takes the max of the town's buildings)."""
    return 1.0 + max([b.get("growth", 0.0) for b in buildings if b.get("faction") == roster] + [0.0])


def scaled(army, k):
    return [{"id": a["id"], "count": max(1, round(a["count"] * k))} for a in army]


def edge_army(edge, start, week):
    unit, k = edge
    return scaled(start if unit == "start" else week, k)


def edge_text(edge):
    unit, k = edge
    return f"{k:g} starting arm{'y' if k == 1 else 'ies'}" if unit == "start" else f"{k:g} week{'' if k == 1 else 's'} of growth"


def simulate(sim_path, data_dir, army, guards):
    """Win rate (percent) of `army` against `guards` over SIM_RUNS battles of battle_sim."""
    out = subprocess.run([str(sim_path), str(data_dir), json.dumps(army), json.dumps(guards), str(SIM_RUNS)],
                         capture_output=True, text=True, check=True).stdout
    m = re.search(r"\(([\d.]+)%\)", out)
    if not m:
        raise Fail(f"battle_sim printed no win rate: {out!r}")
    return float(m.group(1))


def flood(passable, start, blocked=frozenset()):
    """Steps and move cost from start to every reachable cell. A cell's cost is
    paid on entering it, as AdventureSession::stepCost does."""
    steps, queue = {start: 0}, deque([start])
    while queue:
        c = queue.popleft()
        for n in neighbours(c):
            if n in passable and n not in steps and n not in blocked:
                steps[n] = steps[c] + 1
                queue.append(n)
    cost, pq = {start: 0.0}, [(0.0, start)]
    while pq:
        d, c = heapq.heappop(pq)
        if d > cost[c]:
            continue
        for n in neighbours(c):
            if n in passable and n not in blocked:
                nd = d + passable[n]
                if nd < cost.get(n, 1e9):
                    cost[n] = nd
                    heapq.heappush(pq, (nd, n))
    return steps, cost


def days(passable, start, blocked=frozenset(), per_day=MOVES_PER_DAY):
    """The day (1 = the first turn) on which a hero leaving `start` on day 1 can first
    stand on each cell: AdventureSession::affordableSteps spends whole steps, so a
    step that does not fit in what is left waits for the next morning. The label
    (day, moves spent that day) is minimised lexicographically; it is monotone, so
    Dijkstra on it is exact."""
    best, pq = {start: (1, 0.0)}, [((1, 0.0), start)]
    while pq:
        lab, c = heapq.heappop(pq)
        if lab > best[c]:
            continue
        d, used = lab
        for n in neighbours(c):
            if n not in passable or n in blocked:
                continue
            step = passable[n]
            nl = (d, used + step) if used + step <= per_day + 1e-6 else (d + 1, step)
            if nl < best.get(n, (1 << 30, 0.0)):
                best[n] = nl
                heapq.heappush(pq, (nl, n))
    return {c: lab[0] for c, lab in best.items()}


def check(map_json, enc_json, intent, data_dir, sim_path=None):
    """Every rule the map must keep. Returns (errors, facts for the summary)."""
    errors = []
    err = errors.append

    units_doc = json.loads((data_dir / "units.json").read_text())
    buildings_doc = json.loads((data_dir / "buildings.json").read_text())
    units = {u["id"]: u for u in units_doc["units"]}
    buildings = buildings_doc["buildings"]
    rosters = {u.get("faction") for u in units.values()} | {b.get("faction") for b in buildings}
    rosters.discard(None)

    tiles = {(t["q"], t["r"]): t for t in map_json["tiles"]}
    objects = map_json["objects"]
    by_cell = {}
    for o in objects:
        c = (o["q"], o["r"])
        if c in by_cell:
            err(f"two objects share {c}: {by_cell[c]['name']} and {o['name']}")
        by_cell[c] = o
    names = Counter(o["name"] for o in objects)
    for n, k in names.items():
        if k > 1:
            err(f"object name used {k} times: {n} (encounters are keyed by name)")
    by_name = {o["name"]: o for o in objects}

    # 1. Shape and terrain symmetry: the half turn, and both reflections for the ground.
    keys = ("terrain", "passable", "moveCost", "variant", "road")
    for c, t in tiles.items():
        if ring(c) > map_json["radius"]:
            err(f"tile {c} lies outside radius {map_json['radius']}")
        for name, f in (("half turn", mirror), ("river reflection", sigma), ("road-line reflection", tau)):
            m = tiles.get(f(c))
            if m is None:
                err(f"tile {c} has no {name} image")
            elif any(t.get(k) != m.get(k) for k in keys):
                err(f"tile {c} differs from its {name} image {f(c)}")

    # 2. Object symmetry: owners swap 1<->3, town kinds swap, guards are the same army.
    enc = enc_json.get("objects", {})
    for o in objects:
        c = (o["q"], o["r"])
        if c not in tiles:
            err(f"{o['name']} at {c} is off the map")
            continue
        if not tiles[c]["passable"]:
            err(f"{o['name']} at {c} stands on impassable {tiles[c]['terrain']}")
        m = by_cell.get(mirror(c))
        if m is None:
            err(f"{o['name']} at {c} has no mirror object at {mirror(c)}")
            continue
        if m["type"] != o["type"]:
            err(f"{o['name']} ({o['type']}) mirrors {m['name']} ({m['type']})")
        fo, fm = o.get("factionId", 0), m.get("factionId", 0)
        if SWAP_FACTION.get(fo, fo) != fm:
            err(f"{o['name']} owner {fo} does not swap with {m['name']} owner {fm}")
        if fo not in (0, 1, 3):
            err(f"{o['name']} has owner {fo}: a skirmish knows 0 (neutral), 1 and 3")
        if o["type"] == "town":
            if not o.get("kind"):
                err(f"town {o['name']} has no kind")
            elif o["kind"] not in rosters:
                err(f"town {o['name']}: no units or buildings have the roster '{o['kind']}'")
            elif m is not o and SWAP_KIND.get(o["kind"]) != m.get("kind"):
                err(f"town {o['name']} kind {o['kind']} does not swap with {m['name']} kind {m.get('kind')}")
            elif m is o:
                err(f"town {o['name']} is its own mirror: one roster would favour a side")
        elif o.get("kind", "") != m.get("kind", ""):
            err(f"{o['name']} kind differs from its mirror {m['name']}")
        if o["type"] == "guard":
            if o["name"] not in enc:
                err(f"guard {o['name']} has no entry in the encounters file")
            elif m["name"] in enc and enc[o["name"]] != enc[m["name"]]:
                err(f"guard {o['name']} and its mirror {m['name']} differ in army or reward")
    for name, e in enc.items():
        if name not in by_name or by_name[name]["type"] != "guard":
            err(f"encounters entry '{name}' names no guard on the map")
        for g in e.get("guards", []):
            if g["id"] not in units:
                err(f"guard {name}: unknown unit '{g['id']}'")
            elif g["count"] <= 0:
                err(f"guard {name}: {g['id']} count {g['count']}")
        if not e.get("guards"):
            err(f"guard {name} has an empty army")

    # 3. The sides.
    sides = map_json.get("skirmish", {}).get("sides", [])
    if len(sides) != 2:
        err(f"skirmish names {len(sides)} sides, not 2")
        return errors, {}
    starts = [tuple(s["start"]) for s in sides]
    if starts[0] == starts[1]:
        err("both sides start on the same hex")
    if mirror(starts[0]) != starts[1] or sigma(starts[0]) != starts[1]:
        err(f"the starts {starts[0]} and {starts[1]} are not images of each other under both side swaps")
    for i, s in enumerate(sides):
        if s["roster"] not in rosters:
            err(f"side {i + 1}: no units or buildings have the roster '{s['roster']}'")
        if starts[i] not in tiles or not tiles[starts[i]]["passable"]:
            err(f"side {i + 1} starts off passable ground at {starts[i]}")
        town = by_cell.get(starts[i])
        want = (1, 3)[i]
        homes = [o for o in objects if o["type"] == "town" and o.get("factionId", 0) == want]
        if len(homes) != 1:
            err(f"side {i + 1} holds {len(homes)} towns at the start, not 1")
        for h in homes:
            if h.get("kind") != s["roster"]:
                err(f"side {i + 1} plays {s['roster']} but its town {h['name']} is {h.get('kind')}")
        if not town or town.get("factionId", 0) != want:
            err(f"side {i + 1} does not start in its own town")
    if errors:
        return errors, {}

    # 4. Reachability and equal path lengths.
    passable = {c: t["moveCost"] for c, t in tiles.items() if t["passable"]}
    reach = [flood(passable, s) for s in starts]
    for o in objects:
        c = (o["q"], o["r"])
        for i in (0, 1):
            if c not in reach[i][0]:
                err(f"side {i + 1} cannot reach {o['name']} at {c}")
        if c in reach[0][0] and mirror(c) in reach[1][0]:
            if reach[0][0][c] != reach[1][0][mirror(c)] or abs(reach[0][1][c] - reach[1][1][mirror(c)]) > 1e-9:
                err(f"{o['name']}: side 1 walks {reach[0][0][c]} hexes to it, "
                    f"side 2 walks {reach[1][0][mirror(c)]} to its mirror")
    if errors:
        return errors, {}

    # 5. First move: days, not hexes. Side 1 moves first each day, so on anything both
    #    sides can reach on the same day side 1 is there first, and side 2 answers that
    #    same day. A CONTESTED object (one on the river line) must be reached on the same
    #    day by both; every other object belongs to the half it lies in, and its own
    #    side must reach it strictly sooner (else it is a race side 1 always wins).
    open_days = [days(passable, s) for s in starts]
    first_move = []
    for o in objects:
        c = (o["q"], o["r"])
        d1, d2 = open_days[0][c], open_days[1][c]
        h1, h2 = reach[0][0][c], reach[1][0][c]
        if c[0] == 0:
            kind = "contested"
            if d1 != d2:
                err(f"FIRST MOVE: contested {o['name']}: side {1 if d1 < d2 else 2} reaches it on day "
                    f"{min(d1, d2)}, the other side only on day {max(d1, d2)}")
            flag = "" if d1 == d2 else "FLAG"
        else:
            own = 0 if c[0] < 0 else 1
            kind = f"side {own + 1}'s half"
            mine, theirs = (d1, d2) if own == 0 else (d2, d1)
            flag = ""
            if theirs <= mine:
                flag = "FLAG"
                err(f"FIRST MOVE: {o['name']} lies in side {own + 1}'s half but side {2 - own} reaches it on "
                    f"day {theirs}, its own side on day {mine}")
        first_move.append((o, h1, d1, h2, d2, kind, flag))

    # 6. Guards hold what they are meant to hold, and nothing else.
    guard_cells = {o["name"]: (o["q"], o["r"]) for o in objects if o["type"] == "guard"}
    zone = {n: {c, *neighbours(c)} for n, c in guard_cells.items()}
    all_zones = set().union(*zone.values()) if zone else set()
    for i in (0, 1):
        if starts[i] in all_zones:
            err(f"side {i + 1} starts inside a guard's zone")
        free, _ = flood(passable, starts[i], all_zones)
        for o in objects:           # what a side can take on day 1 without a fight
            if o["type"] == "sawmill" and dist((o["q"], o["r"]), starts[i]) <= 6 and (o["q"], o["r"]) not in free:
                err(f"side {i + 1}'s near sawmill {o['name']} is behind a guard")
    for guard, site in intent["gates"]:
        target = (by_name[site]["q"], by_name[site]["r"])
        for i in (0, 1):
            seen, _ = flood(passable, starts[i], zone[guard])
            if target in seen:
                err(f"{site} can be reached from side {i + 1} without meeting {guard}")
            for o in objects:
                c = (o["q"], o["r"])
                if o["name"] not in (site, guard) and c not in zone[guard] and c not in seen:
                    err(f"{guard} also cuts side {i + 1} off from {o['name']}")
    routes = []
    for i in (0, 1):
        mine = intent["route_guards"][i]
        other = starts[1 - i]
        shut = set().union(*(zone[g] for g in mine))
        if other in flood(passable, starts[i], shut)[0]:
            err(f"side {i + 1} can reach the enemy town past none of its route guards: {mine}")
        open_ways = []
        for g in mine:              # each way alone must lead across
            shut = set().union(*(zone[x] for x in mine if x != g))
            s, _ = flood(passable, starts[i], shut)
            if other in s:
                open_ways.append((g, s[other]))
            else:
                err(f"side {i + 1}: the way past {g} does not lead to the enemy town")
        routes.append(open_ways)

    # 7. Guard strength, from data.
    armies = [starting_army(s["roster"], units, buildings) for s in sides]
    weeks = [week_army(s["roster"], units) for s in sides]
    full = [full_growth(s["roster"], buildings) for s in sides]
    start_power = [power(a, units) for a in armies]
    week_power = [power(a, units) for a in weeks]
    base = min(start_power)
    sizing = []
    tier_power = {}
    for name in sorted(enc, key=lambda n: (TIER_ORDER.index(intent["tier_of"][n]), n)):
        tier = intent["tier_of"][name]
        p = power(enc[name]["guards"], units)
        tier_power[tier] = p
        sizing.append((name, tier, enc[name]["guards"], p, p / base))
    edges = [TIERS[t]["edge"] for t in TIER_ORDER]
    rank = [(0 if u == "start" else 1, k) for u, k in edges]
    if rank != sorted(rank):
        err("tier edges do not grow from home toward the centre")
    if "light" in tier_power and base < CLEAR_MARGIN * tier_power["light"]:
        err("the weaker starting army is not 1.5x the light guard: the AI would not clear it on day 1")
    sim, sim_rush = [], []
    if sim_path:
        for tier in TIER_ORDER:
            if tier not in tier_power:
                continue
            guards = [{"id": u, "count": n} for u, n in TIERS[tier]["guards"]]
            edge = TIERS[tier]["edge"]
            half = (edge[0], edge[1] / 2)
            at_edge = [simulate(sim_path, data_dir, edge_army(edge, a, w), guards) for a, w in zip(armies, weeks)]
            at_half = [simulate(sim_path, data_dir, edge_army(half, a, w), guards) for a, w in zip(armies, weeks)]
            sim.append((tier, edge, at_edge, at_half))
            if min(at_edge) < SIM_WINS_AT_EDGE:
                err(f"tier '{tier}': an army of {edge_text(edge)} wins only {min(at_edge):.0f}% (too strong)")
            if min(at_half) > SIM_WINS_AT_HALF:
                err(f"tier '{tier}': half of its edge army still wins {min(at_half):.0f}% (too weak)")
        # The rush: the day-1 army (a starting army plus day 1's recruits) against every
        # camp above what it is meant to beat. It must lose to the camps on the ways
        # across (ROUTE_TIERS), or the "how soon at the enemy town" table below is wrong;
        # the others are printed for information.
        rush_army = ("start", 2.0)
        for tier in TIER_ORDER[TIER_ORDER.index(RUSH[0][1]) + 1:]:
            if tier not in tier_power:
                continue
            guards = [{"id": u, "count": n} for u, n in TIERS[tier]["guards"]]
            rates = [simulate(sim_path, data_dir, edge_army(rush_army, a, w), guards) for a, w in zip(armies, weeks)]
            sim_rush.append((tier, rates))
            if tier in ROUTE_TIERS and max(rates) > RUSH_MAX_WIN:
                err(f"tier '{tier}': the day-1 army ({edge_text(rush_army)}) wins {max(rates):.0f}%: "
                    "it could rush past this camp")

    # 8. How soon a side can stand at the enemy town, by what its army can beat.
    tier_of = intent["tier_of"]
    rush = []
    for label, strongest in RUSH:
        limit = TIER_ORDER.index(strongest)
        shut = set().union(*(zone[g] for g in zone if TIER_ORDER.index(tier_of[g]) > limit), set())
        res = []
        for i in (0, 1):
            dd = days(passable, starts[i], shut)
            hh = flood(passable, starts[i], shut)[0]
            res.append((hh.get(starts[1 - i]), dd.get(starts[1 - i])))
        rush.append((label, res))
    first = rush[0][1]
    for i, (h, d) in enumerate(first):
        if d is not None and d < EARLIEST_ENEMY_DAY:
            err(f"side {i + 1} reaches the enemy town on day {d} with {RUSH[0][0]}")

    # 9. Each roster can reach what its tree needs.
    source = {"Wood": "sawmill", "Stone": "quarry", "Obsidian": "obsidian_vent", "Crystal": "crystal_mine", "Gold": "gold_mine"}
    types = Counter(o["type"] for o in objects)
    needs = {}
    for s in sides:
        need = Counter()
        for b in buildings:
            if b.get("faction") == s["roster"]:
                for res, n in b.get("cost", {}).items():
                    need[res] += n
        unit_need = set()
        for u in units.values():
            if u.get("faction") == s["roster"]:
                unit_need |= {res for res, n in u.get("cost", {}).items() if n > 0}
        needs[s["roster"]] = (dict(need), sorted(unit_need))
        for res in set(need) | unit_need:
            if types[source[res]] == 0:
                err(f"{s['roster']} needs {res} and the map has no {source[res]}")

    facts = {"tiles": tiles, "by_cell": by_cell, "starts": starts, "reach": reach, "routes": routes,
             "armies": armies, "weeks": weeks, "full": full, "start_power": start_power, "week_power": week_power,
             "sizing": sizing, "sim": sim, "sim_rush": sim_rush, "needs": needs, "types": types, "passable": passable,
             "sides": sides, "first_move": first_move, "rush": rush, "open_days": open_days, "units": units}
    return errors, facts


# ── Report ───────────────────────────────────────────────────────────────────
OBJ_GLYPH = {"sawmill": "W", "quarry": "S", "gold_mine": "G", "obsidian_vent": "O", "crystal_mine": "C"}


def sketch(map_json):
    """Flat-top hexes on an offset text grid, two characters per hex: column = q, text line =
    floor(Y), so an odd column's hexes print half a row higher than they sit. Legend: . walkable, ~ river, blank = blocked
    (forest, mountain, lake), 1 / 2 the sides' home towns, T neutral town, W sawmill, S quarry,
    G gold mine, O obsidian vent, C crystal mine; guards: ! camp, + side road or ford, # gate."""
    tiles = {(t["q"], t["r"]): t for t in map_json["tiles"]}
    objs = {(o["q"], o["r"]): o for o in map_json["objects"]}
    R = map_json["radius"]
    lines = []
    for y in range(-R, R + 1):
        line = ""
        for q in range(-R, R + 1):
            c = (q, y - (q + (q & 1)) // 2)         # the hex of column q whose Y is in [y - 0.5, y]
            if c not in tiles:
                line += "  "
            elif c in objs:
                o = objs[c]
                if o["type"] == "town":
                    line += {1: "1", 3: "2"}.get(o.get("factionId", 0), "T") + " "
                elif o["type"] == "guard":
                    line += ("#" if "Gate" in o["name"] else "+" if ("Road" in o["name"] or "Ford" in o["name"]) else "!") + " "
                else:
                    line += OBJ_GLYPH.get(o["type"], "?") + " "
            else:
                line += {"grass": ". ", "river": "~ "}.get(tiles[c]["terrain"], "  ")
        lines.append(line.rstrip())
    return "\n".join(l for l in lines if l.strip())


def summary(map_json, facts, seed):
    tiles, reach, starts = facts["tiles"], facts["reach"], facts["starts"]
    walk = sum(1 for t in tiles.values() if t["passable"])
    out = [f"{map_json['name']}: radius {map_json['radius']}, {len(tiles)} hexes, {walk} walkable "
           f"({100.0 * walk / len(tiles):.0f}%), seed {seed}"]
    out.append("objects: " + ", ".join(f"{k} {n}" for k, n in sorted(facts["types"].items())))
    s, c = reach[0]
    out.append(f"start to start (open ground, guards ignored): {s[starts[1]]} hexes, "
               f"day {facts['open_days'][0][starts[1]]} at {MOVES_PER_DAY:g} moves a day")
    for i, ways in enumerate(facts["routes"]):
        out.append(f"side {i + 1}'s three ways across: " + "; ".join(f"past {g}: {h} hexes" for g, h in ways))
    out.append(f"first move (days at {MOVES_PER_DAY:g} moves a day, day 1 = the first turn; guards ignored):")
    out.append(f"  {'object':28s} {'side 1':>14s} {'side 2':>14s}  whose")
    for o, h1, d1, h2, d2, kind, flag in sorted(facts["first_move"], key=lambda x: (x[2], x[1], x[0]["name"])):
        out.append(f"  {o['name']:28s} {h1:3d} hx day {d1:2d}  {h2:3d} hx day {d2:2d}  {kind} {flag}".rstrip())
    out.append("how soon at the enemy town, by what the army can beat (hexes, day; '-' = no way through):")
    for label, res in facts["rush"]:
        out.append(f"  {label}: " + " / ".join(
            f"side {i + 1} " + (f"{h} hx, day {d}" if d is not None else "-") for i, (h, d) in enumerate(res)))
    for i, side in enumerate(facts["sides"]):
        army = ", ".join(f"{a['count']} {a['id']}" for a in facts["armies"][i])
        week = ", ".join(f"{a['count']} {a['id']}" for a in facts["weeks"][i])
        out.append(f"side {i + 1} {side['roster']}: starts with {army} (strength {facts['start_power'][i]:.1f}); "
                   f"a week's base growth is {week} (strength {facts['week_power'][i]:.1f}); "
                   f"fully built x{facts['full'][i]:g}")
    out.append("guards (edge = the army that only just wins reliably; strength = AdventureSession::power, "
               "as a multiple of the weaker starting army):")
    for name, tier, guards, p, ratio in facts["sizing"]:
        army = ", ".join(f"{g['count']} {g['id']}" for g in guards)
        out.append(f"  {tier:8s} edge {edge_text(TIERS[tier]['edge']):22s} strength {p:7.1f} = {ratio:6.2f}x  {name}: {army}")
    if facts["sim"]:
        rosters = " / ".join(s["roster"] for s in facts["sides"])
        out.append(f"battle_sim, {SIM_RUNS} battles each, win rate of {rosters}:")
        for tier, edge, at_edge, at_half in facts["sim"]:
            half = (edge[0], edge[1] / 2)
            out.append(f"  {tier:8s} with {edge_text(edge)}: " + " / ".join(f"{w:.0f}%" for w in at_edge)
                       + f"   with {edge_text(half)}: " + " / ".join(f"{w:.0f}%" for w in at_half))
    if facts["sim_rush"]:
        out.append("battle_sim, the day-1 army (2 starting armies) against the camps it should not pass, "
                   "win rate of " + " / ".join(s["roster"] for s in facts["sides"]) + ":")
        out.append("  " + ";  ".join(f"{tier} " + " / ".join(f"{w:.0f}%" for w in rates)
                                     for tier, rates in facts["sim_rush"]))
    for roster, (build_, unit) in facts["needs"].items():
        out.append(f"{roster} tree needs {build_}; its units cost {unit}")
    return "\n".join(out)


def dump_map(m):
    """One tile and one object per line: a seed change reads as a diff."""
    head = {k: v for k, v in m.items() if k not in ("objects", "tiles")}
    lines = ["{"]
    for k, v in head.items():
        lines.append(f"  {json.dumps(k)}: {json.dumps(v)},")
    lines.append('  "objects": [')
    lines.append(",\n".join("    " + json.dumps(o) for o in m["objects"]))
    lines.append("  ],")
    lines.append('  "tiles": [')
    lines.append(",\n".join("    " + json.dumps(t) for t in m["tiles"]))
    lines.append("  ]")
    lines.append("}")
    return "\n".join(lines) + "\n"


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--seed", type=int, default=DEFAULT_SEED)
    ap.add_argument("--out", type=Path, default=ROOT / "data" / "maps")
    ap.add_argument("--data", type=Path, default=ROOT / "data")
    ap.add_argument("--check", action="store_true", help="verify the files in --out, write nothing")
    ap.add_argument("--sim", nargs="?", type=Path, const=ROOT / "godot" / "native" / "build" / "battle_sim",
                    help="also fight every guard tier in battle_sim (default godot/native/build/battle_sim)")
    ap.add_argument("--sketch", action="store_true", help="print the map as text")
    args = ap.parse_args()

    map_path = args.out / f"{STEM}.json"
    enc_path = args.out / f"{STEM}.encounters.json"
    try:
        map_json, enc_json, intent = build(args.seed)
    except Fail as e:
        print(f"FAIL {e}")
        return 1
    map_text = dump_map(map_json)
    enc_text = json.dumps(enc_json, indent=2) + "\n"
    if args.check:
        if not map_path.exists() or not enc_path.exists():
            print(f"FAIL {map_path} or its encounters file is missing")
            return 1
        if map_path.read_text() != map_text or enc_path.read_text() != enc_text:
            print(f"FAIL the files in {args.out} differ from what --seed {args.seed} generates")
            return 1
    else:
        args.out.mkdir(parents=True, exist_ok=True)
        map_path.write_text(map_text)
        enc_path.write_text(enc_text)

    # Check the files themselves, as the game will read them.
    written_map = json.loads(map_path.read_text())
    written_enc = json.loads(enc_path.read_text())
    if args.sim and not args.sim.exists():
        print(f"FAIL --sim: {args.sim} is not built")
        return 1
    try:
        errors, facts = check(written_map, written_enc, intent, args.data, args.sim)
    except (Fail, subprocess.CalledProcessError) as e:
        print(f"FAIL {e}")
        return 1
    if args.sketch:
        print(sketch(written_map))
    if errors:
        if facts:
            print(summary(written_map, facts, args.seed))
        for e in errors:
            print(f"FAIL {e}")
        print(f"gen_skirmish_map: {len(errors)} check(s) failed for {map_path}")
        return 1
    print(summary(written_map, facts, args.seed))
    print(f"gen_skirmish_map: OK {map_path} and {enc_path.name} "
          f"({'verified' if args.check else 'written'}, all checks passed)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
