# Shariw · Oasis Shaman and Rhino Rider

Open the [interactive comparison](index.html) locally. Choose a rule, an opponent, a field or a starting side. All results are from Shariw's perspective. The playable roster is unchanged.

**Keep the Shaman's mark available to the whole army and the Rhino's push at two hexes for playtesting.** Restricting the mark to the Rhino costs wins against all six opponents. Push distance has little effect on the overall result.

| Rule tested | Shariw wins / 8,640 | Win rate | Change in points | Approx. 95% interval for change |
|---|---:|---:|---:|---:|
| Current mark and two-hex push | 4,464 | 51.67% | — | — |
| Only the Rhino spends marks | 3,975 | 46.01% | −5.66 | −6.56 to −4.76 |
| One-hex push | 4,510 | 52.20% | +0.53 | −0.10 to +1.17 |
| Three-hex push | 4,459 | 51.61% | −0.06 | −0.59 to +0.48 |
| Shaman shoots without marking | 3,789 | 43.85% | −7.81 | −8.69 to −6.94 |
| Rhino uses ordinary strikes only | 4,046 | 46.83% | −4.84 | −5.78 to −3.90 |

## Tier 4 · Oasis Shaman

A magical shot marks a surviving target for two of that target's turns. The next friendly direct hit spends the mark for +50% damage. A pin adds another 50% and prevents retaliation. A shot can spend an old mark and apply a new one. The new mark cannot benefit the shot that placed it.

Under the original rule, **22,990 of 25,596 marks** were used (89.82%). Dune Stalkers spent 7,200 and the scouts spent 6,842. The Rhino used 2,447, including 1,159 on Heavy Charge.

The [Rhino-only variant](index.html#reserved) lets ordinary Rhino strikes and Heavy Charge spend marks. Other stacks can still attack the marked target. Marked charges rose to 2,073, but only 4,481 of 25,339 marks were used (17.68%). The change turned 510 losses into wins and 999 wins into losses. The simulator scores follow-up attacks using the same eligibility rule as the damage preview and actual hit.

## Tier 5 · Rhino Rider

Heavy Charge adds 10% per hex ridden, capped at 50%. The victim is pushed away along the charge line. A blocked push adds another 25%, including a partial push. The charge is available again on the Rider's fourth turn if used on its first. Ordinary strikes have no push or run-up bonus.

Of 9,617 charges in the original army, 6,084 met a block and 4,452 moved a victim. A partial push can count in both totals. Increasing the push to three hexes gave 7,057 collisions and five fewer wins. Shortening it to one hex gained 46 wins, including 43 against Symmachy alone. The extra reach of the two-hex push remains a useful tactical option.

## Matchups and unit weights

Shariw won 76.60% against Djinn Courts, 58.89% against Giantkin, 55.90% against the Veined, 49.38% against Cruths, 47.99% against [the new Symmachy line](../symmachy-diagnosis/index.html#line10_ice) and 21.25% against Reedfolk. Across opponents it won 64.24% on Narrow Ford, 59.97% on Open Field and 30.80% on Broken Ground. These fixed AI armies leave substantial variation by opponent and terrain.

The original army spends 5,000 gold on five scouts, six Scorpion Riders, four Dune Stalkers, three Oasis Shamans and one Rhino Rider. The Shamans cost 25.5% of the budget and deal 31.91% of Shariw's damage. The Rhino costs 13.5% and deals 14.36%. Bonus damage from a mark is credited to the stack that spends it.

The [weight table](weights.csv) compares 8,640 full battles with 43,200 replays, leaving one stack's hex vacant at a time without spending its gold. Its AI threat column averages the stack's share of the opening threat score. Damage uses actual HP loss. The omission tests include lost bodies and stats. The two ability controls in the table above keep the bodies and stats fixed.

## Reproduce

The six variants played 51,840 battles using seeds 122800–123039, three layouts, six opponents and both starting sides. The original winners match the full weight battles, including all 1,440 previous Shariw versus Symmachy results. Decisions and subsequent rolls can differ even with a shared seed.

The [winner table](games.csv) uses one row per setup and 1 for a Shariw win. [Event totals](groups.csv) sum each 240-game group. [Paired changes](comparisons.csv) include both directions of winner reversal and approximate intervals from the standard error across 240 paired seed means. These are exploratory comparisons.

Run from the repository root with the native build configured.

```sh
cmake --build godot/native/build --target battle_sim --parallel 5
python3 -B scripts/shariw_trials.py --jobs 12
```
