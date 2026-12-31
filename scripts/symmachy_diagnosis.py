"""Paired Symmachy attrition, roster and Ice Arrow experiments. Run from repo root."""
import argparse
import csv
import json
import shutil
import subprocess
import tempfile
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from elite_trials import write
from ice_charge_trials import setup


ROOT = Path("reports/elite-trials")
OUT = ROOT / "symmachy-diagnosis"
IDS = ("levy_spearman", "desert_archer", "armoured_warrior", "rider_archer", "rider_knight")
BASE = (9, 6, 6, 3, 1)
STURDY = {"levy_spearman": {"hitPoints": 12}}
COVER = {"levy_spearman": {"hitPoints": 12, "aura": {"radius": 1, "defense": 2}}}
COVER10 = {"levy_spearman": {**COVER["levy_spearman"], "hitPoints": 10}}
# Keep the three-turn cooldown, half-damage ring, friendly fire and pin rule fixed.
# Freeze is part of the ice chance. 100/25 means 75% Slow and 25% Freeze before resistance.
CASES = {
    "baseline": {},
    "slow": {"slow": 100},
    "freeze10": {"slow": 100, "freeze": 10},
    "freeze25": {"slow": 100, "freeze": 25},
    "freeze50": {"slow": 100, "freeze": 50},
    "levy_hp": {"stats": {"levy_spearman": {"hitPoints": 10}}},
    "guard_move": {"stats": {"armoured_warrior": {"moveRange": 4}}},
    "swap": {"order": (2, 1, 0, 3, 4)},
    "two_knights": {"counts": (10, 4, 6, 2, 2)},
    "more_bows": {"counts": (9, 7, 2, 5, 1)},
    "more_guards": {"counts": (9, 5, 10, 1, 1)},
    "foot_bows_to_guards": {"counts": (9, 3, 8, 3, 1)},
    "riders_to_guards": {"counts": (9, 6, 9, 1, 1)},
    "guards_and_ice": {"counts": (9, 5, 10, 1, 1), "slow": 100, "freeze": 25},
    "levies_to_knight": {"counts": (2, 6, 6, 3, 2)},
    "foot_bows_to_knight": {"counts": (9, 2, 6, 3, 2)},
    "riders_to_knight": {"counts": (10, 6, 6, 1, 2)},
    "knights_and_ice": {"counts": (10, 4, 6, 2, 2), "slow": 100, "freeze": 25},
    "levy12": {"stats": STURDY},
    "levy_cover": {"stats": COVER},
    "levy10_ice": {"stats": {"levy_spearman": {"hitPoints": 10}}, "slow": 100, "freeze": 25},
    "levy12_ice": {"stats": STURDY, "slow": 100, "freeze": 25},
    "levy_cover_ice": {"stats": COVER, "slow": 100, "freeze": 25},
    "line10_ice": {"counts": (10, 4, 6, 2, 2), "stats": {"levy_spearman": {"hitPoints": 10}},
                   "slow": 100, "freeze": 25},
    "line12_ice": {"counts": (10, 4, 6, 2, 2), "stats": STURDY, "slow": 100, "freeze": 25},
    "cover10_ice": {"stats": COVER10, "slow": 100, "freeze": 25},
    "line_cover_ice": {"counts": (10, 4, 6, 2, 2), "stats": COVER10, "slow": 100, "freeze": 25},
    "support_ice": {"stats": {**COVER, "armoured_warrior": {"moveRange": 4}}, "slow": 100, "freeze": 25},
}


def prepare_case(root, case, armies):
    spec = CASES[case]
    directory = root / case
    shutil.copytree(root / "physical", directory)
    units_file = directory / "units.json"
    data = json.loads(units_file.read_text())
    units = {u["id"]: u for u in data["units"]}
    units["desert_archer"]["abilities"].append("ice_arrow")
    units["rider_knight"]["abilities"] = ["pin_charge"]
    for uid, stats in spec.get("stats", {}).items():
        units[uid].update(stats)
    units_file.write_text(json.dumps(data))
    book = directory / "abilities.json"
    data = json.loads(book.read_text())
    ice = next(a for a in data["abilities"] if a["id"] == "ice_arrow")
    ice.update(slow_chance=spec.get("slow", 25), freeze_chance=spec.get("freeze", 0))
    book.write_text(json.dumps(data))
    counts = spec.get("counts", BASE)
    army = [dict(id=IDS[i], count=counts[i]) for i in spec.get("order", range(5))]
    cost = sum(units[r["id"]]["skirmishGold"] * r["count"] for r in army)
    if cost > 5000 or (case == "baseline" and (cost != 5000 or army != armies["symmachy"])):
        raise ValueError(f"Check {case} army and budget ({cost})")
    return {**armies, "symmachy": army}, cost


