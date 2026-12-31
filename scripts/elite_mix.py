"""Cross six exact-budget troop mixes per faction at 5,000 and 10,000 gold."""
import argparse
import itertools
import json
import subprocess
import tempfile
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from blood_frenzy_trials import ROOT, setup
from elite_trials import TRIAL, write
from symmachy_report import read
from unit_weights import describe_roster


OUT = ROOT / "mix"
BUDGETS = (5000, 10000)
MIXES = 6


def exact(prices, left, cap, skipped=False):
    """All four- or five-tier armies with no more than half the budget in one tier."""
    price = prices[0]
    if len(prices) == 1:
        if left <= cap and left % price == 0 and (left or not skipped):
            yield (left // price,)
        return
    for n in range(int(skipped), min(left, cap) // price + 1):
        for tail in exact(prices[1:], left - n * price, cap, skipped or n == 0):
            yield (n, *tail)


def select(roster, budget):
    prices = tuple(u["price"] for u in roster)
    options = list(exact(prices, budget, budget // 2))
    stock = tuple(u["count"] * (budget // 5000) for u in roster)
    if stock not in options or len(options) < MIXES:
        raise ValueError(f"Check budget or prices for {roster}")
    options.remove(stock)
    selected = [stock]
    # One alternative per tier. Allocate 44% there and 14% to each other tier
    # when prices permit. Resolve scarce choices before the well supplied ones.
    def distance(ns, tier):
        return sum((n * p * 100 - budget * (44 if i == tier else 14)) ** 2
                   for i, (n, p) in enumerate(zip(ns, prices)))
    focus = {}
    for tier in sorted(range(5), key=lambda t: -min(distance(ns, t) for ns in options)):
        pick = min(options, key=lambda x: distance(x, tier))
        options.remove(pick)
        focus[tier] = pick
    selected.extend(focus[i] for i in range(5))
    if len(set(selected)) != MIXES:
        raise ValueError("Repeated army")
    return selected


def prepare(root):
    armies = setup(root)
    base = root / "blood_frenzy"
    factions = list(json.loads(TRIAL.read_text())["armies"])
    rosters = {f: describe_roster(base, armies[f]) for f in factions}
    teams, details = {}, []
    for budget in BUDGETS:
        for f, units in rosters.items():
            for ix, counts in enumerate(select(units, budget)):
                army = [dict(id=u["id"], count=n) for u, n in zip(units, counts) if n]
                if sum(u["price"] * n for u, n in zip(units, counts)) != budget or len(army) < 4:
                    raise ValueError(f"Bad roster {f} {budget} {ix}")
                teams[budget, f, ix] = army
                details.append(dict(budget=budget, faction=f, mix=ix,
                                    **{f"t{i+1}": n for i, n in enumerate(counts)}))
    return base, rosters, teams, details


def run(args, root):
    base, rosters, teams, details = prepare(root)
    if args.candidate:
        # A separate simulation directory retains the exact same armies and seeds.
        patch = {
            "storm_caller": {"abilities": ["storm_bolt", "skybreak"]},
            "gododdin_rider": {"minDamage": 4, "maxDamage": 7},
            "painted_blade": {"minDamage": 3},
            "vein_hunter": {"minDamage": 8, "maxDamage": 12},
        }
        data = json.loads((base / "units.json").read_text())
        for u in data["units"]:
            u.update(patch.get(u["id"], {}))
        (base / "units.json").write_text(json.dumps(data))
        book = json.loads((base / "abilities.json").read_text())
        burst = next(a for a in book["abilities"] if a["id"] == "spore_burst")
        next(e for e in burst["effects"] if e["type"] == "scatter").update(damage=18, splash=10)
        (base / "abilities.json").write_text(json.dumps(book))
    fields = json.loads(Path("data/arena.json").read_text())["layouts"]
    args.out.mkdir(exist_ok=True, parents=True)
    write(args.out / "rosters.csv", details)
    reference = {(r["player"], r["enemy"], r["layout"], r["seed"]): r["winner"]
                 for r in read(ROOT / "balance/games.csv")}
    for r in read(ROOT / "blood-frenzy/games.csv"):
        a, b = "below", r["opponent"]
        if r["seat"] == "enemy":
            a, b = b, a
        reference[a, b, r["layout"], r["seed"]] = "below" if r["blood_frenzy"] else r["opponent"]

    def play(job):
        budget, (a, b), i, j, field, swap = job
        seed = args.seed + (MIXES * i + j) * args.runs
        if swap:
            a, b, i, j = b, a, j, i
        own, foe = teams[budget, a, i], teams[budget, b, j]
        cmd = [str(args.sim), str(base), "profile", json.dumps(own), json.dumps(foe), str(args.runs),
               "--layout", field, "--seed", str(seed)]
        res = subprocess.run(cmd, check=True, stdout=subprocess.PIPE)
        games = [json.loads(line) for line in res.stdout.splitlines()]
        if ([g["seed"] for g in games] != list(range(seed, seed + args.runs))
                or any(g["winner"] not in (1, -1) for g in games)):
            raise ValueError(f"Incomplete battle group {job}")
        changed = args.candidate and {"below", "cruths", "djinn_courts"}.intersection((a, b))
        if not changed and budget == 5000 and i == j == 0:
            for g in games:
                ref = reference.get((a, b, field, g["seed"]))
                if ref and ref != (a if g["winner"] == 1 else b):
                    raise ValueError(f"Baseline drift {job} {g['seed']}")
        scores = "".join("1" if g["winner"] == 1 else "0" for g in games)
        row = dict(budget=budget, player=a, player_mix=i, enemy=b, enemy_mix=j, layout=field,
                   seed=seed, games=len(games), wins=scores.count("1"), player_wins=scores)
        stats = {}
        for seat, f, mix, army in [("player", a, i, own), ("enemy", b, j, foe)]:
            for slot, u in enumerate(army):
                stacks = [g[seat]["stacks"][slot] for g in games]
                if any(s["id"] != u["id"] for s in stacks):
                    raise ValueError(f"Changed stack order {job}")
                stats[budget, f, mix, u["id"]] = Counter(
                    games=len(games), dealt=sum(s["dealt"] for s in stacks),
                    taken=sum(s["taken"] for s in stacks), dead2=sum(s["hp2"] == 0 for s in stacks))
        return row, stats

    groups, stats = [], {}
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for budget in BUDGETS:
            jobs = itertools.product([budget], itertools.combinations(rosters, 2), range(MIXES),
                                     range(MIXES), fields, (False, True))
            for row, counts in pool.map(play, jobs):
                groups.append(row)
                for key, values in counts.items():
                    stats.setdefault(key, Counter()).update(values)
                if len(groups) % (MIXES * MIXES * len(fields) * 2 * 3) == 0:
                    print(f"{len(groups)*args.runs:,} games completed", flush=True)
            write(args.out / "battles.csv", groups)
            write(args.out / "stacks.csv", [dict(budget=b, faction=f, mix=m, unit=u, **s)
                                             for (b, f, m, u), s in stats.items()])
    (args.out / "roster.json").write_text(json.dumps(rosters, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sim", type=Path, default=Path("godot/native/build/battle_sim"))
    parser.add_argument("--out", type=Path, default=OUT)
    parser.add_argument("--candidate", action="store_true", help="Run the separate combined trial in out/candidate")
    parser.add_argument("--jobs", type=int, default=12)
    parser.add_argument("--seed", type=int, default=122800)
    parser.add_argument("--runs", type=int, default=8, help="seeds per mix pair, map and seat")
    args = parser.parse_args()
    if args.candidate:
        args.out /= "candidate"
    if args.jobs < 1 or args.runs < 1 or args.seed < 0 or args.seed + MIXES**2 * args.runs > 2**32:
        parser.error("Use positive job and run counts and unsigned 32-bit seeds")
    with tempfile.TemporaryDirectory() as tmp:
        run(args, Path(tmp))
