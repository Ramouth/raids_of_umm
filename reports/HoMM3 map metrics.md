# HoMM3 map metrics: what size, distances and pace look like, and what that means for Twin Fords

Study date: 2026-11-16. Raw data, scripts and outputs: `research_notes/HoMM3 map metrics/`.

**How to read the tags.** **[Q]** = quoted from a source. **[C]** = computed by me from quoted inputs (script named). **[THIN]** = weak evidence (one source, old forum post, or a rough method). Source numbers like (S3) point to the list at the end.

HoMM3 dates are written as month-week-day: "111" = day 1, "131" = day 15, "135" = day 19, "242" = day 51.

---

## 1. Short answer

| Question | HoMM3 (competitive 2-player) | Twin Fords | Ratio |
|---|---|---|---|
| Tiles a hero covers per day | 15-17 straight on grass, 20-23 on dirt road, about 10-13 along a real winding path off-road [C] | ~10 hexes | HoMM3 is 1.0-2x faster per day |
| Days from start to enemy start, by distance alone | 4.5-6 (Jebus Cross geometry) [C]; 5-7.5 on four real maps of size M [C]; HotA rules allow simultaneous turns until day 5-7 because nobody meets earlier [Q] | 2 (shortest route), 3 (other two) | Our contact is 2-3x too early |
| Day of the real first contact or "break" on Jebus Cross | Day 10-15 (break through the 45,000 guard), in the enemy's area by about day 14 [Q][THIN] | n/a | |
| Game length | Tournament final-fight dates: day 19 (Jebus King), day 51 (Jebus Outcast, Duel) [Q]. Jebus games are decided in week 2-3 [Q][THIN] | ~16 days (AI vs AI) | Ours is at the short end of Jebus |
| Walkable share of the surface | 37-58% of all tiles, 40-71% of land tiles; underground 18-25% [C] | 21% | We are a much tighter labyrinth |
| Walkable area per player, in "days squared" (walkable tiles / tiles-per-day²) | 5-8 [C] | 0.6 [C] | HoMM3 has 9-14x more room per player, measured in days of movement |
| Towns per player | 1 own + 2 neutral (Jebus Cross); 2 own + 2 neutral (Jebus Outcast), plus a share of 2-5 central castles [Q] | 1 own + 1 neutral | |
| Mines per player | at least 14 (Jebus Cross), 18 (Jebus Outcast) [Q] | 4 + half of 1 shared | HoMM3 has 3-4x more mines |
| Guard between the two players | One road per side into a central zone, guard value 45,000 = an effective 81,500 AI value on normal strength, about 16 Angels, about 2.4 weeks of a fully built Castle town's growth [C] | camps, no single heavy gate | |

**Recommendation in one line:** about 50 hexes start to start on the shortest route (5 days at 10 hexes/day) and 60-70 hexes on the other two; a hex map of radius about 24-26 (1,800-2,100 hexes) with 25-30% walkable (about 450-630 walkable hexes, 4-5x today); a central gate guard that a main army can beat in week 2-3. That puts first contact around day 6-10 and the decisive fight around day 15-25, so a 3-5 week game. Details in section 7.

---

## 2. Map sizes

| Size | Tiles per side [Q] (S1) | Tiles, one level [C] | With underground (+U) [C] | Template "size" code (36×36 blocks) [C from S5 + S6] |
|---|---|---|---|---|
| S (small) | 36 | 1,296 | 2,592 | 1 (2 with U) |
| M (medium) | 72 | 5,184 | 10,368 | 4 (8) |
| L (large) | 108 | 11,664 | 23,328 | 9 (18) |
| XL (extra large) | 144 | 20,736 | 41,472 | 16 (32) |
| H (huge, HotA) | 180 | 32,400 | 64,800 | 25 (50) |
| XH (extra huge, HotA) | 216 | 46,656 | 93,312 | 36 (72) |
| G (giant, HotA) | 252 | 63,504 | 127,008 | 49 (98) |

- Every size can have an underground level of the same size (S2: the generator lists "s", "s+u" ... "g+u").
- Competitive 2-player templates run on L, L+U, XL or XL+U: Jebus Cross L-XL, Jebus Outcast XL+U by default, mt_Firewalk XL+U, h3dm1 L+U, 2sm4d(3) M to L+U (S3, S6, S7).

