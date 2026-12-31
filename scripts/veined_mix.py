"""Recheck the Grub/Spitter trade and double elites against the six opposing rosters."""
import argparse
import csv
import itertools
import json
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from elite_mix import BUDGETS, MIXES, OUT, prepare, write
from veined_diagnosis import FACTION, LINEUPS


def run(args, root):
    base, roster, teams, _ = prepare(root)
    with (args.out / "battles.csv").open() as stream:
        rows = [r for r in csv.DictReader(stream)
                if (r["player"], r["player_mix"]) == (FACTION, "0")
                or (r["enemy"], r["enemy_mix"]) == (FACTION, "0")]
    expected = 2 * len(json.loads(Path("data/arena.json").read_text())["layouts"]) * MIXES * (len(roster)-1)
    if any(sum(int(r["budget"]) == b for r in rows) != expected for b in BUDGETS):
        raise ValueError("Run elite_mix.py for both budgets first")

    def play(task):
        case, r = task
        b, first = int(r["budget"]), r["player"] == FACTION
        seat = "enemy" if first else "player"
        foe, ix = r[seat], int(r[seat + "_mix"])
        force = [dict(id=u["id"], count=n * (b // 5000))
                 for u, n in zip(roster[FACTION], LINEUPS[case])]
        if sum(u["price"]*v["count"] for u, v in zip(roster[FACTION], force)) != b:
            raise ValueError("Check cost")
        pair = [force, teams[b, foe, ix]]
        if not first:
            pair.reverse()
        cmd = [str(args.sim), str(base), "profile", *map(json.dumps, pair), r["games"],
               "--seed", r["seed"], "--layout", r["layout"]]
        result = subprocess.run(cmd, check=True, stdout=subprocess.PIPE)
        games = [json.loads(line) for line in result.stdout.splitlines()]
        gains = losses = 0
        for offset, (g, prev) in enumerate(zip(games, r["player_wins"], strict=True)):
            if g["winner"] not in (1, -1) or g["seed"] != int(r["seed"]) + offset:
                raise ValueError("Incomplete matchup")
            before, after = (prev == "1") == first, (g["winner"] == 1) == first
            gains += after > before
            losses += after < before
        return b, foe, case, len(games), r["player_wins"].count("1" if first else "0"), gains, losses

    cases = ("grubs", "spitters", "elites")
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        games = list(pool.map(play, itertools.product(cases, rows)))
    result = []
    for budget, case, opponent in itertools.product(BUDGETS, cases, ["all", *(f for f in roster if f != FACTION)]):
        sample = [g[3:] for g in games if g[0] == budget and g[2] == case and opponent in ("all", g[1])]
        n, control, plus, minus = map(sum, zip(*sample))
        result.append(dict(budget=budget, case=case, opponent=opponent, games=n, baseline=control,
                           wins=control+plus-minus, gains=plus, losses=minus, change_pp=round(100*(plus-minus)/n, 3)))
        if opponent == "all":
            print(result[-1])
    write(args.out / "veined-swaps.csv", result)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sim", type=Path, default=Path("godot/native/build/battle_sim"))
    parser.add_argument("--jobs", type=int, default=12)
    parser.add_argument("--out", type=Path, default=OUT)
    with tempfile.TemporaryDirectory() as tmp:
        run(parser.parse_args(), Path(tmp))
