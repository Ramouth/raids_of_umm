# Special character skill trees

The ten playable characters use these 20 paths. [Plan a build](../reports/skill-atlas.html), read the [shared rules](skill-framework.md) or inspect the [simulation results](../reports/skill-progression.md). Training options and masteries come from [sc_classes.json](../data/sc_classes.json).

**Read each tree from left to right.** Start with the character's level-one kit. Choose one row at level 2 and follow it through level 10. Where level 6 offers two skills, take one. At level 10 learn the final skill and modify a known signature move. From then on the kit is complete.

| Character type | What the player decides | Useful improvements |
|---|---|---|
| Defender | Which hex must I hold, and who needs protection? | Guard strength, mark duration, rescue range |
| Booster | Which ally should act from a better position this turn? | Aura reach, timing, damage, movement |
| Displacer | Where do I want this stack to finish its move? | Distance, landing control, follow-up |
| Terrain changer | Which lane should stay open, and for whom? | Obstacle durability, hazard duration, sight lines |

### One decision at a time

Choose a path at level 2. Let its fixed skills arrive automatically. Each improvement level presents a pair of options. For example, a Spore Tender chooses between these trade-offs.

| Level | Skill | Option A | Option B |
|---|---|---|---|
| 3 | Blight | Damage 12 → 15 to punish crossings | Range 4 → 5 to reach a distant lane |
| 5 | Thorn Lash | Slow 1 → 2 turns to hinder a rider | Range 4 → 5 to keep the caster safe |
| 7 | Grasping Roots | Slow adjacent enemies | Cast from one hex farther away |

At level 11 improve the final unlock, then revisit the starter kit. Later levels offer the remaining upgrade on an earlier skill versus +1 Attack or Defence. The prototype stops at level 18. Try the **Character progression** section of the [atlas](../reports/skill-atlas.html).

Mastery changes below use the original action cost and charge limits unless specified. A repeatable cast uses a full action. Forced movement still crosses hazards and never triggers Opportunity Strike. Friendly Drag omits the hostile hit and conditions.

## Cruths

### Tarian · Defender

Starts with **Kindred Ward** and **Challenge**. Stand close enough to protect allies and punish enemies who ignore him.

| Branch | 2 | 4 | 6 | 8 | 10 |
|---|---|---|---|---|---|
| Hook Warden | Drag Out | Bramble Ring | Hook | Hold the Line | Long Spear |
| Shield Guardian | Shield Leap | Hurl | Hook | Hold the Line | Long Spear |

- **Hook Warden** sets brambles beside an enemy formation and drags one stack across them, opening a lane for riders. Improve the ring's damage and Hook's distance. **Level 10 · Hook** Hook also dazes for one turn.
- **Shield Guardian** swaps with a threatened ally, marks the surrounding enemies and throws the most dangerous one away. Improve mark duration and Hurl distance. **Level 10 · Shield Leap** The rescued ally gains +3 defence for one turn.

### Carnyx · Booster

Starts with **Carnyx Call** and **War Note**. Both reward keeping melee allies within earshot.

| Branch | 2 | 4 | 6 | 8 | 10 |
|---|---|---|---|---|---|
| Grove Keeper | Beacon Fire | Grasping Roots | Quick March or Call Grove | Paean | Signal Note |
| Warband Herald | Rally Blast | Thorn Lash | Quick March or Call Grove | Paean | Signal Note |

- **Grove Keeper** lights a lane, then pins an enemy inside it. Improve fire damage or root coverage. **Level 10 · Beacon Fire** Also cast a single Fire II cell each turn.
- **Warband Herald** moves the warband into striking range and slows the enemy most likely to escape. Improve Rally Blast distance or War Note's second-strike chance. **Level 10 · Thorn Lash** Flow. Shoot every turn. Slow lasts one turn.

## Tomb Courts · Symmachy

### Hypaspist · Defender

Starts with **Locked Shields** and **Shield Bash**. Protect a compact formation while moving enemies off key hexes.

| Branch | 2 | 4 | 6 | 8 | 10 |
|---|---|---|---|---|---|
| Siege Engineer | Caltrops | Raise Palisade | Pinning Stakes | Repel | Long Spear |
| Royal Guard | Hold the Line | Othismos | Pinning Stakes | Repel | Long Spear |

- **Siege Engineer** funnels enemies around a barricade and into caltrops. Improve wall length or trap damage. **Level 10 · Raise Palisade** Palisade strength increases to 90 HP.
- **Royal Guard** advances one shield at a time, stepping into the space a shield push clears. Improve Guard strength or push distance. **Level 10 · Othismos** Adjacent allies gain +1 defence for one turn after the strike.

### Auletes · Booster

Starts with **War Pipes** and **Signal Note**. A melee strike can reposition nearby allies.

| Branch | 2 | 4 | 6 | 8 | 10 |
|---|---|---|---|---|---|
| Wind Caller | Fire Pots | Desert Wind | Tailwind or Binding Thread | Rally Blast | Hold the Line |
| Procession Leader | Paean | Close Ranks | Tailwind or Binding Thread | Rally Blast | Hold the Line |

- **Wind Caller** slides enemies into fire or a Scorpion Rider's gas. Improve fire intensity or slide distance. **Level 10 · Desert Wind** Also slide an enemy one hex every turn.
- **Procession Leader** moves an ally into the attack aura, then calls for a concentrated strike. Improve Paean's damage or Close Ranks' protection. **Level 10 · Close Ranks** The moved ally gains +2 attack for one turn.

