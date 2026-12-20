# Skirmish: notes

Plain notes on where the skirmish work stands, what was decided, and what waits on you.
Newest state at the top of each section. Last updated 2026-11-16.

## Where we are

| Part | State |
|---|---|
| Battle skirmish (one battle, buy an army with gold) | **Playable.** Main menu → Battle skirmish. Vs computer or hotseat. |
| Map skirmish: two sides in one game | Done, committed |
| Map skirmish: factions from data, Symmachy town | Done, committed |
| Map skirmish: turns, side-vs-side battles, winner | Done, committed |
| Map skirmish: the computer plays a side | Built, full check passed (25,753 tests), **not committed** |
| First mirrored map, Twin Fords | Built, full check passed, **not committed** |
| Map skirmish in Godot (menu, end turn, winner screen) | Built, full check passed (25,930 tests), **not committed**. Main menu → Map skirmish. |
| Towns defended by unhired troops | Built uncapped, full check passed; stalls games, needs your refinement |
| Larger map at HoMM3 distances: **Wide River** | Built, full check passed, **not committed**. Replaces Twin Fords. |
| Computer spends its money and troops properly | Built, full check passed (26,202 tests), **not committed**. Twin Fords fixed; Wide River 64 days, 25% draws |
| Hire special characters at the hall, wages, unpaid morale, revive | Rules, computer and bridge built (quick check passed). **Switched off in the data** until prices are set; no Godot screen yet |
| 7-slot armies on the map (today 5) | Built for skirmish (story maps keep 5) |
| Expensive items for levelled characters, sold at the hall | Next, after the hall |

## Where we stopped (session end, 2026-11-17)

Everything below "Done" passed the full check (`scripts/verify.sh all`, 26,897 tests, plus
captures). **Nothing since commit `362247f` is committed.**

**Done this session**
- Wide River map; computer economy (spends, takes the mines it lacks, judges fights properly);
  new computer beats the old one 58-80%.
- Champions' hall: hire, wages, unpaid morale (-10%, -25%, leaves), revive, 7-slot armies.
  Built but **switched off in the data** until prices are set.
- Battle computer sees combos (auras, follow-ups).
- Class redesign after D&D 4e (at-will + one encounter power, conditions, marks, zones,
  slide); troop traits trimmed (tiers 1-2 plain, 3-5 one trait). In the data.
- Godot draws zones, marks, conditions; two-click aiming; once-per-battle buttons.
  Screenshots: `godot/artifacts/verify/control_*.png`.
- Trap tests and new-vs-old head-to-head in the simulator.

**Stopped mid-work at session end. Not committed, not pushed.**
1. Battle computer (zones, once-per-battle powers, `free_step` for the battle screen): stopped
   before it changed any source. Nothing to undo; start it again.
2. Fog fairness (routes no longer bend around heroes hidden in the fog): stopped halfway.
   **Its half-finished edits are in the tree:** `src/adventure/AdventureSession.{h,cpp}`,
   `SideAI.{h,cpp}`, `Side.h`, `SessionSave.cpp`, and `godot/native/adventure_bridge.cpp`
   (the per-side block in `snapshot()`: `heroSeen`, `sighting->beaten`, `held`, `inSight`).
   With them in, all 26,897 engine tests and the bridge tests pass; one Godot test failed
   (`north_theme_smoke`, a zoom check that waits a fixed 0.22 s) because the machine was
   overloaded by unrelated `stockfish` processes. No zoom code changed.
   - The last fully checked state of those engine files was saved by the builder in the
     session scratchpad, `orig_adventure/` (taken 00:44, after the last full pass at 00:41).
     `adventure_bridge.cpp` has no saved copy: its block would be restored by hand.

**To commit next session:** either finish the fog fix, or restore those files from
`orig_adventure/` plus the bridge block; then `scripts/verify.sh all` on an idle machine,
then commit and push (you asked for both on 2026-11-17).

**Next, in order**
1. Check the two builders above, full check.
2. **Map balance: Symmachy wins 32 of 50, Cruths 6** since the troop traits changed (no
   characters in those games). Rebalance the troop traits first.
