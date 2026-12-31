# Raids of Umm'Natur — Roadmap

> **Guiding principle:** Always have a playable vertical slice.
> Each milestone produces something you can actually run and feel.
> Gameplay first — visual polish deliberately last.

---

## Shariw · Tier 4 and 5 trials · 31 December 2026

- [Shariw trials](reports/elite-trials/shariw/index.html) compare six rules
  for the Oasis Shaman and Rhino Rider. Keep the mark available to the
  next friendly direct hit and retain the two-hex push for playtesting.
  Reserving marks for the Rhino dropped wins from 51.67% to 46.01%.
  [Results and method](reports/elite-trials/shariw/README.md) cover the
  push tests, the updated Symmachy opponent and the unit weights.

## Symmachy update · 31 December 2026

- [ ] **Revisit Symmachy’s balance.** Moving the ice burst from the Knight
  to the Desert Archer raised wins from 22.37% to 25.38% across 8,640
  paired battles. Double damage on a pinned Charge brought the result to
  25.59%. Giantkin and Reedfolk remain difficult matchups. Review
  these simulation-only changes before updating the playable roster.
  - [Battle diagnosis](reports/elite-trials/symmachy-diagnosis/index.html)
    compares 28 variants across 241,920 battles. The lone Knight falls
    by round two in 65.52% of the original battles. The
    [recommended trial](reports/elite-trials/symmachy-diagnosis/README.md)
    spends 5,000 gold on 10 spearmen, 4 Desert Archers, 6 Armoured
    Warriors, 2 Rider Archers and 2 Rider Knights. It wins 50.34% overall,
    28.68% against Giantkin and 30.56% against Reedfolk.
  - **T1 Levy Spearman** — trial 10 HP at the same 95 gold and 1–3 damage.
    In the two-Knight trial with the new arrow this cuts spear stack losses
    by round two from 7.11% to 2.87%.
  - **T2 Ice Arrow** — trial 75% Slow or 25% Freeze for each survivor
    of the burst before resistance. Freeze prevents the next move and
    still allows an attack from the current hex.
  - [Unit weights](reports/elite-trials/unit-weights/index.html) show what each
    stack costs, how the AI rates it, damage dealt and taken, and the result
    of leaving its hex vacant. [T1 trials](reports/elite-trials/unit-weights/README.md)
    compare extra defence, extra HP and a larger levy.
  - **T2 Desert Archer** — [Ice Arrow](reports/elite-trials/unit-weights/README.md)
    spends one arrow and carries the same burst and Slow chance as Ice Charge.
    In this trial the Knight keeps physical Charge without the burst.
  - **T4 Rider Archer** — [Mounted Archery](reports/elite-trials/mounted-archery/README.md)
    replaces Parting Shot. Split up to three hexes of movement around one
    normal shot, with no cooldown.
  - **T5 Rider Knight** — [Charge on a pin](reports/elite-trials/unit-weights/README.md)
    grants the full +50% run-up bonus alongside the +50% pin bonus, even
    after just one hex. A base hit of 20 becomes 40 without retaliation.
    The earlier [Ice Charge](reports/elite-trials/ice-charge/README.md)
    uses 9–15 base damage and a three-turn cooldown. The direct hit gains
    10% per hex ridden, capped at 50%. Stacks adjacent to the target take
    half normal damage, including allies but excluding the Knight. Each
    surviving victim has a 25% base chance of Slow for one turn.

## Current priorities · 18 December 2026

