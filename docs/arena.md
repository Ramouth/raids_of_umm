# Combat arena · first playtest

## Playtest series

Run `./scripts/run_godot.sh -- --battle-alpha` from the project root. In
**Battle skirmish**, choose the AI or hotseat, then **Playtest series**.
Select any row to inspect both armies and the tactical question. **Deploy**
takes you straight to the board. The first ten games cover all ten pairings.

The first 40 games give every pairing one fight in each band of 1,000–1,500,
4,000–6,000, 8,500–11,500 and 17,000–20,000 gold. Each pair visits Open Field,
Open Flanks, Narrow Ford and Broken Ground. The drafts mix random individual
and batch purchases. Both sides spend the exact same amount on ordinary
troops. Seeds fix the purchases and battle rolls for this version.

Battles 41–80 repeat the same rosters, board and seed with the armies
exchanged. In hotseat, Player 1 still starts on the left and takes the
other faction. **Trade armies** jumps to the partner. **Replay** keeps your
army. Deployment and commands can change how the rolls play out.

### Four useful pairs to start with

| Battles | Gold each | What to try |
|---|---:|---|
| 01 and 41 | 5,525 | Giantkin vs the Veined on Broken Ground. Compare a Frost Giant impact against a tree with pushing a stack out of reach. Count quiet rounds. |
| 02 and 42 | 8,895 | The Veined vs Reedfolk at Narrow Ford. Use Hold the Crossing before contact, then try baiting the Pilot into using it early. |
| 03 and 43 | 20,000 | Reedfolk vs Cruths on Broken Ground. Can the Riders exploit Poisoned Shot before the second tick? Try intercepting them. |
| 15 and 55 | 9,100 | Tomb Courts vs Giantkin on Open Field. Try a coordinated approach to the Liches, then rush the first giant ahead alone. |

### After each fight

The result is recorded as soon as the battle ends, including concessions.
Press **Review battle** to see casualties, damage, kills, powers and the
biggest hit. Pins count flanking attacks, combo hits count explicit damage
bonuses against a vulnerable target, and impacts count blocked pushes that
boost damage. They can overlap. A zero here can still mean a screen or
forced move decided the fight. A round without damage includes deployment
rounds ended by an immediate concession.

Rate fun, the perceived advantage, combos, pace and what decided the game.
In the notes give a round, a decisive move and one plausible reply.
**Save & next** selects the first unreviewed matchup. **Save & series**
returns to the list. Replays keep separate reviews and count once toward
progress. Drafts can be reopened after quitting. Ratings and notes are saved
when you press one of the four save buttons. **Review history** opens any
attempt, including older replays.

**Export reviews** writes one local `reviews.json` with the exact rosters,
budget, seed, board, results, tactics and notes, then reveals it in the file
manager. The folders are `user://playtests/troops-v1/ai/` and
`user://playtests/troops-v1/human/`. Progress is separate for each mode.
No reviews are uploaded. For balance comparisons, separate concessions,
auto-battle and repeated attempts. If a repeatable move overturns the AI's
result, record the missed reply. If an advantage follows one faction across
players and maps, flag the army or unit for follow-up.

## Full crews

Run `./scripts/run_godot.sh -- --battle-alpha` or choose **Battle skirmish** from the main menu. Press **Deploy full crews** to skip purchasing. The default opens The Veined against Giantkin on Open Flanks with seed 10. The 15 × 7 field starts each character on a separate flank beside a troop stack. For the original evaluation matchup, switch to Open Field. Narrow Ford, Broken Ground, seeds 1–10, AI and hotseat are also available.

The gold outline marks the acting stack in combat. Use the bottom bar or number keys to select powers. Hover for details. Instant powers fire on selection. For targeted powers, pink hexes show legal targets and a gold preview shows the terrain effect. Press Esc to step back or select Move / Attack to leave targeting. The Battle log button switches the side panel between details and recent events.

Each side gets its five balanced troop stacks and both level 4 characters on their first paths. The combined gold values vary. The [playtest assessment](arena-fun.md) used the earlier Giantkin roster. Rematch repeats the starting conditions. Decisions during deployment and combat can change the outcome. **Custom armies** opens the gold builder.

## Fixed budget trials

