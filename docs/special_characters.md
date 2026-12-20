# Special characters

Each arena faction recruits two characters. All ten recruitable characters have ten levels. Every level after the first grants the HP, attack, defence and damage growth shown in the character sheet. Skill choices add to that growth. Both paths share the level 1 abilities. Choose one path at level 2 and gain its next power at level 3. At level 5 the first path adds 2 defence and 6 HP, and the second adds 2 attack and 1 damage. Powers with level thresholds also improve at the levels in their descriptions.

| Faction | Character | Level 1 | First path, levels 2 → 3 | Second path, levels 2 → 3 |
|---|---|---|---|---|
| Cruths | Tarian | Kindred Ward, Challenge | Hook Warden · Drag Out → Bramble Ring | Shield Guardian · Shield Leap → Hurl |
| Cruths | Carnyx | Carnyx Call, War Note | Grove Keeper · Beacon Fire → Grasping Roots | Warband Herald · Rally Blast → Thorn Lash |
| Tomb Courts | Hypaspist | Locked Shields, Shield Bash | Siege Engineer · Caltrops → Raise Palisade | Royal Guard · Hold the Line → Othismos |
| Tomb Courts | Auletes | War Pipes, Signal Note | Wind Caller · Fire Pots → Desert Wind | Procession Leader · Paean → Close Ranks |
| Giantkin | Pass Keeper | Granite Wall | Gate Guard · Repel → Hold the Line | Avalanche Guard · Shatterstone → Crushing Step |
| Giantkin | Ridge Breaker | Crushing Step | Wrestler · Hurl → Challenge | Stone Thrower · Shatterstone → Sling Stone |
| Veined | Brood Hunter | Barbed Tongue | Trapper · Grasping Roots → Blight | Stalker · Drag Out → Hurl |
| Veined | Brood Caller | Blood Scent | Spore Tender · Blight → Thorn Lash | Brood Shepherd · Rally Blast → Close Ranks |
| Reedfolk | Willow Ferrier | Ferry Signal | Channel Guide · Cut Channel → Close Ranks | Ferryman · Rally Blast → Hook |
| Reedfolk | Marsh Warden | Reed Screen | Fish Trapper · Pinning Stakes → Hook | Marsh Archer · Sling Stone → Cut Channel |

Thorn Lash has a two-turn cooldown for both the Brood Caller and Carnyx. A shot on turn 1 becomes available again on turn 4. The target is slowed for one turn, increasing to two turns at caster level 5.

### Movement and battlefield control

Each faction pairs a fighter with a battlefield specialist. The roles can overlap. A Giantkin specialist holds the front line, while a Veined fighter sets traps. At level 4 both paths of the named character gain the same once-per-battle power.

| Faction | Fighter | Specialist | Level 4 power and use |
|---|---|---|---|
| Cruths | Tarian | Carnyx | Carnyx sounds Quick March. The caster and allies within 2 gain +2 movement on their next turn. |
| Tomb Courts | Hypaspist | Auletes | Auletes calls Tailwind. The caster and allies within 2 gain +1 movement and +2 initiative for two turns. Turn order updates next round. |
| Giantkin | Ridge Breaker | Pass Keeper | Pass Keeper drops Scree Fall. Its five-hex line deals 8 damage on entry and lasts through the next round. |
| Veined | Brood Hunter | Brood Caller | Brood Hunter sets Barb Snare. Its visible three-hex line dazes on entry. Use Barbed Tongue immediately to pull prey across it. |
| Reedfolk | Willow Ferrier | Marsh Warden | Marsh Warden floods a hex and its six neighbours with Deep Mire. Entering or starting there caps movement at 2 through the affected turn. |

Both haste powers apply immediately and leave the caster free to act. The casting turn does not count towards expiry. Haste does not override the slow cap. All three terrain powers target a hex within 4 and spare allies. Barb Snare and Deep Mire last through the next two rounds. Each marked hex ends an enemy walk, including a bonus step. An enemy can still strike from its landing hex. Forced movement crosses the terrain and triggers entry effects. A trap can catch multiple stacks and triggers on crossing its boundary, not on every hex inside.

### Later choices

At levels 6 and 10 choose the listed move or +12 HP. At level 8 choose the listed move or +2 attack. At levels 7 and 9 choose +12 HP or +2 attack. War Note rises by five percentage points per Carnyx level, from 15% to 60%.

| Character | Level 6 | Level 8 | Level 10 |
|---|---|---|---|
| Tarian | Hook | Hold the Line | Long Spear |
| Carnyx | Call Grove | Paean | Signal Note |
| Hypaspist | Pinning Stakes | Repel | Long Spear |
| Auletes | Binding Thread | Rally Blast | Hold the Line |
| Pass Keeper | Shield Bash | Raise Palisade | Long Spear |
| Ridge Breaker | Repel | Drag Out | Hold the Line |
| Brood Hunter | Sling Stone | Long Spear | Repel |
| Brood Caller | Grasping Roots | Drag Out | Paean |
| Willow Ferrier | Reed Screen | Desert Wind | Long Spear |
| Marsh Warden | Call Grove | Fire Pots | Close Ranks |

