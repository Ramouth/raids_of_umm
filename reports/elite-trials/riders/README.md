# Gododdin Riders · two ways to charge

**Ride-by is the stronger choice for the Cruths T4 slot.** It won 246 more battles than Double Engagement and landed a double in 1,911 more battles. The three-turn cooldown made it a once-per-battle move in most fights. Only 174 of 8,640 Ride-by battles saw two completed charges.

Open [the comparison](../replay.html#ride_by) locally. Switch between the three rules to see the same position in round 2 against Symmachy, seed 122801. The dotted line traces the route and the numbers mark the targets in order.

| Rule | Cruths wins | Win rate | Battles with a completed double | Charges completed / attempted |
|---|---:|---:|---:|---:|
| [Ride Down](../replay.html#ride_down) | 4,014 | 46.46% | — | — |
| [A · Ride-by](../replay.html#ride_by) | 4,340 | 50.23% | 7,004 (81.06%) | 7,178 / 7,180 |
| [B · Double Engagement](../replay.html#double_engagement) | 4,094 | 47.38% | 5,093 (58.95%) | 5,130 / 5,131 |

## What changed on the board

- **A · Ride-by** moves three hexes to hit the Desert Archers for 17, takes 3 from their counter and uses the remaining four hexes to pin the Knight for 21.
- **B · Double Engagement** moves two hexes to a shared landing, finishes the Levy Spearmen and pins the Knight for 18. Both hits come from that landing.
- **Ride Down** hits the Desert Archers once. Its +25% bonus never triggered across 26,267 active strikes. This lineup has no way to mark an enemy or give it a qualifying condition.

Both proposed abilities replace Ride Down. The Riders must move at least one hex before the first hit. A requires another step between hits. Both use a single movement budget of up to seven hexes with no repeated hexes. Each hit deals normal full melee damage to a different enemy stack. Normal pins, casualties, movement hazards and retaliation apply. A counter or an opportunity strike killed the last Rider during each of the three incomplete charges.

The [cooldown replay](../replay.html#rider_cooldown) follows the Riders in seed 122884. They charge in round 2, spend three of their own turns recharging and charge again in round 6. Ordinary attacks and movement remain available throughout.

## How often did the choice matter?

| Paired comparison | Gained wins | Lost wins | Same winner | Net win rate change |
|---|---:|---:|---:|---:|
| Ride-by vs Ride Down | 996 | 670 | 6,974 | +3.77 pp |
| Double Engagement vs Ride Down | 661 | 581 | 7,398 | +0.93 pp |
| Ride-by vs Double Engagement | 843 | 597 | 7,200 | +2.85 pp |

The AI found a legal Ride-by charge in 7,938 battles and a legal Double Engagement in 7,361. It chose Ride-by on 7,180 of 9,604 eligible turns (75%) and Double Engagement on 5,131 of 9,395 (55%). Ride-by lets it choose where to end the turn and which enemies to connect. The AI compares its highest-scoring route with ordinary actions, valuing the final position once and estimating losses to the first counter. A human player might choose different routes.

| Cruths wins by opponent | Ride Down | Ride-by | Double Engagement |
|---|---:|---:|---:|
| Symmachy | 1,048 | 1,118 | 1,055 |
| Shariw’a | 687 | 729 | 682 |
| Djinn Courts | 1,039 | 1,079 | 1,065 |
| Giantkin | 433 | 420 | 408 |
| The Veined | 649 | 776 | 703 |
| Reedfolk | 158 | 218 | 181 |

Each opponent faced 1,440 battles per rule. Giantkin were the only matchup where both new rules won fewer games than Ride Down. Both charges attracted the AI often against them, even though neither improved the matchup.

| Cruths wins by map · 2,880 each | Ride Down | Ride-by | Double Engagement |
|---|---:|---:|---:|
| Open Field | 1,591 | 1,810 | 1,653 |
| Narrow Ford | 1,347 | 1,407 | 1,368 |
| Broken Ground | 1,076 | 1,123 | 1,073 |

## Reproduce the comparison

The [trial army](../../../data/trials/elite_troops.json) costs 5,000 gold. It fields 16 Woad Runners, 11 Cruth Slingers, 4 Painted Blades, 2 Gododdin Riders in one stack and 1 Fire Archer. The script changes only the Riders' ability in temporary copies. Playable rosters are unchanged.

The [paired results](games.csv) use 240 seeds (122800–123039), six opponents, three maps and both deployment sides. Each row holds one matchup under all three rules. A win is 1 for the Cruths on either side. Each ability's counts cover active strikes, turns with a legal charge, uses, completed doubles and turns on cooldown. All 25,920 battles finished.

The first 24 seeds reproduced every winner from the [earlier 864 Cruths games](../2026-12-30/games.csv). Wins were 409, 437 and 422 in table order. On the other 7,776 matchups the three win rates were 46.36%, 50.19% and 47.22%. These are AI results for this lineup and equal matchup weights. Changes in attack count also change later random rolls within a battle.

Run from the repository root to regenerate the CSV. The replay examples are saved snapshots.

```sh
cmake --build godot/native/build --target battle_sim --parallel 6
python3 scripts/rider_trials.py
```