Run `./scripts/run_godot.sh`, choose **Battle skirmish**, set the opponent
to the computer or hotseat, then open **Arena trials**. Each trial starts at
deployment with preset armies worth 5,000 gold each and seed 1. In hotseat
each player keeps their army when swapping sides. Against the AI the human
takes the other army. **New setup** restores the custom skirmish settings.

### Cruth Venom Slingers · Poisoned Shot

Hire **Cruth Venom Slingers** for 160 gold each in Battle skirmish.
Ordinary Cruth Slingers are still available at 145. The upgrade has the
same stats and uses the same art. Each upgraded stack gets one **Poisoned
Shot** per battle. Choose it on the action bar when an enemy is in sight
and the Slingers are free to shoot. It uses one stone, deals normal shot
damage and ends the turn. You can fire ordinary shots and save the poison.

A surviving target takes 5 damage before resistance at the start of each of
its next two turns. Reapplying poison refreshes its duration. The damage
does not stack. **Ride Down** gives Gododdin Riders +25% against a poisoned
target. The opportunity ends at the second tick, before the victim acts.
Check initiative before firing.

In **Arena trials → Poisoned Shot**, start on the left with seed 1. The
Cruths and Giantkin each spend 5,000 gold. In the AI replay, the Slingers
poison the Mauler in round one and the Riders hit it in round two for a
25% bonus without a pin. Try screening the Mauler with Stone Guards, then
swap sides and try saving the shot for a different target.

#### Troop-only check after the upgrade

A paired test covered all four opponents on all three maps with randomized
1,000–20,000 gold budgets, individual and batch purchases, and both starting
sides. Across 4,800 games per version, the original roster won 2,410,
offering both Slinger types won 2,290, and offering only the upgrade in
place of the regular Slingers won 2,402. The purchase seeds were the same.
Changing the number of types changes the armies that random buying produces.

Holding the new armies and prices fixed and disabling just Poisoned Shot
reduced wins from 2,290 to 2,182. Of 2,854 games with both Venom Slingers
and Riders, 1,046 had a Ride Down hit on the stack they poisoned while that
poison was active. In a separate test of the venom preset against the four
balanced armies, the Cruths won 244 of 480 games with poison and 215 with
it disabled. Use seeds 1–20 on each map in both orientations. Splitting
the four Venom Slingers into stacks of 2, 1 and 1 yielded 238 wins with
poison and 161 without. These numbers measure AI play.

### Giantkin at 5,000 gold

| Troop | Gold each | Move | Balanced | Focused | Combo |
|---|---:|---:|---:|---:|---:|
| Hill Giant | 350 | 4 | 1 | 0 | 1 |
| Stone Slinger | 475 | 2 | 2 | 1 | 1 |
| Mauler | 750 | 4 | 1 | 1 | 1 |
| Stone Guard | 825 | 2 | 2 | 3 | 1 |
| Frost Giant | 1,300 | 2 | 1 | 1 | 2 |

On Open Field, try sending the Hill Giant and Mauler ahead. Can the Stone
Guards protect both Slingers when the riders arrive? Swap sides and
try holding the fast pair back until the riders commit.

The separate [elite trials](../data/trials/elite_troops.json) retain the
seven-giant roster, movement and prices used for those comparisons.

#### Crushing Blow

Each Frost Giant **stack** can use Crushing Blow once per battle. Choose a
melee target, then compare the highlighted striking hexes if there is more
than one. A clear line gives normal damage and pushes a survivor two hexes.
If a stack, obstacle or map edge blocks either step, add **25% of base
damage** to the hit. The target moves as far as it can. Normal retaliation
applies before the push. Use an ordinary attack to keep the target close
or save the blow for later. Special characters retain Repel.

#### Human tests for Giantkin

Use 5,000 gold, seed 1, default deployment and no characters. The replay
notes below use computer control on both sides. For each test, repeat
the opening and change one decision. Then trade armies and repeat.

