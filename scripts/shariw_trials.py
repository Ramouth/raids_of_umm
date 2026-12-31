"""Compare the Oasis Shaman and Rhino Rider against the latest elite armies."""
import argparse
import csv
import json
import shutil
import tempfile
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from elite_trials import write
from rider_trials import simulate
from symmachy_diagnosis import OUT as SYMMACHY, prepare_case, setup
from symmachy_report import pair, read
from unit_weights import describe_roster, measure, summarize


OUT = SYMMACHY.parent / "shariw"
CASES = {
    # Keep prices, numbers, initiative, shot damage and ordinary strikes fixed.
    # None removes that special rule only.
    "current": ("ancestral_mark", 2),
    "reserved": ("rhino_mark", 2),
    "push1": ("ancestral_mark", 1),
    "push3": ("ancestral_mark", 3),
    "no_mark": (None, 2),
    "no_charge": ("ancestral_mark", None),
}


def prepare(root):
    factions, armies = setup(root)
    armies, _ = prepare_case(root, "line10_ice", armies)
    base = root / "line10_ice"
    for name, (mark, push) in CASES.items():
        folder = root / name
        shutil.copytree(base, folder)
        path = folder / "units.json"
        data = json.loads(path.read_text())
        units = {u["id"]: u for u in data["units"]}
        units["oasis_shaman"]["abilities"] = [mark] if mark else []
        if push is None:
            units["rhino_rider"]["abilities"] = []
        path.write_text(json.dumps(data))
        if push is not None:
            path = folder / "abilities.json"
            book = json.loads(path.read_text())
            charge = next(a for a in book["abilities"] if a["id"] == "rhino_charge")
            next(e for e in charge["effects"] if e["type"] == "push")["distance"] = push
            path.write_text(json.dumps(book))
    return [f for f in factions if f != "shariw"], armies


def sides(foe, seat):
    return ("shariw", foe) if seat == "player" else (foe, "shariw")


def run(args, root):
    foes, armies = prepare(root)
    roster = describe_roster(root / "current", armies["shariw"])
    claims = ["mark_hit_" + u["id"] for u in roster]
    metrics = ["marks", "mark_hits", "mark_pins", "marked_charges", "rhino_charge",
               "rhino_pushes", "collisions", *claims]
    layouts = json.loads(Path("data/arena.json").read_text())["layouts"]
    jobs = [(foe, layout, seat) for foe in foes for layout in layouts for seat in ("player", "enemy")]
    seeds = range(args.seed, args.seed + args.runs)
    paired = {(*job, s): dict(opponent=job[0], layout=job[1], seat=job[2], seed=s)
              for job in jobs for s in seeds}
    with (SYMMACHY / "games.csv").open() as stream:
        reference = {(r["layout"], r["seat"], int(r["seed"])): int(r["line10_ice"])
                     for r in csv.DictReader(stream) if r["opponent"] == "shariw"}

    def play(task):
        case, job = task
        foe, layout, seat = job
        a, b = sides(foe, seat)
        games = simulate(args.sim, root / case, armies, layout, a, b, args.seed, args.runs)
        sums, wins = Counter(), []
        for g in games:
            win = int((g["winner"] == 1) == (seat == "player"))
            wins.append(win)
            if case == "current" and foe == "symmachy":
                other = "enemy" if seat == "player" else "player"
                if reference.get((layout, other, g["seed"])) == win:
                    raise ValueError(f"Symmachy reference mismatch in {job}, seed {g['seed']}")
            counts = Counter({k: g[seat].get(k, 0) for k in metrics})
            uses = g["opportunities"][seat].get("rhino_charge", {}).get("used", 0)
            if (sum(counts[k] for k in claims) != counts["mark_hits"]
                    or counts["mark_hits"] > counts["marks"]
                    or counts["marked_charges"] > counts["mark_hit_rhino_rider"]
                    or uses != counts["rhino_charge"] or counts["collisions"] > uses
                    or (case == "reserved" and counts["mark_hits"] != counts["mark_hit_rhino_rider"])
                    or (case == "no_mark" and counts["marks"]) or (case == "no_charge" and uses)):
                raise ValueError(f"Inconsistent events in {task}, seed {g['seed']}")
            sums.update(counts)
        group = dict(case=case, opponent=foe, layout=layout, seat=seat, games=len(games),
                     wins=sum(wins), **sums)
        return case, job, group, wins

    def weigh(job):
        foe, layout, seat = job
        a, b = sides(foe, seat)
        games = measure(args, root / "current", armies, layout, a, b)
        if any(g["won"] != paired[(*job, g["seed"])]["current"] for g in games):
            raise ValueError(f"Weight trial mismatch in {job}")
        return summarize(games, roster, dict(layout=layout, player=a, enemy=b))

    args.out.mkdir(exist_ok=True, parents=True)
    groups = []
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        tasks = [(name, job) for name in CASES for job in jobs]
        for case, job, group, wins in pool.map(play, tasks):
            groups.append(group)
            for seed, win in zip(seeds, wins):
                paired[(*job, seed)][case] = win
            if job == jobs[-1]:
                total = sum(r["wins"] for r in groups[-len(jobs):])
                write(args.out / "groups.csv", groups)
                write(args.out / "games.csv", list(paired.values()))
                print(f"{case:12} {total}/{len(paired)} ({total/len(paired):.2%})", flush=True)
        write(args.out / "weights.csv", [r for batch in pool.map(weigh, jobs) for r in batch])
    report(args.out)


