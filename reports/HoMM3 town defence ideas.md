# Town defence ideas: HoMM3, its successors and mods

Research date: 2026-11-16. Raw notes: `research_notes/HoMM3 town defence ideas/notes.md`.
Forum extracts used: `research_notes/Heroes Community forum/`.

Tags: **[SHIPPED]** a mechanic in a released game. **[DEV]** a designer's statement.
**[PLAYER]** player opinion. **[THIN]** weak evidence (one source, a search summary, or an
unread page).

## The problem in one paragraph

In our game an empty town falls to any hero who walks in. Computer-vs-computer games turned
into base trades, sometimes by day 4. The designer's new rule: a town's unhired troops (the
creatures waiting in its dwellings) defend it. This report looks at what other games did and
whether that rule holds up.

## 1. HoMM3 as shipped

- **Walk-in capture.** HoMM3 has no town guard. An empty town is taken by any hero. Players
  accept this. The HotA online rules even define an "encounter" as a battle and say "Castle or
  mine capture without a fight is not considered an encounter." Nothing bans taking empty towns.
  [SHIPPED rules] [1]
- **Walls need a Fort.** Siege combat needs at least a Fort. Without one, the fight is on an
  open field. The moat holds attackers at least one round. A defending hero cannot flee or
  surrender. [SHIPPED] [2]
- **Arrow towers scale with buildings.** Keep: 10-20 + (2-4) x N. Turrets: 6-12 + (2-4) x N/2.
  N is the number of structures built (dwelling upgrades, hall upgrades, Citadel and Castle do
  not count). A full Castle town: keep 44-88, turrets 22-44. Towers ignore the target's defence.
  [SHIPPED] [3]
- **Unbought creatures stay.** "In towns the growth is cumulative, which means that the
  creatures not hired will remain in the dwellings." They do not fight. The new owner can buy
  them. [SHIPPED] [4]
- **Neutral towns already defend with their pool.** Unowned towns start with a random small
  garrison (levels 1-4 only; about 30% start empty). Each week they may gain troops "from the
  town's recruit pool": 80% chance with a Fort or better, 40% without. Player-owned towns never
  get this. This is the closest shipped precedent to our rule. [SHIPPED] [5]
- **Losing every town** gives a player 7 days to take one back. [SHIPPED] [5]
- **Town Portal is the real defence.** Basic Town Portal goes to the nearest allied town;
  Advanced or Expert Earth Magic picks any town. [SHIPPED] [6] Players call Expert Earth +
  Town Portal the answer to "garrison problems", and one calls it "a crutch": one hero answers
  every threat. [PLAYER] [7]

### What players do and say (Heroes Community)

- They leave their **worst troops** at home (tier 1, slow units, shooters). A garrison is not
  meant to beat a main hero, only to make the attack cost more while the towers shoot. Against
  the AI, "garrison is unnecessary". [PLAYER] [7]
- **Hero chains make towns worthless to hold.** One player let his towns fall, "knowing that
  he can get back in one week with a hero chain"; "the game was going no where". [PLAYER] [8]
- **Raiding vs turtling.** If empty towns are easy to take or burn, players either turtle or
  raid; posters disliked both. Ideas: one building destroyed per turn of occupation; strong
  defence in one "capital" only. [PLAYER] [9]
- **Militia when unguarded.** "Another addition to castle defense could be militia if your
  castle is attacked unguarded." (2003). Same thread: each fort level should give more (Fort =
  wall and gate with HP, +25% for troops behind walls; Citadel = one tower and a moat; Castle =
  three towers, +100%). Never shipped. [PLAYER] [10]
- A garrison big enough to stop a high-level hero "is often not worth it"; retaking the town is
  easier. [PLAYER] [THIN, search summary] [11]

## 2. HotA and VCMI

- I found **no HotA or VCMI change** that adds a town guard, changes walk-in capture, or bans
  town grabbing. The HotA rules treat empty-town capture as normal play [1]. [THIN: I could not
  read the full HotA changelog.]
- Competitive play solves defence with map design (templates with guarded zones and few roads)
  and with heroes, not with town rules. [THIN, inference from [1]]

## 3. What later games did

- **Heroes IV.** Armies without a hero cannot capture towns [SHIPPED] [THIN: user review] [12].
  Castles with shooters on towers felt "almost completely impregnable" to some players; others
  answered with spells that knock shooters off towers. [PLAYER] [13]