| Setup, left army first | AI replay | Decision to test |
|---|---|---|
| **Broken Ground**, swap sides so the Veined start on the left | In round 3 the Frost Giants hit a Feeder for +25%. With Giantkin on the left they win in the same nine rounds without using the power. | Leave two clear hexes behind the Feeder. Does denying the impact save a stack or expose an ally? Count rounds without damage if the fight stalls. |
| **Poisoned Shot**, swap sides so Giantkin start on the left | In round 6 a Rider stack moves one hex and takes the impact bonus. | Try an ordinary hit instead. Does staying adjacent prevent another Rider attack or keep the Riders in reach of a Mauler? |
| **Custom armies**, Open Field, balanced Giantkin vs balanced Tomb Courts | In round 2 the Frost Giant pushes Levy Spearmen two hexes. Giantkin lose in round 6. | Hold the line and save the blow. Record which giant first takes concentrated fire and whether the Spearmen still screen the archers. |

Record the first changed move, damage and landing hex, the target's next
action, winner and round. If a repeatable move reverses a loss, inspect
the AI's positioning. If both players can force the same advantage after
trading armies, repeat on another seed and map before adjusting prices.

#### Calibration against the previous troop rules

The baseline is `a561b34` with Repel on Frost Giants. All comparisons use
the same armies, sides and battle seeds within each pair. The pilot covered
1,526 games with Frost Giants. Giantkin won 46.2% with Repel and 47.3%,
48.8% and 49.9% with 15%, 25% and 40% impact respectively. The 40% version
also raised the stronger batch drafts to 55.2%. We kept 25%, matching the
existing charge impact, and left the 1,300-gold price and movement alone.

| Independent AI checks without characters | Games per version | Repel wins | Crushing Blow wins |
|---|---:|---:|---:|
| Random single purchases | 2,400 | 1,073 | 1,120 |
| Random batch purchases | 2,400 | 1,358 | 1,370 |
| Fixed armies at 5,000 gold | 1,440 | 1,049 | 1,065 |

Random budgets span 1,000–20,000 gold across all four opponents, three
maps and both orientations. Of 3,008 fights with a Frost Giant, the AI used
Repel in 28 and Crushing Blow in 1,931. Giantkin won 39.1% on Open Field
and 64.2% on Broken Ground across all random drafts.

The fixed check pairs each of the three Giantkin presets with each
opponent's balanced preset on all three maps, seeds 1–20, both ways.
Giantkin won 341/360 against Cruths and 95/360 against the Tomb Courts,
up from 337 and 86. Keep these separate from the named trials, which
use different army combinations.

### Channel Pilot at 500 gold

In **The Cut** on Narrow Ford, start with seed 1. Screen one crossing and
move the Pilot to cover the other. Activate **Hold the Crossing** before
moving. It costs no action and works once per battle. The watch follows
the Pilot through the end of the next round.

An enemy walking from outside the Pilot’s reach into an adjacent hex
takes 75% of a melee strike before it can continue or attack. Each Pilot
stack can hit each enemy stack once per round. The blow draws no reply
and leaves the Pilot’s normal retaliation available. Forced movement and
free steps are safe. The Willow Ferrier can still learn **Cut Channel**.

Repeat the deployment and delay activation until the giants can reach
the Pilot. Count extra shots the bowmen get, detours and entry strikes.
Then swap sides and try breaking the screen. A watch that buys a shot
without landing a blow still helped. If a human can hold the ford but
the AI spends both rounds out of reach, check activation timing first.

The separate elite trials keep the earlier 485-gold Pilot with Cut Channel.

### The Veined hunt in packs

A Spitter’s damaging shot leaves **Scent of Blood** on a surviving enemy.
The next Vein Hunter to strike that stack spends the scent. It expires
when the Spitter dies or starts its next turn. Shooting the same prey
again refreshes the scent and ties it to the latest Spitter.

- **Predatory Rush** lets a Hunter walk up to 6 hexes to strike scented
  prey. Ordinary movement and attacks use 4. Slow, immobilization and
  other movement restrictions still apply.
- **Infestation** costs enemies next to a Grub stack 1 movement. More
  Grubs do not increase the penalty. If Grubs are still adjacent when
  the Hunter hits scented prey, the strike deals 20% extra damage.
- **Feeding Stride** adds 1 movement to Consume’s +3 attack through
  the Feeder’s next turn. Any adjacent enemy stack death qualifies,
  including a kill by an ally or Blight. Another death refreshes both
  bonuses. The historical elite trials keep the earlier troop profiles.

