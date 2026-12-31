"""Verify the paired trials and prepare the local Symmachy diagnosis page."""
import argparse
import csv
import json
import math
import statistics
from collections import defaultdict
from pathlib import Path

from elite_trials import write
from symmachy_diagnosis import BASE, CASES, IDS, OUT, ROOT


def read(path):
    with path.open() as stream:
        return [{k: int(v) if v.isdigit() else v for k, v in r.items()} for r in csv.DictReader(stream)]


def key(row):
    return row["opponent"], row["layout"], row["seat"]


def pair(games, case, control, opponent):
    by_seed = defaultdict(list)
    wins = before = gains = losses = 0
    for row in games:
        x, y = row[case], row[control]
        wins += x
        before += y
        gains += x > y
        losses += x < y
        by_seed[row["seed"]].append(x - y)
    changes = [100 * statistics.mean(values) for values in by_seed.values()]
    delta = statistics.mean(changes)
    margin = 1.96 * statistics.stdev(changes) / math.sqrt(len(changes)) if len(changes) > 1 else None
    return dict(case=case, control=control, opponent=opponent, games=len(games), wins=wins,
                control_wins=before, gains=gains, losses=losses, change_pp=round(delta, 4),
                low_pp=round(delta-margin, 4) if margin is not None else "",
                high_pp=round(delta+margin, 4) if margin is not None else "")


def generate(folder):
    games = read(folder / "games.csv")
    groups = read(folder / "groups.csv")
    stacks = read(folder / "stacks.csv")
    trials = [case for case in CASES if case in games[0]]
    opponents = list(dict.fromkeys(r["opponent"] for r in games))
    seeds = sorted({r["seed"] for r in games})
    layouts = json.loads(Path("data/arena.json").read_text())["layouts"]
    expected = {(foe, layout, seat) for foe in opponents for layout in layouts for seat in ("player", "enemy")}
    if "baseline" not in trials or len(opponents) != 6 or len(games) != len(expected)*len(seeds):
        raise ValueError("A complete baseline and matching opponents are required")
    board = defaultdict(dict)
    reference = {(r["layout"], r["player"], r["enemy"], r["seed"]):r["pin"]
                 for r in read(ROOT / "unit-weights/pin.csv")}
    for r in games:
        board[key(r)][r["seed"]] = r
        a, b = ("symmachy", r["opponent"]) if r["seat"] == "player" else (r["opponent"], "symmachy")
        previous = reference.get((r["layout"], a, b, r["seed"]))
        if previous is not None and previous != r["baseline"]:
            raise ValueError(f"Reference winner changed for {key(r)} at {r['seed']}")
    if set(board) != expected or any(sorted(v) != seeds for v in board.values()):
        raise ValueError("Duplicate or missing battle")
    indexed = defaultdict(list)
    for r in stacks:
        indexed[r["case"],key(r),r["army"]].append(r)
    seen = set()
    for g in groups:
        tag = g["case"], key(g)
        if tag in seen or g["games"] != len(seeds) or sum(r[g["case"]] for r in board[key(g)].values()) != g["wins"]:
            raise ValueError(f"Inconsistent outcomes in {tag}")
        seen.add(tag)
        for side, army in [("us","symmachy"),("foe",g["opponent"])]:
            units = indexed[g["case"],key(g),army]
            if len({s["unit"] for s in units}) != 5 or len(units) != 5:
                raise ValueError(f"Missing stacks for {tag} {army}")
            for name in ("hp","hp1","hp2","dealt","dealt2","slowed","frozen","frozen_attacks"):
                if sum(s[name] for s in units) != g[side+"_"+name]:
                    raise ValueError(f"Stack totals differ for {tag} {army} {name}")
            if g[side+"_frozen"] > g[side+"_freeze_hits"] or g[side+"_slowed"] > g[side+"_slow_hits"]:
                raise ValueError(f"Invalid control counts for {tag}")
    if len(seen) != len(trials)*len(expected) or len(stacks) != len(seen)*10:
        raise ValueError("Incomplete report")
    comparisons = []
    for foe in ["all", *opponents]:
        battles = games if foe == "all" else [r for r in games if r["opponent"] == foe]
        for case in trials:
            controls = ["baseline"]
            if case.startswith("freeze"):
                controls.append("slow")
            if case in ("guards_and_ice", "knights_and_ice"):
                controls.extend(["freeze25", "more_guards" if case == "guards_and_ice" else "two_knights"])
            controls.extend({
                "levy12": ["levy_hp"],
                "levy_cover": ["levy12"],
                "levy10_ice": ["freeze25", "levy_hp"],
                "levy12_ice": ["freeze25", "levy12", "levy10_ice"],
                "levy_cover_ice": ["freeze25", "levy_cover", "levy12_ice"],
                "line10_ice": ["knights_and_ice", "levy10_ice"],
                "line12_ice": ["knights_and_ice", "levy12_ice", "line10_ice"],
                "cover10_ice": ["levy10_ice"],
                "line_cover_ice": ["line10_ice", "cover10_ice"],
                "support_ice": ["levy_cover_ice"],
            }.get(case, []))
            for control in controls:
                if control in trials:
                    comparisons.append(pair(battles, case, control, foe))
    write(folder/"comparisons.csv", comparisons)
    # Keep only columns needed in the offline view. CSV files retain both sides and all measures.
    def compact(rows, fields):
        return [fields, [[r[k] for k in fields] for r in rows]]
    names = {u["id"]:u["name"] for source in ("data/units.json", "data/trials/elite_troops.json")
             for u in json.loads(Path(source).read_text())["units"]}
    fields = ["case","opponent","layout","seat","games"]
    view = dict(opponents=opponents, layouts=layouts, seeds=[seeds[0], seeds[-1]],
                ids=IDS, names={r["unit"]: names[r["unit"]] for r in stacks},
                rules={c:CASES[c] for c in trials},
                counts={c:CASES[c].get("counts",BASE) for c in trials},
                groups=compact(groups, fields+["gold","wins","us_hp","us_hp1","us_hp2","foe_hp","foe_hp1","foe_hp2",
                                              "us_shots","foe_frozen","foe_frozen_attacks","us_frozen","foe_slowed"]),
                stacks=compact(stacks, fields+["army","unit","hp","hp2","dead2","dealt","dealt2","taken","attacks","never_attacked"]))
    (folder/"data.js").write_text("const study = " + json.dumps(view, separators=(",",":")) + ";\n")
    print(f"Verified {len(games)*len(trials):,} battles across {len(trials)} cases.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--folder", type=Path, default=OUT)
    generate(parser.parse_args().folder)