- **Heroes VI.** Each town and fort controls a zone. Taking the town flips every mine and
  dwelling in it. Losing a town costs the whole zone. [SHIPPED] [THIN, guide summary] [14]
- **Heroes VII.** Cities have a **local guard** of basic and elite creatures. The Defence skill
  "Town Protector" (as governor) raises the basic guard to 60 and the elite guard by 20.
  [SHIPPED] [15] I did not find the base size. [THIN]
- **Heroes Olden Era** (early access). Fortifications I gives walls. One of its upgrade options:
  "When the city is attacked, a stack of tier-1 creatures joins the defender's side."
  Fortifications II adds two towers and +50% growth; III adds a tower and +100% growth.
  [SHIPPED, early access, may change] [16] No reception data found.
- **Songs of Conquest.** A wielder can leave troops in a settlement, but outside the largest
  settlements the slots are too few "to effectively defend against an enemy wielder" [17].
  Guard Towers give **free garrison troops** and ballistae. Patch 0.75.4 doubled the troops;
  0.95/0.97 then "Fixed guard towers giving too much garrison". A walled town with no stored
  wielder defends with the strongest wielder inside the walls (0.94). [SHIPPED] [18]
  Players: towers are "pretty useless" alone, a "force multiplier" with a wielder; one warns
  that strong towers would make towns "nearly impossible to take" and suggests a "home turf"
  bonus or stopping building pillage instead. [PLAYER] [19]
  SoC does **not** use unrecruited troops as defenders, as far as I found. [THIN]
- **Disciples II.** Each capital has a very strong guardian; only the capital can build. Other
  cities are weak. [SHIPPED] [20]
- **Age of Wonders.** The designer of AoW4 wrote: in AoW3 cities "were not defended by default"
  so players kept armies near them; in Planetfall garrisons were added to every city and base,
  but they added many units to battles and "couldn't stop" surprise attacks that overwhelmed the
  garrison in one turn. AoW4's answer is a **siege timer**: a city with at least one wall must
  be besieged; Fortification Health drops 10 per turn (more with siege units or projects); the
  defender sees the timer, can recruit a quick militia, rally help and move units in and out;
  the besieged city loses 50% income and cannot build. [DEV] [21]
  Planetfall's garrison was renamed Colony Militia: units that spawn only in battles at the
  colony or its bases, upgradable. [DEV] [THIN, search summary] [22]
- **Endless Legend.** Cities have militia (from techs and districts) and Fortification points
  (capital 150, others 100) that a siege wears down over turns. Players in 2014-15: "cities are
  falling way too quick", "Militia are paper", but 10-15 militia "would make conquest nearly
  impossible"; and "the AI doesn't recognize threats". No developer reply. [PLAYER] [23]
- **Civilization V.** A city defends itself: 200 HP and a strength from population, hills,
  garrison and walls; it always fights at full strength and has a ranged strike. Capture needs
  its HP at zero, then a melee unit enters. [SHIPPED] [THIN, fan numbers] [24]
- **Fallen Enchantress / Sorcerer King** forums have threads titled "Proposal for town siege
  delays (to address the roaming marauder problem)" and "Capital Guardians for
  Anti-Steamrolling Measure". The pages refused access; titles only. [THIN] [25]
- **Not found:** Hero's Hour, King's Bounty, Warlock, Heroes V specifics, VCMI options.

## 4. Table of approaches

