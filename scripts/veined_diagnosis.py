"""Reproduce the Veined unit comparison with Blood Frenzy enabled."""
import argparse
import json
import shutil
import subprocess
import tempfile
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from blood_frenzy_trials import ROOT, setup
from elite_trials import TRIAL, write
from symmachy_report import pair, read
from unit_weights import describe_roster, measure, summarize


OUT = ROOT / "veined"
FACTION = "below"
BASE = "blood_frenzy"
ABILITIES = {
    "no_consume": ("vein_feeder", []),
    "no_burst": ("vein_caller", ["blight"]),
    "no_blight": ("vein_caller", ["spore_burst"]),
    "no_spells": ("vein_caller", []),
}


def sides(foe, seat):
    return (FACTION, foe) if seat == "player" else (foe, FACTION)


def simulate(args, folder, armies, job):
    foe, field, seat = job
    a, b = sides(foe, seat)
    cmd = [str(args.sim), str(folder), "profile", json.dumps(armies[a]), json.dumps(armies[b]),
           str(args.runs), "--seed", str(args.seed), "--layout", field]
    result = subprocess.run(cmd, check=True, text=True, stdout=subprocess.PIPE)
    games = [json.loads(line) for line in result.stdout.splitlines()]
    if ([g["seed"] for g in games] != list(range(args.seed, args.seed + args.runs))
            or any(g["winner"] not in (1, -1) for g in games)):
        raise ValueError(f"Bad batch in {folder.name} {job}")
    for g in games:
        g["won"] = int((g["winner"] == 1) == (seat == "player"))
    return games


LINEUPS = {
    "grubs": (29, 4, 6, 1, 1),
    "spitters": (15, 12, 6, 1, 1),
    "feeders": (18, 7, 8, 1, 1),
    "callers": (23, 6, 5, 3, 1),
    "elites": (18, 5, 6, 2, 2),
}
STATS = {
    "hunter65": ("vein_hunter", {"hitPoints": 65}),
    "spitter5": ("vein_spitter", {"maxDamage": 5}),
}


def events(game, seat):
    own = seat[0].upper()
    grub, spitter, feeder, caller, hunter = [own + str(i) for i in range(5)]
    m = Counter()
    for turn in game["turns"]:
        actor = turn["actor"]
        before = turn["before"]["stacks"]
        hp = {k: v["hp"] for k, v in before.items()}
        source = ""
        if actor == feeder and "consume" in before[feeder].get("statuses", {}):
            m["fed_turns"] += 1
        for ev in turn["events"]:
            uid = ev.get("unit", "")
            kind = ev["type"]
            if kind == "attack":
                source = ""
                if uid == spitter and ev["ranged"]:
                    m["shots"] += 1
                if uid == feeder and actor == feeder and "consume" in before[feeder].get("statuses", {}):
                    m["fed_attacks"] += 1
                if uid == grub and ev["pin"]:
                    m["grub_pins"] += 1
                if uid == hunter and not ev["retaliation"]:
                    m["hunter_hits"] += 1
                    if turn["round"] == 1:
                        m["hunter_opening_hits"] += 1
            elif kind == "status" and uid == feeder and ev.get("ability") == "consume":
                m["consume"] += 1
            elif kind == "power":
                source = ev["ability"]
                if uid == caller:
                    m[source] += 1
            elif kind == "zone_triggered":
                source = ev["ability"]
                if source == "blight":
                    m["blight_ticks"] += 1
            elif kind == "damage":
                lost = min(hp[uid], ev["damage"])
                hp[uid] -= lost
                if source == "blight":
                    m["blight_hp"] += lost
                if source == "spore_burst":
                    m["burst_ally_hp" if uid.startswith(own) else "burst_enemy_hp"] += lost
            elif kind == "death" and uid == hunter and actor == hunter:
                m["hunter_died_on_turn"] += 1
    for k in ("shots", "consume", "fed_attacks", "grub_pins", "blight_ticks", "burst_enemy_hp",
              "burst_ally_hp", "hunter_hits", "hunter_opening_hits"):
        m[k + "_games"] = int(m[k] > 0)
    m["any_cast"] = int(m["blight"] + m["spore_burst"] > 0)
    m["both_cast"] = int(m["blight"] + m["spore_burst"] == 2)
    return m