#### Open Field playtest

Use seed 3800012, a 3,175-gold cap, default deployment and no characters.
This is a combo demonstration. The Reedfolk spend 2,900 gold.
Keep stack order as listed. The Veined start on the left.

| The Veined | Reedfolk |
|---|---|
| 4 Vein Grubs | 4 Marsh Hunters |
| 6 Spitters | 2 Screen Weavers |
| 1 Feeder | 3 Skiff Bowmen |
| 3 Vein Hunters | 2 Channel Pilots |

In the AI replay the Hunters walk six hexes to strike the scented Pilots
in round one. In round two they walk five to finish the Marsh Hunters.
In round three Grubs are beside the Skiff Bowmen when the Hunters
strike. Look for a 20% combo bonus without a pin. As Reedfolk, try
stepping the Bowmen away before the Grubs reach them, then compare how
many shots they get. Check whether engaging the Spitters earlier
would also have saved the Marsh Hunters.

```sh
godot/native/build/battle_sim data trace \
  '[{"id":"vein_grub","count":4},{"id":"vein_spitter","count":6},{"id":"vein_feeder","count":1},{"id":"vein_hunter","count":3}]' \
  '[{"id":"reed_hunter","count":4},{"id":"reed_weaver","count":2},{"id":"reed_bow","count":3},{"id":"reed_pilot","count":2}]' \
  1 --layout field --seed 3800012 --repeats 1
```

The trace links each rush to its Spitter shot via `setup_turn`. Compare
`predatory_rush` with `infested_rush` to see how often a Grub joined in.

## Troop-only recalibration · January 2027

These figures compare the prices and AI in `b5411faa` with `b028708c`,
before Venom Slingers joined the roster.
Older preset results below use other armies, prices and character rules.
The Veined keep their hunt mechanics. Giantkin keep their movement,
damage and durability. Only skirmish prices changed for these troops.

| Army | Troop | Previous gold | Current gold |
|---|---|---:|---:|
| Symmachy | Levy Spearman | 95 | 75 |
| Symmachy | Shariw'a Scout | 140 | 100 |
| Symmachy | Rider Knight | 620 | 650 |
| Symmachy | Pharaoh Lich | 2,400 | 2,950 |
| Giantkin | Mauler | 800 | 750 |
| Giantkin | Frost Giant | 1,375 | 1,300 |
| The Veined | Blight Caller | 215 | 245 |
| The Veined | Vein Hunter | 525 | 595 |

### Random armies

The final comparison used 12,000 fights per version, with fresh seeds
after tuning. Each faction played 2,400 times per method per version.
Rates give equal weight to all four opponents. Both sides played the same
rosters with sides reversed, so treat each pair of games as one sample
when estimating uncertainty. Small differences can be noise.

| Faction | Single purchases, old → new | Batch purchases, old → new | New, both methods |
|---|---:|---:|---:|
| Cruths | 47.7% → 49.9% | 55.0% → 54.2% | 52.0% |
| Symmachy | 58.8% → 53.3% | 42.1% → 45.0% | 49.1% |
| Giantkin | 26.8% → 44.4% | 50.0% → 57.4% | 50.9% |
| Reedfolk | 50.0% → 53.8% | 46.2% → 45.5% | 49.6% |
| The Veined | 66.9% → 48.7% | 56.6% → 47.9% | 48.3% |

For each of ten faction pairs, play Open Field, Narrow Ford and Broken
Ground. Draw 25 budgets per map in each of four bands covering 1,000–4,999,
5,000–9,999, 10,000–14,999 and 15,000–20,000 gold, one draw per equal
subdivision. Battle seeds run from 6100000 to 6102999. Use default
deployment and d6 initiative. Exclude characters. Include allied troops.
Buy a uniformly random affordable type, either one unit at a time or a
uniform random quantity from one to the affordable maximum. Merge by type
and stop at seven stacks or fewer when nothing else fits. Keep budget,
layout, battle seed and purchase seeds fixed between versions. Price
changes can alter the roster and unspent balance. This measures the
whole change under two buying policies. It cannot isolate a single price.

### What the AI changed