## Earlier design notes (archived)

The material below records the previous eight-class design.

## Overview

Eight classes exist: one per style for each faction, levels 1 to 5, one real choice at level 2.

- **What they are:** named fighters hired at a town's champions' hall, fighting beside the troops.
- **Army:** 7 slots, 5 for troops and 2 that hold an SC or more troops. At most 2 SCs per army.
- **Styles** say how a class plays; the class belongs to its faction:
  - Defender: auras that add defence.
  - Booster: auras that add attack or damage.
  - Changer: changes the battlefield, places obstacles.
  - Displacer: pushes and pulls enemies.

**Every tree has the same shape:**

```
Level 1   signature ability
            |
Level 2   choose:  branch A ----------- branch B
            |                              |
Level 3   stat bonus (A)              stat bonus (B)      signature may grow
Level 4   branch ability grows        branch ability grows
Level 5   stat bonus (A)              stat bonus (B)      signature may grow
```

Each class also grows every level (hit points, attack, defence, damage), listed per class.
"Grows at L3" means the ability gets stronger at that level with no new choice.

## The eight classes at a glance

| Faction | Style | Name | Title | Price | Wage/day | HP | Att | Def | Dmg | Speed | Move |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Cruths | Defender | Tarian | Shield of the Kindred | 1,150 | 100 | 60 | 8 | 8 | 9-13 | 7 | 5 |
| Cruths | Booster | Carnyx | Horn of the Warband | 1,100 | 100 | 42 | 7 | 4 | 7-10 | 8 | 5 |
| Cruths | Changer | Coedwr | Caller of the Thicket | 900 | 100 | 40 | 6 | 4 | 6-10 | 7 | 4 |
| Cruths | Displacer | Bachwr | Hook of the Warband | 1,450 | 100 | 55 | 11 | 6 | 11-16 | 8 | 5 |
| Symmachy | Defender | Hypaspist | Shield-Bearer of the Line | 200 | 100 | 85 | 7 | 12 | 8-12 | 4 | 3 |
| Symmachy | Booster | Auletes | Piper of the Phalanx | 150 | 100 | 50 | 6 | 6 | 6-9 | 5 | 3 |
| Symmachy | Changer | Tekton | Master of Works | 100 | 100 | 55 | 5 | 7 | 6-9 | 5 | 3 |
| Symmachy | Displacer | Promachos | Front-Fighter | 400 | 100 | 80 | 10 | 10 | 10-15 | 5 | 4 |

The prices come from battle tests (what each is worth in troops of the same gold). Symmachy
characters test at 100-400 gold: next to a large army they add almost nothing. See "Balance".

The two factions' characters differ in reach: Cruths auras reach **2 hexes** (a loose
warband), Symmachy auras reach only **friends standing next to him** (a tight phalanx).

---

## Skill trees after the redesign (in the data since 2026-11-17)

Level 1: a small passive (some classes) + an **at-will** (usable every turn). Level 2: choose
one **encounter power** (once per battle). Levels 3-5 grow those; the stat nodes stay.
Conditions and marks last until the end of the target's next turn unless noted.

### Cruths

**Tarian** (Defender). Stats: A +1 speed (L3), +2 def (L5); B +10 HP (L3), +10 HP +1 def (L5).

| Lv | Bramble Ring (A) | Shield Leap (B) |
|---|---|---|
| 1 | **Kindred Ward:** friends within 2 get +1 def. **Challenge:** strike and mark the target. | same |
| 2 | **Bramble Ring:** 3-hex arc within 3, 2 turns; an enemy entering takes 10 and is slowed | **Shield Leap:** swap with a friend within 3; every enemy then next to him is marked |
| 3 | Kindred Ward +2 | Kindred Ward +2 |
| 4 | Bramble Ring 15 damage | Shield Leap mark lasts 2 turns |
| 5 | Challenge mark lasts 2 turns | Challenge mark lasts 2 turns |

**Carnyx** (Booster). Stats: A +1 att (L3), +8 HP (L5); B +1 speed (L3), +8 HP (L5).

| Lv | Beacon Fire (A) | Rally Blast (B) |
|---|---|---|
| 1 | **Carnyx Call:** friends within 2 deal +10% damage. **War Note** gives allies within 3 hexes a 15% chance to strike the same enemy again if both survive the melee exchange. | same |
| 2 | War Note 20%. **Beacon Fire:** 3-hex wall of fire within 4, 2 turns; enemy entering or starting there takes 15 | War Note 20%. **Rally Blast:** does not end his turn; friends within 2 may walk 2 hexes |
| 3 | War Note 25%, Carnyx Call +15% | same |
| 4 | War Note 30%, Beacon Fire 20 damage | War Note 30%, Rally Blast 3 hexes |
| 5 | War Note 35% | same |

