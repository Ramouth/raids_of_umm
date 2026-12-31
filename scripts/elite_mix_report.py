"""Verify and summarize both budgets. Keep all six mixes equally weighted."""
import csv
import json
import math
import statistics
import sys
from collections import Counter, defaultdict
from itertools import permutations
from pathlib import Path

from elite_mix import BUDGETS, MIXES, OUT
from elite_trials import write
from symmachy_report import read


def inside(rate):
    return 45 <= rate <= 55


def generate(folder):
    roster = json.loads((folder / "roster.json").read_text())
    counts = {(r["budget"], r["faction"], r["mix"]): [r[f"t{i}"] for i in range(1, 6)]
              for r in read(folder / "rosters.csv")}
    fields = json.loads(Path("data/arena.json").read_text())["layouts"]
    wins, blocks = Counter(), defaultdict(Counter)
    with (folder / "battles.csv").open() as stream:
        rows = list(csv.DictReader(stream))
    if folder.name == "candidate":
        if (folder / "rosters.csv").read_bytes() != (folder.parent / "rosters.csv").read_bytes():
            raise ValueError("Candidate armies differ from baseline")
        with (folder.parent / "battles.csv").open() as stream:
            for r, old in zip(rows, csv.DictReader(stream), strict=True):
                if any(r[k] != old[k] for k in r if k not in ("wins", "player_wins")):
                    raise ValueError("Unpaired candidate matchup")
                if not {"below", "cruths", "djinn_courts"}.intersection((r["player"], r["enemy"])) and r != old:
                    raise ValueError("Unchanged matchup drifted")
    runs = int(rows[0]["games"])
    cells = MIXES ** 2
    expected = len(BUDGETS) * len(roster) * (len(roster)-1) * cells * len(fields)
    seen = set()
    for r in rows:
        gold, a, b = int(r["budget"]), r["player"], r["enemy"]
        i, j, seed = int(r["player_mix"]), int(r["enemy_mix"]), int(r["seed"])
        key = gold, a, b, i, j, r["layout"]
        scores = r["player_wins"]
        if (key in seen or gold not in BUDGETS or a == b or a not in roster or b not in roster
                or r["layout"] not in fields or not 0 <= i < MIXES or not 0 <= j < MIXES
                or len(scores) != runs or int(r["games"]) != runs or set(scores) - set("01")
                or int(r["wins"]) != scores.count("1")):
            raise ValueError(f"Bad or repeated results {key}")
        seen.add(key)
        for offset, x in enumerate(scores):
            for f, foe, m, n, won in ((a, b, i, j, int(x)), (b, a, j, i, 1-int(x))):
                wins[gold, f, foe, m, n] += won
                blocks[gold, f, foe, m, n, seed+offset].update(wins=won, games=1)
    games = 2 * len(fields) * runs
    if len(seen) != expected or len(blocks) != expected * runs // len(fields):
        raise ValueError("Incomplete pairing grid")
    # Average each seed across the maps and both seats. Estimate sampling error
    # inside each fixed roster pair before averaging the 36 independent blocks.
    by_mix = defaultdict(list)
    for k, s in blocks.items():
        if s["games"] != 2 * len(fields):
            raise ValueError(f"Unpaired seed {k}")
        by_mix[k[:-1]].append(s["wins"] / s["games"])
    pairs, mixes, overall, details = [], [], [], []
    for gold in BUDGETS:
        for f, foe in permutations(roster, 2):
            totals = []
            variance = 0
            for i in range(MIXES):
                values = []
                for j in range(MIXES):
                    key = gold, f, foe, i, j
                    if wins[key] + wins[gold, foe, f, j, i] != games or len(by_mix[key]) != runs:
                        raise ValueError(f"Result mismatch for {key}")
                    if runs > 1:
                        variance += statistics.variance(by_mix[key]) / runs
                    values.append(wins[key])
                totals.append(sum(values))
                details.append(dict(budget=gold, faction=f, opponent=foe, mix=i,
                                    games=MIXES * games, wins=sum(values), by_mix=values))
            rate = 100 * sum(totals) / (cells * games)
            error = 196 * math.sqrt(variance) / cells
            pairs.append(dict(budget=gold, faction=f, opponent=foe, games=cells * games, wins=sum(totals),
                              rate=round(rate, 4), in_band=int(inside(rate)),
                              half_width_pp=round(error, 3) if runs > 1 else ""))
        for f in roster:
            scope = [r for r in pairs if r["faction"] == f and r["budget"] == gold]
            all_rates = [r["rate"] for r in scope]
            size = games * MIXES * len(scope)
            if len({tuple(counts[gold, f, m]) for m in range(MIXES)}) != MIXES:
                raise ValueError("Duplicate rosters")
            for m in range(MIXES):
                ns = counts[gold, f, m]
                if sum(u["price"] * n for u, n in zip(roster[f], ns)) != gold:
                    raise ValueError("Roster cost changed")
                row = [r for r in details if (r["budget"], r["faction"], r["mix"]) == (gold, f, m)]
                w = sum(r["wins"] for r in row)
                mixes.append(dict(budget=gold, faction=f, mix=m, games=size, wins=w,
                                  rate=round(100*w/size, 4), trails_all=int(all(2*r["wins"] < r["games"] for r in row))))
            ws = sum(r["wins"] for r in scope)
            overall.append(dict(budget=gold, faction=f, games=size*MIXES, wins=ws, rate=round(100*ws/(size*MIXES), 4),
                                in_band=sum(r["in_band"] for r in scope), trailing=sum(x < 50 for x in all_rates),
                                below_45=sum(x < 45 for x in all_rates),
                                weakest=min(scope, key=lambda x:x["rate"])["opponent"],
                                strongest=max(scope, key=lambda x:x["rate"])["opponent"]))
    stacks = read(folder / "stacks.csv")
    if sum(r["wins"] for r in overall) != len(seen)*runs or any(r["games"] != size for r in stacks):
        raise ValueError("Stack or winner total mismatch")
    write(folder / "factions.csv", overall)
    write(folder / "matchups.csv", pairs)
    write(folder / "mixes.csv", mixes)
    write(folder / "by-opponent.csv", [{**r, "by_mix": " ".join(map(str, r["by_mix"]))} for r in details])
    data = dict(roster=roster, summary=overall, matchups=pairs, mixes=mixes, details=details,
                counts=read(folder / "rosters.csv"), stacks=stacks, games=games)
    key = "candidate" if folder.name == "candidate" else "baseline"
    (folder / "data.js").write_text("const " + key + " = " + json.dumps(data, separators=(",", ":")) + ";\n")
    print(f"Verified {len(seen)*runs:,} games and {len(counts)} rosters")


if __name__ == "__main__":
    generate(Path(sys.argv[1]) if len(sys.argv)>1 else OUT)