During rounds 1–3 Giantkin melee stacks prefer staying near an armed
Stone Slinger unless enemy ranged threat exceeds twice their Slinger
support. A separate 4,800 fights used the new prices and old AI with
exactly the same Giantkin matchups and stacks. With single purchases,
Giantkin won 869 games with the old AI and 1,065 with the new one.
In 1,363 games at least two Giantkin stacks hit the same enemy in their
first melee round (through round four), up from 1,046. Batch wins changed
from 1,355 to 1,378. Against Symmachy the two methods together produced
493 wins with the old AI and 492 with the new one. The formation change
helped elsewhere.

The Veined fielded both a Spitter and a Hunter in 3,082 fights. A Hunter
used Predatory Rush in 1,735 of those games. In 280 games it also got
the Grub bonus, compared with 273 before the pass. Count games with at
least one trigger. This does not measure how often a rush decided a game.

### Two human checks

Use the order below and default deployment, then swap sides with the
same seed. Take over the losing army and change just its opening plan.

- **Open Field, seed 6101221, cap 4,434.** Left, one each of Levy Spearman,
  Desert Archer, Dune Stalker, Royal Mummy, Rider Knight and Pharaoh Lich.
  Right, one Hill Giant, one Stone Slinger, one Mauler and two Frost Giants.
  Symmachy won both ways in seven rounds. The Hill Giant and Mauler died
  in round two on the right. Try keeping them together until the Frost
  Giants threaten the same target. Record unanswered enemy shots and the
  first round in which two stacks hit the Lich. Giantkin won 29/200 on this map
  with single purchases against Symmachy, versus 90/200 with batches.
  If a coordinated human advance still fails, equalize leftover gold
  and test comparable armies with and without the Lich before repricing it.
- **Broken Ground, seed 6102300, cap 10,198.** Left, 1 Hill Giant, 8 Stone
  Slingers, 2 Maulers, 2 Stone Guards and 2 Frost Giants. Right, 5
  Polers, 13 Marsh Hunters, 5 Screen Weavers, 6 Skiff Bowmen and 10
  Channel Pilots. Giantkin won in 20 rounds and in 14 after swapping.
  The last Guard chased the Bowmen without damage in rounds 15–16.
  Try cutting off the escape route with the Guard before the Slingers
  die. Record the last round of effective shooting and any turns spent
  retracing a path. Across 4,000 Broken Ground games the mean rose from
  7.1 to 7.3 rounds, the 95th percentile stayed at 11 and the maximum
  fell from 23 to 20. This replay is an extreme case.

## Combat principles

1. **Make lore playable.** Give each army a way of fighting that follows
   from its people’s lives, numbers, equipment and terrain. Compare the
   [five arena rosters](../Factions.md) at the same price. Can players
   recognise the Giantkin by their numbers, pace and blows with the names
   hidden? Can they explain why the Reedfolk can change a route?
2. **Keep the basic turn useful.** Walking, attacking, shooting and defending
   should still make sense without setting up a power.
3. **Show the consequence before commitment.** A player should be able to see
   the target, cells, damage or condition, friendly risk and any blocker.
4. **Make area effects matter to formations.** A tight line protects a
   shooter but invites a blast. A scattered force gives a rider more openings.
   Test whether players change their spacing as threats come and go. For a
   random impact, show the odds before the throw and the actual area after it.
5. **Give the opponent a response.** Test one setup and one follow-up.
   Look for a move, formation, timing choice or attack on the source that
   interrupts it. Watch for repeated control that prevents a stack acting.
6. **Compare at equal gold from both sides.** Record seed, deployment and
   army composition. Treat outliers as questions to test with players.
7. **Build spells around combinations.** Each new spell should change a
   decision about position, timing, formation or retaliation. Name the move
   it sets up and a response available to the opponent. Keep standalone
   damage spells rare. A faction can have one signature blast if it fits.

## Combinations to try at level 4

See the [level 4 playtest assessment](arena-fun.md) for action counts and three positions to investigate.

