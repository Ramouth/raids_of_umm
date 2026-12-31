# Elite troop trials

**[Faction balance at 5,000 and 10,000 gold](mix/index.html)** compares six lineups per faction in 72,576 AI battles with Blood Frenzy. Select a budget, matchup and army to see the win rates and each stack’s contribution. The [findings](mix/README.md) flag matchups outside 45–55% and armies trailing all six opponents.

The [Veined unit overview](veined/index.html) separates the effect of removing a stack from switching off its abilities or spending the same gold differently. The [unit findings](veined/README.md) include damage from delayed Blight hits.

**[Original 5,000-gold round robin · 31 December](balance/index.html)** covers 30,240 AI battles with one fixed army per faction before Blood Frenzy. Select a matchup or an overall win rate to see the five stacks, then switch fields to compare terrain. The [winners](balance/games.csv), [matchups](balance/matchups.csv) and [stack totals](balance/stacks.csv) cover 240 seeds per starting side on each of three fields. In both aggregate files, `wins` counts victories for the `player` column. Each battle contributes one result and ten stack records before aggregation.

Reedfolk lead at 74.18% and Djinn Courts trail at 21.83%. Shariw and Symmachy average 51.67% and 50.34%, respectively. Twelve of 21 pairings favour one side by at least 70–30. These results apply to the fixed 5,000-gold trial armies. Reproduce the comparison with `python3 -B scripts/elite_balance.py --jobs 12` from the repository root after building `battle_sim`.

The [Vein Hunter Blood Frenzy trial](blood-frenzy/README.md) compares the original Hunter, an extra strike after a kill and automatic healing when no second enemy is reachable. This follow-up uses the same 8,640 Veined matchups as the balance report.

Open the [Shariw tier 4 and 5 comparison](shariw/index.html) locally to see which stacks spend the Oasis Shaman's marks and how push distance changes Heavy Charge. The [paired results](shariw/README.md) include all six opponents and the updated Symmachy trial army.

Open the [Symmachy battle diagnosis](symmachy-diagnosis/index.html) locally to compare the spear line, Ice Arrow and different ways to pay for a second Knight. The [findings](symmachy-diagnosis/README.md) explain where the army loses HP and which enemy stacks cause the most damage.

Open the [Symmachy unit weights](unit-weights/index.html) locally to compare all five stacks by opponent, battlefield and starting side. The [method and results](unit-weights/README.md) cover the Levy Spearman trials, Ice Arrow and double damage on a pinned Charge.

The [Rider Knight trial](ice-charge/README.md) compares Ice Charge, cooldowns and damage. It uses [Mounted Archery](mounted-archery/README.md) for the Rider Archer and [Ride-by](riders/README.md) for the Gododdin Riders. The [30 December tier 4 and 5 review](2026-12-30/README.md) includes 16 unit examples. The results below are from 28 December.

Open [replay.html](replay.html) locally with [samples.js](samples.js) beside it. Ten examples show what the AI saw, its scores, the action it took and a simpler move from the same position. Switch between **Before**, **AI choice** and **Simple choice**. Select a hex for its coordinates, occupants and conditions.

## Results

**Keep the tier 5 Fire Archer for the next playtest.** Fire added 25 wins against the otherwise identical archer, and that lineup won more often than the tier 4 version. The original Riders and Teulu still won 27 more games than the tier 5 fire lineup. The tier comparison also changes which troop leaves the army, so the results do not settle the archer's tier.

The 6,480 battles use 24 seeds (122800–122823), both starting sides and three layouts (Open Field, Narrow Ford, Broken Ground). The main round robin has 3,024 battles. Each of four alternative Cruth armies plays the same six opponents for 864 more battles. Every game finished.

| Main lineup | Wins / 864 | Win rate |
|---|---:|---:|
| Reedfolk | 660 | 76.4% |
| Giantkin | 574 | 66.4% |
| Shariw | 549 | 63.5% |
| Cruths with tier 5 fire | 419 | 48.5% |
| The Veined | 372 | 43.1% |
| Djinn Courts | 258 | 29.9% |
| Symmachy | 192 | 22.2% |

| Cruth lineup | Wins / 864 | Matched change when adding fire |
|---|---:|---|
| Original Riders and Teulu | 446 | — |
| Tier 5 plain archer | 394 | — |
| Tier 5 Fire Archer | 419 | 39 gains and 14 losses |
| Tier 4 plain archers | 358 | — |
| Tier 4 Fire Archers | 386 | 38 gains and 10 losses |

The fixed lineups leave a large gap between Reedfolk and Symmachy. Other army mixes and more seeds would help separate unit strength from composition and AI performance.