def run(args, root):
    armies = setup(root)
    base = root / BASE
    roster = describe_roster(base, armies[FACTION])
    trial = json.loads(TRIAL.read_text())
    if sum(u["price"] * u["count"] for u in roster) != trial["budget"]:
        raise ValueError("Check Veined budget")
    foes = [f for f in trial["armies"] if f != FACTION]
    fields = json.loads(Path("data/arena.json").read_text())["layouts"]
    jobs = [(f, field, side) for f in foes for field in fields for side in ("player", "enemy")]
    refs = {(r["opponent"], r["layout"], r["seat"], r["seed"]): r
            for r in read(ROOT / "blood-frenzy/games.csv")}
    pairs = {(*job, seed): refs[(*job, seed)].copy() for job in jobs
             for seed in range(args.seed, args.seed + args.runs)}
    args.out.mkdir(exist_ok=True, parents=True)

    def weigh(job):
        foe, field, seat = job
        a, b = sides(foe, seat)
        games = measure(args, base, armies, field, a, b)
        profile = simulate(args, base, armies, job)
        for g, p in zip(games, profile):
            entry = pairs[(*job, g["seed"])]
            if g["won"] != entry[BASE] or p["won"] != entry[BASE]:
                raise ValueError(f"Baseline drift at {job} {g['seed']}")
            for s, t in zip(g["stacks"], p[seat]["stacks"]):
                if (s["id"], s["damage"], s["taken"]) != (t["id"], t["dealt"], t["taken"]):
                    raise ValueError(f"Profile mismatch in {job}")
                entry["without_" + s["id"]] = int(s["without"])
        rows = summarize(games, roster, dict(player=a, enemy=b, layout=field))
        for i, r in enumerate(rows):
            stacks = [p[seat]["stacks"][i] for p in profile]
            for k in ("hp", "hp1", "hp2", "dealt2", "turns", "attacks", "attacks2"):
                r["sum_" + k] = sum(s[k] for s in stacks)
            for k, name in (("hp1", "dead1"), ("hp2", "dead2"), ("dealt", "no_damage"),
                            ("turns", "no_turn"), ("attacks", "no_attack")):
                r[name] = sum(s[k] == 0 for s in stacks)
        return rows

    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        rows = []
        for i, batch in enumerate(pool.map(weigh, jobs), 1):
            rows.extend(batch)
            if i % 6 == 0:
                print(f"Weighed {i}/{len(jobs)} groups", flush=True)
        write(args.out / "weights.csv", rows)
        for case, (uid, powers) in ABILITIES.items():
            shutil.copytree(base, root / case)
            path = root / case / "units.json"
            data = json.loads(path.read_text())
            next(u for u in data["units"] if u["id"] == uid)["abilities"] = powers
            path.write_text(json.dumps(data))
            for job, games in zip(jobs, pool.map(lambda j: simulate(args, root / case, armies, j), jobs)):
                for g in games:
                    pairs[(*job, g["seed"])][case] = g["won"]
            print(case, sum(r[case] for r in pairs.values()), flush=True)
    games = list(pairs.values())
    write(args.out / "games.csv", games)
    comparisons = []
    for foe in ["all", *foes]:
        battles = games if foe == "all" else [g for g in games if g["opponent"] == foe]
        for control in [*("without_" + u["id"] for u in roster), *ABILITIES, "current", "pursuit"]:
            comparisons.append(pair(battles, BASE, control, foe))
    write(args.out / "comparisons.csv", comparisons)

    def trace(job):
        foe, field, seat = job
        a, b = sides(foe, seat)
        cmd = [str(args.sim), str(root / BASE), "trace", json.dumps(armies[a]), json.dumps(armies[b]),
               str(args.runs), "--seed", str(args.seed), "--layout", field, "--repeats", "1"]
        counts = Counter()
        with subprocess.Popen(cmd, stdout=subprocess.PIPE) as process:
            for line, seed in zip(process.stdout, range(args.seed, args.seed + args.runs), strict=True):
                game = json.loads(line)
                win = int((game["winner"] == 1) == (seat == "player"))
                if not game["winner"] or game["seed"] != seed or refs[(*job, seed)][BASE] != win:
                    raise ValueError(f"Trace mismatch for {job} {seed}")
                stats = events(game, seat)
                for power in ("blight", "spore_burst"):
                    if stats[power] != game[seat].get(power, 0) or stats[power] > 1:
                        raise ValueError(f"Bad cast count for {job} {seed}")
                counts.update(stats)
            if process.wait():
                raise RuntimeError(f"Trace failed for {job}")
        return dict(opponent=foe, layout=field, seat=seat, games=args.runs, **counts)

    rows = []
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for i, group in enumerate(pool.map(trace, jobs), 1):
            rows.append(group)
            if i % 6 == 0:
                print(f"Traced {i}/{len(jobs)} groups", flush=True)
    write(args.out / "events.csv", rows)

    variants = {}
    for k, counts in LINEUPS.items():
        if sum(u["price"] * n for u, n in zip(roster, counts, strict=True)) != trial["budget"]:
            raise ValueError(f"Budget error for {k}")
        stacks = [dict(id=u["id"], count=n) for u, n in zip(roster, counts)]
        variants[k] = (base, {**armies, FACTION: stacks})
    for k, (uid, changes) in STATS.items():
        shutil.copytree(base, root / k)
        path = root / k / "units.json"
        data = json.loads(path.read_text())
        next(u for u in data["units"] if u["id"] == uid).update(changes)
        path.write_text(json.dumps(data))
        variants[k] = (root / k, armies)
    trials = {key: {k: row[k] for k in ("opponent", "layout", "seat", "seed", BASE)}
              for key, row in pairs.items()}

    def play(task):
        k, job = task
        folder, teams = variants[k]
        games = simulate(args, folder, teams, job)
        return k, job, [(g["seed"], g["won"], g[job[2]]["stacks"][4]["hp2"] == 0) for g in games]

    results = []
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for k, job, games in pool.map(play, [(k, j) for k in variants for j in jobs]):
            for seed, win, dead in games:
                row = trials[(*job, seed)]
                row[k] = win
                if k == "hunter65":
                    row["hunter65_dead2"] = int(dead)
            if job == jobs[-1]:
                for foe in ["all", *foes]:
                    battles = [r for r in trials.values() if foe == "all" or r["opponent"] == foe]
                    results.append(pair(battles, k, BASE, foe))
                print(k, results[-len(foes)-1], flush=True)
    write(args.out / "probes.csv", results)
    write(args.out / "probe-games.csv", list(trials.values()))