| Faction | Setup and payoff | Opponent’s response |
|---|---|---|
| Cruths | Sound Quick March while the runners are in War Note range. Use the extra reach to flank a target the Tarian has marked. Keep attackers in horn range for the double strike chance. | Fall back beyond the aura or contest the flank. |
| Tomb Courts | Lay Caltrops with a Siege Engineer. A Wind Caller can cast Tailwind and then slide an enemy onto the spikes with Desert Wind. Use the extra movement to surround it. | Keep the important stack beyond Desert Wind’s three-hex reach. |
| Giantkin | Drop Scree Fall across an approach. When the first enemy reaches the giants, use Hurl to throw it back across the scree. It has to cross again. | Spread out and approach around the ends. |
| Veined | Place Barb Snare just short of prey, then use Barbed Tongue in the same turn. A dazed melee stack needs a target already in reach to strike. | Engage the Hunter before it shoots, or leave a screening stack in the pull path. |
| Reedfolk | Flood the approach with Deep Mire. Fight at the edge and use Ferry Signal to step allies back across the flooded hexes after the Ferrier strikes. | Use ranged pressure or take the dry route. |

### Ideas for later skill choices (not implemented)

Before adding another button, try each idea in place of a shared move on one path. For example, give the Gate Guard a temporary wall and keep Shatterstone on the Avalanche Guard.

| Faction | Proposed power | Combination | Counterplay |
|---|---|---|---|
| Cruths | **Echoing Challenge** gives a marked enemy’s challenger one extra retaliation this round. | Tarian holds a gap while the runners flank. | Send a single heavy attacker or shoot past the gap. |
| Tomb Courts | **Fold the Dunes** exchanges two allied stacks without refreshing their actions. | Send a fast scout forward, then exchange it for a mummy that has yet to act. | Screen the landing hexes or pressure the scout before the exchange. |
| Giantkin | **Stone Gate** raises a short wall until the end of the next round. It blocks walking for both sides but leaves shots clear. | Hurl a frontliner away from its escorts, then wall off the gap. | Switch to ranged attacks or use the Willow Ferrier’s Cut Channel to open the wall. |
| Veined | **Borrowed Fury** lets one stack give up defence until its next turn for a single stronger strike. | Draw the retaliation with a guard, then send in the feeders. | Keep a second stack ready to attack the exposed feeders. |
| Reedfolk | **False Crossing** makes a fragile reed double of an ally on a nearby open hex. It occupies the hex until hit or the round ends and cannot attack. | Block the last dry route beside Deep Mire. | Clear it with a cheap shot before moving the main stack. |

## Ten-level character playtest

These results predate the level 4 movement powers. All 3,600 preset fights finished. Each faction played 1,440 times across
three boards and both starting sides. The Cruth combo now includes Tarian
and ten more runners, so its result reflects both changes.

| Faction | Balanced wins | Focused wins | Combo wins | Win rate |
|---|---:|---:|---:|---:|
| Tomb Courts | 360 | 284 | 376 | 70.8% |
| Giantkin | 285 | 310 | 420 | 70.5% |
| Veined | 214 | 243 | 165 | 43.2% |
| Cruths | 220 | 232 | 122 | 39.9% |
| Reedfolk | 121 | 131 | 117 | 25.6% |

For the level 10 comparison, both sides fielded the same balanced army
plus the same character. One side took the first option at every choice,
the other took the second. Each pair played Open Field seeds 1–10 from
each side. Of 200 fights, 199 finished. One Pass Keeper fight reached
the turn limit. The second build won 18 of 20 for Auletes and 17 of 20
for Willow Ferrier. These results compare complete builds, including
later stat choices. See the [skill trees](special_characters.md).

## Earlier arena results

The recorded win counts below predate the ten-level character trees and the Giantkin price and movement changes. The current Cruth combo fields Tarian on the Hook Warden path and ten more runners.

## What to try

Play each trial both ways. Record the trial, side, turn, intended action,
forecast and outcome. Ask what the other player could have done in response.
Note the most memorable turn, the most frustrating one and one thing to try
next. The win counts below are for the first army in 40 computer fights
per trial, with seeds 1 through 20 from each starting side.

