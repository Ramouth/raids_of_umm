# Arena tactics after Venom Gas · 19 December 2026

**Reedfolk benefit most from a change of tactics.** Holding the line lifts them from 29.6% to 50.4% wins across the three builds. For Giantkin, the best opening depends on the army. Rush works best for their focused army, while the combo army prefers stonewall. The Cruths lose ground when forced to rush.

[Strategy breakdown](arena-strategies.csv) · [Battle records and experiment files](arena-simulations.zip)

## Five openings against five openings

Each entry is the win percentage over 3,600 games for one faction playing one style. Opponents use each style equally often. The 45,000 games cover ten faction pairings, all 25 style combinations, three matched builds, three boards, seeds 1–10 and both deployments. One game reached 1,000 AI calls and counted as a win for neither side. It was Tomb Courts stonewall against Veined rush on Broken Ground, combo armies, seed 9, Tomb Courts in the enemy deployment.

| Faction | Standard | Rush | Stonewall | Skirmish | Powers first |
|---|---:|---:|---:|---:|---:|
| Tomb Courts | 78.8 | 65.1 | 83.1 | 83.2 | 79.4 |
| Giantkin | 60.0 | 59.2 | 58.0 | 59.1 | 59.9 |
| Cruths | 43.6 | 31.8 | 33.2 | 35.8 | 43.7 |
| Veined | 41.1 | 31.0 | 43.8 | 46.2 | 41.5 |
| Reedfolk | 29.6 | 26.1 | 50.4 | 38.2 | 28.3 |

The simulator kept the same legal actions, free abilities, pathfinding, combat rules and randomized choice among high scores. Each experimental opening adjusts scores at full strength for rounds 1–4, then fades through rounds 5–6. All use standard play from round 7. These are experimental AI preferences. The playable AI and unit balance are unchanged.

- **Rush** rewards closing distance, melee attacks and attacking shooters.
- **Stonewall** rewards staying close to friendly shooters, defending when no strike is available and hitting adjacent enemies. It penalizes advancing.
- **Skirmish** penalizes exposure to melee, rewards shooting and encourages backing off or screening shooters. Existing rules still favor taking an available shot.
- **Powers first** boosts positive-scoring active powers that spend the turn. It cannot select powers the standard scorer already discarded.

The standard versus standard subset reproduced all 180 grouped results of an independent run of the normal simulator, including round totals. Repeated seeds and identical decisions across styles make small differences weak evidence. The armies face the same build type on both sides. A style can be strong against one opponent and weak against another.

## What to try by build

Each entry gives the highest observed win percentage for that build, over 1,200 games per opening. Treat near ties as equivalent.

| Faction | Balanced | Focused | Combo |
|---|---|---|---|
| Tomb Courts | Stonewall 92.3% | Skirmish 72.0% | Skirmish 89.2% |
| Giantkin | Standard 43.2% | Rush 60.2% | Stonewall 84.8% |
| Cruths | Skirmish 54.6% | Standard or powers 53.8% | Powers 25.8% |
| Veined | Stonewall 50.6% | Skirmish 54.9% | Powers 36.8% |
| Reedfolk | Stonewall 48.2% | Stonewall 60.9% | Stonewall 42.2% |

**Rush needs a specific opportunity.** Focused Giantkin facing focused Tomb Courts rose from 114 to 144 wins in 300 with rush. Against all factions and builds, rush only won 40.4% against standard play. For the Cruths, try a separate flanking experiment that sends riders after exposed shooters while keeping the foot line together. The current rush pushes every melee stack forward.

**Stonewall buys time.** Balanced Reedfolk averaged 10.1 rounds with stonewall and 8.8 with standard play. Focused Cruths fell from 53.8% to 21.6% using stonewall. Test both sides of that matchup before changing troop prices.

## Standard AI before and after the changes

Both runs used 5,000 gold, seeds 1–20, both sides, three boards and all three builds. All 3,600 games per run finished. Each faction played 1,440 games. The earlier data snapshot reproduced the saved ten-level baseline exactly. The new rules shortened mean battles from 8.48 to 8.30 rounds. These rates differ from the opening experiment because every opponent here uses standard play.

| Faction | Before | Current | Balanced wins / 480 | Focused wins / 480 | Combo wins / 480 |
|---|---:|---:|---:|---:|---:|
| Tomb Courts | 70.8% | 76.5% | 428 | 278 | 395 |
| Giantkin | 70.5% | 66.3% | 248 | 302 | 404 |
| Cruths | 39.9% | 43.7% | 245 | 261 | 123 |
| Veined | 43.2% | 40.8% | 182 | 230 | 176 |
| Reedfolk | 25.6% | 22.8% | 97 | 129 | 102 |

### What drives Tomb Courts wins?

Only the balanced preset includes Scorpion Riders. Changing one element at a time in isolated data copies gave these results against the same balanced opponents.

| Rules | Tomb Courts wins / 480 | Win rate |
|---|---:|---:|
| Current | 428 | 89.2% |
| Remove Grave Bind | 428 | 89.2% |
| Remove only lingering poison | 426 | 88.8% |
| Remove Venom Gas entirely | 340 | 70.8% |

Adding lingering poison flipped 13 losses to wins and 11 wins to losses. The full gas ability flipped 107 losses to wins and 19 wins to losses. The standard AI cast gas in 464 fights and Grave Bind in 25. Poison ticked 1,268 times on opponents and 70 times on allies. The next balance test should separate the cloud’s area, immediate damage and weakening effect. Keep lingering poison fixed during that test.

The AI rarely combined the powers. Across 1,200 balanced games per Tomb Courts style, powers first cast Grave Bind in 482 fights but recorded just 3 gas triggers on stacks still carrying Grave Bind after the action. Stonewall recorded 38 such triggers with only 204 fights using Bind. This measures overlap, not whether rooting caused a second gas hit.

### Other checks

- The standard presets omit the Pharaoh Lich. A separate 5,000-gold test with one lich and four Royal Mummies won 131 of 480 against balanced armies. Black Sun was cast in 430 fights. The two-stack lineup changes deployment and action economy, so this alone cannot price the lich.
- Full crews used balanced armies plus both first-path level 4 characters. Of 600 games, 7 reached the 1,000-action cap, including 5 Tomb Courts versus Giantkin games on Broken Ground. Median duration was 9 rounds. There were 143 games with a shove and zone trigger on the same stack in one AI action.
- Across eight preset trials, the first armies won 7, 25, 40, 1, 30, 0, 1 and 21 games out of 40 in arena order. The archive lists the seeds and results by name.
- Level 10 first-choice builds won 66 of 200 games against second-choice builds, with two unfinished Pass Keeper fights. Each pair used the same balanced army on Open Field and seeds 1–10 from both sides.

## Reading the files

The summary CSV groups results by army build, faction, tactic and opponent tactic. Select `all` for pooled builds and `any` for all opposing tactics. These aggregates overlap. In individual battle files, W and L are from army A’s perspective, swap 1 means A deployed on the enemy side, and U denotes the action limit. Gas and poison columns count events against B, while friendly columns count events against A. They represent friendly fire only when A is the gas user. The casts field lists distinct powers used by either side.