## What changed a battle?

Of 11,309 decisions tested with three pairs each, **252 consistently favoured the AI and 48 consistently favoured the simpler move**. Across all 33,927 pairs, 4,215 favoured the AI, 2,167 favoured the simpler move and 27,545 kept the same winner. All pairs finished.

| Selected tactic | Decisions | Pairs gained | Pairs lost | Unanimous gains / losses |
|---|---:|---:|---:|---:|
| Pin across all factions | 4,967 | 2,069 | 757 | 159 / 13 |
| Chain Lightning jump | 365 | 189 | 57 | 16 / 1 |
| Mark followed by a pin | 98 | 32 | 9 | 5 / 1 |
| Rhino charge | 725 | 330 | 173 | 22 / 6 |
| Knight charge | 811 | 286 | 186 | 13 / 3 |
| Fire aimed at a cluster | 97 | 23 | 19 | 1 / 1 |
| Fire aimed at a single stack | 514 | 87 | 62 | 0 / 1 |
| Frost sweep | 143 | 45 | 31 | 2 / 1 |
| Stonewall | 160 | 28 | 39 | 2 / 1 |

**Stonewall needs more AI work.** It lost more pairs than it gained. Look at Open Field, Giantkin against Cruths, seed 122800, turn 41. The guard gives up a 21-damage attack to raise pillars. The attack wins all three pairs. A useful next test would compare how often a pillar actually prevents an enemy attack versus obstructing an ally.

### AI checks

The ten focused suites passed 129 checks, including the Narrow Ford case where a tree divides the target column. The full isolated suite passed 359,082 checks. Full tracing reproduced all 281 battles containing the 300 unanimous changes. Across those 12,557 turns the compact results matched, adjacent board states agreed, and each consumed mark linked back to its application.

- **Cruths** took all 828 legal fire opportunities in 3,336 shots. Every fire arrow placed three cells. Of those zones, 171 never triggered, 550 caught one stack, 102 caught two and 5 caught three. The 878 triggers include repeat burns. Among 97 sampled cluster decisions, only 58 actually burned multiple stacks in the original game. Aiming at a cluster is a weak measure of success by itself.
- **Shariw** consumed 2,292 of 2,528 marks. There were 152 marked pins, 17 of them also charges. Rhino Riders chose 996 of 1,146 available charges. A partial push can also register a collision.
- **Djinn Courts** used Chain Lightning on 368 of 657 legal turns. Every cast jumped. Storm Callers fired 219 bolts, 22 through screens. Only two screen shots differed from the simple policy in the comparison sample, too few to rate their impact.
- **Symmachy** used 882 of 1,036 legal charges. Rider Archers made 1,936 retreat steps. **Giantkin** raised 357 pillars, landed 218 secondary sweep hits on active turns and applied 647 slows including counters.
- **Comparison armies** used their existing powers. Cut Channel was rare at 16 uses in 2,403 legal opportunities. The Stone Slinger's Shatterstone was also rare at 92 in 2,725. Check target quality before increasing either priority.

### Three decisions worth replaying

- **Fire on Open Field** · Cruths against Giantkin, seed 122820, turn 23. The third arrow deals 10 to the Stone Slingers. The first 5 damage from the fire kills one slinger before the stack acts. The Stone Guard also burns later. A plain shot at the Hill Giant deals 10. Only the fire branch wins in all three pairs.
- **Fire on Narrow Ford** · Giantkin against Cruths, seed 122809, turn 22. Shooting the Frost Giant for 13 and covering another enemy looks attractive. The simpler 7 damage to the Stone Guard wins all three pairs instead. Immediate damage alone would rank these moves backwards.
- **Mark, pin and charge** · Shariw against Giantkin, Open Field, seed 122822. The Oasis Shaman marks the Frost Giant on turn 14. On turn 17 the Rhino Rider runs four hexes, pins and collides for 29 damage without a counter. The nearest attack deals 14 and takes 7 in return. The charge wins all three pairs. Giantkin still wins the original game on its own random stream.

### Method

The regular AI plays both sides. For each side and tactic in each main battle, the simulator saves the first decision where the AI and a simple policy choose different targets, end positions, powers or defence. The simple policy attacks the nearest legal enemy from the nearest legal position, otherwise approaches or defends. Passive rules still apply. It skips active powers and optional retreat.

Both branches start from the same position and random state. Immediately after that decision, each pair resumes normal AI play with a shared continuation seed. Three different seeds test sensitivity to later rolls. A gain means only the tactical branch wins for the acting side. A loss means only the simple branch wins. The original game continues independently.

