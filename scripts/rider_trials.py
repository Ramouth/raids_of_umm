"""Paired Gododdin Rider trials. Run from the repository root."""
import argparse
import json
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from elite_trials import prepare, write


VARIANTS = ("ride_down", "ride_by", "double_engagement")


def setup(root):
    for skill in VARIANTS:
        folder = root / skill
        folder.mkdir()
        factions, armies = prepare(folder)
        path = folder / "units.json"
        data = json.loads(path.read_text())
        rider = next(unit for unit in data["units"] if unit["id"] == "gododdin_rider")
        rider["abilities"] = [skill]
        path.write_text(json.dumps(data))
    return factions, armies


def simulate(sim, folder, armies, layout, a, b, seed, runs, trace=False):
    cmd = [str(sim), str(folder), "trace" if trace else "outcomes", json.dumps(armies[a]),
           json.dumps(armies[b]), str(runs), "--seed", str(seed), "--layout", layout, "--repeats", "1"]
    result = subprocess.run(cmd, capture_output=True, text=True)
    if result.returncode:
        raise RuntimeError(f"{folder.name} {layout} {a} {b} {result.stderr[-1500:]}")
    games = [json.loads(line) for line in result.stdout.splitlines()]
    if [g["seed"] for g in games] != list(range(seed, seed + runs)) or any(not g["winner"] for g in games):
        raise ValueError(f"Missing or unfinished battle in {folder.name} {layout} {a} {b}")
    return games


def run(args, root):
    factions, armies = setup(root)
    layouts = json.loads(Path("data/arena.json").read_text())["layouts"]
    jobs = [(layout, a, b) for layout in layouts for foe in factions if foe != "cruths"
            for a, b in [("cruths", foe), (foe, "cruths")]]

    def compare(job):
        layout, a, b = job
        side = "player" if a == "cruths" else "enemy"
        rows = [dict(layout=layout, player=a, enemy=b, seed=s) for s in range(args.seed, args.seed + args.runs)]
        for skill in VARIANTS:
            games = simulate(args.sim, root / skill, armies, layout, a, b, args.seed, args.runs)
            for row, game in zip(rows, games):
                stats = game[side]
                row[skill + "_win"] = int((game["winner"] == 1) == (side == "player"))
                row[skill + "_strikes"] = stats.get("rider_strikes", 0)
                if skill == "ride_down":
                    row["ride_down_hits"] = stats.get("ride_down_hits", 0)
                    continue
                turns = game["opportunities"][side].get(skill, {})
                uses = turns.get("used", 0)
                doubles = stats.get("rider_doubles", 0)
                if uses != stats.get(skill, 0) or doubles > uses or 2 * doubles > row[skill + "_strikes"]:
                    raise ValueError(f"Inconsistent attack counts for {skill} {row}")
                row[skill + "_available"] = uses + turns.get("passed", 0)
                row[skill + "_used"] = uses
                row[skill + "_doubles"] = doubles
                row[skill + "_cooldown"] = turns.get("cooldown", 0)
        return rows

    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        results = [r for batch in pool.map(compare, jobs) for r in batch]
    args.out.mkdir(exist_ok=True, parents=True)
    write(args.out / "games.csv", results)
    for skill in VARIANTS:
        wins = sum(r[skill + "_win"] for r in results)
        doubles = sum(r.get(skill + "_doubles", 0) for r in results)
        battles = sum(r.get(skill + "_doubles", 0) > 0 for r in results)
        print(f"{skill}  {wins}/{len(results)} wins ({wins/len(results):.2%}), {doubles} doubles in {battles} battles")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sim", type=Path, default=Path("godot/native/build/battle_sim"))
    parser.add_argument("--out", type=Path, default=Path("reports/elite-trials/riders"))
    parser.add_argument("--seed", type=int, default=122800)
    parser.add_argument("--runs", type=int, default=240, help="seeds per layout, opponent and side")
    parser.add_argument("--jobs", type=int, default=6)
    with tempfile.TemporaryDirectory() as tmp:
        run(parser.parse_args(), Path(tmp))
