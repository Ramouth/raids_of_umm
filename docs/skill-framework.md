# A shared skill system for Raids of Umm

**Give ranks to effects. Give mastery to characters.** Players learn what Drag II means once. A Brood Hunter can deliver it with a tongue and Tarian can deliver it with a hook. The meaningful differences come from how they set up the pull, what they can combine it with and how often they can do it.

[Open the offline skill atlas](../reports/skill-atlas.html) in a browser. It maps all 56 battle definitions (48 active, 7 aura, 1 passive) to recipes, including grants from the ten playable SCs, four retired classes, units and items. Search for a character, branch, family or ID. The rank buttons compare proposed scales. Expanding a skill shows its current description and raw effects. Regenerate with `python3 scripts/skill_atlas.py` from the repository root. The [live trees](skill-trees.md) and [battle report](../reports/skill-progression.md) cover the integrated rules. The rank tables and independent Ice simulator are design references. Live Slow still caps movement at two hexes. The ice effect is available through Gate Guard’s Repel mastery. Resistance reduces magical attacks, fire, gas, death clouds, poison and the chance to Slow on that push. Other proposed defences against control remain experimental.

## What to borrow from Heroes III

In Heroes III, [Earth Magic](https://heroes.thelazy.net/index.php/Earth_Magic) mastery affects multiple spells. A level-one [Slow](https://heroes.thelazy.net/index.php/Slow) can advance from reducing one enemy's speed by a quarter to halving it and eventually affecting the entire enemy army. [Fire Wall](https://heroes.thelazy.net/index.php/Fire_Wall) grows from two hexes to three before the next mastery improves damage. [Teleport](https://heroes.thelazy.net/index.php/Teleport) gains access to destinations across battlefield barriers.

Borrow the idea that **mastery changes a tactical decision**. Heroes III's spell level measures access. Each I–V rank selects a complete preset for that family. Here a caster occupies the board and spends a stack action. A mass Slow could cover all seven opposing stacks every turn. Give a specialist a choice between one strong target, restricted splash and frequency. Keep initiative separate from walking speed.

## One recipe, five questions

| Question | Authoring rule | Example for Drag Out |
|---|---|---|
| Who knows it? | Source ID, branch, unlock level | Tarian, Hook Warden, level 2 |
| How does it land? | Action, target, range, geometry, hit test | Pick one enemy within 6 |
| What happens in order? | Named effects with explicit ranks or fixed rules | Drag III, then Daze for one target turn |
| When can I use it? | Action cost, reuse pool, cooldown and any per-target limit | Full action, once per battle |
| What improves? | Replace a preset or modify a named parameter | Level 4 sets Drag IV |

The same definition can have several grants. Store the character's choices and stable ability IDs. Resolve upgrades against a named component. A new source never implicitly doubles an effect or grants a second charge. Preserve the existing shared army item pool. Troops and items use their authored ranks unless their own grant explicitly gives progression.

## Rank dictionary for a first playtest

| Family | I | II | III | IV | V | Meaning |
|---|---:|---:|---:|---:|---:|---|
| Drag / Push / Slide / Step | 1 | 2 | 3 | 4 | 5 | Toward / away / chosen landing / voluntary free movement, in hexes |
| Build / Trap | 1 | 2 | 3 | 4 | 5 | Maximum placed cells, subject to legal placement |
| Fire / Hazard | 5 | 10 | 15 | 20 | 25 | HP per stack per trigger |
| Slow | 5 | 4 | 3 | 2 | 1 | Maximum walk after movement modifiers |
| Guard / Attack / March / Initiative | 1 | 2 | 3 | 4 | 5 | Points in the corresponding stat, explicit sign |
| Might / Weaken | 10 | 15 | 25 | 35 | 50 | Percent damage gained / lost |
| Echo | 15 | 25 | 35 | 45 | 60 | Percent chance of a second melee strike |
| Ice | 5 / 20% | 10 / 30% | 15 / 40% | 20 / 50% | 25 / 60% | Damage / chance of Slow III for one target turn |
| Poison | 2 × 2 | 3 × 3 | 5 × 3 | 5 × 4 | 7 × 4 | Damage per tick × future target turns |
| Volley | 22/12 | 25/13 | 32/16 | 46/24 | 95/48 | Centre/adjacent damage per thrower |

The scales are lookup tables. Equal ranks across families do **not** imply equal power. Volley is a catalogue of existing payloads for encounter powers. Keep it locked to the source during the first test. Multiplying by stack size, accuracy, splash and friendly fire makes a universal +1 Volley talent dangerous.

**Rules with parameters** include Root, Daze, Mark, Swap, Follow, Intercept, Clear and Stop. Root forbids walking, with a once-per-target battle limit. Daze forces a choice between walking and attacking. Mark punishes attacks on others. Upgrade the delivery or duration of a rule only when it creates a real choice. Never invent five grades of swapping places.

**Slow deserves special treatment.** Across all 53 unit records, only 12 have base movement above 5. Slow I is a minor effect against fast riders. Reserve I–II for side effects and broad areas. Start a dedicated single-target spell at III or IV. Show the actual result in the targeting preview, e.g. “Walk 6 → 2” or “Already limited to 2”. Never increase a slow unit's walk. Repeated slows use the lowest active cap, each with its own expiry. A weaker long effect can resume when a stronger short effect ends. Root takes precedence. Binding Thread subtracts movement and initiative separately, so a four-hex walker and a seven-hex rider lose the same two points before caps.

## Preserve the shape of each effect

A rank is a convenient name for a set of values. The engine needs all of them. Resolve the rank first, apply the chosen specialization to named fields, then show the final numbers in the tooltip. Keep the underlying values even when two variants have equal total damage.

| Family | Independent parameters | A meaningful specialization |
|---|---|---|
| Poison | Tick damage, tick count, first tick, refresh rule, cleanse eligibility | Fast venom or lingering venom |
| Fire | Damage, entry and start triggers, footprint, lifetime, friendly fire | A narrow hot wall or a wider wall that blocks an escape route |
| Slow | Walk cap, target turns, radius, reapplication | One rider held for two turns or a brief group slow |
| Drag | Distance, direction, collision response, path triggers | Pull through hazards or choose a landing with Slide |
| Mark | Penalty, duration, retaliation requirement, protected allies | Stronger deterrent or wider coverage |
| Protection | Stat, strength, recipients, expiry | Defence against weapons or Resistance against hazards |

### Poison and exposure have separate clocks

In [CombatEngine.cpp](../src/combat/CombatEngine.cpp), Venom Gas affects either side at turn start. It deals 8 immediately, then applies Weaken and Poison to survivors. Poison III is the current 5 damage on each of three future normal turn starts. It follows the stack out of the cloud. The cloud's lifetime, Weaken's duration and Poison's remaining ticks are independent.

| Scenario | Exposure | Next start | +2 | +3 | +4 | HP lost |
|---|---:|---:|---:|---:|---:|---:|
| Leave immediately | 8 | 5 | 5 | 5 | — | 23 |
| Exposed twice | 8 | 5 + 8 | 5 | 5 | 5 | 36 |
| Leave immediately with 20% Resistance | 6 | 4 | 4 | 4 | — | 18 |

Resolve existing poison before a new exposure. A lethal tick ends the sequence. A fresh dose refreshes the same poison without an extra immediate tick. For future mixed strengths, keep each dose's actual expiry and apply only the strongest tick due each turn. Combining the highest damage with the longest duration would manufacture a stronger poison than either caster applied.

For example, compare **8 × 2** and **4 × 4**. Both threaten 16 damage. The first can kill before an enemy acts on its second poisoned turn. The second keeps pressure on a survivor but gives more time for a future cleanse. Test both against short battles, repeated exposure and the value of an early kill. The [atlas](../reports/skill-atlas.html) lets you change both inputs.

### Defence and Resistance

Use two defensive stats. Resolve each component separately. A physical hit delivering poison can meet high Defence and low Resistance on the same target.

| Component | Stat | Proposed treatment |
|---|---|---|
| Physical and piercing attacks | Defence | Keep existing attack comparison and bypass ratios. Guard and Defend still boost Defence. |
| Drag and Push | Defence | Preview final distance. Test a one-hex reduction for high Defence before scaling further. |
| Magical damage, fire, poison and gas | Resistance | Reduce each packet by the displayed percentage. Round to nearest HP, halves up. |
| Slow and Daze | Resistance | Test shorter multi-turn effects at high Resistance. Keep a minimum of one turn. |
| Healing and buffs | Neither | Apply as authored. |

The atlas tests 0–50% Resistance in ten-point steps on fire, poison and gas. No second roll for resistance. The same 20% turns Fire III from 15 to 12 on every trigger. Poison keeps its tick count. Keep control thresholds and splash damage types open until tested. The splash view shows raw damage so players can compare footprints independent of mitigation.

### Ice can Slow on impact

Ice deals reliable damage and rolls once per surviving target stack for **Slow III**. Success caps walking at three hexes on its next turn. Keep the cap and duration constant across ranks. A dedicated Slow spell stays reliable. Ice rewards a player who can exploit a lucky hit.

Apply Resistance to both base damage and base chance, rounding each to the nearest whole number. Ice III against 20% Resistance deals 12 damage and has a 32% chance to Slow. Roll 1–100 once, with 1–32 succeeding. No additional save. A rider with walk 6 loses three hexes on success. A Frost Giant with walk 2 loses none. Show this difference before casting.

Start with a single target. For a future ice splash, resolve the footprint first, then roll separately for each surviving stack hit, once per cast in stable battle order. Multiple shards cannot grant extra rolls. Use normal Slow expiry and never add durations together. Keep the roll separate from the damage so an unlucky caster still contributes.

The Giantkin Frost Giant already has Repel. A possible variant could add the Slow roll after its guaranteed push, without the Ice damage. Compare how often the displaced enemy can return to melee before adding this to its kit.

### Let area effects surprise the player

**Roll once for the shape.** Highlight guaranteed cells with a solid fill and possible cells with their individual odds. A single shared outcome keeps the explosion coherent. Its animation, damage preview and combat log should all refer to that outcome. Try **Show odds** and **Roll once** in the [atlas](../reports/skill-atlas.html).

**Large splashes already scatter.** Keep the current landing distribution. On open ground Sandburst lands on aim 50% of the time and otherwise drifts to one of six neighbours. The aimed stack always takes a hit, either 32 or 16 per thrower, averaging 24. A neighbouring stack has a 75% chance of being hit, including a possible direct hit. Allies share the risk. An off-board or obstructed landing wastes the shot. Preserve that probability in actual map previews. Black Sun keeps its guaranteed landing. The atlas models open terrain with one thrower and omits the later cloud.

**Fire lingers on the ground.** Fire Pots and Beacon Fire keep burning for the rest of the cast round and two more rounds. An enemy entering the wall or starting its turn there takes damage. Leaving the wall carries no burn. Ice can Slow the target, and Poison follows it. Keep spread as an optional mastery called Wildfire. **Wildfire gets one chance to spread.** Keep the original cells and all current trigger rules. At the first round boundary following placement, roll once per surviving wall.

| Outcome | Probability | Result |
|---|---:|---|
| Hold | 75% | Original footprint |
| Extend one end | 12.5% | One extra hex beyond the first endpoint |
| Extend the other end | 12.5% | One extra hex beyond the opposite endpoint |

The extra cell lasts only for that next round, inherits the wall's damage and allegiance rules and cannot spread again. A blocked, occupied, already burning or off-board extension fizzles without rerolling. Use the actual contiguous wall ends. Spread never deals immediate damage. Reveal it before actions, then use normal entry and start triggers. Treat the whole line as one zone for forced movement. A mastery could let the caster choose which end receives the full 25% chance.

A clear board gains 0.25 expected extra cells per wall for one round. This favours the shorter Fire Pots proportionally. Compare each wall separately against the no-spread baseline. Track extra triggers, kills before the next action, forced movement combos and changes in win rate. Avoid extra random damage multipliers until these effects are measured.

For implementation, enumerate weighted outcomes once for AI and preview. Consume combat RNG only on resolution and log the selected cells for FX and replay. Test fixed seeds, blocked ends, interrupted walls, board edges and repeated previews. The browser uses independent demonstration rolls and never reads a battle seed.

### Drag an ally into the fight or out of danger

Give **Opportunity Strike** to the Mauler, Stone Guard and Frost Giant for the first trial. Their short walks make positioning valuable. Tomb Mummy and Maerwen already have the passive. Keep it an explicit grant so ranged giants and cheap recruits retain different roles. Reuse the current one-hex reach and one reaction per stack per round. Retaliation has a separate allowance.

**Friendly Drag** uses the learned Drag distance, range, action cost and reuse pool. Target another friendly stack and pull it toward the caster along the usual legal path. Skip the shot, damage, Daze and hostile Defence check. Preserve caster restrictions. Stop before occupied cells and obstacles. Reject a zero-distance pull before spending an action. Show the path, final hex, zones crossed and remaining reaction before confirming. Pulling a stack grants no new action or reaction.

| Play | Resolution |
|---|---|
| Set up a brawler | Pull an allied Mauler beside an enemy. Arrival deals no damage. If the enemy subsequently walks out of reach, the Mauler strikes before it escapes. |
| Rescue a shooter | Drag an ally away from an enemy Frost Giant. Forced movement provokes no strike. Crossing hostile fire can still kill the shooter. |
| Pin with a hostile hook | Pull an enemy next to your Stone Guard. The pull itself spends no reaction. The enemy can stay and fight, risk walking away, or get rescued. |

Moving between two adjacent hexes within reach never triggers the strike. A forced pull, push, slide or swap never farms free hits. Check hazards on the displaced stack's actual route. Highlight spent reactions. Test the first exit, a second exit in the same round, a blocked rescue, a lethal fire crossing and the reset next round. Compare the three candidates separately before giving a whole faction more control.

## How it plays

| Current skills | Shared rule | What stays distinctive |
|---|---|---|
| Hook, Barbed Tongue, Drag Out | Drag I → II on shots, III → IV on Drag Out | A repeatable shot requires space. The encounter pull reaches farther and dazes. |
| Fire Pots, Beacon Fire | Fire III → IV, entry and turn start | Range 3 and length 2 versus range 4 and length 3. After damage training a pulled target starting there takes 20 + 20 before Resistance. |
| Thorn Lash, Deep Mire, Bramble Ring, Caltrops | Slow IV | Shot, stop zone, damaging arc, damaging line. The shot can gain a second turn through training. |
| Grasping Roots, Pinning Stakes, Grave Bind | Root | The first two can train adjacent Slow IV. Grave Bind stays single-target. |
| Signal Note, Ferry Signal, Rally Blast | Step | A strike opens a small adjacent move. The encounter signal moves a wider group and leaves the caster free. |
| Kindred Ward, Locked Shields, Granite Wall, Item Ward | Guard | Persistent radius and strength trade off. Item Ward spends the army's one item activation. |

An effect's duration uses target turns. Cooldown uses the caster's turns. A zone's data field counts additional rounds after the current round. Show an expiry round in the UI to remove ambiguity. Preserve one entry trigger per zone per movement, including forced movement. A walk through three cells of one wall pays once. Record start damage separately. Preview legal landing, early collision and hazard damage together.

## A tree for the proof of concept

[Explore the ten characters and all twenty branches](skill-trees.md), including upgrade choices and proposed signature masteries.

Offer four disciplines. **Maneuver** teaches Drag, Push, Slide, Step and Swap. **Control** teaches Slow, Root, Daze, Mark and Weaken. **Fieldcraft** teaches Fire, Ice, Hazard, Poison, Build, Trap, Clear and Volley. **Command** teaches stat changes, Echo and reactions. Let the active branch give access to a discipline. Each talent names the exact eligible components and any rank cap. No blanket bonus to every secondary effect on a hybrid move.

| Playable SC | Suggested focus for the first and second existing branches |
|---|---|
| Tarian | Hook Warden · Maneuver / Shield Guardian · Control |
| Carnyx | Grove Keeper · Fieldcraft / Warband Herald · Command |
| Hypaspist | Siege Engineer · Fieldcraft / Royal Guard · Maneuver |
| Auletes | Wind Caller · Fieldcraft / Procession Leader · Command |
| Pass Keeper | Gate Guard · Control / Avalanche Guard · Fieldcraft |
| Ridge Breaker | Wrestler · Maneuver / Stone Thrower · Fieldcraft |
| Brood Hunter | Trapper · Control / Stalker · Maneuver |
| Brood Caller | Spore Tender · Control / Brood Shepherd · Command |
| Willow Ferrier | Channel Guide · Maneuver / Ferryman · Maneuver |
| Marsh Warden | Fish Trapper · Control / Marsh Archer · Control |

Two branches can share a discipline. For example, Channel Guide moves friends and Ferryman pulls enemies.

### Five new skills, then mastery

**Level 10 is the last new skill.** SCs continue earning experience and improving their existing kit. Character level and effect rank are separate. Skill improvements have their own limits.

| Character level | Reward |
|---|---|
| 1 | Keep the current starter kit, including innate auras. |
| 2 | Choose a branch and learn its first skill. |
| 4 | Learn the branch follow-up. |
| 6, 8 | Learn one new skill at each milestone. |
| 10 | Learn the fifth and final new skill. Apply signature mastery to an existing skill. |
| 3, 5, 7, 9 and 11–18 | Choose an improvement. Late choices pair a remaining skill upgrade with stat training. |

Five characters choose between two level-six skills. Carnyx can take Quick March or Call Grove, Auletes Tailwind or Binding Thread, Pass Keeper Scree Fall or Shield Bash, Brood Hunter Barb Snare or Sling Stone, and Marsh Warden Deep Mire or Call Grove.

**One decision at a time.** At levels 3, 5, 7, 9 and 11 improve the skill learned one level earlier. Then revisit the starter kit. Later forks offer a previously unchosen improvement versus +1 Attack or Defence. The prototype ceiling is 18. The commander campaign cap is independent.

A character builds its own copies of the abilities before combat. Training replaces automatic level scaling for the playable classes. Retired entries use their original trees. Loading an older hall save preserves level, XP and the valid choice prefix, then prompts for new training. Old level-four extras are now level-six choices. Old stat picks must be replaced.

### Brood Caller, Spore Tender · one possible build

| Level | Example progression |
|---|---|
| 1 | Start with Blood Scent. |
| 2 | Choose Spore Tender and learn Blight. |
| 3 | Increase Blight damage from 12 to 15. |
| 4 | Learn Thorn Lash. |
| 5 | Extend Thorn Lash to two target turns with its two-turn cooldown. |
| 6 | Learn Grasping Roots. |
| 7 | Improve Grasping Roots to affect adjacent enemies with Slow. |
| 8 | Learn Drag Out. |
| 9 | Improve Drag Out from Drag III to IV. |
| 10 | Learn Paean. Flow makes Thorn Lash repeatable with one-turn Slow. Duration training converts to −1 initiative for one turn. |
| 11 | Improve Paean from Might III to IV. |
| 12 | Improve Blood Scent from Attack I to II. |

Flow still requires a normal action and an unengaged shooter. [Earlier cooldown trials](../reports/arena-effects.md) informed this choice. [Integrated results](../reports/skill-progression.md) include all tree and roster changes.

### Adjacent systems

The atlas appendix lists all 27 regular commander nodes, four story nodes, five SpellDef records and unit tags outside the ability book. Keep IDs namespaced, especially commander Caltrops and Hold the Line. Marshal uses battle-start orders and stat grants, Siegemaster uses deployment unlocks and equipment, Quartermaster uses campaign resources. Reuse typed stat changes where the timing and recipient match.

Map companion travel perks in Specials.cpp separately. Drillmaster, Legend of the Sands, Surveyor and Lowland Roads grant daily movement. Eagle Eye, Old Maps and Deep Reading grant sight. Warlord changes gold payouts. Heron's Patience is the combat Intercept reaction. Ushari and Drest already generate Guard auras. Keep unit identity tags separate from triggers such as charge, ride_down and parting_shot. A tag in the catalogue alone does not establish a working combat effect.

For the separate spell catalogue, Sandstorm can use signed Attack II and Guard II in an area. Djinn Blessing maximizes a roll. Raise Skeleton, Curse of Khepri and Oasis need summon, direct damage and healing payloads scaled by spell power. Keep that multiplier distinct from troop count. These records are outside the 56 battle definitions.
