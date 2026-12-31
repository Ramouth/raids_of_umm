"""Compare Parting Shot with Mounted Archery on the same Rider Archer."""
import argparse
import json
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from elite_trials import prepare, write
from rider_trials import simulate


SKILLS = ("parting_shot", "mounted_archery")
MOVES = ("stationary", "before_only", "after_only", "split")


def setup(root):
    folders = {}
    for skill in SKILLS:
        for ride_by in (False, True):
            folder = root / (skill + ("_ride_by" if ride_by else ""))
            folder.mkdir()
            factions, armies = prepare(folder)
            path = folder / "units.json"
            data = json.loads(path.read_text())
            units = {u["id"]: u for u in data["units"]}
            units["rider_archer"]["abilities"] = [skill]
            if ride_by:
                units["gododdin_rider"]["abilities"] = ["ride_by"]
            path.write_text(json.dumps(data))
            folders[skill, ride_by] = folder
    return folders, factions, armies


def run(args, root):
    folders, factions, armies = setup(root)
    layouts = json.loads(Path("data/arena.json").read_text())["layouts"]
    # Keep the new Cruths pairing separate so the main sample weights each faction equally.
    jobs = [(layout, a, b, ride_by) for ride_by in (False, True) for layout in layouts
            for foe in (["cruths"] if ride_by else factions) if foe != "symmachy"
            for a, b in [("symmachy", foe), (foe, "symmachy")]]

    def compare(job):
        layout, a, b, ride_by = job
        side = "player" if a == "symmachy" else "enemy"
        rows = [dict(layout=layout, player=a, enemy=b, seed=s) for s in range(args.seed, args.seed + args.runs)]
        for skill in SKILLS:
            games = simulate(args.sim, folders[skill, ride_by], armies, layout, a, b, args.seed, args.runs)
            for row, game in zip(rows, games):
                stats = game[side]
                if sum(stats.get(k, 0) for k in MOVES) != stats.get("archer_shots", 0):
                    raise ValueError(f"Unclassified shots for {row} {skill}")
                row[skill + "_win"] = int((game["winner"] == 1) == (side == "player"))
                for key in (*MOVES, "archer_blocked", "opened_shot", "cleared_screen"):
                    row[skill + "_" + key] = stats.get(key, 0)
        return rows

    results = {False: [], True: []}
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for job, rows in zip(jobs, pool.map(compare, jobs)):
            results[job[-1]].extend(rows)
    args.out.mkdir(exist_ok=True, parents=True)
    for ride_by, rows in results.items():
        name = "against_ride_by" if ride_by else "games"
        write(args.out / (name + ".csv"), rows)
        for skill in SKILLS:
            wins = sum(r[skill + "_win"] for r in rows)
            shots = {move: sum(r[skill + "_" + move] for r in rows) for move in MOVES}
            print(f"{name} {skill}  {wins}/{len(rows)} wins ({wins/len(rows):.2%}), {shots}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sim", type=Path, default=Path("godot/native/build/battle_sim"))
    parser.add_argument("--out", type=Path, default=Path("reports/elite-trials/mounted-archery"))
    parser.add_argument("--seed", type=int, default=122800)
    parser.add_argument("--runs", type=int, default=240, help="seeds per layout, opponent and side")
    parser.add_argument("--jobs", type=int, default=6)
    with tempfile.TemporaryDirectory() as tmp:
        run(parser.parse_args(), Path(tmp))