| Game / source | Mechanic | Stops empty-town grabs? | Pitfalls | Reception |
|---|---|---|---|---|
| HoMM3 shipped [2][3] | Walls from Fort; towers scale with buildings; nothing if no troops | No | Lone hero takes any empty town | Accepted as normal play [1] |
| HoMM3 neutral towns [5] | Random garrison + weekly reinforcements from the recruit pool | Yes, for neutrals | Random; owned towns lose it | No data |
| HoMM3 Town Portal [6][7] | Main hero jumps home | Partly (retake fast) | One hero does all defence; "a crutch" | Loved and resented [7] |
| HC proposal: militia [10] | Militia appears if the town is attacked unguarded | Yes | Size not specified | Idea only |
| HC proposal: fort levels [10] | Each fort level adds wall HP, towers, % bonus | Only with troops | Fort upgrades must be worth their cost | Idea only |
| HC proposal: capital / grace [9] | Only one strong town; or one turn before razing | Capital only | Other towns stay cheap | Idea only |
| Heroes IV [12][13] | Only hero-led armies capture | Partly | Castles with tower shooters too strong | Mixed [13] |
| Heroes VI [14] | Town owns a zone; capture flips mines | No (raises stakes) | Raises the cost of a grab | No data found |
| Heroes VII [15] | Built-in local guard, boosted by a skill | Yes | Base size unknown to me | No data found |
| Olden Era [16] | Fort upgrade: tier-1 stack joins defence | Yes, if built | Costs an upgrade choice | Too new |
| Songs of Conquest [17][18][19] | Garrison slots + free troops from Guard Towers | Weakly | Too weak, then too strong, patched both ways | "Useless alone", "force multiplier" |
| Disciples II [20] | Huge guardian in the capital only | Capital only | Other towns easy | Famous, accepted |
| AoW3 / Planetfall [21][22] | None / auto colony militia | No / partly | Militia bloats battles, still lost in one turn | Designer replaced it [21] |
| AoW4 [21] | Siege timer from Fortification Health; defender gets turns to respond | Yes (with a wall) | Slows every capture | Designers chose it over garrisons |
| Endless Legend [23] | Militia + fortification worn down over turns | Yes | Militia weak late; more militia = no conquest | "Cities fall too quick" |
| Civ V [24] | City has its own HP and strength | Yes | Needs siege units; long sieges | Standard in Civ |

## 5. Analysis

### What actually stops the grab

Three families work:

1. **Free defenders that do not depend on the owner** (HoMM3 neutral reinforcements, Heroes
   VII local guard, Planetfall militia, Endless Legend militia, Olden Era tier-1 stack). They
   stop a lone scout. The risk is size: too small and they are "paper" [23]; too big and towns
   become "nearly impossible to take" [19][23]. Designers tune them up and down (SoC patched
   its Guard Towers both ways [18]).
2. **Time to respond** (AoW4 sieges, Endless Legend fortification, the HC "one turn of grace"
   idea). These stop the instant base trade without a big army in the town. They slow every
   capture, which lengthens the game.
3. **Heavier stakes or limits** (Heroes IV hero-only capture, Heroes VI zones, Disciples
   capital). These change what a grab is worth but do not stop it.

None of the HoMM-line games simply makes towns safe. The common pattern is: a cheap thief is
stopped, a real army still wins.

### Our rule: "unhired troops defend"

**Does anyone do it?** Only HoMM3's neutral towns, which gain weekly troops from their recruit
pool [5]. I found no game where a player-owned town is defended by its unbought creatures.
Songs of Conquest and Olden Era give free troops from a building instead [16][18]. [THIN: I
may have missed a mod.]

**What is good about it.** It needs no new unit or building. It is easy to explain. It scales
with the dwellings the owner built. Fresh towns early in a week are guarded, so the day-4 base
trade stops whenever a town still has its first-week growth.

**Pitfalls.**

1. **Normal play empties the town.** Good play is to buy everything on day 1 of the week.
   Then the town is empty again, and the base trade returns. The rule protects the owner who
   did not buy. HoMM players already leave only their worst troops home [7]; this rule pays
   them to leave even more.
2. **Less investment, more defence.** A town whose owner never buys holds a stockpile that
   costs nothing. That rewards turtling and is a free garrison with no gold spent.
3. **The week-7 fortress.** Growth stacks [4]. An unvisited town with six weeks of growth is
   larger than most armies. Endless Legend players warned that big militia make conquest
   "nearly impossible" [23]; SoC had to cut Guard Tower troops [18].
4. **No windfall for the winner.** Defenders who die are gone. The attacker gains a town but
   not its troops. That is fine against snowballing, but it means late attacks on neglected
   towns feel like a loss even when won.
5. **Comebacks vs stalemate.** A losing side keeps strong towns while its army is away, which
   helps comebacks. It also allows the "let it grow, then defend" stall the hero-chain player
   used [8].
6. **AI.** The AI must count unhired troops when it judges whether a town is safe or worth
   attacking. If the AI always buys everything, its own towns get no benefit. If it never buys,
   it turtles. A defend-or-buy choice is new AI logic.

### Refinements we could add

1. **Cap the defence at one week of growth, and only tiers 1-3.** The defenders are at most
   the current week's growth of the lowest three dwellings (top tiers never defend). This
   stops a lone scout, kills the week-7 fortress, and keeps the reason to buy top tiers. It
   matches HoMM3 neutrals (levels 1-4 only) [5] and Olden Era's tier-1 stack [16].