### Walkable share (computed from minimaps) [C]

No source gives a passable share, so I measured it. Method: the HoMM3 minimap draws each tile in a light shade when it is passable and a dark shade when it is blocked by an obstacle or object (colour table from VCMI, S4). Minimaps of real maps from maps4heroes.com (S8) were sampled one pixel per tile. Script: `scripts/minimap_metrics.py`. Output: `minimap_results.txt`.

| Map (version, size) | Walkable, % of all tiles | Walkable, % of land tiles | Blocked land | Water | Neutral flaggable objects per 100 tiles |
|---|---|---|---|---|---|
| 1vs.1 Duel map (SoD, M) | 36.5% | 39.7% | 48.7% | 8.2% | 1.25 |
| Divide et impera (RoE, M) | 58.0% | 58.0% | 38.2% | 0% | 0.68 |
| The Final Clash 3 (RoE, M+U), surface | 50.0% | 70.6% | 17.5% | 29.1% | 0.52 |
| The Final Clash 3, underground | 17.8% | 57.7% | 12.0% | 2.4% (+66.7% solid rock) | 0.19 |
| Charlatans (SoD, XL+U), surface | 40.3% | 51.3% | 35.5% | 21.5% | 0.62 |
| Charlatans, underground | 25.2% | 26.6% | 68.8% | 5.4% | 0.14 |
| **Twin Fords (ours)** | **21%** | 21% | 79% | | 2.4 sites per 100 hexes |

- On the surface, roughly 40-60% of land is walkable. Underground levels are more like ours: 18-25%.
- [THIN] Only four maps, all hand-made, chosen from the most-downloaded 2-player maps that use plain SoD terrains. Treasure piles and monsters also show as "blocked", so the true open ground is a little larger. The minimap does not show roads.

---

## 3. Movement scale

### Movement points (MP) per day [Q] (S9)

| Slowest creature speed | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11+ |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| MP per day on land | 1300 | 1360 | 1430 | 1500 | 1560 | 1630 | 1700 | 1760 | 1830 | 1900 | 1960 | 2000 |

| Bonus [Q] (S9) | SoD | HotA |
|---|---|---|
| Logistics basic / advanced / expert | +10% / +20% / +30% | +5% / +10% / +20% |
| Stables (one visit, rest of the week) | +400 | +300 |
| Boots of Speed | +600 | +400 |
| Equestrian's Gloves | +300 | +200 |

### Cost per tile [Q] (S9)

| Ground | Straight | Diagonal |
|---|---|---|
| Dirt, grass, lava, underground | 100 | 141 |
| Rough | 125 | 176 |
| Sand, snow | 150 | 212 |
| Swamp | 175 | 247 |
| Dirt road | 75 | 106 |
| Gravel road | 65 | 91 |
| Cobblestone road | 50 | 70 |

Expert Pathfinding removes the terrain penalty (S9).

### Tiles per day [C] (`derived_numbers.txt`)

| MP per day | Grass straight | Grass diagonal | Sand | Swamp | Dirt road straight | Dirt road diagonal | Cobblestone |
|---|---|---|---|---|---|---|---|
| 1500 (slow army) | 15.0 | 10.6 | 10.0 | 8.6 | 20.0 | 14.2 | 30.0 |
| 1700 (typical) | 17.0 | 12.1 | 11.3 | 9.7 | 22.7 | 16.0 | 34.0 |
| 2000 (fast army) | 20.0 | 14.2 | 13.3 | 11.4 | 26.7 | 18.9 | 40.0 |
| 2600 (fast + SoD expert Logistics) | 26.0 | 18.4 | 17.3 | 14.9 | 34.7 | 24.5 | 52.0 |

On real paths I measured an average of about 150 MP per tile (mixed straight and diagonal steps, mixed terrain, no roads), so about **11 tiles per day off-road** at 1700 MP and about **15 on roads** [C].

### Days to cross a map, at 1700 MP [C]

