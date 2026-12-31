# Tier 4 and 5 review · 30 December

**Start with [the Cruth Fire Archer](../replay.html#fire_archer).** Select **Before** and **AI choice** on turn 23. The arrow kills the Skiff Bowman, but the ground stays on fire. The adjacent Marsh Hunters take 5 damage on turn 23 and another 5 on turn 31. The fire expires on turn 34. The drop-down includes an example for every unit below.

The [trial rosters](../../../data/trials/elite_troops.json) are temporary. The playable Cruths still have Gododdin Riders and the Teulu. Seven factions entered the trial. A separate undead army still needs a lineup.

## Cruths · what should set up the Riders?

- **[T4 Gododdin Riders](../replay.html#gododdin_rider)** walk seven hexes. Ride Down gives +25% against an enemy with a condition or mark. This five-stack army has no way to apply either. In 864 battles the Riders made 2,532 attacks, pinned 883 times and received **zero Ride Down bonuses**. Of those attacks, 72 hit enemies standing in the archer's fire.
- **[T5 Fire Archer](../replay.html#fire_archer)** can ignite the target hex and two connected hexes on arrows 3, 6, 9 and 12. The stack spends arrows by shooting. Waiting, movement and melee leave the count unchanged. Fire stays on the cells through the end of the following round. An enemy entering the area or starting its turn there takes 5 base damage. Entering three cells in one move triggers the zone once. Allies are safe. Leaving the fire carries no burn.
- **[Follow-up trial](../riders/README.md)** compared Ride Down with [Ride-by](../replay.html#ride_by) and [Double Engagement](../replay.html#double_engagement). Both charges have a three-turn cooldown. The table below keeps the original Ride Down rule.

| T4 | T5 | Wins / 864 | Effect of adding fire to the same archer |
|---|---|---:|---|
| 2 Riders | [1 Teulu](../replay.html#teulu) | 411 | Original army. Renown grants +2 attack per enemy stack destroyed. |
| 2 Riders | 1 plain archer | 388 | Comparison for T5 |
| 2 Riders | 1 Fire Archer | 409 | 34 gains, 13 losses, **+21** |
| 2 plain archers | 1 Teulu | 313 | Comparison for T4 |
| [2 Fire Archers](../replay.html#fire_archer_t4) | 1 Teulu | 328 | 36 gains, 21 losses, **+15** |

Keep the T5 version in the next trial. Its two-win gap to the original lineup is too small to decide the roster. Swapping tiers also changes which melee troop stays. The T5 archer created 887 fire zones and triggered 937 burns, including 223 on stacks other than the original target. The T4 archers created 1,132 zones and triggered 1,179 burns.

## The other six pairs

The [Rider Archer follow-up](../mounted-archery/README.md) compares Parting Shot with three hexes of movement split around a shot. The [Rider Knight follow-up](../ice-charge/README.md) tests Ice Charge and higher damage. The table below describes the original rules.

Charge, Heavy Charge and Chain Lightning are optional. Using one on a stack's first turn makes it available again on its fourth. Ordinary attacks remain available in between.

| Faction | Tier 4 | Tier 5 | What to review |
|---|---|---|---|
| Symmachy | [Rider Archer](../replay.html#rider_archer) can move up to two hexes after shooting. It took 2,481 such moves. | [Rider Knight](../replay.html#rider_knight) gains 10% per hex walked on Charge, up to 50%. The AI charged 872 times in 1,022 legal opportunities. | Can the archer lure a blocker aside to give the knight a five-hex run? |
| Shariw | [Oasis Shaman](../replay.html#oasis_shaman) marks a survivor for two target turns. The next direct hit spends the mark for +50%. The army used 2,391 of 2,636 marks. | [Rhino Rider](../replay.html#rhino_rider) charges, pushes up to two hexes and adds 25% on a blocked push. It charged 960 times. A partial push can still count as a collision. | The mark stacks with a pin. Compare saving it for the Rhino with spending it on the next available hit. |
| Djinn Courts | [Storm Caller](../replay.html#storm_caller) fires a single bolt from two hexes across troops or a palisade. Solid walls block it. Engaging the caster forces melee. | [Djinn](../replay.html#djinn) flies to a free landing. Chain Lightning jumps at half strength to one enemy beside the primary, selected by expected HP loss. All 389 casts jumped. | Only 19 of 238 bolts crossed a screen. Try a deliberate screened formation before changing range. |
| Giantkin | [Stone Guard](../replay.html#giant_guard) defends to raise pillars on clear hexes above and below. They block both sides until the guard's next turn or death. | [Frost Giant](../replay.html#frost_giant) sweeps on attack and retaliation. The centre takes full damage and two flanks take half each. Allies are safe. Only the centre can counter. | Stonewall gained 31 paired wins and lost 40 across 155 decisions. Count friendly shots blocked and attacks forgone before settling the design. |
| The Veined | [Blight Caller](../replay.html#vein_caller) has two once-per-battle powers. Blight deals 12 on entry or turn start over three hexes through two more rounds. Spore Burst scatters and can harm allies. | [Vein Hunter](../replay.html#vein_hunter) walks six hexes and strikes. It has no special rule for wounded prey. | The Caller has two active powers while the Hunter has none. Decide which distinct job the Hunter should have. |
| Reedfolk | [Skiff Bowman](../replay.html#reed_bow) shares Parting Shot with the Rider Archer. It took 1,669 post-shot moves. | [Channel Pilot](../replay.html#reed_pilot) spends a turn to remove one obstacle within two hexes, once per battle. Both sides can use the opening. | The AI used Cut Channel only 16 times in 2,428 legal opportunities. Inspect the routes it opens and the attacks it costs. |

## Tuning fire and ice

Fire measures **board rounds**. In the fire zone, `rounds: 1` means the rest of the placement round plus one full round. Fire Pots and Beacon Fire use two additional rounds. Ice measures **the affected stack's turns**. The Frost Giant rolls separately for each survivor, including on counters. It applied Slow 635 times. A roll on the victim's own turn lasts through its next turn.

| Ice setting | Current Frost Sweep | Meaning |
|---|---:|---|
| `slow_chance` | 25 | Percent before natural resistance and Ice Ward. A 20% resistance and 50% ward together reduce 25% to 10%. |
| `ice_turns` | 1 | Target turns with movement capped at two hexes. A slower unit gains no movement. |
| `freeze` | false by default | Optional higher-rank rule. Success prevents movement for the configured duration. The stack can still attack. No trial unit currently uses Freeze. |

Frost Sweep, Ice Bolt and an ice-enhanced push use the same roll. Ice Bolt and the Gate Guard's mastered Repel have a 40% base chance for one turn. No automatic level threshold was assigned.

## Evidence

Each lineup costs 5,000 gold. The run covered seeds 122800–122823, both starting sides and three layouts. All 6,480 battles finished. The seven main armies played 3,024 battles and four Cruth variants played 864 each. The 11,593 sampled decisions had three paired continuations each. Those comparisons change the whole move, including target and position. Only the matched fire and plain archers isolate the fire ability.

This run uses the current workspace, including local combat and layout changes. Treat the [28 December report](../README.md) as a separate experiment. See the [manifest](manifest.json), [games](games.csv), [effect counts](effects.csv), [legal opportunities](opportunities.csv), [decision comparisons](decisions.csv) and [fire zones](fires.csv). The [Cruth trace counts](cruths.csv) cover the 864 main battles. Each winner matched the batch. The columns `attacks`, `combo`, `pinned` and `on_fire` count Rider attacks excluding retaliation. The remaining combat counts track the archer. `later_turn` counts triggers logged after the setup action and `other_stack` counts triggers on another stack. Those categories overlap.

To reproduce the batch after building the simulator, run the following from the project root. The [viewer excerpts](units.js) use the layout, armies, seed and turn shown on screen. Use the second command to inspect a full battle.

```sh
python3 scripts/elite_trials.py --runs 24 --seed 122800 --repeats 3 --out /tmp/elite-review
python3 scripts/elite_trials.py --replay narrow_ford reedfolk cruths --seed 122814 --out /tmp/elite-review
```
