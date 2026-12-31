# Where the Veined need attention

[Inspect the five stacks](index.html) or [compare all seven factions at two budgets](../mix/index.html).

**Start with the Spitter’s return per gold. Keep Blood Frenzy.** The original 5,000-gold Veined army won 40.54% against six fixed armies. Varying both armies gives a very different result. The Veined won 56.59% at 5,000 gold and 60.15% at 10,000 gold. A faction-wide buff would also help the already strong elite armies.

## What each stack contributes

The original army faced 8,640 matched games with Blood Frenzy enabled. Damage includes the enemy HP actually lost to Blight. The last column is the win rate when the stack is removed and its gold goes unspent. It measures dependence on the stack, so the five effects overlap.

| Stack | Gold share | Damage share | Wiped out by round 2 | Win rate without |
|---|---:|---:|---:|---:|
| 22 Vein Grubs | 35.2% | 37.0% | 0.5% | 0.5% |
| 8 Spitters | 22.4% | 13.7% | 13.3% | 4.7% |
| 6 Feeders | 27.6% | 36.3% | 0.2% | 1.2% |
| 1 Blight Caller | 4.3% | 4.8% | 56.1% | 26.2% |
| 1 Vein Hunter | 10.5% | 8.3% | 72.8% | 15.2% |

- **Grubs** hit a pinned enemy in 70.1% of games. They contribute both bulk and damage. Keep the current unit as a reference.
- **Spitters** fired in 96.9% of games, averaging 2.94 shots. Their low return persists with different opponents. Raising damage from 2–4 to 2–5 added 5.96 percentage points in the original army alone. That is a large adjustment to apply to every lineup.
- **Feeders** attacked with Consume active on their own turn in 86.0% of games. Removing Consume cost 146 net wins, or 1.69 points. Their regular attacks also carry a large share of the army’s damage.
- **Blight Callers** used a spell in 68.8% of games and both spells in 22.1%. Removing both cost 5.36 points. Removing just Blight cost 1.88 points and removing just Spore Burst cost 1.12. These effects interact because the AI changes which spells it uses. Blight inflicted 63,510 HP of delayed damage. Spore Burst dealt 62,337 enemy HP and 9,005 allied HP.
- **Vein Hunters** took an extra strike in 13.2% of games. [Blood Frenzy](../blood-frenzy/README.md) added 0.36 points. A separate 65 HP test added 3.58 points, yet the round-two death rate only fell from 72.8% to 71.8%. With four Hunters in the broader 5,000-gold mix 5, only 48 of 1,728 Hunter stacks were wiped out by round two. A single Hunter's survival is a poor guide to larger stacks.

## Reinvesting the same gold

The first column compares against the original rival armies. The other columns compare against all six mixes of every rival. Counts appear in tier order. The 10,000-gold column doubles those counts. The budget and each opponent stay fixed within each paired comparison.

| Army at 5,000 gold | Fixed opponents | Varied opponents, 5k | Varied opponents, 10k |
|---|---:|---:|---:|
| Original · 22 / 8 / 6 / 1 / 1 | 40.54% | 44.97% | 45.20% |
| More Grubs · 29 / 4 / 6 / 1 / 1 | 48.25% | 49.48% | 50.98% |
| More Spitters · 15 / 12 / 6 / 1 / 1 | 35.28% | 36.86% | 39.53% |
| Two of each elite · 18 / 5 / 6 / 2 / 2 | 52.41% | 56.54% | 58.62% |

Moving 560 gold from Spitters to Grubs improved the win rate by 4.51 and 5.79 points against varied opponents. Moving 560 gold in the opposite direction cost 8.10 and 5.67 points. A useful next test would move some power from large elite stacks to the Spitter. The two-elite comparison changes several counts together.

## Verification

The [stack weights](weights.csv) and [event counts](events.csv) use three fields, both starting sides and 240 seeds per group. Every intact army, profile and replay was checked against the earlier Blood Frenzy winners. Stack removal preserves the remaining deployment and initiative. The [paired games](games.csv) and [comparisons](comparisons.csv) isolate abilities. The [alternative games](probe-games.csv) and [summary](probes.csv) cover changes to stats and counts. The [cross-roster comparisons](../mix/veined-swaps.csv) use 1,728 games per variant and budget from the wider grid.

To reproduce from the repository root with the native simulator built, run

```sh
python3 -B scripts/veined_diagnosis.py --jobs 12
python3 -B scripts/veined_mix.py --jobs 12
```

The second command requires the [two-budget league](../mix/README.md) results. Use `--dashboard-only` with the first command to rebuild the page data from its CSVs.