| Trial | First army vs second | Question | First wins |
|---|---|---|---:|
| Open Field | Cruths vs Giantkin | Can the riders reach the slinger? | 7 |
| Narrow Ford | Tomb Courts vs Giantkin | Can a push reopen a trapped crossing? | 12 |
| Broken Ground | Giantkin vs Veined | Does a detour around blight leave a flank open? | 39 |
| The Press | Cruths vs Tomb Courts | Can the Hook Warden pull a defender into reach of the riders? | 0 |
| Stonefall | Giantkin vs Veined | Can a single throw catch several stacks without hitting a giant? | 19 |
| The Swarm | Veined vs Cruths | Can three elite stacks keep seven cheaper stacks away? | 0 |
| The Cut | Reedfolk vs Giantkin | Can a screen and a guarded crossing buy the bowmen time? | 1 |
| The Dead Ground | Veined vs Tomb Courts | Can a Feeder use its bonus before the archers kill it? | 19 |

### Tomb Courts · hold a stack in gas

Deploy a full Tomb Courts crew. Use the Scorpion Riders’ **Venom Gas** on a
cluster within four hexes. The green cloud covers the target and its neighbours
through the next round. Crossing is safe. Anyone starting a turn inside takes
8 damage and deals half damage that turn. Poison then deals 5 damage at the
start of each of their next three turns, even after they leave. Breathing gas
again refreshes the poison. Both armies are vulnerable.

Use the Royal Mummies’ **Grave Bind** within three hexes before the victim
acts. It cannot walk for one turn, so it may breathe the gas twice. It can
still shoot or strike. Forced movement can rescue a bound stack or bring a
fleeing one back into the cloud. Each power costs a turn and works once per
battle per stack. A stack can only be rooted once in a battle.

### Mage blasts

In **Custom armies**, hire a Pharaoh Lich or Storm Callers from the Tomb Courts.
Try a guard line in front of them, then let a rider through. An adjacent enemy
prevents casting. Each stack can spend one turn per battle on its blast.

| Caster | Power | Range | Lands on aim | Impact / adjacent damage per caster |
|---|---|---|---|---|
| Blight Caller | Spore Burst | 3–5 | 40% | 22 / 12 |
| Wind Djinn | Sandburst | 3–6 | 50% | 32 / 16 |
| Storm Caller | Skybreak | 3–6 | 65% | 25 / 13 |
| Kharim (campaign) | Word of Ruin | 3–6 | 75% | 46 / 24 |
| Pharaoh Lich | Black Sun | 3–7 | 100% | 95 / 48 |

The remaining chance splits equally among the six neighbours. A blast that
lands off the board or on an obstacle is lost. The board shows each hex’s
chance of taking any damage, with allies at risk in red.

Black Sun leaves a purple cloud on the blast hexes through the end of the
following round. **Every stack** starting its turn inside takes 25 damage,
including the lich. Crossing the cloud causes no damage. Try pushing an
enemy back into the cloud before its turn.

### Stonefall · testing a throw

Six giants face seven Veined stacks. In hotseat, advance the three groups
of grubs together, then replay with gaps between them. Compare an ordinary
shot with aiming **Shatterstone** at the empty hex between the grubs.

Each Stone Slinger stack carries one brittle stone in addition to its six
ordinary shots. Once per battle, while unengaged, spend the turn to lob it
over intervening obstacles at an unobstructed hex 3–6 hexes away.

- Roll once for the whole blast. The stone lands on the aim point half the
  time. Each of the six neighbouring hexes has a 1 in 12 chance of receiving
  the impact. A landing off the board or on an obstacle wastes the throw.
- Each surviving slinger deals 7 damage at impact and 4 to each adjacent
  stack. Allies take the same damage as enemies. Each stack is hit once at most.
- The board shows each hex’s chance of taking **any** damage. If all six
  neighbours are open, the aimed hex has a 100% chance to take damage
  because even a scattered stone splashes it. Only half the throws deal
  full damage there. Hovering never changes the roll.

### What the computer actually tried

The ability logs for those eight trials show where to focus a human session.

- Stone Slingers used Shatterstone in 3 of 200 Giantkin fights, twice at
  Narrow Ford and once on Broken Ground. In Stonefall the AI never threw
  the brittle stone, so the 19 wins tell us little about its value. Ask
  players when they would give up an ordinary shot to hit several stacks.
