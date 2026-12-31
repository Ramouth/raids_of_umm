# Symmachy T4 · Rider Archer

**Keep Mounted Archery for the next trial.** Symmachy gained 186 wins across 8,640 matched battles. The biggest change came on Broken Ground, where the archers could ride around obstacles and fire on the same turn. Symmachy still won only 21.45% overall with this lineup.

Open [the paired replay](../replay.html#mounted_archery) locally. Switch between the two rules and select **Before**, **Firing hex** and **AI choice**. Both stacks start turn 7 on the same hex and aim at the Gododdin Riders. With Parting Shot the Armoured Warriors screen the shot, which deals 9 damage. With Mounted Archery the archers ride two hexes, fire for 20 damage and ride one hex back. The Cruths ultimately win the Mounted Archery battle despite the stronger opening shot.

## Rules

- **Parting Shot** lets the archer shoot from its starting hex, then move up to two hexes.
- **Mounted Archery** replaces Parting Shot. One allowance of three hexes covers both sides of one shot. The archer may move before firing, afterward, both or neither. There is no cooldown or extra damage penalty. Normal ammunition, range, screens and movement restrictions apply. A move without shooting still covers up to six hexes.
- The archer must start unengaged and fire from an unengaged hex. Movement before firing can trigger reactions. The remaining movement uses the same free step as Parting Shot, which can trigger ground hazards. The trial adds no escape shot.

## Main comparison

| Map | Parting Shot wins | Mounted Archery wins | Net wins |
|---|---:|---:|---:|
| Open Field | 447 | 482 | +35 |
| Narrow Ford | 481 | 475 | −6 |
| Broken Ground | 739 | 896 | +157 |
| **All maps** | **1,667 (19.29%)** | **1,853 (21.45%)** | **+186** |

Mounted Archery turned 913 losses into wins and 727 wins into losses. The winner stayed the same in 7,000 matchups. The net change was +2.15 percentage points, calculated from unrounded counts.

| Opponent · 1,440 games each | Parting Shot wins | Mounted Archery wins |
|---|---:|---:|
| Cruths with Ride Down | 392 | 408 |
| Shariw | 238 | 274 |
| Djinn Courts | 528 | 591 |
| Giantkin | 73 | 75 |
| The Veined | 361 | 418 |
| Reedfolk | 75 | 87 |

## What changed during play

| Movement around a shot | Parting Shot | Mounted Archery |
|---|---:|---:|
| Before only | 0 | 13,037 (47.65%) |
| After only | 24,455 | 5,959 (21.78%) |
| Before and after | 0 | 6,771 (24.75%) |
| Stationary | 3,826 | 1,591 (5.82%) |
| **All shots** | **28,281** | **27,358** |

Mounted archers moved before firing in 8,322 battles and split their movement at least once in 4,688. They took 923 fewer shots overall. The share of shots that dealt half damage through intervening troops fell from 14.83% to 5.34%. Moving first let them fire 4,882 times at targets initially hidden by terrain and 4,586 times along a clear line to a target initially screened by troops. Those counts describe the chosen targets. A different target may have been available from the starting hex.

## Separate check against Ride-by

With the Gododdin Riders using [Ride-by](../riders/README.md), Symmachy won 322 of 1,440 battles with Parting Shot (22.36%) and 373 with Mounted Archery (25.90%). Replacing the original Cruths matchup with this version in the six-opponent comparison gives 18.48% and 21.04%, respectively.

## Reproduce the trial

The [main CSV](games.csv) and [Ride-by CSV](against_ride_by.csv) have one row per layout, deployment, opponent and seed. Each rule has a Symmachy win indicator and counts for shot timing, shots through troops, newly accessible targets and cleared firing lines. The two comparisons cover 20,160 completed battles using seeds 122800–123039, three layouts and both deployment sides.

The script changes only the Rider Archer's trait between each pair of [5,000-gold trial armies](../../../data/trials/elite_troops.json). The AI scores the best firing hex per target, estimates the value of the remaining move and reassesses the free step after damage. The first 24 control seeds reproduced all 864 original main-trial winners. The separate control reproduced all 1,440 earlier Ride-by results against Symmachy. These figures describe AI play with fixed armies. Playable rosters remain unchanged.

From the repository root, regenerate the two CSV files with the following commands. The viewer uses recorded examples from Broken Ground, seed 122814.

```sh
cmake --build godot/native/build --target battle_sim --parallel 6
python3 scripts/mounted_archery_trials.py
```
