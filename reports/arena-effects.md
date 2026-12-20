# Battle balance and spell control

[Matchup table](arena-effects.csv) · [Battle records, replay scripts and cooldown screenshots](arena-effects.zip)

**Keep the two-turn cooldown through the middle levels. Test continuous casting as a level-ten skill choice.** All 18,320 simulated fights ended within 272 AI actions. No stack repeated an encounter power. This review left the live balance settings unchanged.

## What a level-ten caster gains

The same 1,120 fights ran under each rule. All characters reached level ten, with health at levels six and ten and attack at seven through nine. Carnyx chose Warband Herald and the Brood Caller chose Spore Tender. Each appeared 640 times, sometimes against the other. The AI could cast whenever range and engagement allowed.

| Thorn Lash rule | Casts | Battles with a 3+ turn movement restriction | Veined wins | Cruths wins |
|---|---:|---:|---:|---:|
| Current cooldown, two-turn slow | 663 | 16 | 42.8% | 64.8% |
| Every turn, two-turn slow | 914 | 45 | 43.9% | 66.3% |
| Every turn, one-turn slow | 869 | 15 | 43.8% | 65.5% |

The last option gave 31% more casts while keeping long restrictions rare. Median duration stayed at eight rounds. A skill tree could offer a choice between a frequent shot and stronger control. A restriction means the same stack started at least three consecutive turns slowed or rooted from any source. It could still attack. Initiative changes and other casters can extend the sequence.

## Current battle modes

Win percentages against the other four factions, across all four boards with deployments reversed. Full crews add two level-four characters for free. Fixed presets and computer purchases use 5,000 gold per side.

| Faction | Full crew | Balanced | Focused | Combo | Computer purchases |
|---|---:|---:|---:|---:|---:|
| Cruths | 53.8 | 44.4 | 52.2 | 58.1 | 49.1 |
| Tomb Courts | 42.0 | 28.8 | 44.7 | 57.2 | 49.9 |
| Giantkin | 71.3 | 65.6 | 62.8 | 49.4 | 42.5 |
| Reedfolk | 45.5 | 76.6 | 37.5 | 40.6 | 54.8 |
| Veined | 37.5 | 34.7 | 52.8 | 44.7 | 53.6 |

**Prioritize the default matchup.** In 2,000 additional Open Flanks battles, Tomb Courts won 163 of 800 appearances, including only 11 of 200 each against Giantkin and Cruths. Test a revised Tomb Courts formation first. In a separate 160-game sample, swapping the Levy Spearman and Scorpion Rider raised wins from 23.1% to 29.4%. That still leaves a large gap. Avoid blanket Giantkin penalties given their weaker purchased armies.

**Pacing.** Full crews took a median nine rounds and 72 AI actions. 37 of 1,600 lasted over 20 rounds, including 26 between Giantkin and Tomb Courts. Broken Ground accounted for 20 long games. In contrast only three of 2,400 fixed-budget preset battles exceeded 20 rounds.

**Control.** With identical seeds the cooldown reduced Thorn Lash casts from 254 to 203 in 640 Veined full-crew games. Their wins moved from 38.1% to 37.5%. At level five with both caster paths enabled, casts fell from 961 to 664 and long restrictions fell from 54 to 12 in 1,120 matched fights. Blight appeared in 570 of 640 Veined crew battles. Three distinct stacks cast it in 79. Show the caster and distinguish a zone triggering from a fresh cast. Deep Mire fired in only 69 of 640 Reedfolk games but triggered in 62. Barb Snare appeared in 430 Veined games and triggered in 108. A trap can still force a detour.

## Playtests

Use full crews, unchanged deployment and auto-battle for the closest comparison. Manual choices will change the sequence.

- Giantkin vs Veined, Open Flanks, seed 2. Check three spaced Thorn Lash casts over 14 rounds.
- Tomb Courts vs Reedfolk, Field, seed 4. Check whether a single Deep Mire cast with six triggers reads clearly.
- Giantkin vs Tomb Courts, Broken Ground, seed 6. Check a 29-round fight with 43 consecutive AI calls without unit damage.

## Scope

The main sample used seeds 1–20 for full crews and level five, 1–10 for the three same-preset comparisons, plus 1,760 matched zero-cooldown games involving the caster paths. The additional samples used 3,200 computer purchases, 2,400 deployment tests, 2,000 Open Flanks confirmations and 3,360 level-ten battles. Repeated armies and paired seeds are correlated. These are AI outcomes and pacing measures. Human enjoyment, timing and perceived power need player review. Godot control, engagement, motion, combat and skirmish tests passed. A level-five battle showed two turns remaining, one turn remaining and then a usable shot.