**Coedwr** (Changer). Stats: A +8 HP (L3, L5); B +2 dmg (L3), +2 att +1 speed (L5).

| Lv | Call Grove (A) | Grasping Roots (B) |
|---|---|---|
| 1 | **Thorn Lash:** shot, range 4, target slowed. | same |
| 2 | **Call Grove:** 3 trees in a row within 4 | **Grasping Roots:** one enemy within 4 is **immobilized** |
| 4 | 4 trees | enemies next to the held stack are also slowed |
| 5 | Thorn Lash slows for 2 turns | Thorn Lash slows for 2 turns |

**Bachwr** (Displacer). Stats: A +1 att (L3), +2 dmg (L5); B +8 HP (L3), +2 def (L5).

| Lv | Drag Out (A) | Hurl (B) |
|---|---|---|
| 1 | **Hook:** thrown hook, shot at range 5, pulls the target 1 hex. *(See open question: the drafted melee version can't be built yet.)* | same |
| 2 | **Drag Out:** an enemy within 6 is pulled 3 hexes and **dazed** | **Hurl:** slide an adjacent enemy 3 hexes where you choose |
| 4 | pull 4 | slide 4 |
| 5 | Hook pulls 2 | Hook pulls 2 |

### Symmachy

**Hypaspist** (Defender). Stats: A +10 HP (L3), +2 def (L5); B +2 dmg (L3), +2 att +2 dmg (L5).

| Lv | Caltrops (A) | Hold the Line (B) |
|---|---|---|
| 1 | **Locked Shields:** friends next to him +2 def. **Shield Bash:** strike, mark the target, push it 1. | same |
| 2 | **Caltrops:** 3-hex line within 2, 3 turns; enemy entering takes 10 and is slowed | **Hold the Line:** does not end his turn; marks every enemy next to him; friends next to him +2 def until his next turn *(substitute for the drafted version)* |
| 3 | Locked Shields +3 | Locked Shields +3 |
| 4 | Caltrops 15 | Hold the Line +3 def |
| 5 | Shield Bash mark lasts 2 turns | Shield Bash mark lasts 2 turns |

**Auletes** (Booster). Stats: A +8 HP (L3), +2 def (L5); B +1 speed (L3), +8 HP (L5).

| Lv | Fire Pots (A) | Paean (B) |
|---|---|---|
| 1 | **War Pipes:** friends next to him +1 attack. **Signal Note:** strike; every friend next to him may step 1 hex. | same |
| 2 | **Fire Pots:** 2 burning hexes within 3, 2 turns, 15 damage | **Paean:** does not end his turn; friends within 2 deal +25% damage until their next turn ends |
| 3 | War Pipes +2 | War Pipes +2 |
| 4 | Fire Pots 20 | Paean +35% |
| 5 | Signal Note steps 2 | Signal Note steps 2 |

**Tekton** (Changer). Stats: A +8 HP (L3), +2 def (L5); B +10 HP (L3), +2 att +2 dmg (L5).

| Lv | Raise Palisade (A) | Pinning Stakes (B) |
|---|---|---|
| 1 | **Sling Stone:** shot, range 4, target **weakened** (half damage). | same |
| 2 | **Raise Palisade:** 3-hex barricade within 3 | **Pinning Stakes:** one enemy within 3 is **immobilized** |
| 4 | 4 hexes | enemies next to the held stack are also slowed |
| 5 | Sling Stone weakens for 2 turns | Sling Stone weakens for 2 turns |

**Promachos** (Displacer). Stats: A +1 att (L3), +2 dmg (L5); B +10 HP (L3), +2 def (L5).

| Lv | Long Spear (A) | Close Ranks (B) |
|---|---|---|
| 1 | **Othismos:** strike, push 1 and step into its place. | same |
| 2 | **Long Spear:** an enemy within 2 is pushed 3 hexes and **dazed** | **Close Ranks:** does not end his turn; slide a friend within 4 up to 3 hexes, +2 def for 1 turn |
| 4 | push 4 | +3 def |
| 5 | Othismos pushes 2 | Othismos pushes 2 |

### Worth in gold of troops, before → after the redesign

| Class | Level 1 | Level 5, A | Level 5, B |
|---|---|---|---|
| Tarian | 1,272 → 1,255 | 1,405 → 1,537 | 1,500 → 1,625 |
| Carnyx | 1,120 → 1,170 | 1,385 → 1,425 | 1,425 → 1,410 |
| Coedwr | 1,010 → 1,180 | 1,170 → 1,400 | 1,343 → 1,410 |
| Bachwr | 1,425 → 1,365 | 1,682 → 1,848 | 1,655 → 1,762 |
| Hypaspist | 410 → 410 | 600 → 670 | 687 → 817 |
| Auletes | 153 → 153 | 853 → **450** | 890 → **630** |
| Tekton | 147 → 263 | 433 → 640 | 583 → 657 |
| Promachos | 517 → 583 | 937 → 1,080 | 970 → 1,000 |

Most classes gained, mostly at level 5. Symmachy is still far below the Cruths, and Auletes
fell (it lost its big always-on attack aura). The computer rarely uses the zone and hold
powers: Bramble Ring 3.5% of battles, Pinning Stakes 14%, Grasping Roots 15%, Caltrops 17%.

---

## Old trees (before the redesign, kept for reference)

### Cruths (old)

### Tarian, Shield of the Kindred (Defender)

Protects the friends near him. He runs with the warband, so fighters who stay apart are still covered.
Growth per level: +6 HP, +1 attack, +1 defence, +1 damage.

| Level | Far Shield branch | Baleful Paint branch |
|---|---|---|
| 1 | **Kindred Ward:** every friend within 2 hexes has +2 defence, always. | (same) |
| 2 | **Far Shield:** pick a friend within 4 hexes: +3 defence for 2 turns. Rests 2 turns. | **Baleful Paint:** every enemy within 2 hexes has -2 attack, always. |
| 3 | +1 speed. Kindred Ward +3. | +10 HP. Kindred Ward +3. |
| 4 | Far Shield +4 defence. | Baleful Paint -3 attack. |
| 5 | +2 defence. Kindred Ward +4. | +10 HP, +1 defence. Kindred Ward +4. |

### Carnyx, Horn of the Warband (Booster)

Makes the friends near him hit harder. He blows the boar-headed war horn.
Growth per level: +5 HP, +1 attack, +1 damage.

| Level | Blood Call branch | Fleet Call branch |
|---|---|---|
| 1 | **Carnyx Call:** every friend within 2 hexes deals +20% damage, always. | (same) |
| 2 | **Blood Call:** pick a friend within 4 hexes: +4 attack for 2 turns. Rests 2 turns. | **Fleet Call:** every friend within 2 hexes has +2 speed and walks 1 hex further for 1 turn; does not end his turn. Rests 3 turns. |
| 3 | +1 attack. Carnyx Call +25%. | +1 speed. Carnyx Call +25%. |
| 4 | Blood Call +5 attack. | Fleet Call walks 2 hexes further. |
| 5 | +8 HP. Carnyx Call +30%. | +8 HP. Carnyx Call +30%. |

### Coedwr, Caller of the Thicket (Changer)

Changes the field: the wood grows where the enemy wants to stand, or shoot.
Growth per level: +5 HP, +1 attack, +1 damage.

| Level | Grove branch | Pathbreaker branch |
|---|---|---|
| 1 | **Call Thicket:** pick an empty hex within 4: 2 trees grow (that hex and the one below). Trees block movement and shots, 60 HP each. Rests 2 turns. | (same) |
| 2 | **Call Grove:** 3 trees in a row within 4 hexes. Rests 4 turns. | **Break Path:** remove a tree, barricade or stakes within 3 hexes, rests 1 turn. **Breach:** every enemy next to him has -2 defence, always. +2 attack. |
| 3 | +8 HP. | +2 damage. |
| 4 | Call Grove makes 4 trees. | Breach -3 defence. |
| 5 | +8 HP. | +2 attack, +1 speed. |

### Bachwr, Hook of the Warband (Displacer)

Moves enemies out of their place. The warband is waiting where it lands.
Growth per level: +6 HP, +1 attack, +2 damage.

| Level | Hamstringer branch | Flinger branch |
|---|---|---|
| 1 | **Drag Out:** pick an enemy within 6 hexes: pulled 2 hexes toward him, -3 defence for 2 turns. No damage. Not while an enemy stands next to him. Rests 1 turn. | (same) |
| 2 | **Hamstring:** pick an enemy within 3 hexes: -2 speed, walks 2 hexes less for 2 turns. Rests 2 turns. | **Fling:** an enemy next to him is thrown 2 hexes straight back. No damage. Rests 1 turn. |
| 3 | +1 attack. | +8 HP. |
| 4 | Hamstring: walks 3 hexes less. | Fling throws 3 hexes. |
| 5 | +2 damage. Drag Out pulls 3 hexes. | +2 defence. Drag Out pulls 3 hexes. |

### Symmachy (old)

### Hypaspist, Shield-Bearer of the Line (Defender)

He stands in the phalanx, and the men at his shoulders do not break.
Growth per level: +8 HP, +1 defence, +1 damage.

| Level | Wall branch | Sentinel branch |
|---|---|---|
| 1 | **Locked Shields:** every friend next to him has +3 defence, always. | (same) |
| 2 | **Brace the Line:** every friend next to him has another +2 defence for 2 turns. Rests 3 turns. | **Opportunity Strike:** once a round he strikes an enemy that walks away from him; it does not strike back. +2 attack. |
| 3 | +10 HP. Locked Shields +4. | +2 damage. Locked Shields +4. |
| 4 | Brace the Line +3. | (no growth) |
| 5 | +2 defence. Locked Shields +5. | +2 attack, +2 damage. Locked Shields +5. |

### Auletes, Piper of the Phalanx (Booster)

He pipes the line into step.
Growth per level: +6 HP, +1 defence, +1 damage.

| Level | Paean branch | Cadence branch |
|---|---|---|
| 1 | **War Pipes:** every friend next to him has +3 attack, always. | (same) |
| 2 | **Paean:** every friend next to him deals +15% damage for 2 turns; does not end his turn. Rests 3 turns. | **Cadence:** every friend next to him has +2 speed, always. |
| 3 | +8 HP. War Pipes +4. | +1 speed. War Pipes +4. |
| 4 | Paean +25%. | Cadence +3 speed. |
| 5 | +2 defence. War Pipes +5. | +8 HP. War Pipes +5. |

### Tekton, Master of Works (Changer)

The camp goes up wherever the line stops.
Growth per level: +6 HP, +1 defence, +1 damage.

| Level | Staker branch | Sapper branch |
|---|---|---|
| 1 | **Raise Palisade:** pick an empty hex within 2: a 2-hex barricade. Blocks movement and shots, 40 HP. Rests 3 turns. | (same) |
| 2 | **Plant Stakes:** one empty hex within 3: blocks movement, shots pass over, 20 HP. Rests 1 turn. | **Pull Down:** remove a tree, barricade or stakes within 2, rests 1 turn. **Undermine:** an enemy within 2 hexes has -3 defence for 2 turns; does not end his turn. Rests 2 turns. +2 defence. |
| 3 | +8 HP. | +10 HP. |
| 4 | (no growth) | Undermine -4 defence. |
| 5 | +2 defence. | +2 attack, +2 damage. |

### Promachos, Front-Fighter (Displacer)

He leads the shield-push.
Growth per level: +8 HP, +1 attack, +1 defence, +1 damage.

| Level | Long Spear branch | Close Ranks branch |
|---|---|---|
| 1 | **Othismos:** an enemy next to him is driven 2 hexes straight back. No damage. Rests 1 turn. | (same) |
| 2 | **Long Spear:** an enemy within 2 hexes is driven 2 hexes back. No damage. Rests 2 turns. | **Close Ranks:** a friend within 4 hexes is pulled 2 hexes toward him, +2 defence for 2 turns; does not end his turn. Rests 2 turns. |
| 3 | +1 attack. | +10 HP. |
| 4 | Long Spear drives 3 hexes. | Close Ranks pulls 3 hexes. |
| 5 | +2 damage. Othismos drives 3 hexes. | +2 defence. Othismos drives 3 hexes. |

---

## Combos the design intends, and whether the computer sees them

The battle computer (`src/combat/CombatAI.{h,cpp}`) plays **one stack at a time, one turn
ahead**. It scores each ability by what its effect does right now (threat changed, a shooter
freed, an enemy shut out), in the same currency as an attack. It does not plan for two units
together, so a combo that needs a second unit to act on the first one's setup is mostly invisible.

| Combo | What it needs | Does the computer see it? |
|---|---|---|
| Bachwr **Drag Out** into the warband | Pull an enemy (-3 defence) next to friends, who then strike it | **Partly.** It values "dragged into our reach" and the -3 defence, but no friend plans to be waiting where the enemy lands. |
| Drag Out + **Hamstring** | Pull the enemy out, then it can't walk back | **No.** Each is scored alone. |
| Coedwr / Tekton **walls + shooters** | Block the melee lane so archers shoot freely | **Yes.** Obstacles are scored by "enemy melee shut out from our shooters", for the side that shoots more. |
| **Pathbreaker / Sapper** opening a wall for a charge | Remove an obstacle so the warband gets through | **Yes**, removing an obstacle is scored by "our melee let through". |
| Phalanx **auras** (Locked Shields, War Pipes, Cadence) | Friends stand *next to* the character | **Half.** The character walks to where its aura covers most friends, but friends never walk to stand beside the character. A Symmachy aura that covers only adjacent friends therefore rarely covers much. |
| Promachos **Close Ranks** | Pull a friend into the line next to the auras | **Partly.** It values bringing a melee stack within reach, not into the aura. |
| Fling / Long Spear **off a shooter** | Push a melee enemy off our archers | **Yes.** "Frees one of our shooters" is scored. |
| Carnyx **Fleet Call** + a charge | Speed friends, then they charge this turn | **Partly.** It is free (does not end the turn), so used first; its value is a small speed bonus, not the charge it enables. |

**Update 2026-11-16, fix 1 built (full check passed, 26,536 tests).** The battle computer now
sees: friends stepping into an ally's aura, a pull or debuff worth the strikes friends then
land, Hamstring worth the reach it denies, Fleet Call worth the charges it enables. Uses per
battle: Drag Out ~3x, Hamstring 1.7x, Far Shield 1.4x. Battles without characters are
unchanged, bit for bit.

But **worth in gold barely moved** (within ±50-140 noise), except Tarian level 1 (+130) and
Hypaspist level 1 (+90):

| Class | Level 1 | Level 5, branch A | Level 5, branch B |
|---|---|---|---|
| Tarian | 1,140 → 1,272 | 1,440 → 1,405 | 1,610 → 1,500 |
| Carnyx | 1,090 → 1,120 | 1,410 → 1,385 | 1,440 → 1,425 |
| Coedwr | 1,010 → 1,010 | 1,170 → 1,170 | 1,378 → 1,343 |
| Bachwr | 1,425 → 1,425 | 1,682 → 1,682 | 1,640 → 1,655 |
| Hypaspist | 317 → 410 | 567 → 600 | 760 → 687 |
| Auletes | 170 → 153 | 813 → 853 | 933 → 890 |
| Tekton | 147 → 147 | 433 → 433 | 567 → 583 |
| Promachos | 517 → 517 | 897 → 937 | 940 → 970 |

So better play is not the missing piece: **the abilities themselves are too weak**, Symmachy's
most of all. That is what the redesign (below) is for. Fleet Call is still fired whenever it is
ready; the computer has no notion of saving a power for the right moment yet, which matters
once encounter powers are once per battle.

The table above was written before fix 1; read it as "before". Two fixes, either or both:
1. **Teach the battle computer formations:** friends get value for standing in an ally's aura,
   and a setup (pull, debuff, wall) counts the follow-up strikes friends can make on it.
2. **Make the abilities forgiving:** wider aura reach for Symmachy (2 hexes, or "in a line"),
   pulls that also stun or pin, so the combo pays even when played alone.

### Decided 2026-11-16: do both

**Fix 1 (being built):** the battle computer learns formations (friends step into an ally's
aura), counts follow-ups (a pull or debuff is worth the strikes friends can land on it), values
a hamstring by the reach it denies, and values Fleet Call by the charges it enables.
Measured per class before and after: worth in gold of troops, at level 1 and 5.

**Fix 2 (next, after fix 1 is measured), my proposals; strike any you don't want:**

| Ability | Today | Proposal | Why |
|---|---|---|---|
| Symmachy auras (Locked Shields, War Pipes, Cadence, Brace the Line, Paean) | friends next to him | friends within 2 hexes | Next-to-him covers 1-2 stacks; the Cruths' 2-hex auras cover 3-5 |
| Drag Out (Bachwr) | pull 2, -3 defence, no damage | also: the dragged enemy cannot strike back until its next turn | Pays the moment anyone hits it, no planning needed |
| Fling, Othismos, Long Spear | push, no damage | push + half a normal strike | A push that only moves is wasted when nothing follows up |
| Close Ranks (Promachos) | pull a friend 2, +2 defence | unchanged; pays once auras reach 2 hexes | |
| Hamstring, Fleet Call, Breach, Undermine | | unchanged | They already pay alone |

After fix 2, battle tests re-price every class (worth in gold of troops), so prices follow.

### Design rule (2026-11-16): an aura carrier is never only an aura

Your words: "The aura casters must never become purely aura casters. That becomes boring. They
should also be able to add an aura like a 'wall of flame': enemy enters it and gets burned."

- **Every class has an active ability from level 1**, beside its aura. No branch choice may
  leave a character with nothing to do on its turn. Today two branches break this:
  Tarian's Baleful Paint and Auletes' Cadence (both passive).
- **New battle effect, ground zones:** a character marks hexes for a few turns; an enemy that
  enters or starts its turn there is hurt (or slowed). The battle computer avoids them and
  places them where enemies must walk. Godot draws them on the field.

Proposed zone abilities, one per aura class (names and numbers are drafts):

| Class | Zone | Effect (draft) |
|---|---|---|
| Tarian (Cruths defender) | **Bramble Ring:** 3 hexes in an arc within 3 | Enemy entering stops there and takes 10 damage; 2 turns. A ward you hide behind. |
| Carnyx (Cruths booster) | **Beacon Fire:** a wall of flame, 3 hexes in a line within 4 | Enemy entering or starting there burns for 15 damage; 2 turns. Your example. |
| Hypaspist (Symmachy defender) | **Caltrops:** 3 hexes in a row in front of him | Enemy entering loses 2 speed for 2 turns and takes 8 damage; 3 turns. The line's moat. |
| Auletes (Symmachy booster) | **Fire Pots:** 2 hexes within 3 | Enemy entering or starting there burns for 15 damage; 2 turns. |

The changers (Coedwr, Tekton) already place things, and the displacers already act every
turn, so they keep their trees. Numbers grow with level like the other abilities.

*(The zone table above and the fix 2 table are superseded by the redesign below, if you agree.)*

## Redesign proposal: control, after D&D 4th edition (2026-11-16, draft)

Your direction: take inspiration from D&D 4e, "not stack all the things together, but lend from
the ideas of control." What we borrow, and what we leave:

**Borrowed**
1. **Roles.** Our styles already match 4e's: Defender = Defender (holds enemies' attention),
   Booster = Leader (makes allies act better), Changer = Controller (shapes the field),
   Displacer = forced movement, the controller's other half.