| Size | Edge on grass | Edge on dirt road | Corner to corner (diagonal, grass) |
|---|---|---|---|
| S | 2.1 | 1.6 | 3.0 |
| M | 4.2 | 3.2 | 6.0 |
| L | 6.4 | 4.8 | 9.0 |
| XL | 8.5 | 6.4 | 11.9 |
| H | 10.6 | 7.9 | 14.9 |
| XH | 12.7 | 9.5 | 17.9 |
| G | 14.8 | 11.1 | 20.9 |

### Days from start to the enemy start

| Map | Straight line (tiles) | Path (tiles) | Path ÷ straight | Days off-road @1500 / @2000 | Days if all road @1700 | Tag |
|---|---|---|---|---|---|---|
| 1vs.1 Duel map (M) | 47 | 75 | 1.6 | 7.5 / 5.6 | 4.9 | [C] |
| Divide et impera (M) | 67 | 76 | 1.13 | 7.4 / 5.5 | 4.9 | [C] |
| The Final Clash 3 (M+U) | 62 | 91 | 1.47 | 7.5 / 5.6 | 5.0 | [C] |
| Charlatans (XL+U) | 98 | 147 | 1.5 | 16.7 / 12.5 | 11.0 | [C][THIN: the town pair was picked automatically] |
| Jebus Cross L, through the centre | 54 | about 54-70 | | | 3.4-4.5 | [C, geometry] |
| Jebus Cross XL, through the centre | 72 | about 72-95 | | | 4.5-6.0 | [C, geometry] |
| **Twin Fords** | | **20 / 28** | | | **2 / 3** | given |

**What the rulebook implies** [Q] (S6): HotA online rules allow simultaneous turns (both players move at once) until day 5 (most XL+U templates, 2sm4d(3), h3dm1), day 6 (Jebus Cross) or day 7 (mt_Firewalk, Nostalgia). Players drop to normal turns when they may meet, so the community expects **no contact before about day 5-7**. The Duel template runs simultaneous turns until day 14 (S11).

**Contact is gated by guards, not distance.** On Jebus Cross the road to the centre is 2-3 days long, but the 45,000 guard blocks it. Forum players (2005-2007) said: "a week 3 day 1 break is common"; strong players "break early or mid week 2 and they are in [the] opponent['s] area end week 2"; one could not "break sooner than 131" (day 15) and admired others who broke on days 12-13 (S12) [Q][THIN: old SoD era, anecdotes].

---

## 4. Objects per player on competitive templates

Template files parsed: HotA `.h3t` files (S5) with `scripts/parse_h3t.py`, and VCMI JSON templates (S2). Outputs: `parsed_hota_templates.txt`, `parsed_jebus_outcast_all.txt`. "Size" is a relative weight: a zone's share of the map is its size divided by the sum of all zone sizes on that level. Mine counts are the template **minimums**; the generator can add more.

| Template | Map size | Zones | Start zone share of the map | Own towns in start zone | Neutral towns near the player | Mines in start zone (minimum) | Contested middle | Routes between the players and their guards |
|---|---|---|---|---|---|---|---|---|
| **Jebus Cross** (HotA = VCMI) | L or XL | 5 (4 starts + centre) | 30/160 = 19% (XL: about 3,900 tiles, about 62×62) [C] | 1 castle | 2 towns in the start zone | 14: wood 4, ore 4, mercury 1, sulfur 1, crystal 1, gems 1, gold 2 | Centre (40/160 = 25%): 2 neutral castles, 4 gold mines, "strong" monsters, treasure 10,000-55,000 per pile | 1 road per player into the centre, guard 45,000 |
| **Jebus Outcast** (HotA, MKC v3.01, 126 variants) | XL+U by default (L+U to G+U) | 7 (median of 126 variants; 5-15) | 10/108 = 9% (median of the variants) [C] | 2 castles | 2 towns | 18: wood 6, ore 6, mercury 2, sulfur 1, crystal 1, gems 1, gold 1 | Centre (size 64): 5 neutral castles; underground gold zones (2 gold mines each) | **4 parallel roads** per player into the centre, each 45,000; own underground gold zone behind 6,000; 60,000 teleport from the centre underground |
| **mt_Firewalk** (HotA, mirror; one half shown) | XL+U | 9 per half | start zone 40 of 250 per half | 3 (1 town + 2 castles) | white zone next door: 1 town + 2 castles | 14 (as Jebus Cross) | gold zones with 5+ gold mines; army zone; dragon utopia zone | 45,000 into the contested zones; teleports guarded 5,000 and 15,000 |
| **h3dm1** (HotA, mirror; one half shown) | L+U | 10 per half | 20 of 170 per half | 1 castle | 3 neutral castles (wood + ore each) and 6 neutral towns per half | 6: wood, mercury, ore, sulfur, crystal, gems (no gold) | none (mirror border zones) | every link 6,000; "hard in week 1, easy from week 2" (S3) |
| **2sm4d(3)** (VCMI version) | M to L+U | 10 (6 starts + 4 treasure) | 15/150 = 10% | 1 castle | unused start zones get neutral towns when the AI is off (S3) | 2: wood 1, ore 1 | 4 treasure zones, each 3 mines incl. 1 gold, "strong" monsters | direct link player 1 to player 2 at 45,000; all other links 6,000 |
| **Nostalgia** (HotA) | XL+U | 24 (8 starts) | 23/544 | 1 castle | 3 side zones, each 1 neutral town + 2 rare mines; 9 more town zones further out | 2: wood 1, ore 1 | central treasure zone (strong) | players meet only through the centre: 45,000 each; side links 3,000, outer links 6,000-12,500 |

