# Blood Frenzy for the Vein Hunter

**Keep the automatic heal for playtesting.** Finishing a stack in a crowd gives the Hunter a choice of targets. Finishing an isolated stack can help it survive the next hit. Both outcomes use the same check, so the player never needs to choose between attacking and healing.

## Rule

Once per turn, when the Hunter destroys an enemy stack with its own attack, it may move up to three more hexes to strike another enemy for 75% damage. If it cannot reach any enemy, it automatically recovers up to 20% of its maximum HP, or **11 HP** for the 55 HP Hunter.

Check reach after the defeated stack leaves the board. Obstacles and movement restrictions count. The extra strike can draw retaliation and cannot trigger another frenzy. Passing gives no healing. Healing only restores missing HP on a surviving Hunter.

## Results

| Vein Hunter in the trial | Veined wins in 8,640 games | Win rate | Net wins vs. original |
|---|---:|---:|---:|
| Original | 3,472 | 40.19% | — |
| Extra strike only | 3,498 | 40.49% | +26 |
| Extra strike with automatic healing | 3,503 | 40.54% | +31 |

The AI took 1,239 extra strikes across 1,137 games (13.16%) with the full rule. It hit a pinned target 293 times. The Hunter recovered HP 179 times. Of those heals, 155 occurred in 147 games (1.70%) while an enemy was still alive. The other 24 came on the last kill.

Comparing the two versions with the extra strike isolates the heal. Eight losses became wins and three wins became losses. The net change was +0.058 percentage points, with an approximate 95% interval of −0.017 to +0.133 points. This small sample of changed outcomes leaves the heal's effect on win rate uncertain.

## Two examples against Cruths

Both examples use the Veined on the player side.

- **Open Field, seed 122806, round 2.** After a kill, the Hunter crossed three hexes and dealt 15 damage, killing two enemies. It took 27 damage in retaliation. Both versions with the extra strike won this game. The original lost.
- **Narrow Ford, seed 122858, round 3.** After a kill, the Hunter had no second target and healed 11 HP. It survived a 37-damage hit and retaliated for 18 before dying the next round. Without the heal, the same hit killed it immediately. Only the version with healing won.

## Method and data

Each variant faced six opponents on Open Field, Narrow Ford and Broken Ground, with both starting sides and 240 matched seeds (122800–123039). All 8,640 original outcomes matched the [round robin](../balance/games.csv). This separate trial uses temporary copies of the 5,000-gold armies. The playable roster is unchanged.

The AI can take or pass on a follow-up. It uses its usual scoring for the opening attack. The results describe these fixed armies and this AI. A changed action can affect later decisions and random rolls. The intervals use variation across seeds after averaging the matched differences within each seed.

- [Matched games](games.csv) records a Veined win as 1 in each of the three variants. Event counts in this file refer to the full rule.
- [Group totals](groups.csv) splits all three variants by opponent, map and side. `pursue` counts available follow-ups and `strikes` counts those taken. `feed` counts kills without an available strike, including at full HP. `heals` counts actual HP gains.
- [Paired comparisons](comparisons.csv) gives wins gained and lost, changes in percentage points and approximate 95% intervals.

To reproduce from the repository root, run

```sh
cmake --build godot/native/build --target battle_sim --parallel 5
python3 -B scripts/blood_frenzy_trials.py --jobs 12
```