def report(folder):
    games = read(folder / "games.csv")
    groups = read(folder / "groups.csv")
    weights = read(folder / "weights.csv")
    foes = list(dict.fromkeys(r["opponent"] for r in games))
    layouts = json.loads(Path("data/arena.json").read_text())["layouts"]
    seeds = {g["seed"] for g in games}
    expected = {(f, layout, side) for f in foes for layout in layouts for side in ("player", "enemy")}
    def key(r):
        return r["opponent"], r["layout"], r["seat"]
    if len(foes) != 6 or len(games) != len(expected)*len(seeds) or len(groups) != len(expected)*len(CASES):
        raise ValueError("Incomplete Shariw matchup grid")
    results = {(*key(g), g["seed"]): g for g in games}
    summaries = {(*key(g), g["case"]): g for g in groups}
    units = {r["id"] for r in weights}
    if len(units) != 5 or len(weights) != 5*len(expected):
        raise ValueError("Each matchup needs five stack weights")
    for foe, layout, seat in expected:
        rows = [results[foe, layout, seat, s] for s in seeds]
        for case in CASES:
            group = summaries[foe, layout, seat, case]
            if group["games"] != len(rows) or group["wins"] != sum(r[case] for r in rows):
                raise ValueError(f"Unpaired results for {case} against {foe} on {layout} as {seat}")
        stacks = [w for w in weights if w[seat] == "shariw" and w["layout"] == layout
                  and (w["player"], w["enemy"]) == sides(foe, seat)]
        if {s["id"] for s in stacks} != units or sum(s["count"]*s["price"] for s in stacks) != 5000:
            raise ValueError("Incomplete army or wrong budget")
        for stack in stacks:
            stack["threat_share"] = float(stack["threat_share"])
            if (stack["wins"] != summaries[foe, layout, seat, "current"]["wins"]
                    or stack["games"] != len(seeds)
                    or stack["gains"] - stack["losses"] != stack["wins"] - stack["without"]):
                raise ValueError(f"Unmatched weights for {stack['id']} against {foe}")
    comparisons = []
    for foe in ["all", *foes]:
        battles = games if foe == "all" else [g for g in games if g["opponent"] == foe]
        for case in CASES:
            comparisons.append(pair(battles, case, "current", foe))
    write(folder / "comparisons.csv", comparisons)
    view = dict(groups=groups, weights=weights, cases=list(CASES), foes=foes)
    (folder / "data.js").write_text("const trial = " + json.dumps(view, separators=(",", ":")) + ";\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sim", type=Path, default=Path("godot/native/build/battle_sim"))
    parser.add_argument("--seed", type=int, default=122800)
    parser.add_argument("--runs", type=int, default=240)
    parser.add_argument("--jobs", type=int, default=8)
    parser.add_argument("--out", type=Path, default=OUT)
    args = parser.parse_args()
    args.faction = "shariw"
    if args.jobs < 1 or args.runs < 1 or args.seed < 0 or args.seed + args.runs > 2**32:
        parser.error("Use positive job and run counts and unsigned 32-bit seeds")
    with tempfile.TemporaryDirectory() as tmp:
        run(args, Path(tmp))