**Treasure value bands** [Q] (S5): start zones 300-3,000 (14 piles), 5,000-16,000 (6), 12,000-22,000 (1) on Jebus Cross; centre 10,000-55,000. Gold and treasure zones on other templates: 6,000-30,000. "Density" is the relative number of piles per tier.

**Monster strength.** Each zone is "weak", "average" or "strong", shifted by the global setting chosen at map start. Connection guards ignore the zone setting. Guard formula from VCMI's generator (S4), a port of the SoD generator:

| Template guard value | Weak map | Normal map | Strong map | Normal, in Angels (AI 5,019) | Behemoths (AI 3,162) |
|---|---|---|---|---|---|
| 3,000 | 1,125 | 2,000 | 3,750 | 0.4 | 0.6 |
| 6,000 | 3,375 | 5,000 | 9,250 | 1.0 | 1.6 |
| 12,500 | 12,000 | 16,500 | 25,500 | 3.3 | 5.2 |
| 15,000 | 15,750 | 21,500 | 31,750 | 4.3 | 6.8 |
| 45,000 | 60,750 | 81,500 | 106,750 | 16.2 | 25.8 |
| 60,000 | 83,250 | 111,500 | 144,250 | 22.2 | 35.3 |

[C] Effective AI value. AI values and growth are from S10. **Scale check:** one Castle town's base weekly growth is worth 17,148 AI value, or 34,296 with a Castle (+100%). So a 45,000 gate is about 2.4 weeks of one fully built town, which matches the "break in week 2-3" anecdotes. A 6,000 side guard is about 0.3 weeks of base growth: a week-1 hurdle. [C][THIN: AI value is not the same as battle strength; HotA's own generator may differ from VCMI's port.]

---

## 5. Game length and town defence

### Game length

| Evidence | Value | Tag |
|---|---|---|
| HotA lobby, Jebus Cross family, 500,270 games | Average 84 minutes of real time; 14% under 30 min, 27% 30-60, 19% 60-90, 16% 90-120, 24% over 2 h (S13) | [Q] real time, not game days |
| Jebus Cross official rules | "There is no limit on the game length"; a date victory for whoever holds the centre is used only in some tournaments (S6) | [Q] |
| Jebus King tournament rule | Final fight on 135 = **day 19** (S14) | [Q] |
| Jebus Outcast and Duel tournament rule | Final fight on 242 = **day 51** (S7, S11) | [Q] |
| Jebus Cross, decisive break | Typical day 15; skilled players day 10-13, in the enemy's area by about day 14 (S12) | [Q][THIN] |
| Simultaneous turns end (proxy for earliest contact) | Day 5-7 on most templates, day 14 on Duel (S6, S11) | [Q] proxy |
| Heroes Community, 2003, multiplayer | About 3-4 h per game, 2 h minimum on rush maps, 8-14+ h on big maps (S15) | [Q][THIN] hours, not days |

