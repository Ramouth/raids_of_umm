# Symmachy T5 · Rider Knight

**Keep Ice Charge for its positioning trade-off.** A clear approach rewards a long run, and the decision to charge depends on who is standing around the target. At 9–15 base damage the Knight helped Symmachy win 115 more battles than the original trial Knight. Symmachy still won only 22.37% of this set.

## How Ice Charge works

- Ride at least one hex and strike a single enemy. Each hex ridden adds 10% to the direct hit, up to 50%. Normal pinning and retaliation rules apply.
- The six hexes next to the struck enemy take the burst. Every other stack there takes half a normal melee hit against its own defence, including allies. The charging Knight is safe. The burst still happens if the main hit kills its target. Only the primary target can retaliate.
- Every surviving victim, including the primary target and each ally hit, independently rolls a 25% chance of Slow before natural resistance and Ice Ward. Slow caps movement at two hexes for the victim's next turn.
- The Knight can make ordinary attacks during the three-turn cooldown. Charging on its first turn makes the ability available on its fifth. The trial raises base damage from 8–14 to 9–15 for ordinary attacks, retaliation and charges.

Open the [recorded comparison](../replay.html#ice_charge) locally. On turn 14 against the Reedfolk, the Knight rides six hexes and hits the Polers for 28. The Marsh Hunters and the Knight's own Rider Archers each take 8. All three are slowed in this example. The comparison buttons show the same board under all five rules. Damage rolls after the burst can differ because the burst consumes additional random numbers.

## Results

All armies use the [Mounted Archery](../mounted-archery/README.md) and [Ride-by](../riders/README.md) changes where applicable. Each row covers the same 8,640 matchups.

| Rule | Base damage | Cooldown | Symmachy wins | Win rate | Charges |
|---|---:|---:|---:|---:|---:|
| Original Charge | 8–14 | 2 | 1,818 | 21.04% | 8,843 |
| Charge | 8–14 | 3 | 1,805 | 20.89% | 8,434 |
| Ice Charge | 8–14 | 3 | 1,795 | 20.78% | 8,103 |
| Charge | 9–15 | 3 | 1,965 | 22.74% | 8,206 |
| **Ice Charge** | **9–15** | **3** | **1,933** | **22.37%** | **7,942** |

At 9–15 damage and a three-turn cooldown, adding ice changed 643 losses to wins and 675 wins to losses. The remaining 7,322 winners were unchanged. The net gap of −0.37 percentage points is small relative to the variation between seeds. An approximate 95% interval for the difference spans −1.19 to +0.45 points, using the 240 paired seed averages across the 36 matchups per seed.

Increasing base damage gained 138 wins with ice and 160 without it at the same three-turn cooldown. At 8–14 damage, extending the cooldown alone cost 13 wins. These results cover fixed armies under AI control.

Of the 7,942 stronger Ice Charges, 1,061 (13.36%) hit at least one extra enemy and 326 (4.10%) hit at least one ally. A single burst can do both. The AI considers expected friendly damage and lost movement when choosing its attack.

| Burst results | Enemy | Friendly |
|---|---:|---:|
| Adjacent stacks hit | 1,155 | 339 |
| HP lost by adjacent stacks | 8,320 | 2,562 |
| Slow applications, including the primary target | 1,941 | 73 |

The Knight used Ice Charge in 7,800 battles. It charged more than once in 140. The cooldown typically makes this a single tactical decision in these battles.

| Opponent · 1,440 games each | Original wins | New wins |
|---|---:|---:|
| Cruths | 373 | 421 |
| Shariw | 274 | 289 |
| Djinn Courts | 591 | 616 |
| Giantkin | 75 | 100 |
| The Veined | 418 | 423 |
| Reedfolk | 87 | 84 |

## Reproduce the comparison

The [results CSV](games.csv) pairs each deployment, opponent, layout and seed under all five rules. The column prefixes follow table order (`original`, `longer`, `ice`, `physical`, `stronger`). A win is 1 for Symmachy. The 5,000-gold [elite armies](../../../data/trials/elite_troops.json) fight on three maps from both starting sides with seeds 122800–123039. All 43,200 battles finished. The original Knight reproduced every prior winner with the updated archers and Riders. The game roster is unchanged.

Run from the repository root to regenerate the CSV. The replay examples are saved snapshots of seed 122985 on Broken Ground.

```sh
cmake --build godot/native/build --target battle_sim --parallel 6
python3 scripts/ice_charge_trials.py
```
