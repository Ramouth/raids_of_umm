"""Replay only affected pairs when testing one troop at a time."""
import argparse
import csv
import json
import subprocess
import tempfile
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from elite_mix import MIXES, OUT, prepare, write


CASES = {
    "caller42": ("storm_caller", {"hitPoints": 42}),
    "skybreak": ("storm_caller", {"abilities": ["storm_bolt", "skybreak"]}),
    "rider47": ("gododdin_rider", {"minDamage": 4, "maxDamage": 7}),
}


def run(args, root):
    base, roster, teams, _ = prepare(root)
    original = json.loads((base / "units.json").read_text())
    with (args.out / "battles.csv").open() as stream:
        games = list(csv.DictReader(stream))
    for case in args.cases:
        uid, patch = CASES[case]
        faction = next(f for f, units in roster.items() if any(u["id"] == uid for u in units))
        units = json.loads(json.dumps(original))
        next(u for u in units["units"] if u["id"] == uid).update(patch)
        (base / "units.json").write_text(json.dumps(units))
        selected = [r for r in games if faction in (r["player"], r["enemy"])]

        def replay(r):
            budget = int(r["budget"])
            armies = [teams[budget, r[k], int(r[k+"_mix"])] for k in ("player", "enemy")]
            cmd = [str(args.sim), str(base), "profile", *map(json.dumps, armies), r["games"],
                   "--layout", r["layout"], "--seed", r["seed"]]
            replayed = subprocess.run(cmd, check=True, stdout=subprocess.PIPE)
            first = r["player"] == faction
            foe = r["enemy" if first else "player"]
            mix = int(r["player_mix" if first else "enemy_mix"])
            totals = Counter(games=0, baseline=0, wins=0, gains=0, losses=0)
            for i, (line, prev) in enumerate(zip(replayed.stdout.splitlines(), r["player_wins"], strict=True)):
                g = json.loads(line)
                if g["seed"] != int(r["seed"]) + i or g["winner"] not in (1, -1):
                    raise ValueError(f"Incomplete probe {r}")
                before, after = (prev == "1") == first, (g["winner"] == 1) == first
                totals.update(games=1, baseline=before, wins=after, gains=after > before, losses=before > after)
            return budget, foe, mix, totals

        results = {}
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            for gold, foe, mix, counts in pool.map(replay, selected):
                for f in ("all", foe):
                    for m in ("all", mix):
                        results.setdefault((gold, f, m), Counter()).update(counts)
        report = []
        for (budget, foe, mix), counts in results.items():
            rate = 100 * counts["wins"] / counts["games"]
            row = dict(budget=budget, faction=faction, opponent=foe, mix=mix, **counts, rate=round(rate, 4))
            report.append(row)
            if foe == mix == "all":
                print(case, row, flush=True)
        if len(report) != 2 * len(roster) * (MIXES + 1):
            raise ValueError("Incomplete grid")
        write(args.out / (case + ".csv"), report)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sim", type=Path, default=Path("godot/native/build/battle_sim"))
    parser.add_argument("--jobs", type=int, default=12)
    parser.add_argument("--out", type=Path, default=OUT)
    parser.add_argument("--cases", nargs="+", choices=list(CASES), default=list(CASES))
    with tempfile.TemporaryDirectory() as tmp:
        run(parser.parse_args(), Path(tmp))