**Reading:** on the most-played template the decisive fight is in **week 2-3 (day 10-21)**. Tournament organisers force a final fight on day 19 (fast template) or day 51 (slower, richer template). No source gave a median game length in days. Most games are effectively over within **3-4 weeks**, and slow templates run to about 7 weeks. [C, from the rows above][THIN]

### Town defence in HoMM3 [Q]

| Rule | Detail | Source |
|---|---|---|
| No fort = no siege | A town needs at least a Fort for siege combat; otherwise the fight is on a normal battlefield | S16 |
| Fort | 5,000 gold, 20 wood, 20 ore: walls; required for all creature dwellings | S17 |
| Citadel | 2,500 gold, 5 ore: moat (Tower: land mines) and the main arrow tower; +50% creature growth | S17 |
| Castle | 5,000 gold, 10 wood, 10 ore: 2 more arrow towers at half strength, stronger walls; +100% growth in total | S17 |
| Arrow towers | Ignore the range penalty and the target's defence; act first each round | S16 |
| Defending hero | Cannot flee or surrender in a siege (except Stronghold's Escape Tunnel and a few artifacts) | S16 |
| Empty town | Taking a castle or mine without a fight is normal play; HotA rules state it "is not considered an encounter" | S6 |
| Unhired creatures | Stay in the dwellings and pile up week to week; they do **not** defend a player's town | S18 |
| Neutral towns | Random starting garrison of tiers 1-4 (about 30% start empty) and weekly reinforcements (80% chance with a fort, 40% without). **Player towns never get reinforcements.** | S19 |
| Lose your last town | 7 days to take one back, or you are out | S19 |

So HoMM3 already has a close precedent for our change: neutral towns defend with troops they did not pay for. Player towns never do. A player's empty town falls to any hero who walks in, and players leave slow units and shooters as a garrison only to make an attack cost more (see `research_notes/Heroes Community forum/` and `research_notes/HoMM3 town defence ideas/`).

---

## 6. Density

| Map | Neutral flaggable objects per 100 tiles | per 100 walkable | per "day²" of walkable area (×225 tiles at 15/day) | Nearest neutral object from start | Neutral objects within 1 day / 2 days of start (off-road, 1700 MP) |
|---|---|---|---|---|---|
| 1vs.1 Duel map (M) | 1.25 | 3.4 | 7.7 | 4-6 tiles (0.3-0.4 days) | 5-8 / 18-20 |
| Divide et impera (M) | 0.68 | 1.2 | 2.6 | 7-9 tiles (0.5 days) | 2 / 5-10 |
| The Final Clash 3 (M+U) | 0.52 | 1.0 | 2.3 | 6 tiles (0.4 days) | 3 / 7-8 |
| Charlatans (XL+U) | 0.62 | 1.5 | 3.5 | 4-11 tiles | 2 / 4-6 |
| **Twin Fords** (13 sites: 2 own towns, 2 neutral towns, 9 mines) | 2.4 per 100 hexes | 11.3 | 11.3 (100 hexes at 10/day) | 4 hexes (0.4 days) | 4 / 6 (per side, counting the shared crystal mine) |

[C] "Neutral flaggable objects" are grey items on the minimap: mines, dwellings, lighthouses and other things you can flag, as separate blobs. Monsters, treasure and one-time sites do not show on the minimap, so **guards per 100 tiles could not be measured** [gap]. For our map: 14 guard camps = 2.6 per 100 hexes, 12 per 100 walkable hexes.

| Distances from start (Jebus Cross XL, geometry + template) [C][THIN] | Tiles | Days at 1700 MP |
|---|---|---|
| Own mines and 2 neutral towns | inside a ~62×62 start zone, so mostly within ~30 tiles | 0.3-2 |
| Map centre (contested castles, 4 gold mines) | ~36 diagonal steps + gate | 2.2 (road) - 3.0 (off-road), but the gate holds until week 2-3 |
| Enemy start | ~72 diagonal steps via the centre | 4.5-6 |

---

## 7. Comparison with Twin Fords and recommendation

### What the numbers say

1. **Contact is too early.** Our enemy is 2 days away. HoMM3 maps put the enemy 4.5-7.5 days away by distance, and HotA rules assume nobody meets before day 5-7. On Jebus a big gate pushes real contact to day 10-15. Ours is 2-3x closer in days and has no big gate.
2. **The map is small for the speed.** Per player we have about 0.6 "day²" of walkable ground, against 5-8 in HoMM3: 9-14x less room, measured in days of travel. Part of that is on purpose (a labyrinth with 21% walkable, close to a HoMM3 underground level). Most of it is simply size: 547 hexes is between an S map (1,296 tiles) and half of one.
3. **Near objects are fine; far objects are missing.** Our sawmill and quarry at 4 hexes (0.4 days) match HoMM3's nearest objects (0.3-0.5 days). But HoMM3 keeps feeding the player: 5-20 more flaggable objects within 2 days, 2 neutral towns inside the home zone, and a rich centre 2-3 days out. Ours runs out after about 1.5 days.
4. **Density per day of travel is higher than HoMM3.** We have 11 sites per day² against 2-8. The map is not empty; it is cramped. Scaling up should spread the sites out a little, not add sites in proportion.
5. **Game length.** 16 days is at the fast end of Jebus Cross (decisive fight day 10-21). A 3-5 week skirmish needs contact around day 6-10 and the decisive fight around day 15-25.
6. **Five tiers instead of seven.** HoMM3's gates are tuned in "weeks of growth": 45,000 ≈ 2.4 weeks of one fully built town. Our armies have fewer tiers, so a gate should be sized in **our** weeks of growth (simulate it), not copied as a HoMM3 number. [C: reasoning, not measured]

### Suggested target (hexes, 10 hexes per day)

| Item | Now | HoMM3 anchor | Suggested | Days |
|---|---|---|---|---|
| Map | radius 13, 547 hexes | M map 5,184 tiles; Jebus start zone ~3,900 | **radius 24-26, 1,800-2,100 hexes** | |
| Walkable share | 21% | 40-60% surface, 18-25% underground | **25-30%** (keeps the labyrinth feel) → about 450-630 walkable hexes | |
| Walkable per player | 58 hexes, 0.6 day² | 5-8 day² | 200-300 hexes, **2-3 day²** (smaller than HoMM3 on purpose: fewer tiers, fewer object types) | |
| Start → wood / stone mines | 4 | 0.3-0.5 days | **4-6** | 0.5 |
| Start → gold mine | 7 | within the start zone | **10-15** | 1-1.5 |
| Start → neutral town | 14 | 2 towns inside the start zone (Jebus) | **15-20**, lightly guarded (a HoMM3 "6,000" guard: a week-1 hurdle) | 1.5-2 |
| Start → rare resource (obsidian) | 14 | 1 of each rare in the start zone | **15-20** own, plus a second one in the contested middle | 1.5-2 |
| Start → contested centre (shared crystal, rich site) | 10 | 2-3 days, behind the heavy gate | **25-30**, behind a gate worth about 1.5-2.5 weeks of one town's growth | 2.5-3 |
| Start → enemy start, shortest route | 20 | 4.5-7.5 days | **50** (through the gated centre) | 5 |
| Start → enemy start, the two side routes | 28 | longer, lighter guards | **60-70**, medium guards (a HoMM3 "12,500-15,000": about one week of growth) | 6-7 |
| Guard camps | 14 (2.6 per 100 hexes) | not measurable from minimaps | **about 30-40**: 2-3 light ones around each home, 1 heavy gate per route, medium ones on the side routes | |

**Expected pace** [C, reasoning, to be checked with the AI-vs-AI simulator]: the first possible contact by distance is about day 5, real contact once the side or centre guards fall (around day 8-12), and the decisive fight around day 15-25, i.e. 3-4 weeks. Stretching the centre gate toward 2.5 weeks of growth pushes it to 4-5 weeks.

If a larger map is not possible yet, the cheapest lever is the gate: one strong guard on the shortest route (about 2 weeks of growth) and medium guards on the two side routes. That alone should push contact from day 2 to about day 7-10 on the current map. The ~1 day of travel between sites stays too short for the mid-game, though.

---

## 8. Method notes and caveats

- **Template numbers** come straight from the `.h3t` and JSON files. Zone "size" is relative, so tile counts are my conversion (zone share × map tiles) and ignore that the generator bends zone shapes. Mines are minimums.
- **The guard formula** is VCMI's port of the SoD generator (S4). HotA's generator is closed source and may differ.
- **Minimap method:** the images are 144×144 px for every map size, so I sampled the centre pixel of each tile (2×2 px per tile on M, 1 px on XL). Heroes may walk through object tiles in my path search, and roads are invisible, so path costs are off-road estimates. For Charlatans (three towns per player) the town pair was picked automatically and may not be the true start pair.
- **Game-length evidence is thin in days.** The big dataset (S13) counts minutes. Day figures come from tournament rules and old forum anecdotes.
- **Not done:** HoMM3 guard density per 100 tiles (monsters are not on minimaps; the guide would be to parse `.h3m` files), and HotA ladder stats by game day (not published on the sites found).

## Sources

- S1 VCMI source, map size constants: https://github.com/vcmi/vcmi/blob/develop/lib/mapping/CMapHeader.h
- S2 VCMI RMG templates and size codes: https://github.com/vcmi/vcmi/tree/develop/Mods/vcmi/Content/config/rmg (jebusCross.json, nostalgia.json, 2sm4d(3).json); https://github.com/vcmi/vcmi/blob/develop/lib/rmg/CRmgTemplate.cpp
- S3 HotA template descriptions (Jebus Cross, mt_Firewalk, Nostalgia, 2sm4d(3), h3dm1): https://h3hota.com/en/templates
- S4 VCMI generator guard formula: https://github.com/vcmi/vcmi/blob/develop/lib/rmg/modificators/ObjectManager.cpp ; monster strength enum: https://github.com/vcmi/vcmi/blob/develop/lib/rmg/CRmgTemplate.h ; terrain minimap colours and move costs: https://github.com/vcmi/vcmi/blob/develop/config/terrains.json ; road costs: https://github.com/vcmi/vcmi/blob/develop/config/roads.json ; movement points: https://github.com/vcmi/vcmi/blob/develop/config/gameConfig.json
- S5 HotA `.h3t` template files (Jebus Cross, Jebus Outcast, mt_Firewalk, h3dm1, Nostalgia) and format reference: https://github.com/sokie/heroes3-template-util (templates/hota_complete/, docs/format_reference.md)
- S6 HotA online gaming rules (simultaneous-turn days, Jebus Cross rules, capture without a fight): https://h3hota.com/en/rules
- S7 Jebus Outcast template page (sizes, FF242, guards): https://www.h3templates.com/mkc/jebus-outcast
- S8 maps4heroes.com map listing and minimaps: https://www.maps4heroes.com/heroes3/maps.php (maps: 1vs.1 Duel map, Divide et impera, The Final Clash 3, Charlatans; images under https://www.maps4heroes.com/heroes3/img/ and /img_und/)
- S9 Movement (MP table, terrain and road costs, Logistics, artifacts): https://heroes.thelazy.net/index.php/Movement
- S10 List of creatures (AI value, growth): https://heroes.thelazy.net/index.php/List_of_creatures
- S11 Duel template page (FF242, simultaneous turns 127): https://www.h3templates.com/mkc/duel
- S12 Heroes Community, "Jebus" thread (2005-2009), break timing: http://heroescommunity.com/viewthread.php3?TID=15265
- S13 HotA Meta, Jebus Cross family statistics: https://hotameta.com/family/Jebus%20Cross ; site totals: https://hotameta.com/
- S14 Jebus King template page (FF135): https://www.h3templates.com/templates/jebus-king
- S15 Heroes Community, game length in hours (TID 7885), summarised in `research_notes/Heroes Community forum/README.md`: http://heroescommunity.com/viewthread.php3?TID=7885
- S16 Siege: https://heroes.thelazy.net/index.php/Siege
- S17 Fort, Citadel, Castle: https://heroes.thelazy.net/index.php/Fort
- S18 Dwelling (unhired creatures accumulate): https://heroes.thelazy.net/index.php/Dwelling
- S19 Town (neutral garrisons, reinforcements, 7-day rule): https://heroes.thelazy.net/index.php/Town
