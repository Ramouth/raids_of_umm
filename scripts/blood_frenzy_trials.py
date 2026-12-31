"""Pair the Vein Hunter's kill, follow-up and fallback heal against the elite round robin."""
import argparse
import csv
import json
import shutil
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from elite_trials import TRIAL, write
from rider_trials import simulate
from shariw_trials import prepare
from symmachy_report import pair


ROOT = Path("reports/elite-trials")
CASES = ("current", "pursuit", "blood_frenzy")
METRICS = ("pursue", "strikes", "pins", "feed", "heals", "hp", "midfight_heals")


def setup(root):
    _, armies = prepare(root)
    for name in CASES[1:]:
        folder = root / name
        shutil.copytree(root / "current", folder)
        path = folder / "units.json"
        data = json.loads(path.read_text())
        hunter = next(u for u in data["units"] if u["id"] == "vein_hunter")
        hunter["abilities"].append("blood_frenzy")
        path.write_text(json.dumps(data))
        if name == "pursuit":
            path = folder / "abilities.json"
            book = json.loads(path.read_text())
            ability = next(a for a in book["abilities"] if a["id"] == "blood_frenzy")
            ability["effects"][0]["heal_pct"] = 0
            path.write_text(json.dumps(book))
    return armies


def run(args, root):
    armies = setup(root)
    foes = [f for f in json.loads(TRIAL.read_text())["armies"] if f != "below"]
    fields = json.loads(Path("data/arena.json").read_text())["layouts"]
    with (ROOT / "balance/games.csv").open() as stream:
        reference = {(r["player"], r["enemy"], r["layout"], int(r["seed"])): r["winner"] == "below"
                     for r in csv.DictReader(stream) if "below" in (r["player"], r["enemy"])}
    jobs = [(foe, field, side) for foe in foes for field in fields for side in ("player", "enemy")]

    def play(task):
        case, (foe, field, side) = task
        a, b = ("below", foe) if side == "player" else (foe, "below")
        games = simulate(args.sim, root / case, armies, field, a, b, args.seed, args.runs)
        rows = []
        for g in games:
            win = int((g["winner"] == 1) == (side == "player"))
            key = a, b, field, g["seed"]
            if case == "current" and key in reference and reference[key] != win:
                raise ValueError(f"Baseline drift at {key}")
            metrics = {k: g[side].get("frenzy_" + k, 0) for k in METRICS}
            if (not 0 <= metrics["pins"] <= metrics["strikes"] <= metrics["pursue"]
                    or not 0 <= metrics["midfight_heals"] <= metrics["heals"] <= metrics["feed"]
                    or (case != "blood_frenzy" and metrics["hp"])
                    or (case == "current" and any(metrics.values()))):
                raise ValueError(f"Inconsistent events in {task} at seed {g['seed']}")
            rows.append(dict(opponent=foe, layout=field, seat=side, seed=g["seed"], win=win, **metrics))
        return case, rows

    paired, groups = {}, []
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        tasks = [(case, job) for case in CASES for job in jobs]
        for case, rows in pool.map(play, tasks):
            context = {k: rows[0][k] for k in ("opponent", "layout", "seat")}
            for r in rows:
                game = paired.setdefault((*context.values(), r["seed"]), dict(**context, seed=r["seed"]))
                game[case] = r["win"]
                if case == "blood_frenzy":
                    game.update({k: r[k] for k in METRICS})
            groups.append(dict(case=case, **context, games=len(rows), wins=sum(r["win"] for r in rows),
                               **{k: sum(r[k] for r in rows) for k in METRICS}))
            if len(groups) % len(jobs) == 0:
                print(case, sum(r["wins"] for r in groups[-len(jobs):]), "wins of", len(paired), flush=True)
    games = list(paired.values())
    if len(games) != args.runs*len(jobs) or any(set(CASES) - g.keys() for g in games):
        raise ValueError("Missing or repeated battles")
    comparisons = []
    for foe in ["all", *foes]:
        battles = games if foe == "all" else [g for g in games if g["opponent"] == foe]
        for case, control in [("pursuit", "current"), ("blood_frenzy", "current"), ("blood_frenzy", "pursuit")]:
            comparisons.append(pair(battles, case, control, foe))
    args.out.mkdir(exist_ok=True, parents=True)
    write(args.out / "games.csv", games)
    write(args.out / "groups.csv", groups)
    write(args.out / "comparisons.csv", comparisons)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sim", type=Path, default=Path("godot/native/build/battle_sim"))
    parser.add_argument("--jobs", type=int, default=8)
    parser.add_argument("--runs", type=int, default=240)
    parser.add_argument("--seed", type=int, default=122800)
    parser.add_argument("--out", type=Path, default=ROOT / "blood-frenzy")
    args = parser.parse_args()
    if args.jobs < 1 or args.runs < 1 or args.seed < 0 or args.seed + args.runs > 2**32:
        parser.error("Use positive job and run counts and unsigned 32-bit seeds")
    with tempfile.TemporaryDirectory() as tmp:
        run(args, Path(tmp))