3. Symmachy characters: stronger numbers (keep "next to him"), then battle tests price all
   eight; then switch the hall on and raise wages until the spare gold (~27,000) is gone.
4. Expensive items for levelled characters (crystal for the best).
5. Game length: Wide River 64 days vs 3-5 week target; the tail is mine ping-pong.
6. Your playtest: Main menu → Map skirmish (Wide River) and Battle skirmish.

**Waiting on you**
- Commit the work since `362247f`.
- How troops reach the front (buy into a town without the hero / second hero / as is).
- Town-defence details you wanted to clarify (rule today: all unhired troops defend, no cap).
- Retire Twin Fords.
- My defaults to confirm: listed in `docs/special_characters.md` (durations, which encounter
  powers don't end the turn, Hold the Line substitute) and below.

Design doc for the characters: `docs/special_characters.md`.

## Wide River, the second map

- Hex radius 25, 1,951 hexes, 481 walkable (25%): four times Twin Fords' walkable ground.
- Enemy town: 54 hexes (day 6) through the centre, 64 (day 7) by either side road.
  Twin Fords was 20 and 28.
- Fair by construction: the ground is mirrored twice, so everything on the river is exactly
  as far from both starts. A check counts days, not hexes, so the side moving first never
  reaches a shared prize a day earlier.
- One gate per side on the centre route (like Jebus Cross), worth 2 weeks of a fully built
  town. A day-1 army cannot reach the enemy by any route.
- Per side: 2 sawmills, 2 quarries, 2 gold mines, obsidian vent, a neutral town; shared:
  crystal isle and two ford vents. 30 guard camps.
- Computer vs computer, after the computer was taught to spend (80 games, factions swapped,
  84-day limit):

  | | Mean length | Draws | Cruths wins | Symmachy wins |
  |---|---|---|---|---|
  | Twin Fords, before | 60 days | 56% | 9 | 26 |
  | Twin Fords, after | 35 days | 2% | 35 | 43 |
  | Wide River, before | 82 days | 88% | 6 | 4 |
  | Wide River, after | 66 days | 30% (40% on other seeds) | 42 | 14 |

  Wide River is still too long (target 3-5 weeks). Giving towns more troops made draws
  *worse* (55-75%), because a bigger unhired pool makes towns harder to take.
- **The gate is not what slows the game (measured 2026-11-16).** Copies of the map with
  smaller gates, 160 computer games each (two seed sets, factions swapped):

  | Gate guards | Mean length | Draws | First mover wins | Second mover wins | Enemy half reached |
  |---|---|---|---|---|---|
  | 100% (as built) | 68 days | 36% | 28% | 36% | day 39 |
  | 75% | 67 days | 33% | 33% | 35% | day 39 |
  | 50% | 64 days | 30% | 43% | 27% | day 38 |
  | 50%, side roads and fords too | 64 days | 31% | 42% | 27% | day 38 |
  | 25% | 64 days | 34% | 49% | 17% | day 36 |

  A smaller gate barely shortens games, and it hands the side that moves first an edge
  (49% to 17% at a quarter gate). Keep the gate as built. What holds the game back is the
  towns: the computer leaves ~94% of turns with troops unbought, worth ~2,600 power, and
  every one of them defends the town. The town-defender cap is the lever to test next.
- **Capping town defenders doesn't fix it either (measured, 160 games each).** A test
  switch in the simulator only; the game still uses no cap.

  | Town defenders | Mean length | Draws | Won games, median | Cruths / Symmachy wins |
  |---|---|---|---|---|
  | All unhired troops (today) | 68 days | 36% | 57 days | 73 / 29 |
  | One week's growth | 62 days | 20% | 54 days | 95 / 33 |
  | One week, tiers 1-3 only | 63 days | 25% | 53 days | 91 / 29 |
  | None (old rule) | 63 days | 21% | 53 days | 96 / 31 |

  A cap cuts draws but not length, and no side gains from moving first. Even with no
  defenders at all, both sides only reach the enemy half around day 39.
- **The real cause: troops cost wood and obsidian, and the computer has none.** In a traced
  game the Symmachy computer held 7,000-17,900 gold from day 15 to 24, with 60+ troops
  waiting in its town, but **0 wood from day 5 to day 28**. Its archers (tier 2) and
  rider archers (tier 4) cost 1 wood each, so even at home it could not buy them. The free
  sawmill 3-5 hexes from its town was only taken on day 29.
  (I first blamed the hero being far from home; a ride-home rule was built and measured,
  and it made games *longer*, 73-75 days. Not kept.)
- **Compared with HoMM3, our troops eat building materials.** Every faction unit from tier 2
  up costs a material besides gold: tier 2 wood, tier 3 stone, tier 4 wood + obsidian,
  tier 5 stone + 2 obsidian. In HoMM3, creatures of levels 1-5 cost gold only; only the top
  tiers cost one rare resource. Wood and ore are for buildings. With 2 wood a day per
  sawmill, a week of Symmachy archers (28) alone needs two weeks of a sawmill.
  So gold piles up (mean ~20,000-25,000 held at turn end on Wide River) while troops wait.
- **Computer taught about materials (2026-11-16, full check passed, 26,202 tests).** It now
  takes the mine of what it is short of first, searches near home for it, skips troop
  buildings it can't pay in materials, and allows for an enemy growing since last seen.
  Wide River, 160 games swapped: **73.8 → 64.4 days, draws 46% → 25%**, enemy half reached
  day 42 → 35, armies at day 21: 1,250 → 1,900 power, turns ended out of wood down ~80%.
  Cruths/Symmachy wins now about even (57/64). Twin Fords unchanged (37 days, 2% draws).
  Still: gold piles up (~27,000 held), mostly in a second town the hero never visits.
- **Rule changes tested on the improved computer (simulator only, 160 games each + mirrors).**

  | Rules | Mean length | Draws | Gold held | Power day 14 / 21 / 28 | Mirror: 1st / 2nd mover wins |
  |---|---|---|---|---|---|
  | Today | 64 days | 24% | 27,600 | 990 / 1,920 / 3,120 | 30 / 26 |
  | Town defence capped at a week | 63 days | 21% | 27,000 | 990 / 1,920 / 3,130 | 31 / 28 |
  | Tiers 1-4 gold only | 65 days | 25% | 57,800 | 1,220 / 2,350 / 2,880 | 38 / 17 |
  | Both | 64 days | 22% | 55,900 | 1,220 / 2,350 / 2,880 | 40 / 17 |

  Neither change shortens games. Gold-only troops give bigger armies early, but by day 28
  everything on offer is bought and gold doubles to ~57,000 with nothing to spend it on.
  It also seems to favour the side moving first in mirror games (soft, 40 games each).
  So the army is capped by weekly growth, not by money: **there is too much gold.**
- **Gold compared with HoMM3.** A fully built town's week of troops (with castle):
  HoMM3 Castle ~28,900 gold; ours ~14,100 (Cruths) / ~14,300 (Symmachy).
  Income: HoMM3 capitol 4,000/day = 28,000/week, so one town's troops eat one capitol;
  each gold mine (1,000/day) adds only 25%. Ours: top hall 2,000/day = 14,000/week, the
  same 1:1, but each gold mine (1,000/day) adds **50%**, and Wide River gives two per side
  plus large guard rewards (up to 3,000). So gold mines are twice as rich as in HoMM3.
  Options: gold mine 500/day; or troops cost more (×1.5-2); or give gold a sink
  (special characters' hire and wages, which are still to be built, are the natural one).
- **The hall, measured (2026-11-16, halls switched on in a test copy of the data).**
  The computer hires ~2.7 characters a game, never misses a wage, and spends ~15,000-20,000
  gold on them over a game (wages are 100/day at levels 1-2, 200 at 3-4, 300 at 5).
  That is only ~250 gold a day: **gold held stays ~27,000, so not yet a real sink.**
  It also flips the factions: Cruths win 9-17 of 80, Symmachy 35-39, because Symmachy
  characters cost 100-400 gold and Cruths 900-1,450. Games a little longer (63 → 68 days).
  7-slot armies alone: games ~3 days shorter, gold held ~4,000 lower, factions even.
- **New computer vs old computer (2026-11-17, Wide River, ~50 games per batch, new class data).**

  | Match | Today's computer wins | Older wins | Draws |
  |---|---|---|---|
  | vs this morning's computer, factions swapped | 58% | 12% | 31% |
  | same, Cruths both sides | 56% | 10% | 34% |
  | same, Symmachy both sides | 80% | 4% | 16% |
  | vs today without "takes what it's short of" | 60% | 12% | 29% |

  Today's changes really are stronger play, not just different.
- **The last 30 days.** After a side first reaches the enemy half (~day 35) the game runs ~32
  more days. What fills them: taking mines and dwellings (36%; mines change hands ~14 times a
  game, almost half straight back), marching (17%), hunting/exploring (14%), mustering (11%),
  sieges (9%), field battles (8%). Only ~6 battles a game. Typical: the two heroes pass each
  other and raid the other half, then take each other's towns at the same time; a fallen
  hero restarts at home 6 days away; a strong side dawdles on mines instead of finishing.
- **Trap tests:** bait, out-of-sight army and a fight to refuse: handled. **Lure: a real
  mistake** (it rides for an empty far town while a stronger enemy is near home). A "wary"
  rule fixed it in the test but lost head to head, so it is off for now.
- **Fairness bug found:** routes bent around enemy heroes hidden in the fog (for you and the
  computer). Being fixed: you run into what you cannot see.
- **Faction balance after the class redesign:** Symmachy 32 wins, Cruths 6, of 50 (was 18/24).
- **Also different from HoMM3:** one hero per side, and recruiting needs that hero in town.
  HoMM3 has up to 8 heroes, buys into a hero-less garrison, and ferries troops with spare
  heroes. Smaller effect than the materials, but it is the next gap.
- **Kept, needs your nod:** the computer now plans a ride home with tomorrow's building already
  paid, so it no longer turns back halfway (abandoned rides 10 of 103 → 6 of 113; armies
  ~20% stronger at day 14). Side effect: Wide River games 72-75 days instead of 65-70,
  draws up. Twin Fords unchanged (35 days). Easy to undo if you prefer.
- **Cruths beat Symmachy 3 to 1 on Wide River.** Hidden before, since nearly every game drew.
- Generator: `scripts/gen_skirmish_map.py`. Twin Fords' generator kept as
  `scripts/gen_skirmish_twin_fords.py` until that map is removed.

Map questions: centre route 54 hexes vs ~50 target; gate 2 weeks (1.5 = faster games);
two gold mines per side or one; names are placeholders.

Git: tag `skirmish-restart` marks the last commit before the skirmish restart (`cafb662`).
Commit `362247f` holds the battle skirmish and map steps 1 to 3.

## What you decided

- First deliverable: skirmish on balanced versus maps. Campaign waits.
- Opponent: computer and hotseat.
- Factions: Cruths vs Symmachy.
- Core units: 5 per faction.
- Army: 7 slots. 5 for troops, 2 that hold a special character or more troops.
- At most 2 special characters per army.
- Special characters come in **classes per faction**, about 4 each.
- **Styles** are not classes. The four styles:
  - Defender: auras that add defence.
  - Changer: changes the battlefield, places obstacles.
  - Booster: auras that add attack.
  - Displacer (your "transmuter"): pushes and pulls enemies.
  A style can be a different class in each faction.
- Hire special characters at a town building (the champions' hall). Hire price + daily wage.
- A fallen special character returns to the hall. Waiting time is the same at every level;
  the fee depends on level. They lose their gear.
- **Gold sink = the champions' hall (2026-11-16).** Hiring and wages soak up spare gold.
  (You also floated giving gold a different value; kept as a fallback.)
- **Expensive items for levelled characters (2026-11-16, your idea).** A second gold sink:
  really expensive items a special character can only use from level X. Planned as the
  step after the hall. My defaults: sold at the champions' hall; level gates at 2, 3 and 5
  (characters top out at level 5); prices from ~2,000 to ~10,000 gold, the best also
  costing crystal (gives the crystal mine a job); one item per slot. Since a fallen
  character loses its gear (your rule), an item is a risk and gold keeps draining.
  Today: 20 items in data/items.json (slots, effects, no price or level), 3 artifacts
  with prices.
- **Crystal is the special characters' resource (2026-11-16).** It was unused by both
  factions; you said bind it in or remove it, and chose to bind it: revive fees and the
  top items cost crystal (maybe high-level hires too). Same for both factions, so the
  centre crystal isle on Wide River becomes the prize. Amounts to be set from tests.
- **Unpaid wages (2026-11-16):** morale drops first 10%, then 25%, then the character leaves.
  My defaults for the details: counted in days unpaid in a row; morale = a cut to the
  character's attack and defence; a paid day restores it; a character who leaves goes back
  to the hall, keeps its level, and can be hired again at full price.

- **Towns defend themselves (2026-11-16).** You saw games end too fast because towns could
  be left empty. Rule: the troops waiting in a town's dwellings, not yet bought, fight for it.
  An empty town with troops waiting is a battle, not a walk-in. Being built now.
  Research (`reports/HoMM3 town defence ideas.md`): no other game does exactly this. Risks:
  buying everyone empties the town again; a town you neglect gets stronger; troops pile up
  week after week. Suggested fixes: cap the defenders (one week's growth, tiers 1-3); capture
  takes a day (the owner gets one turn to answer); a small militia from the fort line.
  **Built and measured (uncapped):** base trades are gone, but games now stall. On Twin Fords
  56% of computer games hit the 84-day limit (mean 60 days, was 16). The computer leaves
  troops unbought almost every turn, so a town's defence grows to 5-10x a hero's army.
  Needs a cap or similar; waiting for your choice.

**Moving first matters a lot on the small maps** (same faction both sides, old rule):
Twin Fords Cruths vs Cruths: first side wins 8%, second 92%. Fixture Symmachy vs Symmachy:
first side 78%. Your point about the starts was right.

## My defaults, not yet confirmed by you

- Revive wait: 3 days, flat.
- Revive fee: 25% of the hire price per level.
- A fallen character's gear goes to the winner of the battle.
- A side is out when it holds no town and its hero is beaten.
- A beaten hero with a town left comes back there next turn, with no troops.
- An attacker who loses or retreats loses the hero's whole army.
- Both sides start with one week's growth of their two starting units.
- A captured town keeps its own faction's buildings and troops (as in HoMM3).

## Numbers measured

**Start position is fair.** Computer vs computer, factions swapped halfway: 50% / 50% on
both maps.

**Faction balance depends on game length.**

| Test | Cruths win | Symmachy win |
|---|---|---|
| Single battles, equal gold | ~70% | ~30% |
| Twin Fords map, 80 games, ~16 days each | 30% | 70% |
| Tiny test map, 80 games, ~4 days each | 98% | 2% |

Cruths win with cheap troops early; Symmachy win once the top tiers arrive. This is as
played by the computer, not a final verdict.

**Special characters are worth little beyond their body.** In battle tests, a character's
value is almost all its hit points and attack; its abilities add little when the computer
plays them. Symmachy characters are worth close to nothing beside a large army.

**Starting armies are not equal.** By the engine's strength measure the Symmachy start is
about 20% stronger (105 against 87).

## Twin Fords, the first map

- Two home towns either side of a river: West Hold (Cruths), East Hold (Symmachy).
- Three crossings: the isle in the middle (2 days from home to home, strongest guards),
  and a ford north and south (3 days).
- Each side: free sawmill, guarded quarry, guarded gold mine, obsidian vent, a neutral town.
- One crystal mine on the isle.
- One-hex roads: a labyrinth with chokepoints.
- Neutral guards sized by test battles so both factions need the same army to beat them.
- Generator: `scripts/gen_skirmish_map.py --check`.

**Compared with HoMM3** (`reports/HoMM3 map metrics.md`):

| | HoMM3 two-player maps | Twin Fords |
|---|---|---|
| Days from start to enemy start | 4.5-7.5 | 2-3 |
| Walkable ground per player (in days of travel, squared) | 5-8 | 0.6 |
| Heavy guard between the players | yes (a gate of ~2 weeks of growth) | no |
| Nearest object from start | 0.3-0.5 days | 0.4 days |
| Decisive fight | about day 10-25 | game over by ~day 16 |

So the map is too small and too open between the players, not too empty. Suggested: radius
about 25 (4-5x the walkable ground), enemy start about 5 days away, a strong gate at the
centre. Cheapest step on today's map: one strong gate on the middle route and medium guards
on the fords, which should push first contact from day 2 to about day 7-10.

## How the computer plays

- Same actions as a human. No extra gold, no sight through fog.
- Judges a fight by three practice battles before it commits.
- Builds in an order read from the faction's buildings: income, then troop buildings by
  tier, then growth.
- When it attacks you, the game pauses and you play the defence.

- Recruits before it builds; spends everything while its army is weaker than the troops
  waiting in its towns; buys missing resources at the market.
- Goals in order: attack what it beats, defend a town, gather recruits within 2 days, push
  to the enemy town when clearly stronger, hunt the enemy hero, take undefended sites,
  clear camps it beats every time, explore toward the enemy only.
- Remembers enemy sites as last seen, like a player would. No sight through fog.

Weak spots seen:
- Never garrisons on purpose.
- Its finishing push trusts old sightings, so it can walk into a hero that has grown.
- On Wide River it spends weeks re-taking mines the other side keeps taking back.
- Defends only against an enemy it saw in the last two days.
- From week 4 it attacks on worse odds. That ends stalemates but is reckless against you.
- Does not use the market, mills, watchtowers, or hire special characters.

## Economy

Full report: `reports/Strategy game resource economies.md`.

Its four proposals, waiting for you:
1. Go from 5 resources to 4: merge wood and stone.
2. Make crystal the special-character resource (hire, revive).
3. A smoother wage curve: 100, 150, 200, 250, 300, 400, 500, 600 gold by level.
4. A lossy gold-to-crystal exchange, and maybe pay crystal to skip the revive wait.

Proposal 2 is decided: crystal is the special characters' resource (see "What you decided").

## Questions waiting for you

**Gold and troop costs (2026-11-16)**
00. ~~Too much gold: which fix?~~ Decided: the special-character hall and wages.
    Still open: gold-only troops (tiers 1-4) for simplicity? Measured: no change in pace.

**Getting troops to the front (new, 2026-11-16)**
0. Today one hero per side, and only that hero can recruit, standing in its town. Options:
   a. Buy troops into the town's garrison with no hero present (HoMM3 rule). Cheap; the
      garrison then defends the town and the hero picks them up on the way past.
   b. A second, weaker hero or a caravan that walks troops to the main hero (HoMM3 hero
      chains, HoMM5 caravans).
   c. Both. Or keep one hero and accept a slower game.

**Balance**
1. Tune the ten core units now, or play first?
2. Make character abilities stronger and their bodies weaker, or play first?

**Economy**
3. The four proposals above.

**Buildings**
4. The champions' hall can be built on day 1. Move it behind the Hillfort / Acropolis?
5. The Archers' Tower helps Symmachy more (two shooting units against one). Keep it?
6. Drill Square gives Symmachy +1 attack, like the Cruths. A defence bonus would suit them
   better but needs a small engine change.
7. Symmachy building names are proposals. "League Hall" says "league" where the unit
   text says "the Compact".

**Twin Fords**
8. Neutral towns: each side's nearer neutral town is its own faction. Swap them, or
   remove them?
9. Crystal mine: keep as a prize, change to gold, or leave the isle bare?
10. Size: the same roads fit a smaller map if games run long.
11. Guard names and town names are placeholders.

**Crew**
12. The map generator has no owner in the crew's permission table. Add
    `scripts/gen_skirmish*.py` to the story role?

## Not built yet

- Map skirmish screens in Godot: start, end turn, enemy heroes, defending a battle, winner.
- Hiring special characters, wages, revive.
- 7-slot armies on the map.
- Hazard ground in battle.
- Art for the class characters.
- Hotseat: player 2 is still drawn in enemy red; the computer's army is visible during
  deployment.