2. **Every turn there is something to do.** Each character has an **at-will**: a normal attack
   with a small control *rider*. The aura becomes a small passive, never the whole character.
3. **One big moment per battle.** An **encounter power**: once per battle, no cooldown counting.
   The level-2 choice picks which one. (Today's "rests N turns" goes away for these.)
4. **A short list of conditions** instead of piles of +N. Each lasts until the end of the
   target's next turn, so nothing needs tracking for long:

   | Condition | Effect |
   |---|---|
   | Slowed | walks at most 2 hexes |
   | Immobilized | cannot walk (can still strike and shoot). **The big one** (see below) |
   | Dazed | walks or strikes, not both |
   | Weakened | deals half damage |
   | Marked | -2 attack against anyone but the marker; if it strikes someone else, the marker strikes it at once |

   **Approved 2026-11-16**, with one rule from you: "immobilized should be a very, very big one."
   So immobilized is rare and costly:
   - Only from an **encounter power** (once per battle), never from an at-will or a zone that
     lingers. One class per faction has it: the changer (Coedwr, Tekton).
   - It hits **one stack**, and that stack cannot be immobilized again in the same battle.
   - The other zones that had it now **slow** instead (Bramble Ring).

5. **Zones and walls.** Hexes that hurt or hinder enemies entering or starting there, for 2-3 turns.
6. **Forced movement: push, pull, slide.** A slide moves the enemy where *you* choose. Forced
   movement into a zone sets the zone off: the 4e combo, and the reason displacers matter.

**Left out:** daily powers, healing surges, saving throws, opportunity attacks on every move,
action points. Too much to track beside a whole army.

**Each character carries three things at most:** a small passive, an at-will, one encounter
power (chosen at level 2). Levels 3-5 grow them; no new pieces.

| Class | Passive (small) | At-will: attack + rider | Encounter, branch A | Encounter, branch B |
|---|---|---|---|---|
| **Tarian** (Cruths defender) | Kindred Ward: friends within 2 hexes +1 defence | **Challenge:** strike and **mark** the target | **Bramble Ring:** 3-hex zone; enemies entering are **slowed** and take damage | **Shield Leap:** jump up to 3 hexes to a friend, swap places, and mark every enemy next to it |
| **Carnyx** (Cruths booster) | Carnyx Call grants +10% damage within 2 hexes. War Note grants a 15–35% chance of a second melee strike within 3 hexes. | Ordinary attack | **Beacon Fire:** wall of flame, 3 hexes; enemies entering or starting there burn | **Rally Blast:** every friend within 2 hexes may walk 2 hexes at once |
| **Coedwr** (Cruths changer) | none (his at-will is the control) | **Thorn Lash:** shoot (range 4) and the target is **slowed** | **Call Grove:** a wall of trees, 3-4 hexes, blocks movement and shots | **Grasping Roots:** roots seize one enemy stack within 4 hexes: **immobilized** |
| **Bachwr** (Cruths displacer) | none | **Hook:** strike, then **pull** the target 1 hex | **Drag Out:** pull an enemy up to 6 hexes away 3 hexes toward him; it is **dazed** | **Hurl:** **slide** an enemy next to him 3 hexes (into a zone, next to the warband) |
| **Hypaspist** (Symmachy defender) | Locked Shields: friends next to him +2 defence | **Shield Bash:** strike, **mark** the target and push it 1 | **Caltrops:** 3 hexes in front; enemies entering are **slowed** and take damage | **Hold the Line:** until his next turn, friends next to him cannot be moved and enemies stepping next to him stop there |
| **Auletes** (Symmachy booster) | War Pipes: friends next to him +1 attack | **Signal Note:** strike; on a hit every friend next to him may step 1 hex | **Fire Pots:** 2 burning hexes within 3 | **Paean:** every friend within 2 hexes deals +25% damage this round |
| **Tekton** (Symmachy changer) | none | **Sling Stone:** shoot (range 4) and the target is **weakened** | **Raise Palisade:** a 3-hex barricade within 3 | **Pinning Stakes:** stakes driven round one enemy stack within 3 hexes: **immobilized** |
| **Promachos** (Symmachy displacer) | none | **Othismos:** strike, **push** the target 1 hex and step into its place | **Long Spear:** push an enemy up to 2 hexes away 3 hexes; it is **dazed** | **Close Ranks:** **slide** a friend within 4 hexes up to 3 hexes into the line; it gets +2 defence |

**Combos this sets up, two characters or a character and troops:**
- Bachwr Hurl / Promachos Long Spear **into** Beacon Fire, Fire Pots, Caltrops or Bramble Ring.
- Tarian or Hypaspist **mark** a big stack; it either attacks the defender or gets punished.
- Coedwr Thorn Lash **slows** a charger so it never reaches your shooters; Tekton **weakens** it.
- Position Carnyx within three hexes of where the raiders will strike. Auletes can use Signal Note to move the phalanx into place.

What it needs in the engine: marks, the five conditions, zones (enter / start-of-turn triggers),
slide, once-per-battle powers, attacks with riders. Then the battle computer scores them (it
already scores push, pull and status by effect, and fix 1 adds follow-ups), and Godot draws
zones, marks and conditions.

## Troops stay simple (2026-11-16)

Your words: "the battle units should be very straight forward. The complexity comes from SCs".
A troop = its numbers + its kind (melee, shooter, mounted) + at most one simple trait.

Today: the Cruths carry 7 traits over 5 units (Lone Wolf, Renown, Great Renown, Strike and
Return), Symmachy none. Proposal:
- Woad Runner keeps Strike and Return; Teulu keeps Renown; Painted Blade and Gododdin Rider
  lose their second trait.
- Lone Wolf becomes one Cruths faction rule for all their troops.
- ~~Open: a matching Symmachy rule, or Symmachy plain?~~ Your answer: "No need for 100% plain.
  Especially the later ones." So, both factions alike, **tiers 1-2 plain, tiers 3-5 one trait**,
  no faction-wide rules (proposal, strike what you don't want):

  | Tier | Cruths | Symmachy |
  |---|---|---|
  | 1 | Woad Runner: plain (loses Lone Wolf, Strike and Return) | Levy Spearman: plain |
  | 2 | Cruth Slinger: plain shooter | Desert Archer: plain shooter |
  | 3 | Painted Blade: **Lone Wolf** (+25% damage with no friend next to it) | Armoured Warrior: **Shield Wall** (+2 defence with a friend next to it) |
  | 4 | Gododdin Rider: **Ride Down** (+25% damage against a stack carrying a condition). Chosen 2026-11-16; Strike and Return was "a bad design" | Rider Archer: **Parting Shot** (may step 2 hexes after shooting) |
  | 5 | Teulu: **Renown** (+2 attack for each stack it destroys) | Rider Knight: **Charge** (+5% damage per hex walked before striking, at most +25%) |

  The two factions mirror each other: Cruths reward fighting alone and hit-and-run, Symmachy
  reward the line and the charge. Ride Down makes the riders the finishers of what the
  characters set up. Shield Wall, Parting Shot, Charge and Ride Down are new engine traits.

## Hiring, wages and death (rules)

Decided:
- Hire at the champions' hall for a price + a daily wage.
- **Unpaid wages:** morale drops first 10%, then 25%, then the character leaves.
- A fallen character returns to the hall: the same waiting time at every level, a revive fee by
  level. It loses its gear.
- **Crystal is the special characters' resource:** revive fees and the top items cost crystal.
- **Expensive items for levelled characters:** a second gold sink, sold at the hall.

My defaults (not yet confirmed):
- Unpaid is counted in days in a row; morale = a cut to attack and defence; a paid day restores it.
- A character who leaves keeps its level and can be hired again at full price.
- Revive: wait 3 days, fee 25% of the hire price per level (plus crystal, amounts from tests).
- Items: level gates 2, 3 and 5; ~2,000-10,000 gold, the best also crystal; one per slot.

State: the hall rules are being built now. Items come after.

## Balance

- **Bodies, not abilities:** in battle tests a character's worth is almost all its hit points and
  attack. Abilities add little as the computer plays them (see Combos).
- **Prices are lopsided:** Cruths 900-1,450 gold, Symmachy 100-400, all on the same 100/day wage.
  A Symmachy character costs a week of wages more than its price.
- **Wage is flat:** every class pays 100 a day at level 1. The proposed curve by level: 100, 150,
  200, 250, 300 (to level 5).

## Open questions

1. Battle computer formations (fix 1 above) or more forgiving abilities (fix 2), or both?
2. Symmachy auras: keep "next to him" (phalanx flavour) or widen to 2 hexes?
3. Should abilities count for more and bodies for less (lower HP, stronger abilities)?
4. Wage by class (a stronger class costs more a day) or by level only?
5. Four classes per faction today (one per style). More later, or a second class per style?