## Giantkin

### Pass Keeper · Defender

Starts with **Granite Wall**. Keep the slow giants together until the enemy commits.

| Branch | 2 | 4 | 6 | 8 | 10 |
|---|---|---|---|---|---|
| Gate Guard | Repel | Hold the Line | Scree Fall or Shield Bash | Raise Palisade | Long Spear |
| Avalanche Guard | Shatterstone | Crushing Step | Scree Fall or Shield Bash | Raise Palisade | Long Spear |

- **Gate Guard** holds a choke point and pushes attackers back out of it. Improve Granite Wall or Hold the Line. **Level 10 · Repel** 40% chance to slow after the push.
- **Avalanche Guard** breaks up a crowded approach with Shatterstone and claims the opening with Crushing Step. Improve accuracy or push distance. **Level 10 · Shatterstone** Also throw one aimed stone each turn for 7 damage.

### Ridge Breaker · Displacer

Starts with **Crushing Step**. Drive one stack away and occupy its old position.

| Branch | 2 | 4 | 6 | 8 | 10 |
|---|---|---|---|---|---|
| Wrestler | Hurl | Challenge | Repel | Drag Out | Hold the Line |
| Stone Thrower | Shatterstone | Sling Stone | Repel | Drag Out | Hold the Line |

- **Wrestler** throws a frontliner aside or pulls a friendly Mauler up to guard the breach. Improve Hurl distance or Challenge duration. **Level 10 · Hurl** Also slide an adjacent enemy one hex each turn.
- **Stone Thrower** uses splash against groups and Sling Stone to weaken the most dangerous survivor. Improve accuracy or Weaken duration. **Level 10 · Shatterstone** Increase centre damage from 7 to 12.

## The Veined

### Brood Hunter · Displacer

Starts with **Barbed Tongue**. Pick a victim, then decide where the rest of the brood should meet it.

| Branch | 2 | 4 | 6 | 8 | 10 |
|---|---|---|---|---|---|
| Trapper | Grasping Roots | Blight | Barb Snare or Sling Stone | Long Spear | Repel |
| Stalker | Drag Out | Hurl | Barb Snare or Sling Stone | Long Spear | Repel |

- **Trapper** drags prey through Blight and roots survivors in the hazard. Improve Blight damage or the area around Grasping Roots. **Level 10 · Blight** Extend Blight to four cells.
- **Stalker** isolates a target, then throws it toward waiting allies. Improve Barbed Tongue or Hurl distance. **Level 10 · Barbed Tongue** Friendly pulls reach three hexes even while engaged.

### Brood Caller · Booster

Starts with **Blood Scent**. Improve nearby attacks and decide whether the enemy or the brood should move.

| Branch | 2 | 4 | 6 | 8 | 10 |
|---|---|---|---|---|---|
| Spore Tender | Blight | Thorn Lash | Grasping Roots | Drag Out | Paean |
| Brood Shepherd | Rally Blast | Close Ranks | Grasping Roots | Drag Out | Paean |

- **Spore Tender** keeps enemies in Blight. Improve Thorn Lash duration or Blight damage. **Level 10 · Thorn Lash** Flow. Shoot every turn. Slow lasts one turn.
- **Brood Shepherd** moves the brood around a target before Paean. Improve Rally Blast distance or Close Ranks' Guard. **Level 10 · Close Ranks** Also move one friend a single hex each turn without the defence bonus.

## Reedfolk

### Willow Ferrier · Booster

Starts with **Ferry Signal**. Strike to let adjacent allies take a free step.

| Branch | 2 | 4 | 6 | 8 | 10 |
|---|---|---|---|---|---|
| Channel Guide | Cut Channel | Close Ranks | Reed Screen | Desert Wind | Long Spear |
| Ferryman | Rally Blast | Hook | Reed Screen | Desert Wind | Long Spear |

- **Channel Guide** opens a route, moves an ally through and closes the lane behind them. Improve Cut Channel range or Close Ranks' Guard. **Level 10 · Cut Channel** Allies within 2 may immediately step one hex.
- **Ferryman** brings a brawler forward with Hook or pulls a shooter out of danger. Improve Hook distance or Rally Blast movement. **Level 10 · Hook** A friendly pull also grants +2 defence for one turn.

### Marsh Warden · Terrain changer

Starts with **Reed Screen**. One barricade blocks both movement and shots, so decide whose firing lane matters.

| Branch | 2 | 4 | 6 | 8 | 10 |
|---|---|---|---|---|---|
| Fish Trapper | Pinning Stakes | Hook | Deep Mire or Call Grove | Fire Pots | Close Ranks |
| Marsh Archer | Sling Stone | Cut Channel | Deep Mire or Call Grove | Fire Pots | Close Ranks |

- **Fish Trapper** pulls a target into bad ground and pins it there. Improve Hook distance or the Slow around Pinning Stakes. **Level 10 · Pinning Stakes** Extend cast range by two hexes.
- **Marsh Archer** blocks enemy fire, then cuts a sight line for Sling Stone. Improve screen durability or Weaken duration. **Level 10 · Reed Screen** Reed Screen becomes a 60 HP wall.

## After level 10

A level 11 Hook Warden improves Long Spear. At 12 they improve Kindred Ward and at 13 they improve Challenge. At 14 they can take the other Drag Out improvement or gain one Attack. Both paths still end at level 18 with the same five unlocks they had at level 10.
