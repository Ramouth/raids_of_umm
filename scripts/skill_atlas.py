"""Generate the offline design reference. No runtime data is written."""
import json
from collections import defaultdict
from html import escape
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(name):
    return json.loads((ROOT / "data" / (name + ".json")).read_text())


# Keys are player-facing families. Families with the same unit can share a scale.
SCALES = [
    ("Drag / Push / Slide / Step", "hexes", [1, 2, 3, 4, 5]),
    ("Build / Trap", "cells", [1, 2, 3, 4, 5]),
    ("Fire / Hazard", "damage per trigger", [5, 10, 15, 20, 25]),
    ("Slow", "maximum walk", [5, 4, 3, 2, 1]),
    ("Guard / Attack / March / Initiative", "stat points", [1, 2, 3, 4, 5]),
    ("Might / Weaken", "% damage change", [10, 15, 25, 35, 50]),
    ("Echo", "% second strike", [15, 25, 35, 45, 60]),
    ("Ice", "base damage / chance of Slow III", [[5, 20], [10, 30], [15, 40], [20, 50], [25, 60]]),
    ("Poison", "damage × future turns", [[2, 2], [3, 3], [5, 3], [5, 4], [7, 4]]),
    ("Volley", "centre / adjacent per thrower", ["22 / 12", "25 / 13", "32 / 16", "46 / 24", "95 / 48"]),
]

# Each row describes a recipe shared by one or more stable IDs.
RECIPES = [
    ("item_march quick_march", "March II", "Friendly pulse · radius 2"),
    ("item_ward", "Guard IV", "Friendly pulse · radius 2"),
    ("item_rally", "Attack IV", "Friendly pulse · radius 2"),
    ("tailwind", "March I + Initiative II", "Friendly pulse · radius 2"),
    ("scree_fall", "Trap V + Stop", "Entry · legacy 8 damage"),
    ("barb_snare", "Trap III + Stop + Daze", "Entry"),
    ("deep_mire", "Slow IV + Stop", "Area 1 · entry and start"),
    ("sandburst", "Volley III", "50% aim"),
    ("spore_burst", "Volley I", "40% aim"),
    ("skybreak", "Volley II", "65% aim"),
    ("word_of_ruin", "Volley IV", "75% aim"),
    ("black_sun", "Volley V + Hazard V", "Certain aim · cloud hits both sides on start"),
    ("shatterstone", "Scatter", "Troop payload · legacy 7 / 4 per thrower"),
    ("reed_screen", "Build I", "Opaque barricade · 25 HP"),
    ("cut_channel", "Clear", "Remove one obstacle"),
    ("grave_bind", "Root", "Once per target"),
    ("venom_gas", "8 damage + Weaken V + Poison III", "Area 1 · both sides on start · 5 × 3 future turns"),
    ("desert_wind", "Slide II", "Enemy · choose landing"),
    ("repel", "Push II", "Away from caster"),
    ("blight", "Hazard", "Line 3 · entry and start · legacy 12 damage"),
    ("binding_thread", "Weaken III", "L3 adds March −II and Initiative −II · roll 3+"),
    ("opportunity_strike", "Intercept", "Leaving reach · once per round"),
    ("kindred_ward", "Guard I → II", "L3 · radius 2"),
    ("challenge", "Mark", "L5 extends duration"),
    ("bramble_ring", "Hazard II → III + Slow IV", "L4 · arc 3 · entry"),
    ("shield_leap", "Swap then Mark", "Adjacent after swap · L4 extends mark"),
    ("carnyx_call", "Might I → II", "L3 · radius 2"),
    ("war_note", "Echo I → V", "Proposed milestones · retain legacy 10 steps for parity"),
    ("beacon_fire", "Fire III → IV", "L4 · line 3 · entry and start"),
    ("rally_blast", "Step II → III", "L4 · radius 2"),
    ("thorn_lash", "Slow IV", "L5 extends duration · cooldown 2"),
    ("call_grove", "Build III → IV", "L4 · trees"),
    ("grasping_roots pinning_stakes", "Root", "Once per target · L4 adds adjacent Slow IV"),
    ("hook barbed_tongue", "Drag I → II", "L5 · toward caster"),
    ("drag_out", "Drag III → IV + Daze", "L4 · toward caster"),
    ("hurl", "Slide III → IV", "L4 · enemy · choose landing"),
    ("locked_shields granite_wall", "Guard II → III", "L3 · radius 1"),
    ("shield_bash", "Mark + Push I", "L5 extends mark"),
    ("caltrops", "Hazard II → III + Slow IV", "L4 · line 3 · entry"),
    ("hold_the_line", "Mark + Guard II → III", "L4 · adjacent enemies marked · friendly pulse"),
    ("war_pipes blood_scent", "Attack I → II", "L3 · radius 1"),
    ("signal_note ferry_signal", "Step I → II", "L5 · radius 1"),
    ("fire_pots", "Fire III → IV", "L4 · line 2 · entry and start"),
    ("paean", "Might III → IV", "L4 · radius 2"),
    ("sling_stone", "Weaken V", "L5 extends duration"),
    ("raise_palisade", "Build III → IV", "L4 · barricades"),
    ("othismos crushing_step", "Push I → II + Follow", "L5 · step into vacated hex"),
    ("long_spear", "Push III → IV + Daze", "L4 · away from caster"),
    ("close_ranks", "Slide III + Guard II → III", "L4 · ally · choose landing"),
]


