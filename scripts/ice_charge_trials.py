"""Paired Symmachy Rider Knight trials with Mounted Archery and Cruth Ride-by."""
import argparse
import json
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from elite_trials import prepare, write
from rider_trials import simulate


# Separate the effects of recharge time, the ice burst and base damage.
VARIANTS = {
    "original": ("knight_charge", 2, 8, 14),
    "longer": ("knight_charge", 3, 8, 14),
    "ice": ("ice_charge", 3, 8, 14),
    "physical": ("knight_charge", 3, 9, 15),
    "stronger": ("ice_charge", 3, 9, 15),
}
BURST_STATS = ("multi_casts", "extra_enemies", "extra_enemy_hp", "enemy_slows",
               "friendly_casts", "allies", "ally_hp", "ally_slows")


def setup(root):
    for variant, (skill, cooldown, low, high) in VARIANTS.items():
        folder = root / variant
        folder.mkdir()
        factions, armies = prepare(folder)
        path = folder / "units.json"
        data = json.loads(path.read_text())
        units = {u["id"]: u for u in data["units"]}
        units["gododdin_rider"]["abilities"] = ["ride_by"]
        units["rider_archer"]["abilities"] = ["mounted_archery"]
        units["rider_knight"].update(abilities=[skill], minDamage=low, maxDamage=high)
        path.write_text(json.dumps(data))
        book = folder / "abilities.json"
        data = json.loads(book.read_text())
        charge = next(a for a in data["abilities"] if a["id"] == skill)
        charge["cooldown"] = cooldown
        book.write_text(json.dumps(data))
    return factions, armies


def run(args, root):
    factions, armies = setup(root)
    layouts = json.loads(Path("data/arena.json").read_text())["layouts"]
    jobs = [(layout, a, b) for layout in layouts for foe in factions if foe != "symmachy"
            for a, b in [("symmachy", foe), (foe, "symmachy")]]

    def compare(job):
        layout, a, b = job
        side = "player" if a == "symmachy" else "enemy"
        rows = [dict(layout=layout, player=a, enemy=b, seed=s) for s in range(args.seed, args.seed + args.runs)]
        for variant, (skill, *_) in VARIANTS.items():
            games = simulate(args.sim, root / variant, armies, layout, a, b, args.seed, args.runs)
            for row, game in zip(rows, games):
                stats = game[side]
                opportunities = game["opportunities"][side].get(skill, {})
                uses = stats.get(skill, 0)
                if uses != opportunities.get("used", 0):
                    raise ValueError(f"Charge usage mismatch for {variant} {row}")
                row[variant + "_win"] = int((game["winner"] == 1) == (side == "player"))
                row[variant + "_charges"] = uses
                row[variant + "_available"] = uses + opportunities.get("passed", 0)
                if skill == "ice_charge":
                    for key in BURST_STATS:
                        row[variant + "_" + key] = stats.get("ice_" + key, 0)
                    if (stats.get("ice_friendly_casts", 0) > uses or stats.get("ice_multi_casts", 0) > uses
                            or stats.get("ice_ally_slows", 0) > stats.get("ice_allies", 0)
                            or stats.get("ice_enemy_slows", 0) > uses + stats.get("ice_extra_enemies", 0)):
                        raise ValueError(f"Inconsistent ice counts for {variant} {row}")
        return rows

    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        rows = [r for batch in pool.map(compare, jobs) for r in batch]
    args.out.mkdir(exist_ok=True, parents=True)
    write(args.out / "games.csv", rows)
    for variant in VARIANTS:
        wins = sum(r[variant + "_win"] for r in rows)
        charges = sum(r[variant + "_charges"] for r in rows)
        print(f"{variant}  {wins}/{len(rows)} wins ({wins/len(rows):.2%}), {charges} charges")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sim", type=Path, default=Path("godot/native/build/battle_sim"))
    parser.add_argument("--out", type=Path, default=Path("reports/elite-trials/ice-charge"))
    parser.add_argument("--seed", type=int, default=122800)
    parser.add_argument("--runs", type=int, default=240, help="seeds per layout, opponent and side")
    parser.add_argument("--jobs", type=int, default=6)
    with tempfile.TemporaryDirectory() as tmp:
        run(parser.parse_args(), Path(tmp))
