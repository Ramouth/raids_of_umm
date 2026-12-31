"""Transfer the Knight's ice burst to the Desert Archer in the fixed trial army."""
import argparse
import csv
import json
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from ice_charge_trials import BURST_STATS, setup, simulate
from elite_trials import write
from unit_weights import REPORT, describe_roster, measure, summarize


def run(args, root):
    factions, armies = setup(root)
    # Physical Charge already matches the Ice Charge profile in every other respect.
    base = root / "physical"
    path = base / "units.json"
    data = json.loads(path.read_text())
    units = {u["id"]: u for u in data["units"]}
    units["desert_archer"]["abilities"].append("ice_arrow")
    charge = "pin_charge" if args.pin_charge else "knight_charge"
    units["rider_knight"]["abilities"] = [charge]
    variant = "pin" if args.pin_charge else "arrow"
    path.write_text(json.dumps(data))
    roster = describe_roster(base, armies[args.faction])
    source = args.reference or (args.out / "arrow.csv" if args.pin_charge else REPORT.parent / "ice-charge/games.csv")
    with source.open() as stream:
        reference = {(r["layout"], r["player"], r["enemy"], int(r["seed"])): r
                     for r in csv.DictReader(stream)}

    def compare(job):
        layout, a, b = job
        side = "player" if a == args.faction else "enemy"
        context = dict(layout=layout, player=a, enemy=b)
        games = measure(args, base, armies, layout, a, b)
        effects = simulate(args.sim, base, armies, layout, a, b, args.seed, args.runs)
        records = []
        for game, played in zip(games, effects):
            seed = game["seed"]
            original = reference[layout, a, b, seed]
            if game["won"] != ((played["winner"] == 1) == (side == "player")):
                raise ValueError(f"Battle mismatch for {job} seed {seed}")
            stats = played[side]
            shots = stats.get("ice_arrow", 0)
            if (stats.get("ice_charge", 0) or shots != played["opportunities"][side].get("ice_arrow", {}).get("used", 0)
                    or stats.get("ice_multi_casts", 0) > shots or stats.get("ice_friendly_casts", 0) > shots):
                raise ValueError(f"Invalid ice attribution for {job} seed {seed}")
            control = (dict(arrow=int(original["arrow"])) if args.pin_charge else
                       dict(knight=int(original["stronger_win"]), physical=int(original["physical_win"])))
            if stats.get("pinned_charges", 0) > stats.get(charge, 0) or stats.get("collisions", 0):
                raise ValueError(f"Invalid Charge attribution for {job} seed {seed}")
            records.append(dict(**context, seed=seed, **control, **{variant: int(game["won"])},
                                shots=shots, charges=stats.get(charge, 0), pinned_charges=stats.get("pinned_charges", 0),
                                **{key: stats.get("ice_" + key, 0) for key in BURST_STATS}))
        totals = {key: sum(r[key] for r in records) for key in records[0] if key not in context and key != "seed"}
        return summarize(games, roster, context), records, {**context, **totals}

    layouts = json.loads(Path("data/arena.json").read_text())["layouts"]
    jobs = [(layout, a, b) for foe in factions if foe != args.faction for layout in layouts
            for a, b in [(args.faction, foe), (foe, args.faction)]]
    rows, records, groups = [], [], []
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for i, (weights, results, summary) in enumerate(pool.map(compare, jobs), 1):
            rows.extend(weights)
            records.extend(results)
            groups.append(summary)
            if i % (2 * len(layouts)) == 0:
                print(f"{i}/{len(jobs)} groups finished", flush=True)
    args.out.mkdir(exist_ok=True, parents=True)
    write(args.out / f"{variant}-weights.csv", rows)
    write(args.out / f"{variant}.csv", records)
    report = dict(seed=args.seed, runs=args.runs, rows=rows, groups=groups)
    script = "pin-charge.js" if args.pin_charge else "ice-arrow.js"
    (args.out / script).write_text(f"const {variant}Trial = " + json.dumps(report, ensure_ascii=False) + ";\n")
    print(f"{charge} with Ice Arrow won {sum(r[variant] for r in records):,} of {len(records):,} battles")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.set_defaults(faction="symmachy")
    parser.add_argument("--sim", type=Path, default=Path("godot/native/build/battle_sim"))
    parser.add_argument("--reference", type=Path, help="override the corresponding previous trial CSV")
    parser.add_argument("--pin-charge", action="store_true", help="use full run-up damage on pins, paired with arrow.csv")
    parser.add_argument("--out", type=Path, default=REPORT)
    parser.add_argument("--seed", type=int, default=122800)
    parser.add_argument("--runs", type=int, default=240)
    parser.add_argument("--jobs", type=int, default=6)
    args = parser.parse_args()
    if args.jobs < 1 or args.runs < 1:
        parser.error("Use positive job and run counts")
    with tempfile.TemporaryDirectory() as tmp:
        run(args, Path(tmp))
