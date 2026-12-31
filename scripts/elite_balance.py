"""Round robin of the current elite trial armies. Run from the repository root."""
import argparse
import csv
import itertools
import json
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from elite_trials import TRIAL, write
from shariw_trials import prepare
from unit_weights import describe_roster


ROOT = Path("reports/elite-trials")


def verify(games):
    results = {(r["player"], r["enemy"], r["layout"], r["seed"]): r["winner"] for r in games}
    if len(results) != len(games):
        raise ValueError("Duplicate battle")
    for faction, folder, rule in [("symmachy", "symmachy-diagnosis", "line10_ice"),
                                  ("shariw", "shariw", "current")]:
        checked = 0
        with (ROOT / folder / "games.csv").open() as stream:
            for r in csv.DictReader(stream):
                a, b = faction, r["opponent"]
                if r["seat"] == "enemy":
                    a, b = b, a
                key = a, b, r["layout"], int(r["seed"])
                if key in results:
                    if (results[key] == faction) != bool(int(r[rule])):
                        raise ValueError(f"{rule} winner changed for {key}")
                    checked += 1
        print(f"{faction}: {checked:,} prior winners verified")


def run(args, root):
    _, armies = prepare(root)
    base = root / "current"
    trial = json.loads(TRIAL.read_text())
    factions = list(trial["armies"])
    layouts = json.loads(Path("data/arena.json").read_text())["layouts"]
    roster = {f: describe_roster(base, armies[f]) for f in factions}
    for f, units in roster.items():
        if sum(u["price"]*u["count"] for u in units) != trial["budget"] or len(units) != 5:
            raise ValueError(f"Check budget or stack count for {f}")
    seeds = range(args.seed, args.seed + args.runs)
    jobs = [(a, b, field) for a, b in itertools.permutations(factions, 2) for field in layouts]

    def play(job):
        a, b, field = job
        cmd = [str(args.sim), str(base), "profile", json.dumps(armies[a]), json.dumps(armies[b]),
               str(args.runs), "--layout", field, "--seed", str(args.seed)]
        result = subprocess.run(cmd, check=True, stdout=subprocess.PIPE, text=True)
        games = [json.loads(line) for line in result.stdout.splitlines()]
        if [g["seed"] for g in games] != list(seeds) or any(g["winner"] not in (1, -1) for g in games):
            raise ValueError(f"Missing or incomplete games in {job}")
        wins = sum(g["winner"] == 1 for g in games)
        detail = []
        for side, faction in [("player", a), ("enemy", b)]:
            ids = [u["id"] for u in roster[faction]]
            if any([s["id"] for s in g[side]["stacks"]] != ids for g in games):
                raise ValueError(f"Stack order changed for {job}")
            for i, uid in enumerate(ids):
                stacks = [g[side]["stacks"][i] for g in games]
                detail.append(dict(unit=uid, faction=faction,
                                   dealt=sum(s["dealt"] for s in stacks),
                                   taken=sum(s["taken"] for s in stacks),
                                   dead2=sum(s["hp2"] == 0 for s in stacks)))
        return (dict(player=a, enemy=b, layout=field, games=len(games), wins=wins, units=detail),
                [dict(player=a, enemy=b, layout=field, seed=g["seed"],
                      winner=a if g["winner"] == 1 else b) for g in games])

    groups, results = [], []
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for group, games in pool.map(play, jobs):
            groups.append(group)
            results.extend(games)
            if len(groups) % ((len(factions)-1)*len(layouts)) == 0:
                print(f"{len(results):,} battles finished", flush=True)
    verify(results)
    args.out.mkdir(exist_ok=True, parents=True)
    write(args.out / "games.csv", results)
    matchups = [{k: v for k, v in g.items() if k != "units"} for g in groups]
    write(args.out / "matchups.csv", matchups)
    write(args.out / "stacks.csv", [dict(**row, **u) for row, g in zip(matchups, groups) for u in g["units"]])
    view = dict(roster=roster, layouts=layouts, groups=groups, seed=args.seed, runs=args.runs)
    (args.out / "data.js").write_text("const trial = " + json.dumps(view, separators=(",", ":")) + ";\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sim", type=Path, default=Path("godot/native/build/battle_sim"))
    parser.add_argument("--seed", type=int, default=122800)
    parser.add_argument("--runs", type=int, default=240)
    parser.add_argument("--jobs", type=int, default=8)
    parser.add_argument("--out", type=Path, default=ROOT / "balance")
    args = parser.parse_args()
    if args.jobs < 1 or args.runs < 1 or args.seed < 0 or args.seed + args.runs > 2**32:
        parser.error("Use positive job and run counts and unsigned 32-bit seeds")
    with tempfile.TemporaryDirectory() as tmp:
        run(args, Path(tmp))
