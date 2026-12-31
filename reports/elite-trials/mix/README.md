# Faction balance across army mixes

[Open the interactive matchup table](index.html). Select the budget and rule set, then pick a faction or an opponent percentage to see the troop counts and win rates for each lineup. Choosing an army shows how much each stack cost, how much damage it dealt and how often the last member died by round two.

## What changed in the test

The [previous round robin](../balance/index.html) used one 5,000-gold army per faction. This test includes Blood Frenzy and crosses **six different armies per faction per budget**. The baseline uses 84 armies and 72,576 battles. The combined trial repeats those 72,576 battles with the same formations, seeds and prices. All changes are confined to temporary simulator data.

The first check is a 45–55% win rate for each faction at each budget. The second applies that same window separately to every head-to-head pairing. A faction or individual army trails all six if its win rate is below 50% against every opposing faction, averaging over their six lineups. These flags use the underlying counts before rounding.

## Results

**Keep the combined changes experimental.** They remove the faction that lost to everyone at 5,000 gold, and 24 of 42 matchups across both budgets land in range, up from 13. But the number of individual armies that trail every rival rises from 15 to 20. The interactive table lists each of them.

| Faction | Baseline 5k | Trial 5k | Baseline 10k | Trial 10k |
|---|---:|---:|---:|---:|
| Cruths | 61.43% | 52.88% | 65.94% | 56.98% |
| Symmachy | 45.99% | 46.51% | 47.08% | 47.89% |
| Shariw | 47.44% | 48.07% | 49.98% | 50.66% |
| Djinn Courts | 36.24% | 46.59% | 34.91% | 48.27% |
| Giantkin | 55.32% | 56.16% | 43.79% | 43.62% |
| The Veined | 56.59% | 52.01% | 60.15% | 53.92% |
| Reedfolk | 46.99% | 47.78% | 48.16% | 48.67% |
| Factions within 45–55% | 3 / 7 | 6 / 7 | 3 / 7 | 5 / 7 |
| Matchups within 45–55% | 7 / 21 | 11 / 21 | 6 / 21 | 13 / 21 |
| Factions trailing all six | 1 | 0 | 0 | 0 |
| Armies trailing all six | 7 / 42 | 10 / 42 | 8 / 42 | 10 / 42 |

### Priorities

1. **Storm Caller and Gododdin Rider.** Djinn Courts trail all six rivals at 5,000 gold and beat only Giantkin at 10,000 in the baseline. Cruths lead against every rival at both budgets. Skybreak helps, but even in the combined trial the Storm Caller-heavy army wins only 21.88% and 27.08%. Its Cruths matchup and the high returns to large Rider stacks deserve attention.
2. **Spitters and other weak low-tier armies.** Seven mix labels trail every rival at both budgets in the combined trial. These are Symmachy 1 and 2, Shariw 1, Djinn Courts 4, Veined 2, and Reedfolk 1 and 2. The same label can have different counts at each budget. The [Spitter swap](../veined/README.md) isolates a particularly clear problem. Keep the two-elite and Spitter-heavy armies in future tests to detect whether changes widen that gap.
3. **Giantkin scale differently with gold.** In the combined trial they win 68.34% against Reedfolk at 5,000 but only 32.87% against Djinn Courts at 10,000. Their Hill Giant and Stone Slinger-heavy 10,000-gold mixes both trail all six. An across-the-board stat increase would also strengthen their already good 5,000-gold matchups.

## One-unit experiments

| Test in isolation | 5,000 gold | 10,000 gold |
|---|---:|---:|
| Djinn Courts baseline | 36.24% | 34.91% |
| [Storm Caller from 21 to 42 HP](caller42.csv) | 38.04% | 36.31% |
| [Storm Caller keeps Storm Bolt and regains Skybreak](skybreak.csv) | 45.01% | 45.94% |
| Cruths baseline | 61.43% | 65.94% |
| [Gododdin Rider from 5–9 to 4–7 damage](rider47.csv) | 55.58% | 59.34% |

Each row uses 10,368 games per budget with the same opponents and seeds. The Storm Caller-heavy lineup improved from 2.08% to 20.25% at 5,000 gold and from 3.47% to 26.33% at 10,000 with Skybreak. This outlier still needs work. Against unchanged enemies the Rider-heavy army went from 89.18% to 80.09% and from 92.48% to 83.33%. Ride-by stayed available.

The combined trial uses Skybreak and the 4–7 Rider. It also tests Painted Blade damage at 3–7 instead of 4–7, Vein Hunter damage at 8–12 instead of 9–14, and Spore Burst at 18 impact and 10 splash instead of 22 and 12. The combined results include interactions between these changes. Only the isolated tests above measure an individual change at both budgets.

The [Veined stack tests](../veined/README.md) include [three same-cost trades](veined-swaps.csv) against every opposing mix. More Spitters hurt the Veined at both budgets. More Hunters and Callers made an already strong faction stronger.

## Sampling and limits

- Each faction pairing has 36 roster combinations, three maps, two starting sides and eight seeds per combination. That gives 1,728 games per pairing and budget, 288 per lineup against one faction and 48 per exact lineup pair.
- Each lineup pair gets a distinct eight-seed block within the matchup. The same seeds are reused across maps, seats, budgets and versions. Approximate 95% margins average each seed over maps and seats, estimate uncertainty within each of the 36 lineup pairs and combine them with equal weights. They measure simulation variability for these particular armies. Results close to 45% or 55% can change with fresh seeds.
- The original lineup doubles at 10,000. For the other five lineups, enumerate exact spends with four or five unit types and at most half the budget in any one type. For each tier aim for 44% of the budget there and 14% elsewhere. Choose the closest unused spend by squared distance, starting with the hardest target. Price increments matter. At 5,000 gold Giantkin have only six eligible lineups and only one includes all five tiers. Mix numbers identify intended emphasis. Check the actual counts for each.
- The comparison gives equal weight to all six armies. Real players may recruit different mixes. These trials use the AI, tier order, no heroes and no duplicate stacks. A lineup’s win rate includes all five recruitment choices, deployment and opponent interactions. The individual stack view reports credited damage, which omits delayed zone damage. The Veined detail page accounts for Blight separately.

## Data and reproduction

The baseline [faction totals](factions.csv), [pairings](matchups.csv), [army flags](mixes.csv), [results by opponent](by-opponent.csv), [stack totals](stacks.csv) and [raw winners](battles.csv) use the [same counts](rosters.csv) as the [combined trial](candidate/factions.csv). See the trial’s [pairings](candidate/matchups.csv), [army flags](candidate/mixes.csv), [stack totals](candidate/stacks.csv) and [raw winners](candidate/battles.csv). A 1 in the raw winner string means the player side won at the row’s starting seed plus the zero-based character index.

Run from the repository root with the native build configured.

```sh
cmake --build godot/native/build --target battle_sim --parallel 5
python3 -B scripts/elite_mix.py --jobs 14
python3 -B scripts/elite_mix_report.py
python3 -B scripts/elite_mix_probe.py --jobs 14
python3 -B scripts/veined_mix.py --jobs 14
python3 -B scripts/elite_mix.py --candidate --jobs 14
python3 -B scripts/elite_mix_report.py reports/elite-trials/mix/candidate
```
