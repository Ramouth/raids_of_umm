"""Measure every stack in one elite trial army. Run from the repository root."""
import argparse
import csv
import json
import shutil
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from elite_trials import write
from ice_charge_trials import setup, simulate


REPORT = Path("reports/elite-trials/unit-weights")
BASE = "stronger"  # Ice Charge at 9–15, Mounted Archery and Ride-by
LEVY = {"defence": {"defense": 7}, "health": {"hitPoints": 10}, "numbers": {"skirmishGold": 77}}


def measure(args, folder, armies, layout, a, b):
    cmd = [str(args.sim), str(folder), "weights", json.dumps(armies[a]), json.dumps(armies[b]),
           str(args.runs), "--seed", str(args.seed), "--layout", layout]
    if b == args.faction:
        cmd.append("--weigh-enemy")
    result = subprocess.run(cmd, check=True, text=True, stdout=subprocess.PIPE)
    games = [json.loads(line) for line in result.stdout.splitlines()]
    if [g["seed"] for g in games] != list(range(args.seed, args.seed + args.runs)):
        raise ValueError(f"Missing seeds on {layout} for {a} versus {b}")
    expected = [(s["id"], s["count"]) for s in armies[args.faction]]
    for game in games:
        if [(s["id"], s["count"]) for s in game["stacks"]] != expected:
            raise ValueError(f"Unexpected stacks on {layout} for {a} versus {b}")
    return games


def summarize(games, roster, context):
    wins = sum(g["won"] for g in games)
    rows = []
    for i, unit in enumerate(roster):
        stacks = [g["stacks"][i] for g in games]
        without = sum(s["without"] for s in stacks)
        gains = sum(g["won"] and not s["without"] for g, s in zip(games, stacks))
        losses = sum(not g["won"] and s["without"] for g, s in zip(games, stacks))
        if gains - losses != wins - without:
            raise ValueError("Unpaired stack outcomes")
        # Normalize within each opening board before averaging across opponents.
        threat = sum(s["threat"] / sum(x["threat"] for x in g["stacks"])
                     for g, s in zip(games, stacks)) / len(games)
        rows.append(dict(**context, **unit, games=len(games), wins=wins, without=without,
                         gains=gains, losses=losses, threat_share=round(threat, 9),
                         damage=sum(s["damage"] for s in stacks), taken=sum(s["taken"] for s in stacks)))
    return rows


def describe_roster(base, groups):
    data = json.loads((base / "units.json").read_text())
    types = {u["id"]: u for u in data["units"]}
    roster = []
    for group in groups:
        u = types[group["id"]]
        price = u.get("skirmishGold") or u["cost"]["Gold"]
        roster.append(dict(**group, name=u["name"], tier=u["tier"], price=price, hp=u["hitPoints"]))
    return roster


def run(args, root):
    factions, armies = setup(root)
    if args.faction not in factions:
        raise ValueError(f"Choose a faction from {factions}")
    base = root / BASE
    roster = describe_roster(base, armies[args.faction])

    reference = {}
    if args.reference:
        if args.faction != "symmachy":
            raise ValueError("The Ice Charge reference is for Symmachy")
        with args.reference.open() as stream:
            for r in csv.DictReader(stream):
                reference[r["layout"], r["player"], r["enemy"], int(r["seed"])] = int(r["stronger_win"])

    variants = LEVY if args.faction == "symmachy" and not args.skip_levy else {}
    for name, changes in variants.items():
        folder = root / name
        shutil.copytree(base, folder)
        path = folder / "units.json"
        units = json.loads(path.read_text())
        next(u for u in units["units"] if u["id"] == "levy_spearman").update(changes)
        path.write_text(json.dumps(units))

    def compare(job):
        layout, a, b = job
        games = measure(args, base, armies, layout, a, b)
        if args.reference:
            for g in games:
                key = layout, a, b, g["seed"]
                if reference.get(key) != g["won"]:
                    raise ValueError(f"Missing or changed reference result for {key}")
        context = dict(layout=layout, player=a, enemy=b)
        rows = summarize(games, roster, context)
        results = []
        for name in variants:
            crew = armies
            if name == "numbers":
                crew = {**armies, "symmachy": [dict(s, count=11) if s["id"] == "levy_spearman" else s
                                               for s in armies["symmachy"]]}
            trial = simulate(args.sim, root / name, crew, layout, a, b, args.seed, args.runs)
            won = [(g["winner"] == 1) == (a == args.faction) for g in trial]
            results.append(dict(**context, variant=name, games=len(games), wins=sum(won),
                                gains=sum(w and not g["won"] for w, g in zip(won, games)),
                                losses=sum(not w and g["won"] for w, g in zip(won, games))))
        return rows, results

    layouts = json.loads(Path("data/arena.json").read_text())["layouts"]
    jobs = [(layout, a, b) for foe in factions if foe != args.faction for layout in layouts
            for a, b in [(args.faction, foe), (foe, args.faction)]]
    rows, levy = [], []
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for i, (measured, options) in enumerate(pool.map(compare, jobs), 1):
            rows.extend(measured)
            levy.extend(options)
            if i % (2 * len(layouts)) == 0:
                print(f"{i}/{len(jobs)} groups finished", flush=True)

    out = args.out or (REPORT if args.faction == "symmachy" else REPORT / args.faction)
    out.mkdir(parents=True, exist_ok=True)
    write(out / "weights.csv", rows)
    if levy:
        write(out / "levy.csv", levy)
    report = dict(faction=args.faction, seed=args.seed, runs=args.runs, rows=rows, levy=levy)
    (out / "data.js").write_text("const trial = " + json.dumps(report, ensure_ascii=False) + ";\n")
    for file, variant in [("ice-arrow.js", "arrow"), ("pin-charge.js", "pin")]:
        if not (out / file).exists():
            (out / file).write_text(f"const {variant}Trial = null;\n")
    if out.resolve() != REPORT.resolve():
        shutil.copyfile(REPORT / "index.html", out / "index.html")
    print(f"{out}/index.html • {len(jobs) * args.runs:,} full battles")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sim", type=Path, default=Path("godot/native/build/battle_sim"))
    parser.add_argument("--out", type=Path)
    parser.add_argument("--faction", default="symmachy")
    parser.add_argument("--seed", type=int, default=122800)
    parser.add_argument("--runs", type=int, default=240, help="seeds per layout, opponent and side")
    parser.add_argument("--jobs", type=int, default=6)
    parser.add_argument("--reference", type=Path, help="check full battles against Ice Charge games.csv")
    parser.add_argument("--skip-levy", action="store_true", help="omit the separate T1 experiments")
    args = parser.parse_args()
    if args.runs < 1 or args.jobs < 1 or args.seed < 0 or args.seed + args.runs > 2**32:
        parser.error("Use positive job and run counts and unsigned 32-bit seeds")
    with tempfile.TemporaryDirectory() as tmp:
        run(args, Path(tmp))