1. **Settle the base combat rules.** Test deployment, initiative, movement,
   strikes, shots, retaliation, flanking, defence, zones and forced movement.
   Test how area attacks change formation choices. For attacks that scatter,
   show the odds of damage to each hex and the risk to allies before aiming is confirmed.
   Check that the preview matches the outcome and that each setup leaves a
   reasonable response. Record the rules the designer wants to keep and cover
   them with regression tests. Each faction’s play style must follow its
   lore. For example, Giantkin should field a handful of slow, heavy fighters
   at the same price as a much larger warband. See [the combat principles](docs/arena.md#combat-principles).
   Combat is still open for playtesting.
2. **Finish and approve the arena.** The first trials are playable under
   Battle skirmish. Use the same armies in hotseat, against the computer and
   on the simulation bench. Replay the eight trials from both sides. Review
   confusing turns and lopsided matchups before settling roster jobs, prices
   or power limits. See [the arena notes](docs/arena.md).
3. **After both approvals, improve the architecture and efficiency.** Profile
   the same seeded fights for AI turn time, preview latency, memory use and
   simulation throughput. Use the approved fights as regression cases while
   separating rules, AI evaluation and presentation. Measure each change
   against the baseline and investigate any changed battle outcomes.

The designer signs off on combat and the arena separately. Automated results
help choose what to play next. Neither milestone has been signed off.

## Campaign context

The campaign travels through four lands. The [faction notes](Factions.md)
distinguish the campaign peoples from the provisional arena rosters.
Earlier campaign and economy work remains below as background.

---

## Completed

- [x] Hex grid, camera, world builder (save/load map, F1 alignment editor)
- [x] Adventure map — hero movement, pathfinding, object visits, turn system
- [x] Combat — initiative queue, BFS movement, click-move/attack, flanking/pinned
- [x] Combat AI — ranged priority, melee fallback, auto-battle toggle
- [x] Attack-type triangle — Physical / Piercing (50% bypass) / Magical (full bypass); data-driven per unit
- [x] Dungeon state — guard combat, SC recruitment, loot drop, result overlay
- [x] Town / Castle — unit recruitment, weekly growth, treasury
- [x] Special Character system — XP, levelling, stat growth
- [x] SC skill tree — branching level-up choices, branch-gated nodes, combat overlay
- [x] Party screen (F key) — view hero army and SC slots
- [x] Wondrous items — data layer, ResourceManager, hero inventory, equipment screen
- [x] Unique SC per dungeon (Ushari / Sekhara)
- [x] Session save / load — Ctrl+S / Ctrl+L, single JSON (hero, army, SCs, objectControl, treasury, day)
- [x] Main menu — New Game / Continue / World Builder / Quit; Continue greyed when no save exists
- [x] ESC exit prompt — Save & Exit / Exit / Cancel (optional save on leaving adventure)
- [x] Animated sprites — AnimatedSprite + clip state machine across adventure, dungeon, combat
- [x] Canonical map — `data/maps/default.json` with 2 towns, 2 dungeons, 2 gold mines, 1 crystal mine, 1 artifact
- [x] Hero spawns at Khemret (west starting town), not map origin
- [x] Four campaign lands documented in Factions.md
- [x] Economy design — resources, income, building tree approach, Djinn Manifest system (economy.md)
- [x] **Milestone 1 — Economy Foundation** — 5 resources (Gold/Wood/Stone/Obsidian/Crystal), mine income wired, town passive income +500g/day, Sawmill/Quarry/ObsidianVent on map, all unit costs remapped
- [x] **Road logic** — `MapTile.road` flag, moveCost halved (0.5), visual stone-block texture (PixelLab), 9-tile route Khemret → Tharakh
- [x] **Fog of War** — BFS radius-4 visibility, black void / dark shroud / full-visible render, progressive reveal per step, objects hidden in fog (owned assets always shown), persisted in session save

---

## Campaign backlog — Chapter 1 "The Marches" (2026-10-09)

The campaign is now an odyssey through four lands: the Marches (Lush) → the Under-road → the Desert → the Walled Nation. Chapter 1 has four maps (1.0 The Last Hunt, 1.1 Varenhold, 1.2 The Camps, 1.3 The East Road), built from `scripts/gen_chapter1.py` and `scripts/chapter1_story.py` (whose header is the Chapter 1 story summary). Factions are tied to land: see `Factions.md`. Engineering steps: `docs/build_plan.md`.

Earlier plans included the Varen Barrow as a walkable dungeon (special characters only) holding the clue to which of 1.1's three roads leads on; the ability/status system (magic schools per land); then chapter 2.

> The sections below about three stages and the "Old Passage" demo are **archived**: they describe the earlier demo (wolves, Corvin, Rookwatch). The priorities at the top supersede older scheduling notes.

## Campaign arc — three stages, north to south (archived)

| Stage | Land | Status |
|-------|------|--------|
| **1 — The Northern Marches** | meadows, pine and oak forest, lakes, the Coldwater river, the Greyfang mountains | ◀ the demo (`data/maps/old_passage.*`, `scripts/gen_north_map.py`, `scripts/north_story.py`) |
| **1b — The Greyfen Road** | House Rook's domain: above-ground causeway, ruined watchtower, southern escarpment | planned follow-on level; not yet playable |
| 2 — The Desert of Umm'Natur | sand, dunes, oases, ruins; the first desert draft | parked as `data/maps/desert_passage.*` |
| 3 — The Scorched Black Earth | burnt plains, obsidian, ash | ⬜ |

The opening level identifies the surface route toward the old passage.
A second above-ground level, The Greyfen Road, comes before the passage
and the journey south to Umm'Natur.
Map density for every stage follows HoMM3; see `docs/map_density.md`.

### Stage 1 — story
- **Opening:** clear three wolf packs so Ushari can reach Varenhold. She expected to leave with Aldren; he has already gone east. Your father wants you to bring him home.
- **Search:** visit Corvin at Hallowmere, then trace Aldren's camp and the old shafts. Corvin supplies a signet, timber and affordable soldiers. He remains an ally, but pushes an optional conquest of his family's old rival, House Rook.
- **Computer opponent:** Lord Edric Rook holds Rookwatch beyond Greyfang. His castle, gold mine, sawmill and quarry exist from the start. After Corvin's warning he develops towns, pays for weekly recruits, gathers supplies and contests mines and towns with a roaming army. Until that meeting his income, construction, recruitment and weekly growth are paused, so tutorial exploration cannot secretly multiply his strength. He can cross west two days after the warning. The northern demo uses northern troops, not Shariw riders.
- **Corvin's interest:** the Hales and Rooks have disputed the roads and mining estates for generations. Corvin presents taking Rookwatch as necessary to protect the search, offering 750 gold and 5 wood toward the campaign. Ushari challenges the diversion. The southern Troll Gate remains an alternative route; conquest is not required for either chapter ending.
- **Passage request:** at the northern approach, the player can ask House Rook for passage. A messenger promises an escort; its soldiers surround the party and attack. Their captain singles out Ushari, saying House Rook would have killed all her people. He promises to purge witches and witch-lovers once the house takes the vacant throne of Umm'Natur. Ushari answers that her people still survive despite the conquest. This opens a normal battle with retreat available. Declining the offer avoids this scripted ambush, but not the strategic rivalry. The request schedules a meeting at Greyfang Watch, with a journal objective and a warning that Rook is hostile. Its separate, finite road patrol exists from the start; it does not strip troops from the castle. Defeating it yields a patrol schedule opening a third approach into Greyfen and 300 gold.
- **House Rook's ambition:** seize the vacant throne of Umm'Natur and use that power to exterminate witches and their allies. This is a southern claim beyond the Hale–Rook land dispute, not a northern throne.
- **Enemy perspective:** Edric accuses Corvin of using a Varen army to settle the Hale–Rook feud. The passage ambush gives the player an independent grievance, without proving Corvin's version of the land dispute or revealing Aldren's fate.
- **Conquest:** capturing Rookwatch grants a usable town with its buildings, recruitment and income. A surviving enemy field army remains a threat; defeating the army alone leaves the castle able to recruit a garrison. On the player's next visit, Corvin celebrates and offers his steward to administer the disputed estates. This reveals how much he benefits, without transferring the player's castle or triggering his later betrayal.
- **Ushari:** from the last witch tribe; her people's rulers governed these lands before the Compact families conquered them. She seeks the household records beyond the gate as well as Aldren. She accompanies the search, rather than serving as a general lore narrator. She cannot govern a town or abandon this chapter over unpaid upkeep; unpaid abilities still lapse and battle injuries still matter.
- **Aldren's trail:** a note at his abandoned camp names the mine surveyors' road chart. His note names Kaldur, and his annotated copy always survives in the surface lodge at the Old Mine of Kaldur. Visiting the camp is required before interpreting the survey. His handwriting and corrected bearings establish that he was there; these are traces of his earlier journey, not proof that he is still alive.
- **The level's discovery:** Ushari matches the survey diagram's original place names to the surviving inscriptions. This yields a definite itinerary through House Rook's domain: the Greyfen causeway, south past the split watchtower, then the southern escarpment to the old road cut. The level does not find or open the old passage. Ishara and its household records remain a destination ahead.
- **Return to your father:** report Aldren's route. At Varenhold that night, his riderless horse returns with blood beneath its saddle. Ushari returns with the expedition; together you report and provision the next march. She does not depart alone into a house's domain whose soldiers threatened to kill her.
- **Follow Ushari:** set out on Aldren's marked road across Greyfen together, still above ground and unaware of the horse's return. The next playable journey must cross that country before reaching the passage.
- **Continuity:** both endings record `route: greyfen_road`, `aldren_trace: annotated_survey`, `passage_entered: false`, and `next_chapter: greyfen_road`. Both branches retain Ushari and her progression; the father's evidence and departure plan remain branch-specific. The outcome also records the secured approach, whether Rookwatch supplies the army, patrol orders, the southern track, Corvin's supplies and the fate of Edric's field army. These are handoff data; Greyfen and its consequences are not playable yet. Use a new expedition for the revised fixed survey and escort flow; retained IDs do not migrate old in-progress choices.
- **Later reveal — author knowledge:** **Aldren has become a zombie.** Do not disclose this in the opening level's dialogue, journal, survey or ending. Who changed him, how, exactly when, his remaining awareness and any possibility of recovery are undecided. The later encounter should reframe the traces already found, not erase them.
- **Deferred:** Kharim, Maerwen, the discovery of Aldren's condition and Corvin's betrayal. Optional stones and relics retain brief, unexplained details.

The three readings are enforced by the scenario and the puzzle UI; guessing the fixed answer is insufficient. Enemy troop losses persist after retreat and through saves. Required border/camp/survey guards are sized for the demo; optional treant and other high-tier sites remain dangerous.

The beat-by-beat player-context audit and verification record live in [Demo flow](docs/demo_flow.md). Map/story integration priorities are in the [map and story handoff](docs/map_story_handoff.md). At each transition ask: **Does the player know enough context and plot to understand the objective and make the next decision?**

### Next level — The Greyfen Road (planned, above ground)

**Greyfen is House Rook's domain.** The next level takes the expedition into
their lands. Rookwatch guards the western approach; capturing that castle
secures a foothold, not the whole domain. Its fall and the defeat of Edric's
local army do not erase the house's remaining authority and forces farther in.
The political owner is established; the commanders and encounters of the next
level remain to be designed.

The objective is to follow the known itinerary, not repeat a search among random
shafts. Cross the Greyfen causeway, reach the split watchtower, then follow the
southern escarpment to the old road cut, all within House Rook's domain. Traversal, hostile forces and control of
supplies provide the obstacles. The passage entrance belongs at or after the far
end of this level; descending underground is outside the opening demo.

Continue Aldren's trail with identifiable evidence along that road. The specific
encounters and the timing of the zombie reveal remain to be designed. If the
player went home, provide a reason to resume the search and reunite with Ushari;
if they followed her, begin together. Preserve the two branches' different
knowledge of the riderless horse. This is a plot outline, not an implemented map.

### Stage 1 — HoMM3-style adventure objects (native, tested)
Resource piles, campfires, chests (gold **or** experience), windmills/watermills (weekly),
stables (+3 movement for the week), watchtowers (reveal radius 9), learning stones,
obelisks, creature dwellings (capture, recruit weekly), artifacts on the map, bridges,
lakes and swamps, and **guard zones of control** (walking next to a camp starts the fight;
routes go around camps when they can).

## Demo — "The Old Passage" (Godot) (archived)

A 20–30 min handcrafted scenario that shows off the core loop:
clear the vale → meet Corvin → search for Aldren while contending with House Rook → identify Aldren's road across Greyfen → report home or continue together.
Rookwatch is an optional conquest, not a prerequisite for the search.
Edric expands east of Greyfang during the opening; two days after Corvin's warning he can march west. His AI does not seal the passage or impose a hidden chapter deadline.
Built in the Godot slice (`godot/`); turn/economy/fog logic moves into the native
GDExtension like CombatEngine did, so it stays covered by `raids_tests`.

### Locked decisions
- **Engine:** Godot. SDL build stays as reference/test host.
- **Player faction:** Ivory Compact (Gold + Wood emphasis).
- **Complete the chapter:** visit Aldren's camp, collect the three inscriptions and find his annotated survey at **Kaldur**. Secure one approach—Rookwatch, Troll Gate or the escort's patrol orders—then trace the route and choose to report home or continue with Ushari. Neither choice enters the passage or costs resources.
- **Lose:** the hero's army is destroyed. House Rook does not search or seal the passage.
- **Rival:** **House Rook**, with Rookwatch, owned resource sites, paid town development and recruitment, and Lord Edric's field army.
- **Mine defence:** HoMM3-style garrisons — leave troops in a mine.
- **Mines = resources only (model A).** Units cost specialty resources, HoMM3-style;
  capturing a mine does not unlock units.
- **SC upkeep** is a deliberate exception to economy.md Q8 ("no unit upkeep").

### Earlier desert map layout (archived for stage 2)

The following layout describes the parked desert draft, not the northern demo.
The playable north has 1,027 hexes: Varen vale, the Coldwater crossings,
Hallowmere, the Greyfang passes and the far marches around Rookwatch.

Desert draft: radius ~13 (~547 cells). Linear west → east push.

| Zone | Contents | Guards |
|------|----------|--------|
| Home valley (west) | Start town Khemret, Gold Mine, Sawmill (oasis) | none — learn controls |
| **Ridge Pass** | mountain chokepoint | G1 — first real fight, ~day 3–4 |
| Contested middle | Quarry, Obsidian Vent, Tharakh (neutral town), Old Mines A + B, small dungeon (fetch item) | light/medium stacks |
| **Canyon Ford** | river/canyon chokepoint | G3 — hardest guard, needs T4–T5 |
| Far reach (east) | Crystal Cavern, Kharim's camp, Old Mines C + D, Shariw town | strong stacks |

Story regions (trigger targets): start, Ridge Pass sighted, first Old Mine sighted,
entering the far reach, wrong Old Mine cleared, passage found.

### Old Mines
Guarded; clearing one reveals **loot**, **a collapse/trap**, or **the passage**.
The quest giver sells clues that eliminate candidates — gold buys time.

### Army (Ivory Compact, T1–T5 for the demo — costs provisional)
| Tier | Unit | Cost driver |
|------|------|-------------|
| 1 | Levy Spearman | Gold |
| 2 | Desert Archer | Gold + Wood |
| 3 | Armoured Warrior | Gold + Stone |
| 4 | Rider Archer | Gold + Wood + Obsidian |
| 5 | Rider Knight | Gold + Stone + Obsidian |

Crystal is unused by the Compact's roster — it feeds high-level SC upkeep instead.

### Special Characters — "more and more special"
Levels add *rule-breaking* abilities, not just stats:

| Stage | Lv | Gains |
|-------|----|-------|
| Recruit | 1–2 | stat bumps, one basic action |
| Veteran | 3–4 | first branch choice + an adventure-map ability (e.g. +2 sight radius) |
| Champion | 5–7 | signature combat ability (double strike, revive a stack) |
| Legend | 8+ | changes how the game plays (cross mountains, double adjacent mine output) |

- **Stationing:** an SC can stay in a town — Governor (+income / cheaper recruits),
  Warden (defends the town), Mentor (recruits there gain XP). Role follows branch.
- **Upkeep:** gold/day rising with level (~100 → 300 → 600); Legend stage also costs
  1 Crystal/week. Same upkeep in town or in the field.
- **Unpaid:** loyalty drops — 3 days unpaid = abilities off, 7 days = SC leaves.
- Demo cast: Ushari (starts with hero), Kharim (quest giver — see below), + one found in a dungeon.

### Quest giver (proposal)
**Kharim** is out in the far reach studying the old maps. He's data-driven via
`data/quests.json` (condition + reward):
- **Tribute** — pay N gold → a clue (rules out one Old Mine)
- **Fetch** — bring back an item from the middle dungeon → a clue
- **Control** — hold 3 mines at once → Kharim joins as an SC

### Storytelling — Warcraft 3 style
WC3 is the reference for narrative delivery and hero-centric play.
- **In-mission transmissions** — portrait + dialogue line pops up while the player keeps
  control. Carries most of the story; long cutscenes are rare.
- **Trigger system** — per-map `triggers.json`: *event → condition → action*.
  Events: enter region, day N, capture object, combat won, item acquired, quest completed.
  Actions: show dialogue, reveal fog, add/complete quest, spawn stack, give item/resource, win/lose.
  Quests, clues and the win condition all run through it — new missions are mostly data.
- **Quest log** — main quest ("Find the old passage") + optional quests (Kharim's tasks),
  each announced with portrait + sound.
- **Guard stacks drop items** — neutral guards are WC3 creep camps: clearing one rewards, not just unblocks.
- **Short intro + outro** — camera pan + one dialogue exchange before control;
  a closing scene when the passage is found.
- **Map regions** — the map marks named regions for story beats
  ("entering the far reach", "first sight of an Old Mine").

### Rival — the Shariw (AI)
- **Town** in the far reach; capturing it is a major optional objective.
- **1–2 AI heroes**, priority list: defend town → grab weakly-held mines (incl. yours)
  → search unsearched Old Mines (the race) → hunt the player if clearly stronger → retreat to recruit.
- **Same rules as the player** — town recruits weekly, mines pay income. Difficulty via
  starting bonuses, not cheats.
- **Enemy turn** after End Day: visible moves animated, fogged moves instant.
- **Stolen mines** flip ownership + income next day, with a transmission
  ("Scouts report the Quarry has fallen to the Shariw").
- Fog needs 3 states (unseen / remembered / visible) — enemy heroes only shown while visible.
- Scripted escalation via triggers: day 3 scouts sighted, day 5 raid on the Sawmill,
  day 7 a Shariw hero enters the middle.
- *Optional:* The Veined as a scripted surprise in a far-reach Old Mine (triggers only, no second AI).

### Screens (Godot screen stack)
- **Root `Game` scene** owns session state (native `UmmAdventure`, army, inventory).
  Screens are pushed on top and pop with a result — the SDL `StateMachine` model.
- Screens: **Adventure** (stays loaded underneath), **Combat**, **Town** (HoMM3-style:
  buildings, recruit panel, garrison), later **Hero/Party**, **Main menu**.
- **Underground (after the demo):** maps gain levels (surface / underground), portals link
  hexes between levels, fog per level, adventure view shows one level at a time.
  Story hook: *the old passage is the way down.*

### Build order (self-verified by Claude in large batches; user beta-tests)

Story beats live in the Claude Doc "The Old Passage — Story Script" (symbol legend: 💬 dialogue, ⚔️ battle,
👁️ discovery, 📜 quest, 🔍 clue, 💰 reward, 🚩 capture, 🐍 rival, 🏆 victory, ☠️ defeat).
Balance tool: `godot/native/build/battle_sim data '<army>' '<guards>' [runs]`.
| # | Step | Status |
|---|------|--------|
| 1 | Map layout on paper (zones, objects, story regions) → author in editor → import to Godot | 🟡 draft generated (`scripts/gen_old_passage_map.py`), needs hand-tuning |
| 2 | Turns + movement points in Godot (native `AdventureSession` → `UmmAdventure`) | ✅ |
| 2b | Screen stack: root Game scene; combat moved onto it | ✅ |
| 3 | Trigger system (`triggers.json`) + dialogue/portrait panel | ✅ |
| 4 | Port fog of war to Godot | ✅ |
| 5 | Mine capture + daily income + neutral guard stacks with item drops | ✅ |
| 6 | Mine garrisons (HoMM3-style) | ✅ |
| 7 | Town recruitment with resource costs (Ivory Compact T1–T5 in units.json) | ✅ |
| 8 | SC stationing + upkeep + loyalty | 🟡 native done; Godot party screen next |
| 9 | Shariw rival: town, AI heroes, enemy turn, hero-vs-hero combat | ✅ |
| 10 | Old Mines + random passage + race-loss + win/lose + intro/outro scenes | ✅ (outro illustrations in progress) |
| 11 | Kharim + `quests.json` + quest log | ✅ (quests live in triggers.json) |
| 12 | SC stage abilities (Veteran map ability, Champion signature) | 🟡 adventure abilities done; SCs in combat ⬜ |
| 13 | PixelLab art: Old Mine, Kharim + Ushari portraits, Compact + Shariw units/heroes, new mine objects | 🟡 objects + units done (PixelLab + OpenAI) |
| 14 | **Stage 1 north:** northern map at HoMM3 density, sites, dwellings, zone of control, obelisks + lore codex, families/betrayal story, northern art | ✅ first pass (demo_bot 6/12 won, average day 40, so the race needs tuning) |
| 15 | **Combat AI + clarity:** scored AI (spreads out, flanks, seeded randomness), turn-order bar, hover damage/kill forecast, combat log, stack inspector | ✅ |
| 16 | **Move-and-attack in one turn** (HoMM3): melee walks up and strikes; cursor side picks the standing hex; decided 2026-09-24 | ✅ (demo_bot 6/12 won, 4 sealed, 2 timeout) |
| 17 | **Hero growth**: XP visible (✅ 7d69c03); spell tree, 1 point per level, no mana: **Command** (Banner aura, Wider Banner, Rally, Oathbound) · **Sand** (Displace, Quicksand, Stone Wall, Ward) · **Veined**, after 2 obelisks (Vein Sight, Grave Harvest, Listen Below, The Door). Designed 2026-09-24 | 🟡 designed |
| 17b | **Companions in battle: powerful but vulnerable**: single figure, high damage, low HP (Ushari 75 +10/level); troops deploy walling them in, front first, the source of an aura (Ushari +3 defence, radius 1); a stack beside them takes half of every melee blow; the enemy AI hunts them; red warning when they can be reached. Falls = wounded 3 days, lost if the battle is lost too | ✅ (demo_bot 6/12 won, same as before; ~2 wounds a game) |
| 17e | **Line of sight**: any stack between a shooter and its target halves the shot; the forecast and a drawn line of fire show it. Moving units (Displace, walls) will open or close lines | ✅ |
| 17g | **Shooters (HoMM3)**: an archer with an enemy next to it cannot shoot, it fights hand to hand. **Readied shot** (fire once a round at an enemy moving closer, before its strike) is an advanced ability: Marksmen's Tower (needs a Citadel); guards can be given it | ✅ |
| 19 | **Town buildings** (HoMM3): one per town per day; Hall line (500/1000/2000 gold), Fort line (growth +50%/+100%), dwellings gate tiers 3–5, Marketplace, Drill Yard (+1 attack); Build and Market tabs | ✅ first pass (demo_bot builds nearly everything by day 40, so costs may need raising) |
| 20 | **HoMM3 map pop-ups** (for the true feel; optional, later): visiting a site opens a small framed box with the site's picture, the message and OK; choices (chest: gold or experience) as buttons in the same box; replaces the notice line for site events | ⬜ later |
| 17f | **Sand spells**: Displace, Quicksand, Stone Wall, Ward in the combat engine (hero tree + Sekhara/Khet) | ⬜ next |
| 17c | **Grave Harvest (necromancy, HoMM3 caveats)**: raise skeletons from living enemies only; cap 3 × hero level per battle; dead stack ≤ largest living stack; decay 10%/week unless paid Crystal; Ushari and northern towns object | ⬜ |
| 17d | **Baldur's Gate companions**: approval per companion (wages fold in), interjections at choice points, "X disapproves", warning scene, leaving on crossed lines, personal quests at high approval, camp banter | ⬜ |
| 18 | **Atmosphere beyond text**: obelisk sound sting + violet tint, ambient audio per region, slower "strange" transmissions, a visual for the Veined | ⬜ next |

---

## Milestone 2 — Combat Depth

These must be validated with **heuristic calculations** before building on top of them.
Target: each match-up produces fights that last 8–15 rounds; no unit is obviously broken.

| # | Item | Status |
|---|------|--------|
| 1 | **Unit ability tags** | Wire `undead`, `poison_strike`, `curse_strike`, `raise_dead`, `flying`, `consumption` into engine | ⬜ |
| 2 | **Combat simulation harness** | Headless N-vs-M sim script — DPS/survivability tables per matchup | ⬜ |
| 3 | **Economy balance sheet** | Income curve vs unit cost; time-to-tier-5 per faction; validated against sim | ⬜ |
| 4 | **Commander aura** | Passive buff to adjacent stacks (Ushari / Kharim) | ⬜ |
| 5 | **ZoC (Zone of Control)** | Heavy units lock adjacent enemies — moving past triggers free attack | ⬜ |
| 6 | **Terrain in combat** | Rubble / High Ground / Pit tiles with move cost + def modifiers | ⬜ |
| 7 | **SC permadeath** | SC dies in battle → items drop, removed from hero roster permanently | ⬜ |

---

## Milestone 3 — Dungeon Narrative

Each dungeon tells a self-contained story with SC interaction.

| # | Item |
|---|------|
| 1 | Dungeon event sequence — enter → narration panel → optional SC dialogue → encounter |
| 2 | SC fear / refusal system — certain SCs refuse specific dungeons |
| 3 | Cutscene overlay — text + portrait, ESC to skip |
| 4 | Per-dungeon loot table and guard variant tied to dungeon template JSON |
| 5 | Eye shard as collectible dungeon reward (tracks toward Crown win) |

---

## Milestone 4 — Faction System & Win Conditions (archived six-faction plan)

| # | Item |
|---|------|
| 1 | Six factions defined in JSON with unit rosters, resource costs, building trees |
| 2 | Faction selection on New Game |
| 3 | Win condition: **Military** (destroy all enemy towns) |
| 4 | Win condition: **Crown of Pha'raxh** (assemble Eye shards → enter vault → claim Crown) |
| 5 | Faction-specific unit unlocks (building tree gating wired into CastleState) |
| 6 | Multiple heroes (hire second hero at castle) |
| 7 | **Djinn Manifest** — Manifest Fragments, Ritual Town, summoning action |
| 8 | **Sylvan Host corruption mechanic** — SC corruption arc, ability shift |

---

## Milestone 5 — Map & Exploration Polish

- Enemy hero AI — basic wander/capture/attack loop
- **Iron Conclave advantage** — partial fog-of-war reveal in ruins terrain
- More mine types on default map; second dungeon variant
- Fog-of-war sight radius tied to hero stats (upgradeable)

---

## Milestone 6 — Campaign

- Act I: one mission per faction (tutorial-pace, guided objectives)
  - Ivory Compact: march toward Pha'raxh, first contact with The Veined
  - Shariw: defend ancestral territory as outside factions pour in
  - Djinn Courts: race to the Crown before it falls into mortal hands
  - Sylvan Host: enter the ruins, first corruption beat
  - Iron Conclave: reach the city before anyone starts asking questions
  - The Veined: surface for the first time; reclaim what was always yours
- Act II: faction paths collide over dungeon control; SC fear events begin
- Act III: convergence — Pha'raxh, the vault, the Crown. Faction-driven finale.
- Branching: linear within acts (WC3-style), choice at act boundary
- Campaign save separate from skirmish save

---

## Phase 3 — Visual Polish *(deliberately deferred)*

> Art that covers broken systems is wasted work.

**Non-negotiable technical baseline before any art work:**

1. **GL_NEAREST everywhere** — audit every `glTexParameteri` in `Texture.cpp`; no blur on pixel art
2. **Integer display scaling** — render to fixed logical res (e.g. 960×540), scale up by integer factor via offscreen FBO
3. **SpriteBatcher** — one draw call per texture instead of one per sprite; must land before Phase 3 art begins

**Phase 3 deliverables in order:**

| # | Task |
|---|------|
| 1 | Audit + fix all texture filters → GL_NEAREST |
| 2 | Integer-scale FBO pass |
| 3 | SpriteBatcher |
| 4 | Hex edge blending shader (Sand↔Dune soft transitions) |
| 5 | Sprite per ObjType on adventure map |
| 6 | Full unit roster sprites (all 42 units across 6 factions) |
| 7 | Unit hit-flash + death animation |
| 8 | Pixel-art HUD frame, portrait slots, minimap |

SC branch-choice overlay is an explicit placeholder — designed to be swapped wholesale here.

---

## Asset Queue (PixelLab)

| Asset | Size | Status |
|-------|------|--------|
| sand, dune, mountain, rock, oasis, ruins, obsidian, river terrain | 64×64 | ✅ |
| castle, dungeon, goldmine objects | 64×64–128×128 | ✅ |
| armoured_warrior, enemy_scout units | 128×128 | ✅ |
| rider variants (archer, banner, knight, lance) | 128×128 | ✅ |
| road terrain tile | 128×128 | ✅ |
| Ushari, Sekhara SC portraits | 128×128 | ⬜ |
| new mine type objects (sawmill, quarry, obsidian vent) | 64×64 | ⬜ |
| unit sprites — all 6 faction rosters | 128×128 | ⬜ |
