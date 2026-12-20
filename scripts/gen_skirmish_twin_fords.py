#!/usr/bin/env python3
"""
gen_skirmish_map.py — the first mirrored skirmish map: "Twin Fords".

Builds the WEST half of a two-side versus map and mirrors it by point reflection
through the centre, (q, r) -> (-q, -r), so both sides have exactly the same
distances, terrain, mines and guards. Writes

    data/maps/skirmish_twin_fords.json              (version-1 map + root "skirmish")
    data/maps/skirmish_twin_fords.encounters.json   (the neutral guards, by object name)

and then CHECKS what it wrote (see check()); any failure exits non-zero.

The shape (west half; the east half is the same turned half a circle):

    a river runs down the middle column (q = 0) and can be crossed in three places:
    the north ford, the isle at the exact centre, and the south ford.
    From the home town three one-hex-wide roads lead to them, each with a guard on it.
    Near home: a free sawmill, a lightly guarded quarry, a gold mine behind a guard.
    On the home bank of the south ford: an obsidian vent. On the home bank of the
    north ford: a neutral town. On the isle: one crystal mine, its own mirror image.

The seed bends the roads (so path lengths change with it, equally for both sides)
and picks the blocked terrain; the sites and the guards are authored below.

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
NAME = "Twin Fords"
STEM = "skirmish_twin_fords"
RADIUS = 13
DEFAULT_SEED = 1
WOBBLE = 0.6          # how far the seed may bend a road off the straight line

# (passable, moveCost): mirrors terrainDefaultMoveCost() in src/world/MapTile.h.
TERRAIN = {
    "grass":    (True,  1.0),
    "forest":   (False, 1.5),
    "mountain": (False, 2.0),
    "lake":     (False, 0.0),
    "river":    (False, 0.0),
}
ROAD_COST = 0.5       # WorldMap::loadJson: a road tile costs at most 0.5
DIRS = [(1, 0), (1, -1), (0, -1), (-1, 0), (-1, 1), (0, 1)]

# The sides, in turn order. factionId 1 is the first side, 3 the second (2 is the war-bands').
WEST = {"faction": 1, "roster": "cruths"}
EAST = {"faction": 3, "roster": "symmachy"}
SWAP_FACTION = {1: 3, 3: 1}
SWAP_KIND = {WEST["roster"]: EAST["roster"], EAST["roster"]: WEST["roster"]}

FORD_R = 8            # the fords are (0, +8) and (0, -8); the isle is (0, 0)

# ── The west half ────────────────────────────────────────────────────────────
# Nodes: name -> (q, Y). Roads are routed between them over cells with q < 0.
NODES = {
    "home":        (-10,  0.0),
    "north_bend":  (-8,  -5.0),
    "north_fork":  (-4,  -7.0),
    "north_bank":  (-1,  -7.5),   # beside the north ford (0, -8)
    "mid_fork":    (-6,   0.0),
    "isle_bank":   (-1,   0.5),   # beside the isle (0, 0)
    "south_bend":  (-8,   5.0),
    "south_fork":  (-4,   7.0),
    "south_bank":  (-1,   8.5),   # beside the south ford (0, 8)
    "sawmill":     (-12, -3.0),
    "quarry":      (-12,  3.0),
    "gold":        (-5,  -3.5),
    "town":        (-3, -10.5),
    "obsidian":    (-3,  10.5),
}
# Roads in carving order: (from, to, guard tier or None). A guard stands on the
# road hex just before `to`, so its zone (the six hexes around it) holds the way.
ROADS = [
    ("home",       "mid_fork",   None),
    ("mid_fork",   "isle_bank",  "centre"),
    ("home",       "north_bend", None),
    ("north_bend", "north_fork", "road"),
    ("north_fork", "north_bank", None),
    ("home",       "south_bend", None),
    ("south_bend", "south_fork", "road"),
    ("south_fork", "south_bank", None),
    ("home",       "sawmill",    None),
    ("home",       "quarry",     "light"),
    ("mid_fork",   "gold",       "moderate"),
    ("north_fork", "town",       "town"),
    ("south_fork", "obsidian",   "obsidian"),
]
# Sites: node -> (type, west name, east name, owned by its side?)
SITES = {
    "home":     ("town",          "West Hold",        "East Hold",        True),
    "sawmill":  ("sawmill",       "West Sawmill",     "East Sawmill",     False),
    "quarry":   ("quarry",        "West Quarry",      "East Quarry",      False),
    "gold":     ("gold_mine",     "West Gold Mine",   "East Gold Mine",   False),
    "town":     ("town",          "North Ford Town",  "South Ford Town",  False),
    "obsidian": ("obsidian_vent", "South Ford Vent",  "North Ford Vent",  False),
}
CENTRE = ("crystal_mine", "Isle Crystal Mine")
# Guard names by the road they stand on: (to-node) -> (west name, east name)
GUARD_NAMES = {
    "quarry":     ("West Quarry Wolves",    "East Quarry Wolves"),
    "gold":       ("West Mine Brigands",    "East Mine Brigands"),
    "north_fork": ("West North Road Bears", "East South Road Bears"),
    "south_fork": ("West South Road Bears", "East North Road Bears"),
    "obsidian":   ("South Vent Wights",     "North Vent Wights"),
    "town":       ("North Town Trolls",     "South Town Trolls"),
    "isle_bank":  ("West Isle Trolls",      "East Isle Trolls"),
}
# Guard tiers, weak near home and strong at the centre. All of it is a proposal for
# the designer. `edge` is the size of army that only just wins reliably, counted in
# starting armies (1 = one week's growth of each starting dwelling, what a side
# rides out with; 2 = that plus the first week's recruits bought on day 1).
# An army twice the edge clears the camp in comfort. The counts were found with
# godot/native/build/battle_sim (CombatAI on both sides, 200 battles): the largest
# camp of each mix that BOTH rosters beat 95 times in 100 at the edge.
# `--sim` measures it again and fails if a camp has drifted from its tier.
TIERS = {
    "light":    {"edge": 0.5, "guards": [("grey_wolf", 8)],                               "reward": {"Gold": 200}},
    "moderate": {"edge": 1.0, "guards": [("brigand", 6), ("grey_wolf", 6)],               "reward": {"Gold": 400}},
    "road":     {"edge": 1.5, "guards": [("highland_bear", 8)],                           "reward": {"Gold": 500}},
    "obsidian": {"edge": 2.0, "guards": [("barrow_wight", 9), ("skeleton_warrior", 27)],  "reward": {"Gold": 600}},
    "town":     {"edge": 3.0, "guards": [("forest_troll", 6), ("brigand", 12)],           "reward": {"Gold": 800}},
    "centre":   {"edge": 4.0, "guards": [("forest_troll", 10), ("highland_bear", 10)],    "reward": {"Gold": 1000}},
}
TIER_ORDER = ["light", "moderate", "road", "obsidian", "town", "centre"]
SIM_RUNS = 200
SIM_WINS_AT_EDGE = 90.0      # percent: both rosters must win this often at the edge ...
SIM_WINS_AT_HALF = 50.0      # ... and at most one of them this often with half of it
CLEAR_MARGIN = 1.5           # Rivals.cpp: the AI attacks a camp only when this much stronger
# What a guard must stand in front of: the site is out of reach unless you enter its zone.
GATES = {"quarry": "quarry", "gold": "gold", "town": "town", "obsidian": "obsidian"}
ROUTE_GUARDS = ["north_fork", "south_fork", "isle_bank"]   # the three ways across


# ── Hex helpers ──────────────────────────────────────────────────────────────
def ring(c):
    return max(abs(c[0]), abs(c[1]), abs(c[0] + c[1]))


def at(q, y):
    """(q, screen-row Y) -> axial (q, r)."""
    return (q, round(y - q / 2))


def mirror(c):
    return (-c[0], -c[1])


def dist(a, b):
    dq, dr = a[0] - b[0], a[1] - b[1]
    return max(abs(dq), abs(dr), abs(dq + dr))


def neighbours(c):
    return [(c[0] + dq, c[1] + dr) for dq, dr in DIRS]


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
    """Cheapest road a -> b over the west half's interior (q < 0, off the rim).
    A new hex may not touch an older road except close to its own two ends, so
    roads stay one hex wide and never join where no fork was authored."""
    def allowed(c):
        if c == b:
            return True
        if c[0] >= 0 or ring(c) >= RADIUS:
            return False
        if dist(c, a) <= slack_a or dist(c, b) <= slack_b:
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


def build_half(seed):
    """The west half: {cell: terrain} for q < 0 and (q == 0, r > 0), its road cells,
    and its objects as dicts with a 'tier' key on guards."""
    node = {k: at(*v) for k, v in NODES.items()}
    for k, c in node.items():
        if c[0] >= 0 or ring(c) >= RADIUS:
            raise Fail(f"node {k} at {c} is not inside the west half")
    home = node["home"]
    carved = {home, *neighbours(home)}                  # a small yard around the town
    guards = []
    for a, b, tier in ROADS:
        path = route(node[a], node[b], carved, seed, 2 if a == "home" else 1, 1)
        carved.update(path)
        if tier:
            if len(path) < 4:
                raise Fail(f"road {a} -> {b} is too short to hold a guard off the fork")
            guards.append((b, path[-2], tier))

    half = {}
    for q in range(-RADIUS, 1):
        for r in range(-RADIUS, RADIUS + 1):
            c = (q, r)
            if ring(c) > RADIUS or (q == 0 and r <= 0):
                continue
            if q == 0:
                half[c] = "river"
            elif c in carved:
                half[c] = "grass"
            elif ring(c) == RADIUS:
                half[c] = "mountain"
            elif smooth(q, r, seed + 11) > 0.60:
                half[c] = "mountain"
            elif noise(q, r, seed + 21) > 0.93:
                half[c] = "lake"
            else:
                half[c] = "forest"
    fords = {(0, FORD_R)}

    objects = []
    for key, (typ, west_name, _east, owned) in SITES.items():
        o = {"q": node[key][0], "r": node[key][1], "type": typ, "name": west_name}
        if owned:
            o["factionId"] = WEST["faction"]
        if typ == "town":
            o["kind"] = WEST["roster"]
        o["_site"] = key
        objects.append(o)
    for to, cell, tier in guards:
        if any((o["q"], o["r"]) == cell for o in objects):
            raise Fail(f"the guard before {to} would stand on another object at {cell}")
        objects.append({"q": cell[0], "r": cell[1], "type": "guard", "name": GUARD_NAMES[to][0],
                        "_tier": tier, "_site": to})
    return half, fords, objects, node


def mirrored_object(o):
    east = {k: v for k, v in o.items()}
    east["q"], east["r"] = -o["q"], -o["r"]
    if o["type"] == "guard":
        east["name"] = GUARD_NAMES[o["_site"]][1]
    else:
        east["name"] = SITES[o["_site"]][2]
    if "factionId" in o:
        east["factionId"] = SWAP_FACTION[o["factionId"]]
    if o["type"] == "town":
        east["kind"] = SWAP_KIND[o["kind"]]
    return east


def build(seed):
    half, fords, west_objects, node = build_half(seed)
    tiles = dict(half)
    for c, t in half.items():
        tiles[mirror(c)] = t
    tiles[(0, 0)] = "grass"                              # the isle: its own mirror image
    fords = fords | {mirror(c) for c in fords}

    objects = []
    for o in west_objects:
        objects.append(o)
        objects.append(mirrored_object(o))
    objects.append({"q": 0, "r": 0, "type": CENTRE[0], "name": CENTRE[1], "_site": "centre"})

    encounters = {}
    for o in objects:
        if o["type"] == "guard":
            tier = TIERS[o["_tier"]]
            encounters[o["name"]] = {"guards": [{"id": u, "count": n} for u, n in tier["guards"]],
                                     "reward": dict(tier["reward"])}

    out_tiles = []
    for (q, r), t in sorted(tiles.items()):
        ok, cost = TERRAIN[t]
        tile = {"q": q, "r": r, "terrain": t, "passable": ok, "moveCost": cost, "variant": 0}
        if (q, r) in fords:
            tile.update(passable=True, road=True, moveCost=ROAD_COST)
        out_tiles.append(tile)

    home = node["home"]
    map_json = {
        "_comment": f"Generated by scripts/gen_skirmish_map.py --seed {seed}. Do not hand-edit: "
                    "the east half is the west half turned half a circle, and the generator checks it.",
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
    intent = {
        "gates": [(GUARD_NAMES[g][side], SITES[s][1 + side]) for g, s in GATES.items() for side in (0, 1)],
        "route_guards": [[GUARD_NAMES[g][side] for g in ROUTE_GUARDS] for side in (0, 1)],
        "tier_of": {o["name"]: o["_tier"] for o in objects if o["type"] == "guard"},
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


def scaled(army, k):
    return [{"id": a["id"], "count": max(1, round(a["count"] * k))} for a in army]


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
    mine_income = {m["type"]: m["dailyIncome"] for m in buildings_doc.get("mineIncome", [])}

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

    # 1. Shape and terrain symmetry.
    for c, t in tiles.items():
        if ring(c) > map_json["radius"]:
            err(f"tile {c} lies outside radius {map_json['radius']}")
        m = tiles.get(mirror(c))
        if m is None:
            err(f"tile {c} has no mirror tile")
        elif any(t.get(k) != m.get(k) for k in ("terrain", "passable", "moveCost", "variant", "road")):
            err(f"tile {c} differs from its mirror {mirror(c)}")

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
    if mirror(starts[0]) != starts[1]:
        err(f"the starts {starts[0]} and {starts[1]} are not mirror images")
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
    passable = {c: (ROAD_COST if t.get("road") else t["moveCost"]) for c, t in tiles.items() if t["passable"]}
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

    # 5. Guards hold what they are meant to hold, and nothing else.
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
            err(f"side {i + 1} can reach the enemy town past none of its road guards: {mine}")
        open_ways = 0
        for g in mine:              # each road alone must lead across
            shut = set().union(*(zone[x] for x in mine if x != g))
            if other in flood(passable, starts[i], shut)[0]:
                open_ways += 1
            else:
                err(f"side {i + 1}: the road past {g} does not lead to the enemy town")
        routes.append(open_ways)

    # 6. Guard strength, from data.
    armies = [starting_army(s["roster"], units, buildings) for s in sides]
    start_power = [power(a, units) for a in armies]
    base = min(start_power)
    sizing = []
    tier_power = {}
    for name in sorted(enc, key=lambda n: (TIER_ORDER.index(intent["tier_of"][n]), n)):
        tier = intent["tier_of"][name]
        p = power(enc[name]["guards"], units)
        tier_power[tier] = p
        sizing.append((name, tier, enc[name]["guards"], p, p / base))
    order = [tier_power[t] for t in TIER_ORDER if t in tier_power]
    if order != sorted(order):
        err("guards do not grow stronger from home toward the centre (AdventureSession::power)")
    if "light" in tier_power and base < CLEAR_MARGIN * tier_power["light"]:
        err("the weaker starting army is not 1.5x the light guard: the AI would not clear it on day 1")
    sim = []
    if sim_path:
        seen = set()
        for name, tier, guards, _p, _r in sizing:
            if tier in seen:
                continue
            seen.add(tier)
            edge = TIERS[tier]["edge"]
            at_edge = [simulate(sim_path, data_dir, scaled(a, edge), guards) for a in armies]
            at_half = [simulate(sim_path, data_dir, scaled(a, edge / 2), guards) for a in armies]
            sim.append((tier, edge, at_edge, at_half))
            if min(at_edge) < SIM_WINS_AT_EDGE:
                err(f"tier '{tier}': an army of {edge:g} starting armies wins only {min(at_edge):.0f}% (too strong)")
            if min(at_half) > SIM_WINS_AT_HALF:
                err(f"tier '{tier}': half of its edge army still wins {min(at_half):.0f}% (too weak)")

    # 7. Each roster can reach what its tree needs.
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
             "armies": armies, "start_power": start_power, "sizing": sizing, "sim": sim, "needs": needs,
             "types": types, "passable": passable, "mine_income": mine_income, "sides": sides}
    return errors, facts


# ── Report ───────────────────────────────────────────────────────────────────
GLYPH = {"grass": ". ", "forest": "^ ", "mountain": "M ", "lake": "o ", "river": "~ "}
OBJ_GLYPH = {"sawmill": "W ", "quarry": "S ", "gold_mine": "G ", "obsidian_vent": "O ",
             "crystal_mine": "C ", "guard": "! "}


def sketch(map_json):
    """Flat-top hexes on a text grid: column = q, text row = 2r + q (odd columns sit half a row lower)."""
    tiles = {(t["q"], t["r"]): t for t in map_json["tiles"]}
    objs = {(o["q"], o["r"]): o for o in map_json["objects"]}
    R = map_json["radius"]
    lines = []
    for row in range(-2 * R, 2 * R + 1):
        line = ""
        for q in range(-R, R + 1):
            if (row - q) % 2:
                line += "  "
                continue
            c = (q, (row - q) // 2)
            if c not in tiles:
                line += "  "
            elif c in objs:
                o = objs[c]
                if o["type"] == "town":
                    line += {1: "1 ", 3: "2 "}.get(o.get("factionId", 0), "T ")
                else:
                    line += OBJ_GLYPH.get(o["type"], "? ")
            elif tiles[c]["terrain"] == "river" and tiles[c]["passable"]:
                line += "= "
            else:
                line += GLYPH.get(tiles[c]["terrain"], "? ")
        lines.append(line.rstrip())
    return "\n".join(l for l in lines if l.strip())


def summary(map_json, facts, seed):
    tiles, reach, starts = facts["tiles"], facts["reach"], facts["starts"]
    walk = sum(1 for t in tiles.values() if t["passable"])
    out = [f"{map_json['name']}: radius {map_json['radius']}, {len(tiles)} hexes, {walk} walkable, seed {seed}"]
    out.append("objects: " + ", ".join(f"{k} {n}" for k, n in sorted(facts["types"].items())))
    out.append(f"ways across per side: {facts['routes'][0]} and {facts['routes'][1]}")
    s, c = reach[0]
    out.append(f"start to start: {s[starts[1]]} hexes, move cost {c[starts[1]]:g}")
    out.append("from the west start (the east start is the same to each mirror):")
    for o in sorted(map_json["objects"], key=lambda o: (s[(o["q"], o["r"])], o["name"])):
        cell = (o["q"], o["r"])
        out.append(f"  {s[cell]:3d} hexes  cost {c[cell]:5.1f}  {o['type']:14s} {o['name']} {cell}")
    for i, side in enumerate(facts["sides"]):
        army = ", ".join(f"{a['count']} {a['id']}" for a in facts["armies"][i])
        out.append(f"side {i + 1} {side['roster']}: starts with {army}; strength {facts['start_power'][i]:.1f}")
    out.append("guards (edge = the army, in starting armies, that only just wins reliably; "
               "strength = AdventureSession::power, as a multiple of the weaker starting army):")
    for name, tier, guards, p, ratio in facts["sizing"]:
        army = ", ".join(f"{g['count']} {g['id']}" for g in guards)
        out.append(f"  {tier:9s} edge {TIERS[tier]['edge']:3g}  strength {p:7.1f} = {ratio:5.2f}x  {name}: {army}")
    if facts["sim"]:
        rosters = " / ".join(s["roster"] for s in facts["sides"])
        out.append(f"battle_sim, {SIM_RUNS} battles each, win rate of {rosters}:")
        for tier, edge, at_edge, at_half in facts["sim"]:
            out.append(f"  {tier:9s} with {edge:g} starting armies: " + " / ".join(f"{w:.0f}%" for w in at_edge)
                       + f"   with {edge / 2:g}: " + " / ".join(f"{w:.0f}%" for w in at_half))
    for roster, (build, unit) in facts["needs"].items():
        out.append(f"{roster} tree needs {build}; its units cost {unit}")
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
    if errors:
        for e in errors:
            print(f"FAIL {e}")
        print(f"gen_skirmish_map: {len(errors)} check(s) failed for {map_path}")
        return 1
    if args.sketch:
        print(sketch(written_map))
    print(summary(written_map, facts, args.seed))
    print(f"gen_skirmish_map: OK {map_path} and {enc_path.name} "
          f"({'verified' if args.check else 'written'}, all checks passed)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