A unanimous change is a candidate for a defining play. Several can occur in one game. Each decision gets one label, so a marked, pinning charge is counted under `mark_pin`. Effect counts can overlap. A comparison can change the target, position and ability together. It measures the **whole move**. To isolate the fire ability itself, compare the matched archer lineups. Small samples and repeated positions make these results exploratory.

## Troops and assumptions

The [trial data](../../data/trials/elite_troops.json) overlays a temporary copy of the game data. Each army spends 5,000 gold across five stacks. [The manifest](manifest.json) lists every stack, seed setting and input checksum. The playable rosters are unchanged.

| Faction | Rules used in the trial |
|---|---|
| Cruths | Keep Gododdin Riders and test the Fire Archer in the Teulu slot. Also try it in the Riders' slot with the Teulu retained. Only shots 3, 6, 9 and 12 can ignite ground. Waiting, movement and melee spend no arrows. Fire covers the target and two more connected cells, preferring the same column and spreading around cover. Enemies take 5 base damage on entry or turn start through the following round. |
| Symmachy | Rider Archer keeps Parting Shot. Rider Knight can choose Charge for +10% per hex walked up to +50%. Ordinary blows have no charge bonus. |
| Shariw | Scout, Scorpion Rider and Dune Stalker lead off. Scorpion melee poisons one target. The Oasis Shaman's magical shot marks a survivor for the next direct hit within two target turns. Mark and pin add 50% each. Rhino Rider's charge pushes up to two hexes, with +25% on a blocked push. |
| Djinn Courts | Sand Wraith, Dust Sprite and Wind Stalker form the early ranks. Storm Caller can arc lightning two hexes over a screen or palisade. Solid walls stop it. Djinn flies to an empty landing and can use Chain Lightning for one half-strength jump to the neighbouring enemy with the most expected effective damage. |
| Giantkin | Stonewall is provisional. Defend raises pillars on clear hexes above and below the guard until its next turn or death. The Frost Giant sweeps on attack and retaliation. Flanks take half damage, allies are safe, only the primary can answer. Each surviving victim has a separate 25% slow chance before resistance. |
| The Veined and Reedfolk | Existing troops serve as comparison armies. The separate undead lineup remains open. |

Both charges and Chain Lightning can be used on turns one and four of the same stack. All new stats, the archer's tier, damage and duration, the mark expiry, jump targeting and pillar rules are trial settings.

## Reproduce or inspect

Use Python 3.10+ and the native simulator from the same checkout. The report uses a clean build with the trial changes. Local edits to the combat rules, arena or AI can change the results. From the repository root run

```sh
cmake -S godot/native -B godot/native/build
cmake --build godot/native/build --target battle_sim --parallel 4
python3 scripts/elite_trials.py --runs 24 --seed 122800 --repeats 3 --out /tmp/elite-results
python3 scripts/elite_trials.py --replay field shariw giantkin --seed 122822 --out /tmp/elite-results
```

Choose **Open replay JSON** in the viewer for a turn-by-turn battle. Replay generation checks the trace against a run without detailed logging and checks that every turn starts on the previous turn's final board. To regenerate the checked-in sample set and tables, omit `--out` from the batch command.

| File | How to read it |
|---|---|
| [games.csv](games.csv) | Starting sides, seed, winner and rounds. Includes all Cruth comparisons. |
| [opportunities.csv](opportunities.csv) | Each active power's turns. Legal opportunities are used plus passed. Other columns explain unavailability. Quiver includes the shot interval and empty ammunition. |
| [effects.csv](effects.csv) | Main-game counts. A cluster has at least two enemies in the aimed area before impact. Frost sweeps count secondary hits on active turns. Slows include counters. Flight over a blocker uses obstructed sight as a proxy. |
| [fires.csv](fires.csv) | Each main-game fire arrow with distinct stacks reached and total triggers, including later movement. |
| [decisions.csv](decisions.csv) | Sampled decisions, individual paired outcomes and decisions with unanimous outcomes by faction and tactic. |
| [examples.csv](examples.csv) | All unanimous changes with both actions and immediate HP lost. This includes effects at the start of the next stack's turn. Targets are zero-based enemy stack indices. |
| [audit.jsonl.gz](audit.jsonl.gz) | One record per battle, including effect links to setup turns, eligibility counts and every sampled branch and continuation seed. Main winners use +1 for player and −1 for enemy. Branch results use +1 for the acting side winning and −1 for losing. Zero is unfinished. Controls run without branches. |

In the native CLI, `outcomes` records battle results and effects, `tactics` adds paired decisions and `trace` adds full boards, scores, legal power targets and events. Coordinates are axial. Stack IDs use P or E and a zero-based roster index. The viewer's follow-on turns always follow the original battle.
