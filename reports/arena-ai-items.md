# Combat AI and equipped items · 19 December 2026

The AI now saves limited powers when the immediate gain is small and the caster is likely to survive. It gives a strong cast its full expected value once that value reaches twice the reserve for a later turn. It accounts for cast odds, reachable attackers, poison, the radius of each condition, and damage due when a displaced unit starts its turn in a hazard. Rooting a foe in a persistent hazard can earn credit for another tick. After four rounds without damage, AI units choosing to move or defend pursue the enemy until damage resumes.

## What changed in battle

Each entry counts battles where either side used the power at least once. Both versions use the same armies, boards, seeds and deployments. The arena armies carry no commander gear, isolating the AI changes. [Battle records and experiment files](arena-ai-items.zip) include the previous AI runs for comparison.

| Power | Sample | Before | After |
|---|---|---:|---:|
| Sandburst | 480 balanced Tomb Courts matchups | 101 | 287 |
| Spore Burst | Same | 33 | 71 |
| Grave Bind | Same | 25 | 52 |
| Venom Gas | Same | 464 | 464 |
| Desert Wind | Same | 11 | 75 |
| Shatterstone | 600 full crews | 13 | 41 |
| Deep Mire | Same | 10 | 22 |
| Black Sun | 480 lich squad matchups | 430 | 469 |

All 600 full-crew battles finished within 1,000 AI calls, up from 593. Median length stayed at nine rounds. Gas triggered 16 times on units under Grave Bind, up from zero. In 320 mixed trials, Spore Burst appeared in 97 battles, up from 32.

The balanced Tomb Courts won 428 of 480 both times. The isolated lich and four mummies won 116 of 480, down from 131. Both sides got the AI changes, so this comparison cannot attribute the drop to Black Sun alone.

In the 3,600 standard arena battles, Tomb Courts won 1,113 of 1,440 appearances, Giantkin 944, Veined 629, Cruths 624 and Reedfolk 290. All battles finished. The large faction spread remains a balance concern.

## Opening strategies

Win percentages over 720 appearances per cell. All 9,000 games finished across three builds, three boards, ten faction pairs, 25 strategy pairs, seeds 1–2 and both deployments. The experimental opening preferences fade by round seven. Small gaps are inconclusive with only two seeds.

| Faction | Standard | Rush | Stonewall | Skirmish | Powers first |
|---|---:|---:|---:|---:|---:|
| Tomb Courts | 79.9 | 67.5 | 83.8 | 85.7 | 79.2 |
| Giantkin | 60.3 | 60.1 | 54.9 | 60.6 | 58.9 |
| Veined | 46.2 | 36.7 | 44.9 | 46.2 | 45.3 |
| Cruths | 41.1 | 29.2 | 33.2 | 31.8 | 41.2 |
| Reedfolk | 29.0 | 22.2 | 49.4 | 35.8 | 26.9 |

## Using equipment

Open the commander screen with **H**, equip an item and choose a map action. The commander has one use across all equipment each day. Swapping gear or reloading preserves that limit. Scouting already charted terrain leaves the use available.

In combat, select an item power from a regular troop’s ability bar. The army has one independent use each battle. It buffs the acting troop and allies within two hexes for one turn and leaves the troop free to act. Duplicate powers share one button. All 19 wearable items retain their passive bonuses. The keepsake remains readable.

| Map action | Battle power |
|---|---|
| March grants two extra moves today | March grants +2 movement |
| Scout charts terrain within seven hexes | Ward grants +4 defence |
| Gather supplies grants one wood and one stone | Rally grants +4 attack |