2. **A militia floor that buying does not remove.** Each town always fields a small guard, for
   example half a week of its tier-1 growth, plus the unhired troops up to the cap. Buying no
   longer strips the town bare, so the base trade stays fixed even in the computer's hands.
   The Fort line can raise the floor and add towers whose damage grows with buildings, as in
   HoMM3 [3] and the Heroes Community fort-level idea [10].
3. **Capture takes a day.** A hero who walks into an undefended (or beaten) town starts an
   occupation; the town changes owner at the start of his next turn if he is still there. The
   owner gets one turn to answer, like AoW4's siege timer [21] and the HC grace idea [9]. This
   alone ends instant base trades and gives the AI a clear signal: "my town is under
   occupation, go home."

Recommended set for the skirmish: (1) plus (3). They are simple, the AI can read them, and
neither makes a town impossible to take. Add (2) if the computer still trades bases.

## Sources

1. HotA online gaming rules. https://h3hota.com/en/rules
2. Siege (HoMM3 wiki). https://heroes.thelazy.net/index.php/Siege
3. Arrow tower (HoMM3 wiki). https://heroes.thelazy.net/index.php/Arrow_tower
4. Dwelling (HoMM3 wiki). https://heroes.thelazy.net/index.php/Dwelling
5. Town (HoMM3 wiki). https://heroes.thelazy.net/index.php/Town
6. Town Portal (HoMM3 wiki, via search summary). https://heroes.shoutwiki.com/wiki/Town_Portal
7. Heroes Community, "HOMM3: Garrisoned vs. creeping" (2011). http://heroescommunity.com/viewthread.php3?TID=36378
8. Heroes Community, "After being defeated, 2 ideas" (2004). http://heroescommunity.com/viewthread.php3?TID=13474
9. Heroes Community, "Raize Towns" (2001). http://heroescommunity.com/viewthread.php3?TID=1157
10. Heroes Community, "Sieges" (2003). http://heroescommunity.com/viewthread.php3?TID=8465
11. GOG forum, campaign help thread (search summary). https://www.gog.com/forum/heroes_of_might_and_magic_series/request_general_help_with_campaign_mode
12. GameSpot user review of Heroes IV. https://www.gamespot.com/heroes-of-might-and-magic-iv/user-reviews/2200-536448/
13. GOG forum, "HoMM4 castles nearly impregnable". https://gog.com/forum/heroes_of_might_and_magic_series/homm4_castles_nearly_impregnable
14. Heroes VI control zones guide (search summary). https://www.gamepressure.com/mightandmagicheroesvi/control-zones/zc3144
15. Heroes VII Defense skill guide. https://www.gamepressure.com/mightandmagicheroes7/defense/z27c3e
16. Olden Era fortifications guide. https://commonsensegamer.com/heroes-of-might-and-magic-olden-era-fortifications-upgrade-guide/
17. Songs of Conquest armies and battles guide. https://www.gamepressure.com/songs-of-conquest/armies-and-battles/z5fc75
18. Songs of Conquest changelog archive. https://www.songsofconquest.com/changelog-archive
19. Steam discussion, Songs of Conquest guard towers. https://steamcommunity.com/app/867210/discussions/0/4839692156576487618
20. Disciples II (Wikipedia). https://en.wikipedia.org/wiki/Disciples_II:_Dark_Prophecy
21. Age of Wonders 4 Dev Diary 14: Sieges. https://www.paradoxinteractive.com/games/age-of-wonders-4/news/age-of-wonders-4-dev-diary-14
22. Age of Wonders: Planetfall Dev Diary 18 (search summary). https://admin-forum.paradoxplaza.com/forum/threads/age-of-wonders-planetfall-dev-diary-18-colony-development-part-ii.1126248
23. Endless Legend forum, "Militia and fortification". https://community.amplitude-studios.com/amplitude-studios/endless-legend/forums/6-game-design/threads/3397-militia-and-fortification?page=1
24. CivFanatics, city combat strength formula (search summary). https://forums.civfanatics.com/threads/formula-for-city-combat-strength.535944
25. Sorcerer King / Fallen Enchantress forum threads (titles only). https://forums.sorcererking.com/425419 ; https://forums.deadmansdrawgame.com/430016
