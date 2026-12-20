# Skill progression playtest

**21,120 AI fights finished.** None reached the 1,000-action stop or repeated an encounter power on the same stack. The longest took 422 actions. Across the 17,920 fights with the integrated rules, the median was nine rounds. Another 3,200 matched fights isolated the new Giantkin opportunity attacks.

[Results by cohort](skill-progression.csv) · [Battle records, inputs and replay scripts](skill-progression.zip) · [Live character trees](../docs/skill-trees.md)

## Faction win rates

The first five rows give balanced preset troops two free characters each. The last row lets each side purchase its army for 5,000 gold, including any characters. The denominator for a faction is its own appearances. Each appeared in 40% of the fights in its row.

| Level or mode | Fights | Cruths | Tomb Courts | Giantkin | Reedfolk | Veined |
|---|---:|---:|---:|---:|---:|---:|
| 4 · default crews | 1,600 | 46.6% | 38.9% | 83.6% | 46.6% | 34.4% |
| 5 · caster paths | 1,600 | 40.9% | 44.1% | 88.6% | 45.5% | 30.9% |
| 10 · four builds | 6,400 | 50.0% | 24.7% | 88.1% | 44.6% | 42.6% |
| 12 · two builds | 3,200 | 51.3% | 22.7% | 86.6% | 40.3% | 49.1% |
| 18 · two builds | 3,200 | 54.7% | 9.6% | 87.9% | 42.6% | 55.2% |
| Computer purchases | 800 | 45.6% | 57.8% | 37.8% | 47.5% | 61.3% |

**Prioritize the Giantkin and Tomb Courts full crews.** Compared with the [previous default crews](arena-effects.md), Giantkin rose from 71.3% to 83.6% and the Veined fell from 37.5% to 34.4%. At level 10 Giantkin won 607 of 640 on Broken Ground and 512 of 640 on Open Flanks. At 18 the Tomb Courts won 123 of 1,280. Check their deployment, tactical choices and how character damage scales with level before adjusting faction-wide unit prices. The paid-army results run in the opposite direction.

## What changed in combat

- **Opportunity strikes.** Disable only the new reactions on Mauler, Stone Guard and Frost Giant. At level 4, Giantkin wins fall from 535 to 496 in 640 matched games, a 6.1 percentage point change. At level 10 they fall from 2,255 to 2,190 in 2,560 games, a 2.5 point change. The advantage remains substantial. Tomb Mummy and Maerwen keep their existing reactions in both runs.
- **Continuous casting.** A separate 1,120 fights use the same maps, deployments, seeds and caster paths as the earlier level-10 test. Thorn Lash rose from 663 to 857 casts. Fights with three or more consecutive slowed or rooted turns for a stack, from any source, rose from 16 to 19. Median duration stayed at eight rounds. Multiple changes landed together, so this comparison cannot isolate Flow.
- **Rescue.** Across the 17,920 integrated battles, the AI used the friendly variant of Hook 2,403 times, Drag Out 2,682 times and Barbed Tongue 1,233 times. These figures measure use, not the value of the rescue.
- **Long fights.** Replay Tomb Courts versus Giantkin, Broken Ground, level 18, second paths and second options, seed 319, Giantkin on the player deployment. The longest fight by action count included 41 aimed stones, 36 Binding Threads and 260 defends. Check whether the AI should close distance earlier.

## Reproduction and limits

Each balanced cohort covers all ten cross-faction pairs, four boards and both deployments. Levels 4 and 5 use seeds 1–20. Higher levels use 301–320. The purchasing sample uses 401–410. The purchase seed for the second army adds 1,000. Repeated armies, reversed deployments and common seeds are correlated.

The CSV labels each group by level and two digits. The first is the branch index, the second is the index of the chosen upgrade or level-six skill. Both armies follow the same policy. Level 5 and the special 10-20 cohort give Carnyx Warband Herald and Brood Caller Spore Tender. The latter covers only pairs involving Cruths or the Veined. Levels 12 and 18 use policies 00 and 11. At 18, policy 00 takes the remaining skill upgrade at every revisit and 11 takes the stat. The paired strike rows cover Giantkin matchups only and reuse the integrated games. Do not sum overlapping CSV rows.

These are scripted extremes across all twenty branches. They do not measure every build, human decisions or the experience of using the controls. No unit pricing or roster rebalance was applied in response to these results.