def summarize(games, case, layout, foe, seat, cost, teams):
    group = dict(case=case, opponent=foe, layout=layout, seat=seat, gold=cost, games=len(games))
    totals, units, outcomes = Counter(), {}, []
    for g in games:
        win = int((g["winner"] == 1) == (seat == "player"))
        outcomes.append(win)
        totals["wins"] += win
        board = {}
        for side in ("player", "enemy"):
            us = side == seat
            army = "symmachy" if us else foe
            stacks = g[side]["stacks"]
            if [r["id"] for r in stacks] != [r["id"] for r in teams[army]]:
                raise ValueError(f"Bad stack order in {group}")
            state = Counter()
            for stack in stacks:
                record = units.setdefault((army, stack["id"]), Counter())
                record.update({k:v for k,v in stack.items() if k != "id"})
                record["dead2"] += stack["hp2"] == 0
                record["never_attacked"] += stack["attacks"] == 0
                record["no_attack2"] += stack["attacks2"] == 0
                for k in ("hp", "hp1", "hp2", "dealt", "dealt2", "frozen", "frozen_attacks", "slowed"):
                    state[k] += stack[k]
            ice = g[side]["ice"]
            state["freeze_hits"] = ice.get("frozen", 0)
            state["slow_hits"] = ice.get("slowed", 0)
            state["shots"] = ice.get("shots", 0)
            if state["frozen_attacks"] > state["frozen"] or state["frozen"] > state["freeze_hits"]:
                raise ValueError(f"Bad freeze accounting in {group}")
            prefix = "us" if us else "foe"
            totals.update({prefix+"_"+k:v for k,v in state.items()})
            board[prefix] = state
        if board["us"]["hp2"] < board["foe"]["hp2"]:
            totals["behind2"] += 1
            totals["wins_behind2"] += win
    stacks = [dict(**group, army=army, unit=uid, **record) for (army,uid), record in units.items()]
    return dict(**group, **totals), stacks, outcomes


def run(args, root):
    factions, armies = setup(root)
    layouts = json.loads(Path("data/arena.json").read_text())["layouts"]
    with (ROOT / "unit-weights/pin.csv").open() as f:
        reference = {(r["layout"], r["player"], r["enemy"], int(r["seed"])): int(r["pin"])
                     for r in csv.DictReader(f)}
    cases = {case: prepare_case(root, case, armies) for case in args.cases}
    jobs = [(layout, foe, seat) for foe in factions if foe != "symmachy" for layout in layouts
            for seat in ("player","enemy")]
    seeds = range(args.seed, args.seed + args.runs)
    paired = {(*job, s):dict(layout=job[0], opponent=job[1], seat=job[2], seed=s) for job in jobs for s in seeds}

    def play(task):
        case, job = task
        layout, foe, seat = job
        a, b = ("symmachy",foe) if seat == "player" else (foe,"symmachy")
        teams, cost = cases[case]
        cmd = [str(args.sim), str(root / case), "profile", json.dumps(teams[a]), json.dumps(teams[b]),
               str(args.runs), "--seed", str(args.seed), "--layout", layout]
        result = subprocess.run(cmd, check=True, stdout=subprocess.PIPE, text=True)
        games = [json.loads(line) for line in result.stdout.splitlines()]
        if [g["seed"] for g in games] != list(seeds) or any(g["winner"] not in (1,-1) for g in games):
            raise ValueError(f"Incomplete trial for {task}")
        row, stacks, wins = summarize(games, case, layout, foe, seat, cost, teams)
        if case == "baseline":
            for seed, win in zip(seeds, wins):
                key = layout, a, b, seed
                if key in reference and reference[key] != win:
                    raise ValueError(f"Changed reference winner for {key}")
        return case, job, row, stacks, wins

    rows, stacks = [], []
    args.out.mkdir(exist_ok=True, parents=True)
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        tasks = [(case, job) for case in cases for job in jobs]
        for i, (case, job, row, detail, wins) in enumerate(pool.map(play, tasks), 1):
            rows.append(row)
            stacks.extend(detail)
            for seed, win in zip(seeds, wins):
                paired[(*job,seed)][case] = win
            if i % len(jobs) == 0:
                count = sum(r["wins"] for r in rows[-len(jobs):])
                # Checkpoint complete paired blocks, never partial matchups.
                write(args.out / "groups.csv", rows)
                write(args.out / "stacks.csv", stacks)
                write(args.out / "games.csv", list(paired.values()))
                print(f"{case:24} {count}/{len(paired)} ({count/len(paired):.2%})", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sim", type=Path, default=Path("godot/native/build/battle_sim"))
    parser.add_argument("--seed", type=int, default=122800)
    parser.add_argument("--runs", type=int, default=240)
    parser.add_argument("--jobs", type=int, default=8)
    parser.add_argument("--cases", nargs="+", choices=list(CASES), default=list(CASES))
    parser.add_argument("--out", type=Path, default=OUT)
    args = parser.parse_args()
    if args.runs < 1 or args.jobs < 1 or args.seed < 0 or args.seed + args.runs > 2**32:
        parser.error("Use positive job and run counts and unsigned 32-bit seeds")
    with tempfile.TemporaryDirectory() as tmp:
        run(args, Path(tmp))