def dashboard(folder):
    """Check all paired outcomes again before publishing the local overview."""
    groups = {(r["opponent"], r["layout"], r["seat"]): dict(**r, stacks=[], wins={})
              for r in read(folder / "events.csv")}
    for r in read(folder / "weights.csv"):
        key = ((r["enemy"], r["layout"], "player") if r["player"] == FACTION
               else (r["player"], r["layout"], "enemy"))
        group = groups[key]
        if r["games"] != group["games"]:
            raise ValueError(f"Different sample sizes for {key}")
        group["stacks"].append(r)
    paired = read(folder / "games.csv")
    probes = read(folder / "probe-games.csv")
    if len(paired) != sum(g["games"] for g in groups.values()):
        raise ValueError("Missing groups")
    seen = set()
    for r, probe in zip(paired, probes, strict=True):
        key = r["opponent"], r["layout"], r["seat"]
        if (key, r["seed"]) in seen or any(probe[k] != r[k] for k in ("opponent", "layout", "seat", "seed", BASE)):
            raise ValueError(f"Unpaired seed in {key}")
        seen.add((key, r["seed"]))
        g = groups[key]
        for k in (BASE, "current", "pursuit", *ABILITIES, *LINEUPS, *STATS):
            g["wins"][k] = g["wins"].get(k, 0) + (probe[k] if k in probe else r[k])
        for k in ("strikes", "midfight_heals"):
            g[k] = g.get(k, 0) + int(r[k] > 0)
    for key, group in groups.items():
        stacks = group["stacks"]
        if len(stacks) != 5 or any(s["wins"] != group["wins"][BASE] for s in stacks):
            raise ValueError(f"Inconsistent weights for {key}")
        if group["blight_ticks"] * 12 < group["blight_hp"] or group["burst_enemy_hp"] > stacks[3]["damage"]:
            raise ValueError(f"Check spell damage in {key}")
    data = dict(groups=list(groups.values()), lineups=LINEUPS)
    (folder / "data.js").write_text("const trial = " + json.dumps(data, separators=(",", ":")) + ";\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sim", type=Path, default=Path("godot/native/build/battle_sim"))
    parser.add_argument("--out", type=Path, default=OUT)
    parser.add_argument("--jobs", type=int, default=8)
    parser.add_argument("--seed", type=int, default=122800)
    parser.add_argument("--runs", type=int, default=240)
    parser.add_argument("--dashboard-only", action="store_true", help="Refresh data.js from the saved CSVs")
    args = parser.parse_args()
    args.faction = FACTION
    if args.runs < 1 or args.jobs < 1:
        parser.error("Use positive job and run counts")
    if not args.dashboard_only:
        with tempfile.TemporaryDirectory() as tmp:
            run(args, Path(tmp))
    dashboard(args.out)