def catalogue():
    abilities = read("abilities")["abilities"]
    rows = [(key, (recipe, note)) for keys, recipe, note in RECIPES for key in keys.split()]
    lookup = dict(rows)
    ids = {a["id"] for a in abilities}
    if len(lookup) != len(rows) or len(ids) != len(abilities) or ids != lookup.keys():
        raise ValueError(f"Duplicate or missing skill mapping {ids ^ lookup.keys()}")
    sources = defaultdict(list)
    for c in read("sc_classes")["classes"]:
        owner = c["faction"] + " · " + c["name"] + (" (retired)" if c.get("retired") else "")
        branches = {m["id"]: m["name"] for n in c["tree"] for m in n.get("choice", [])}
        for n in c["tree"]:
            for m in [n] + n.get("choice", []):
                path = branches.get(n.get("requires", m.get("id")), "")
                for key in m.get("abilities", []):
                    sources[key].append(f"{owner} L{n['level']} {path}".strip())
    tags = defaultdict(list)
    for u in read("units")["units"]:
        for key in u.get("abilities", []):
            (sources if key in ids else tags)[key].append(u["name"])
        if "aura" in u:
            aura = u["aura"]
            tags[f"unit_aura · Guard {aura['defense']} · radius {aura['radius']}"].append(u["name"])
    for item in read("items")["items"]:
        if item.get("power"):
            sources[item["power"]].append(item["name"])
    if sources.keys() - ids:
        raise ValueError(sources.keys() - ids)
    for a in abilities:
        key = a["id"]
        a["recipe"], a["note"] = lookup[key]
        a["sources"] = sources[key]
    return abilities, tags


def appendix(tags):
    tree = read("hero_tree")
    for path in tree["paths"] + [tree["wildcard"]]:
        for node in path["nodes"]:
            yield path["name"], node["name"], node["text"], node.get("effect", {})
    for spell in read("spells")["spells"]:
        yield "SpellDef", spell["name"], spell["description"], spell["effects"]
    for tag, owners in sorted(tags.items()):
        yield "Unit metadata", tag, " · ".join(owners), {}


def live_paths(abilities):
    """Use the same grants and mutually exclusive upgrades as the game."""
    classes = read("sc_classes")
    upgrades = classes["training"]
    for a in abilities:
        training = upgrades.get(a["id"])
        if training:
            a["upgrades"] = [option["description"] for option in training["options"]]
            a["description"] = training["base"]
            a["note"] = "Choose · " + " or ".join(a["upgrades"])
            a["effects"] = [e for e in a["effects"] if e.get("min_level", 1) == 1]
    for character in classes["classes"]:
        if character.get("retired"):
            continue
        tree = character["tree"]
        branches = next(n["choice"] for n in tree if n["level"] == 2)
        for branch in branches:
            grants = defaultdict(list)
            for node in tree:
                if node.get("requires", branch["id"]) != branch["id"]:
                    continue
                level = node["level"]
                sources = [branch] if level == 2 else [node] + node.get("choice", [])
                slot = level
                for source in sources:
                    grants[slot].extend(source.get("abilities", []))
            title = character["name"] + " · " + branch["name"]
            mastery = next(n["description"] for n in tree if n.get("improve") and n.get("requires") == branch["id"])
            path = {"mastery": mastery, "revisit": character["revisit"], "max": character["max_level"]}
            seen = set()
            for level in (1, 2, 4, 6, 8, 10):
                keys = grants[level]
                if not keys or seen.intersection(keys) or len(set(keys)) != len(keys) or set(keys) - upgrades.keys():
                    raise ValueError(f"Missing upgrade or repeated unlock for {title} at {level}")
                seen.update(keys)
                path[level] = keys
            yield title, path


def generate():
    abilities, tags = catalogue()
    template = Path(__file__).with_suffix(".html").read_text()
    extra = "".join(
        f"<p><small>{escape(group)}</small> <b>{escape(name)}</b> · {escape(desc)}"
        f"<br><code>{escape(json.dumps(effect)) if effect else ''}</code></p>"
        for group, name, desc, effect in appendix(tags)
    )
    data = json.dumps([SCALES, abilities, dict(live_paths(abilities))], ensure_ascii=False).replace("<", r"\u003c")
    output = template.replace("<!-- appendix -->", extra).replace("/* data */", data)
    (ROOT / "reports" / "skill-atlas.html").write_text(output)


if __name__ == "__main__":
    generate()