- In this older run Giantkin never used Repel in 200 fights. See
  [Crushing Blow](#crushing-blow) for the current Frost Giant rules.
- In the earlier version of The Cut, before Hold the Crossing, the
  Reedfolk used Reed Screen once and Cut Channel zero
  times across 40 fights. In the first 20, the computer found legal
  placements for the screen but assigned no value to any placement on
  98.9% of turns when the Weaver chose another action.
- In The Press, Bachwr used Drag Out in 8 of 40 fights. Watch whether
  the rider acts before the target recovers.
- The Blight Caller used Blight in 24 of 40 Broken Ground fights and
  only 2 of 40 Swarm fights. Try placing the line one turn earlier.

Start with **The Dead Ground** for a close fight, then try **The Press** to
see if a human can make the pull work. Narrow Ford uses destructible trees
to form two crossings. The Dead Ground creates casualties during play.
Feeders gain 3 attack when an adjacent enemy stack dies. The effect lasts
through the Feeder’s next turn, and another death refreshes the duration.
No corpse tokens are placed.

## Repeat the automated screen

From the repository root, run

```sh
./scripts/build_godot_combat.sh
godot/native/build/battle_sim data arena 20 --seed 1 > build/arena.csv
```

The simulator checks every preset against the engine’s prices, slot limits
and battle roster before running. The matrix pairs each faction with the
other four, matching balanced against balanced, focused against focused
and combo against combo. It uses Open Field, Narrow Ford and Broken Ground.
The CSV reports each starting side separately from army A’s perspective.
The eight playable trials mix shapes and are a separate sample. For an
individual trial, pass the two JSON arrays from `data/arena.json` to
`battle_sim data '<first>' '<second>' 20 --swap --seed 1 --layout <id>`.
The existing `abilities` mode reports which powers the AI used.

### Five-faction matrix · 18 December 2026

All 3,600 battles finished. Each faction played 1,440 times, including
480 fights per shape. Counts are wins. Each battle contributes to both
participants’ sample sizes.

| Faction | Balanced | Focused | Combo | Overall |
|---|---:|---:|---:|---:|
| Tomb Courts | 360 | 284 | 386 | 71.5% |
| Giantkin | 285 | 310 | 423 | 70.7% |
| The Veined | 214 | 243 | 210 | 46.3% |
| Cruths | 220 | 232 | 2 | 31.5% |
| Reedfolk | 121 | 131 | 179 | 29.9% |

In this run, the Giantkin combo fielded two Frost Giants, two Stone Slingers
and a Stone Guard. Each moved two hexes per turn. That army won 423 of 480
battles. The current combo has a third Stone Slinger.
For the current version of **The Cut**, use the Channel Pilot test above.
If the giants need tuning, preserve their low numbers and slow pace.

The [combat proposal](../reports/Combat%20system%20and%20faction%20playtest%20proposal.md)
flags results outside 40–60% for investigation. The Cruth combo spends
2,175 gold on level-two Bachwr. The Tomb Courts spend 300 on a level-two
Hypaspist. Replacing Bachwr with 13 more runners, 5 slingers, 2 blades and
1 rider for exactly the same gold produced **341 wins in 480** against
the same combo opponents. This changes troop counts and deployment too.
Check when the AI uses Drag Out and whether a rider can follow up before
changing prices. The all-troop balanced and focused trials also favour
the Tomb Courts. No human judgement or final balance decision is recorded.

## Where the definitions live

- `data/units.json` declares each selectable faction with a `battle` entry.
  Its optional allies also supply troops and classes. The Tomb Courts use
  the existing `symmachy` ID with `shariw` and `tombs` allies. Giantkin,
  Cruths, Veined and Reedfolk use `giantkin`, `cruths`, `below` and `reedfolk`.
  The campaign’s Northern Warrior still belongs to `ice`. Towns retain their own
  recruitment lists. New arena troops have zero weekly growth.
- `data/abilities.json` defines Shatterstone, Desert Wind, Crushing Blow, Repel, Blight,
  Reed Screen, Hold the Crossing and Cut Channel. Consume uses
  the engine’s stack-death event and timed status rules. The arena uses
  existing unit art as temporary stand-ins.
- `data/arena.json` holds the armies, seed and trial pairings.
  `data/combat_layouts.json` holds the boards. The old Python scratchpad
  does not run these rules.
