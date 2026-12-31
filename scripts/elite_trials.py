"""Replay elite troop decisions on both sides of the three arena fields. Run from repo root."""
import argparse
import csv
import gzip
import hashlib
import itertools
import json
import shutil
import subprocess
import tempfile
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path


TRIAL = Path("data/trials/elite_troops.json")


def prepare(folder):
    source = Path("data")
    for path in source.glob("*.json"):
        shutil.copyfile(path, folder / path.name)
    trial = json.loads(TRIAL.read_text())
    factions = list(trial["armies"])
    book = json.loads((folder / "abilities.json").read_text())
    book["abilities"].extend(trial["abilities"])
    (folder / "abilities.json").write_text(json.dumps(book))
    data = json.loads((folder / "units.json").read_text())
    data["factions"].append({"id": "djinn_courts", "name": "Djinn Courts"})
    data["units"].extend(trial["units"])
    units = {u["id"]: u for u in data["units"]}
    for key, changes in trial["overrides"].items():
        units[key].update(changes)
    teams = trial["armies"]
    # Keep order, price, counts and all other profiles fixed within each comparison.
    for tier, archer, ordinary in [(4, "fire_archer_t4", "gododdin_rider"), (5, "fire_archer", "teulu")]:
        plain = dict(units[archer], id=f"plain_archer_t{tier}", abilities=[])
        data["units"].append(plain)
        units[plain["id"]] = plain
        if tier == 4:
            teams["fire_t4"] = {archer if k == ordinary else "teulu" if k == "fire_archer" else k: n
                                for k, n in teams["cruths"].items()}
        crew = teams["fire_t4" if tier == 4 else "cruths"]
        teams[f"plain_t{tier}"] = {plain["id"] if k == archer else k: n for k, n in crew.items()}
    teams["original"] = {"teulu" if k == "fire_archer" else k: n for k, n in teams["cruths"].items()}
    for name, team in teams.items():
        price = sum(n * (units[u].get("skirmishGold") or units[u]["cost"]["Gold"]) for u, n in team.items())
        if price != trial["budget"] or len(team) != 5:
            raise ValueError(f"{name} has {len(team)} stacks at {price} gold")
    (folder / "units.json").write_text(json.dumps(data))
    return factions, {name: [{"id": k, "count": n} for k, n in team.items()] for name, team in teams.items()}


def write(path, rows):
    if not rows:
        raise ValueError(f"No records for {path}")
    with path.open("w", newline="") as stream:
        fields = list(dict.fromkeys(k for row in rows for k in row))
        writer = csv.DictWriter(stream, fieldnames=fields, restval=0, lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)


def fire_results(game, layout, a, b):
    """Count distinct victims per arrow, including later entrants and repeat ticks."""
    zones = {}
    for event in game["links"]:
        if event.get("ability") != "fire_arrows":
            continue
        if event["type"] == "zone_placed":
            if len({tuple(h) for h in event["path"]}) != 3:
                raise ValueError(f"Invalid flame footprint on seed {game['seed']}")
            zones[event["zone"]] = (event, Counter())
        elif event["type"] == "zone_triggered":
            shot, hits = zones[event["zone"]]
            if (shot["turn"] != event["setup_turn"] or event["unit"][0] == shot["unit"][0]
                    or event["hex"] not in shot["path"]):
                raise ValueError(f"Misattributed fire tick on seed {game['seed']}")
            hits[event["unit"]] += 1
    for shot, hits in zones.values():
        yield dict(layout=layout, player=a, enemy=b, seed=game["seed"], turn=shot["turn"],
                   archer=shot["unit"], zone=shot["zone"], stacks=len(hits), ticks=sum(hits.values()),
                   victims=" ".join(sorted(hits)))


