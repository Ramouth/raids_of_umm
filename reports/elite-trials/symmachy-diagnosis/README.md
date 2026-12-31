# Symmachy · Where the line breaks

Open the [battle diagnosis](index.html) locally. Select an army, opponent, battlefield or starting side to see the same fights under different rules. The [unit weights](../unit-weights/index.html) show what each stack contributed to the previous trial.

## What goes wrong

The original army still has **317.6 HP against 315.7** on average after round two. But the lone Rider Knight has already died in **65.52%** of battles. The Armoured Warriors hold 160.2 of their starting 168 HP and have taken just 0.72 attack turns by then. That leaves much of the army's staying power in a stack that has barely engaged. Moving the warriors one hex farther raises wins from 25.59% to 31.84%. Simply swapping their deployment slot with the spearmen yields 26.19%.

The opponents that punish this opening most have expensive stacks that survive it.

- **Reedfolk** win 91.11% of the original battles. Five Channel Pilots keep 234 of 260 HP through round two and deal 338.1 damage per battle, 76.8% of their army's total.
- **Giantkin** win 88.82%. Two Stone Guards and one Frost Giant keep 296.4 of 308 HP through round two and deliver 73.6% of their army's damage. On Broken Ground the original Symmachy army wins just 7 of 480.

## A spear line to playtest

Try [ten 10 HP spearmen and two Knights](index.html#line10_ice). Each spearman keeps 1–3 damage and costs 95 gold. Trading two Desert Archers and one Rider Archer pays exactly for the extra spearman and Knight. The new army costs 5,000 gold and starts with 488 HP.

| Stack | Original count | Trial count | Trial gold | Original out by round two | Trial out by round two |
|---|---:|---:|---:|---:|---:|
| Levy Spearman | 9 | 10 | 950 | 12.41% | 2.87% |
| Desert Archer | 6 | 4 | 680 | 18.48% | 21.98% |
| Armoured Warrior | 6 | 6 | 1,380 | 0.00% | 0.01% |
| Rider Archer | 3 | 2 | 750 | 6.39% | 13.90% |
| Rider Knight | 1 | 2 | 1,240 | 65.52% | 22.31% |

The spearmen absorb 88.6 damage per battle, up from 70.4. Their extra HP helps them survive into later rounds. They take only 20.0 damage through round two, down from 26.4. The smaller archer stacks get wiped out earlier more often. This is a durable infantry line with no forced targeting or interception.

### Change one thing at a time

Each row builds on the previous row. Each step uses the same 8,640 battle setups.

| Step | Wins | Win rate | Gain in percentage points |
|---|---:|---:|---:|
| Original Ice Arrow with 25% Slow and double damage on a pinned Charge | 2,211 | 25.59% | — |
| Apply area Slow to every surviving victim before resistance | 2,394 | 27.71% | +2.12 |
| Upgrade one quarter of those effects to Freeze | 2,428 | 28.10% | +0.39 |
| Reallocate the 5,000 gold to the two-Knight lineup above | 3,881 | 44.92% | +16.82 |
| Raise each spearman from 8 to 10 HP | 4,349 | **50.34%** | +5.42 |
| Raise each spearman again to 12 HP | 4,829 | 55.89% | +5.56 |

With the same two-Knight lineup and Ice Arrow, the 8 to 10 HP step cuts spear stack losses by round two from 7.11% to 2.87%. It turns 1,200 losses into wins and 732 wins into losses. A further +2 defence for adjacent allies gives [49.86%](index.html#line_cover_ice), with little evidence of a gain. Start with the simpler 10 HP version.

Keeping all original counts is also viable. [12 HP spearmen with adjacent defence, faster warriors and the new arrow](index.html#support_ice) win 49.50%. The Desert Archer stack is lost by round two in only 13.21% of battles. The lone Knight still falls in 67.13%.

### Where the recommended army still struggles

| Opponent | Original | 10 HP spearmen, two Knights and ice |
|---|---:|---:|
| Cruths | 30.69% | 58.13% |
| Shariw | 22.29% | 52.01% |
| Djinn Courts | 46.04% | 72.29% |
| Giantkin | 11.18% | 28.68% |
| The Veined | 34.44% | 60.35% |
| Reedfolk | 8.89% | 30.56% |

Giantkin on Broken Ground still hold Symmachy to 61 wins in 480. Against Reedfolk, the Channel Pilots still have 230.3 HP after round two. Test how the AI prioritises those surviving stacks before increasing faction-wide stats again.

## Ice Arrow

The Desert Archer spends one arrow with a three-turn cooldown. The primary target takes the ordinary shot. Each occupied adjacent hex takes half normal damage, including allies. Each surviving victim rolls independently for **75% Slow or 25% Freeze** before resistance and Ice Ward. Slow caps movement at two hexes. Freeze removes movement for the next turn. Both allow attacks from the current hex.

In the original lineup, 25% Freeze added 34 wins over reliable Slow. The approximate 95% interval for the difference spans −0.15 to +0.94 percentage points. The extra benefit is uncertain. In the recommended lineup, 3,676 enemy Freeze applications led to 3,425 frozen turns. Enemies still attacked on 1,440 of them. Friendly fire also froze allies for 44 turns.

## Method and reproduction

These are simulation-only changes. The playable roster is unchanged. The trial keeps Mounted Archery, the Knight's 9–15 physical damage, double damage on a pinned Charge and Cruth Ride-by. [Trial definitions](../../../scripts/symmachy_diagnosis.py) apply overrides to temporary copies. Some alternative armies leave gold unspent. The report shows the actual cost.

The engine played 28 variants × six opponents × three battlefields × two starting sides × 240 seeds (122800–123039), or **241,920 battles**. Every original winner matches the [previous pinned Charge trial](../unit-weights/pin.csv). Each matchup has equal weight. These fixed AI armies cannot predict human play or an unrestricted draft. The same seed pairs starting conditions, though different moves change subsequent random draws.

- [Winners](games.csv) uses one row per setup. A 1 means Symmachy won.
- [Matchups](groups.csv) and [stack records](stacks.csv) sum the 240 runs in each group. Divide by games for per-battle averages. HP snapshots include the final board if a battle ends early. Damage counts actual HP lost, including friendly fire. Attack turns exclude counters and reactions. Ice applications and turns affected are separate because a victim can die before acting.
- [Paired changes](comparisons.csv) records reversals and percentage-point differences. Approximate 95% intervals use the standard error across the 240 paired seed means. These are exploratory comparisons across many variants.

From the repository root with the native build configured, run

```sh
cmake --build godot/native/build --target battle_sim --parallel 6
python3 -B scripts/symmachy_diagnosis.py --jobs 12
python3 -B scripts/symmachy_report.py
```