def run(args, folder):
    main, teams = prepare(folder)
    controls = [name for name in teams if name not in main]
    pairs = list(itertools.combinations(main, 2)) + list(itertools.product(controls, [k for k in main if k != "cruths"]))
    layouts = json.loads(Path("data/arena.json").read_text())["layouts"]
    jobs = [(layout, a, b) for layout in layouts for pair in pairs for a, b in (pair, pair[::-1])]

    def play(job, trace=False, one_seed=None):
        layout, a, b = job
        mode = "trace" if trace else "tactics" if a in main and b in main else "outcomes"
        runs = 1 if one_seed is not None else args.runs
        seed = args.seed if one_seed is None else one_seed
        cmd = [str(args.sim), str(folder), mode, json.dumps(teams[a]), json.dumps(teams[b]), str(runs),
               "--seed", str(seed), "--layout", layout, "--repeats", str(args.repeats)]
        result = subprocess.run(cmd, capture_output=True, text=True)
        if result.returncode:
            raise RuntimeError(f"{job} {result.stderr[-1500:]}")
        games = [json.loads(line) for line in result.stdout.splitlines()]
        if [g["seed"] for g in games] != list(range(seed, seed + runs)):
            raise ValueError(f"Missing games for {job}")
        return games

    args.out.mkdir(exist_ok=True, parents=True)
    manifest = dict(schema=1, first_seed=args.seed, seeds=1 if args.replay else args.runs, repeats=args.repeats,
                    layouts=layouts, factions=main, controls=controls, armies=teams,
                    sha256={path.name: hashlib.sha256(path.read_bytes()).hexdigest() for path in
                            (args.sim, TRIAL, folder / "units.json", folder / "abilities.json", folder / "combat_layouts.json")})
    sizes = {l["id"]: [l["width"], l["height"]]
             for l in json.loads((folder / "combat_layouts.json").read_text())["layouts"]}

    def replay(layout, a, b, seed):
        job = (layout, a, b)
        if layout not in layouts or a not in teams or b not in teams:
            raise ValueError(f"Unknown battle {job}. Use {layouts} and {list(teams)}")
        trace = play(job, trace=True, one_seed=seed)[0]
        plain = play(job, one_seed=seed)[0]
        keys = ["player", "enemy", "opportunities", "links", "winner", "rounds"]
        if a in main and b in main:
            keys.append("forks")
        if any(plain[k] != trace[k] for k in keys):
            raise ValueError("Tracing changed the simulation")
        for earlier, later in itertools.pairwise(trace["turns"]):
            if earlier["after"] != later["before"]:
                raise ValueError("Discontinuous replay")
        return dict(layout=layout, size=sizes[layout], armies=[a, b], battle=trace)

    if args.replay:
        layout, a, b = args.replay
        trace = replay(layout, a, b, args.seed)
        target = args.out / f"{layout}-{a}-{b}-{args.seed}.json"
        target.write_text(json.dumps(dict(manifest=manifest, **trace), indent=2) + "\n")
        print(f"{target} • {len(trace['battle']['turns'])} turns, verified against untraced run")
        return

    results, examples, fires = [], [], []
    tactics = defaultdict(Counter)
    effects = defaultdict(Counter)
    opportunities = defaultdict(Counter)
    with ThreadPoolExecutor(args.jobs) as pool, gzip.GzipFile(folder / "audit.jsonl.gz", "wb", mtime=0) as audit:
        for (layout, a, b), games in zip(jobs, pool.map(play, jobs)):
            for g in games:
                results.append(dict(layout=layout, player=a, enemy=b, seed=g["seed"],
                                    winner={1: a, -1: b, 0: "unfinished"}[g["winner"]], rounds=g["rounds"]))
                audit.write((json.dumps(dict(layout=layout, armies=[a, b], **g), separators=(",", ":")) + "\n").encode())
                shots = list(fire_results(g, layout, a, b))
                for faction, side in ((a, "player"), (b, "enemy")):
                    if faction not in ("cruths", "fire_t4"):
                        continue
                    cruths = g[side]
                    if (len(shots) != cruths.get("fire_arrows", 0) or
                            len(shots) > cruths.get("arrows", 0) // 3 or
                            sum(s["ticks"] for s in shots) != cruths.get("burns", 0)):
                        raise ValueError(f"Fire mismatch for {(layout, a, b)} on seed {g['seed']}")
                if a not in main or b not in main:
                    continue
                fires.extend(shots)
                for side, faction in [("player", a), ("enemy", b)]:
                    effects[faction].update(g[side])
                    for power, reasons in g["opportunities"][side].items():
                        if reasons.get("used", 0) != g[side].get(power, 0):
                            raise ValueError(f"Usage mismatch for {(layout, a, b)} {power} on seed {g['seed']}")
                        opportunities[faction, power].update(reasons)
                for branch in g["forks"]:
                    faction = a if branch["player"] else b
                    key = (faction, branch["tactic"])
                    c = tactics[key]
                    c["decisions"] += 1
                    for stat in ("gains", "losses", "unfinished"):
                        c[stat] += branch[stat]
                    c["unchanged"] += args.repeats - branch["gains"] - branch["losses"] - branch["unfinished"]
                    c["all_gains"] += branch["gains"] == args.repeats
                    c["all_losses"] += branch["losses"] == args.repeats
                    if max(branch["gains"], branch["losses"]) == args.repeats:
                        examples.append(dict(layout=layout, player=a, enemy=b, seed=g["seed"], faction=faction,
                                             turn=branch["turn"], round=branch["round"], actor=branch["actor"], tactic=branch["tactic"],
                                             better="tactical" if branch["gains"] else "simple",
                                             **{f"{p}_{k}": v for p in ("chosen", "simple") for k, v in branch[p].items()}))
    shutil.copyfile(folder / "audit.jsonl.gz", args.out / "audit.jsonl.gz")
    (args.out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    write(args.out / "games.csv", results)
    write(args.out / "fires.csv", fires)
    write(args.out / "effects.csv", [dict(faction=k, **v) for k, v in sorted(effects.items())])
    write(args.out / "opportunities.csv", [dict(faction=k, power=p, **v) for (k, p), v in sorted(opportunities.items())])
    write(args.out / "decisions.csv", [dict(faction=k, tactic=t, **v) for (k, t), v in sorted(tactics.items())])
    write(args.out / "examples.csv", examples or [dict(layout="No unanimous changes")])
    # Keep one win and one loss per pattern for the offline viewer. Full logs
    # are available via --replay even when no comparison changed the winner.
    samples = []
    for tactic in ("fire_cluster", "mark_pin", "stonewall", "lightning_jump", "frost_sweep"):
        for better in ("tactical", "simple"):
            row = next((r for r in examples if r["tactic"] == tactic and r["better"] == better), None)
            if not row:
                continue
            sample = replay(row["layout"], row["player"], row["enemy"], row["seed"])
            game = sample["battle"]
            game["turns"] = [t for t in game["turns"] if t["turn"] == row["turn"]]
            game["forks"] = [f for f in game["forks"] if f["turn"] == row["turn"]]
            samples.append(sample)
    (args.out / "samples.js").write_text("const samples = " + json.dumps(samples, separators=(",", ":")) + ";\n")
    print(f"{len(results)} games, {sum(c['decisions'] for c in tactics.values())} distinct decisions, "
          f"{len(examples)} unanimous changes.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sim", type=Path, default=Path("godot/native/build/battle_sim"))
    parser.add_argument("--out", type=Path, default=Path("reports/elite-trials"))
    parser.add_argument("--seed", type=int, default=122800)
    parser.add_argument("--runs", type=int, default=24)
    parser.add_argument("--repeats", type=int, default=3)
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--replay", nargs=3, metavar=("LAYOUT", "PLAYER", "ENEMY"),
                        help="write full board, candidate and event logs for one fight using --seed")
    options = parser.parse_args()
    if min(options.runs, options.repeats, options.jobs) < 1 or not 0 <= options.seed <= 2**32 - options.runs:
        parser.error("runs, repeats and jobs must be positive and seeds must fit in uint32")
    with tempfile.TemporaryDirectory() as temp:
        run(options, Path(temp))
