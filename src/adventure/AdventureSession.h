#pragma once
#include "CampaignState.h"
#include "Scenario.h"
#include "Side.h"
#include "core/ResourceManager.h"
#include "core/TurnManager.h"
#include "hero/Hero.h"
#include "world/ObjectControl.h"
#include "world/TownState.h"
#include "world/WorldMap.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>
#include <map>
#include <optional>
#include <string>
#include <set>
#include <unordered_set>
#include <vector>

/*
 * AdventureSession — adventure-map rules with no rendering or input.
 *
 * Owns the calendar, the map's objects and their ownership, and the sides
 * (Side.h: each side's hero, movement points, fog of war, company, items).
 * A story map has one side; heroPos(), specials(), treasury() and the other
 * player accessors and actions always mean the active side.
 * The Godot slice drives it through the GDExtension bridge; raids_tests
 * exercises it directly. AdventureState (SDL) still has its own copy of
 * these rules and can migrate onto this class later.
 *
 * Movement uses weighted terrain cost (road 0.5, sand 1.0, dune 1.5, ...).
 * travel() walks as far along the route as the day's points allow and
 * stops; the rest of the route is left for the next day (HoMM3-style).
 *
 * Encounters (guards, old mines) block their hex until beaten. Travelling
 * into one stops the hero next to it and reports `encounter`; the caller
 * runs the battle and calls resolveEncounter(). A scenario may name its survey mine; legacy maps choose one at random.
 * Clearing it either wins or starts a scripted discovery.
 */
// Bonuses every troop stack of the hero's army fights with (commander's
// items, town buildings such as the Drill Yard).
struct ArmyBonus { int attack = 0, defense = 0, speed = 0; bool readiedShot = false; std::vector<std::string> itemPowers; };
class CombatEngine;
// AdventureSession::PoolCap and ::SkirmishOptions (outside the class: a default
// member initializer in a nested struct cannot serve the class's own default arguments).
enum class SkirmishPoolCap { None, Week, WeekT3, Off };
struct SkirmishStartOptions { std::vector<std::string> control; SkirmishPoolCap poolCap = SkirmishPoolCap::None; };

class AdventureSession {
public:
    static constexpr int   SIGHT_RADIUS       = 4;   // hero
    static constexpr int   OWNED_SIGHT_RADIUS = 2;   // owned towns and mines
    static constexpr float DEFAULT_MOVES      = Side::DEFAULT_MOVES;
    static constexpr int   STARTING_GOLD      = 2000;

    struct Encounter {
        std::string guardsJson = "[]";  // combat army, opaque to the session
        ResourcePool reward;            // paid on victory
        std::string item;               // item id granted on victory ("" = none)
        std::vector<std::string> items; // reward "items": more ids granted on victory (keepsakes)
        std::string layout = "field";   // battlefield (combat_layouts.json id); from the file, never saved
    };

    // What the last resolveEncounter() handed over: the reward (Warlord bonus
    // included), an old mine's loot, and items newly gained (one already
    // carried is not listed). Empty after a defeat, a retreat or a war-band.
    // xp: the experience the commander actually gained for the victory, after
    // the level cap (a war-band's too); 0 after a defeat. Not part of empty().
    // defenderXp: versus, what the defending side's commander gained for holding
    // (see "Versus"); 0 unless its hero stood there and won.
    struct Spoils {
        ResourcePool resources;
        std::vector<std::string> items;
        int xp = 0;
        int defenderXp = 0;
        bool empty() const {
            return items.empty() && std::all_of(resources.amounts.begin(), resources.amounts.end(),
                                                [](int n) { return n == 0; });
        }
    };

    // Outcome of clearing an old mine.
    enum class MineFind { None, Passage, Loot, Collapse };

    struct Step {
        HexCoord    cell;
        std::string capture;  // non-empty when this step took an object ("Desert Quarry")
        std::vector<HexCoord> revealed;  // cells explored for the first time on this step
        std::string found;    // what a visited site gave ("Wood Pile: +5 Wood"), "" if nothing
    };

    // One-time pickups: resource piles, campfires, artifacts and chests.
    // A chest offers a HoMM3 choice — gold, or experience for the companions.
    struct Pickup {
        ResourcePool reward;
        std::string  item;       // artifact item id ("" = none)
        int          xp = 0;     // tome: experience; chest: the experience alternative
        bool         chest = false;   // a choice of gold or experience (only if data gives it xp)
    };
    static constexpr int   WATCHTOWER_RADIUS = 9;
    static constexpr float STABLES_BONUS     = 3.0f;  // extra moves per day until week's end
    static constexpr int   LEARNING_XP       = 400;
    static constexpr int   TOME_XP           = 150;   // a war journal, read once

    // Loads the map + data registry and seeds ownership from map factionIds.
    // Hero starts at the map's "start" cell; without one, at the first player-owned
    // town (else first town, else first passable tile). With no carried state the
    // army is the triggers' start_army and the treasury its start_resources (if any).
    // encountersPath: optional JSON of guard armies + rewards (see data/maps/*.encounters.json).
    // seed picks the discovery mine unless the scenario names a survey_site.
    // triggersPath: optional Scenario script (quests, dialogue, clues).
    std::optional<std::string> start(const std::string& mapPath, const std::string& dataDir,
                                     const std::string& encountersPath = "", uint32_t seed = 0,
                                     const std::string& triggersPath = "");
    std::optional<std::string> start(WorldMap map, const std::string& dataDir,
                                     const std::string& encountersPath = "", uint32_t seed = 0,
                                     const std::string& triggersPath = "");
    // A campaign map: as above, then the carried state (flags, level cap and,
    // once carried, commander, army, items, companions, treasury) is applied
    // after the per-map reset and before the "start" triggers fire.
    std::optional<std::string> start(const std::string& mapPath, const std::string& dataDir,
                                     const std::string& encountersPath, uint32_t seed,
                                     const std::string& triggersPath, const CampaignState& carry);
    std::optional<std::string> start(WorldMap map, const std::string& dataDir,
                                     const std::string& encountersPath, uint32_t seed,
                                     const std::string& triggersPath, const CampaignState& carry);
    // A skirmish: the map's "skirmish" sides (WorldMap::skirmishSides(), two or
    // more), each with its own hero at its start cell, the roster it plays, the
    // same treasury and startingArmy(its roster). Side i plays faction 1 (i = 0)
    // or 2 + i: the map's factionId gives it towns and mines. No story, no
    // war-bands, no companion, no level cap below MAX_HERO_LEVEL. The sides take
    // turns (endTurn()) and fight each other; see "Versus" below.
    // options.control: who plays each side, by index: "human" or "ai". A side it
    // does not name ("" or too short a list) takes the map's ("skirmish" side
    // "control"), else the default: the first side a human, the others the computer.
    // options.poolCap: how much of a town's unhired recruit pool defends it
    // (hostilePool()). None: all of it; Week: at most one week's growth per
    // dwelling; WeekT3: the same, tiers 1-3 only; Off: none (the old rule).
    // What does not defend stays on offer. A measuring knob: the game plays None.
    using PoolCap = SkirmishPoolCap;
    using SkirmishOptions = SkirmishStartOptions;
    static constexpr const char* POOL_CAP_NAMES[] = {"none", "week", "week_t3", "off"};   // by PoolCap, in saves
    static std::optional<PoolCap> poolCapNamed(const std::string& name) {
        for (int i = 0; i < 4; ++i) if (name == POOL_CAP_NAMES[i]) return static_cast<PoolCap>(i);
        return std::nullopt;
    }
    std::optional<std::string> startSkirmish(const std::string& mapPath, const std::string& dataDir,
                                             const std::string& encountersPath = "", uint32_t seed = 0,
                                             const SkirmishOptions& options = {});
    std::optional<std::string> startSkirmish(WorldMap map, const std::string& dataDir,
                                             const std::string& encountersPath = "", uint32_t seed = 0,
                                             const SkirmishOptions& options = {});
    // What this map hands to the next: carried parts, flags, and this map's
    // stats in lastMap. The campaign position is the Campaign's to fill.
    CampaignState carryOut() const;

    // ── Story flags (the campaign's memory; carried and saved) ───────────────
    const Scenario::Json& flags() const { return m_flags; }
    void setFlag(const std::string& name, const Scenario::Json& value) { m_flags[name] = value; }
    // The map the ending names ("ending": {"next": id}); "" = next in order.
    std::string nextMap() const { return m_scenario.nextMap(); }

    // ── Movement ─────────────────────────────────────────────────────────────
    // Route from the hero to 'to', excluding the hero's own cell. Empty = no route.
    // It steps around encounters and guard zones; in a skirmish only those the
    // active side knows of (knownEncounter(), knownGuardZoneAt()): a hero in the
    // fog is no obstacle, and travel() runs into it (HoMM3).
    std::vector<HexCoord> route(const HexCoord& to) const;
    float stepCost(const HexCoord& cell) const;
    float routeCost(const std::vector<HexCoord>& path) const;
    // How many leading steps of 'path' today's points cover.
    int   affordableSteps(const std::vector<HexCoord>& path) const;
    // Moves the hero along the route as far as points allow. Stops beside an
    // uncleared encounter on the route; pendingEncounter() then names it.
    std::vector<Step> travel(const HexCoord& to);

    // ── Encounters ───────────────────────────────────────────────────────────
    bool isEncounter(const HexCoord& c) const;       // uncleared guard / old mine
    // HoMM3 zone of control: the neutral guard camp next to 'c' that attacks a
    // hero stepping there (old mines and war-bands do not). nullopt = none.
    std::optional<HexCoord> guardZoneAt(const HexCoord& c) const;
    // The same as the active side knows them (a story map: the truth). In sight,
    // the truth; out of sight, a camp or old mine as remembered (campSeen()) and a
    // site of another side last seen defended (siteSeen()); never another side's
    // hero, nor anything on ground it has not seen.
    bool knownEncounter(const HexCoord& c) const;
    std::optional<HexCoord> knownGuardZoneAt(const HexCoord& c) const;
    const Encounter* encounterAt(const HexCoord& c) const;
    std::optional<HexCoord> pendingEncounter() const { return m_pending; }
    // The fight about to start is not fought; the hero stays where travel stopped.
    void cancelEncounter() { m_pending.reset(); m_pendingAmbush = false; m_pendingZone = false; }
    // The story choice raised at this fight's "engage" is still open: the fight
    // waits for the answer (an option may withdraw the camp). resolveEncounter()
    // refuses while it holds (nothing changes, the fight stays pending).
    bool encounterAwaitsChoice() const;
    // Story: the named guard camp or old mine is gone (vanish / withdraw). Its hex
    // and zone of control clear and a fight pending with it is called off.
    // False = no standing encounter by that name.
    bool removeEncounter(const std::string& objectName);
    // Called after the battle. Victory clears the hex, pays the reward and moves the
    // hero onto it (spending its step cost). Returns what an old mine held.
    // bitten: rabies (see CombatEngine::kBiteChance); kept per unit id in the hero's army.
    struct Stack { std::string id; int count = 0; bool bitten = false; };
    MineFind resolveEncounter(bool victory, const std::optional<std::vector<Stack>>& enemySurvivors = std::nullopt);
    const Spoils& lastSpoils() const { return m_spoils; }
    bool won() const { return m_won; }
    std::optional<HexCoord> passageMine() const { return m_passage; }

    // ── Adventure sites (mills, stables, watchtowers, pickups, dwellings) ────
    const Pickup* pickupAt(const HexCoord& c) const;
    // Travel stops on a chest; the choice is made here (gold=false takes the xp).
    std::optional<HexCoord> pendingChest() const { return m_pendingChest; }
    std::string claimChest(bool gold);
    // True when a weekly site (mill, stables) was already used this week, or a
    // one-time site (watchtower, learning stone) was already visited.
    bool siteUsed(const HexCoord& c) const;

    // ── Army ─────────────────────────────────────────────────────────────────

    std::vector<Stack> army() const;
    // Replaces the hero's army (e.g. with combat survivors). Unknown ids are dropped.
    // Stacks of one id merge; the merged stack is bitten if any of them was.
    // At most Hero::ARMY_SLOTS (5) stacks ride: stacks of a sixth (or later) unit
    // are left out, logged to stderr, and returned (empty = everyone fit).
    std::vector<Stack> setArmy(const std::vector<Stack>& stacks);
    std::string unitName(const std::string& unitId) const;   // display name (the id if unknown)
    // Rabies: unit ids in the hero's army that carry a bite. A stack that dies
    // out (or leaves the army) loses its mark. Ending a day in a player-owned
    // town tends them all; endDay() then says so and tendedIn() names the town.
    bool isBitten(const std::string& unitId) const { return cur().bitten.count(unitId) > 0; }
    const std::string& tendedIn() const { return cur().tendedIn; }   // "" = no one tended last endDay()

    // ── Garrisons (HoMM3-style: troops left at an owned mine or town) ────────
    const std::vector<Stack>* garrison(const HexCoord& c) const;
    // Moves 'count' of a unit between the hero (standing there) and the site's garrison.
    // toGarrison=false moves them back. Returns an error, or nullopt.
    std::optional<std::string> transfer(const HexCoord& site, const std::string& unitId,
                                        int count, bool toGarrison);

    // ── Towns ────────────────────────────────────────────────────────────────
    // The roster (data faction id) of an owner with no side: the first side's
    // default for Faction::Player, the rival horde's for Faction::AI, else "".
    static std::string rosterFor(int owner);
    // The roster of an owner: its side's, or rosterFor() if it is no side.
    std::string rosterOf(int owner) const;
    // The roster a town builds and recruits from. In order: the map's (a town
    // object's "kind"); the one settled when a side first held it on a map of
    // several sides (it then keeps it under any owner); else its owner's.
    std::string townRoster(const HexCoord& c) const;
    const TownState* town(const HexCoord& c) const;
    // Recruit into the hero's army. Hero must stand in a town the player owns.
    // Returns an error message, or nullopt on success.
    std::optional<std::string> recruit(const HexCoord& town, const std::string& unitId, int count);

    // ── Town buildings (data/buildings.json) ─────────────────────────────────
    // One building per town per day, in any town the player holds (no hero
    // needed, as in HoMM3). A new dwelling brings its first week of recruits.
    std::optional<std::string> build(const HexCoord& town, const std::string& buildingId);
    // Why `buildingId` cannot be built in `town` right now ("" = it can).
    std::string buildBlocker(const HexCoord& town, const std::string& buildingId) const;
    bool canRecruitHere(const HexCoord& town, const std::string& unitId) const;   // dwelling built?
    double growthBonus(const HexCoord& town) const;      // best fort: 0, 0.5, 1.0
    int    townGold(const HexCoord& town) const;         // best hall's income (else the flat town income)
    bool   hasMarket() const;                            // a marketplace in any town the player holds
    int    armyAttackBonus() const { return armyBonus().attack; }

    // ── Commander's equipment (HoMM3 paper doll) ─────────────────────────────
    // Items the commander wears help every troop stack: +attack, +defence,
    // +speed. Unworn items sit in the backpack. A cursed item cannot be taken
    // off once worn. Slots: helm, amulet, armor, weapon, boots, trinket1, trinket2.
    bool itemUsedToday() const { return cur().itemDay == day(); }
    std::optional<std::string> useItem(const std::string& id);
    static const std::vector<std::string>& equipSlots();
    std::optional<std::string> equip(const std::string& itemId);
    std::optional<std::string> unequip(const std::string& slot);
    const std::map<std::string, std::string>& equipped() const { return cur().equipped; }
    std::vector<std::string> backpack() const;   // owned, not worn, not keepsakes (sorted)
    using ArmyBonus = ::ArmyBonus;
    ArmyBonus armyBonus() const;                  // worn items + buildings (e.g. Drill Yard)
    // Marketplace: sell `amount` of `give` for as much `get` as it buys.
    // Returns the amount received, or an error.
    struct TradeResult { int received = 0; std::string error; };
    TradeResult trade(Resource give, Resource get, int amount);
    static int tradeQuote(Resource give, Resource get, int amount);
    const ResourceManager& resources() const { return *m_resources; }
    // The last start() or loadState() succeeded (a failed one leaves a half-built session).
    bool started() const { return m_started; }

    // ── Story (Scenario hooks and effects) ───────────────────────────────────
    Scenario&       scenario()       { return m_scenario; }
    const Scenario& scenario() const { return m_scenario; }
    void revealArea(const HexCoord& center, int radius);
    void give(const ResourcePool& resources);
    // A house turns on the player: the named town/site flies the rival banner
    // and a war-band with 'army' rides out of it. Returns false if no such object.
    // hunts: the band rides for the hero and attacks whenever it reaches him,
    // whatever the odds (Rival::hunts); otherwise it picks goals as any war-band.
    bool betray(const std::string& objectName, const std::string& bandName, const std::vector<Stack>& army,
                bool hunts = false);
    // Every soldier of `unitId` in the hero's army and garrisons turns on the
    // player: they leave, form a war-band beside the hero and attack at once.
    // Returns how many turned (0 = none were hired, nothing happens).
    int turncoats(const std::string& unitId, const std::string& bandName);
    bool ambushFrom(const std::string& townName, const std::string& bandName, bool hunts = false);
    // Story "disband": every living war-band of that name leaves the map. No
    // battle, no experience, no "rival_beaten"; sites it took stay as they are.
    // A fight pending with it is called off. False if no such band is alive.
    bool disband(const std::string& bandName);
    // Rules out one wrong old mine not yet searched or ruled out; returns its name.
    std::optional<std::string> giveClue();
    const std::unordered_set<HexCoord>& ruledOut() const { return m_ruledOut; }
    // Every item the hero gains comes through addItem (story "item", pickups,
    // rewards, the bridge); every item that leaves through releaseItem. Both keep
    // the regalia ledger: story flags "holder.<piece>" (world.json "regalia").
    void addItem(const std::string& id);
    bool hasItem(const std::string& id) const { return cur().items.count(id) > 0; }
    // Story "take_item": the hero hands it over (taken off if worn) to 'to'
    // (a regalia piece's new holder; "" = "lost"). False = not carried.
    bool takeItem(const std::string& id, const std::string& to = "");
    // How many regalia pieces the hero carries (condition leaf "regalia").
    int regaliaCarried() const;
    // Keepsakes carried (items.json "kind": "keepsake"), sorted by id: read, never worn.
    std::vector<const WondrousItem*> keepsakes() const;
    // Story "open": [q, r] — a closed tile (map "passable": false, e.g. a
    // gatekeeper's bridge) becomes passable for the rest of this map. Saved,
    // not carried. False if the map has no such tile.
    bool openTile(const HexCoord& c);
    const std::unordered_set<HexCoord>& opened() const { return m_opened; }
    // The map's passability with the opened tiles applied (false off the map).
    bool passable(const HexCoord& c) const;
    const std::unordered_set<std::string>& items() const { return cur().items; }
    // Accept a scenario offer at the hero's current object. Error or nullopt.
    std::optional<std::string> acceptOffer(const std::string& id);
    int minesHeld() const { return minesHeld(cur().faction); }   // the active side's
    int minesHeld(int faction) const;

    // ── Hero growth (Specials.cpp) ───────────────────────────────────────────
    // The commander levels from the same experience as the companions, up to
    // MAX_HERO_LEVEL (then the campaign hands you a new hero). Experience is
    // rare off the battlefield: fights, quests and the odd war journal.
    static constexpr int MAX_HERO_LEVEL = 10;
    using HeroProgress = Side::HeroProgress;
    const HeroProgress& heroProgress() const { return cur().heroProgress; }
    // Each map caps the commander's level (campaign max_level, else MAX_HERO_LEVEL).
    // At the cap, experience past xpForLevel(cap) is lost, not banked; it is counted.
    int levelCap() const { return m_levelCap; }
    int capReachedDay() const { return cur().capReachedDay; }   // first day at the cap on this map, -1 = not yet
    int xpLostToCap() const { return cur().xpLostToCap; }
    // Experience a victory at 'c' would give (guards, old mines, war-bands); 0 = none.
    int encounterXp(const HexCoord& c) const;
    // Experience for the commander and every travelling companion (victories, story rewards).
    void grantXp(int xp);

    // The faction's paths (data/hero_tree.json). At level 2 the player chooses
    // one for good; every level then grants that path's skill for the level.
    // The Veined is the wildcard: shown, offered by the story, never chosen here.
    struct HeroEffects {
        int fieldworks = 0;
        int tactics = 0, attack = 0, defense = 0, moves = 0, sight = 0, gold = 0;
        double growth = 0;
        bool readiedShot = false;
    };
    struct TreeNode {
        int level = 0;
        std::string id, name, text;
        bool live = false;          // has an effect in the demo
        HeroEffects effect;
    };
    struct TreePath { std::string id, name, text; std::vector<TreeNode> nodes; };
    const std::vector<TreePath>& heroPaths() const { return m_paths; }
    const TreePath& wildcardPath() const { return m_wildcard; }
    const std::string& heroPath() const { return cur().path; }
    bool needsPath() const { return cur().path.empty() && cur().heroProgress.level >= 2; }
    std::optional<std::string> choosePath(const std::string& pathId);
    bool learned(const std::string& nodeId) const;
    HeroEffects heroEffects() const;          // everything the commander's skills add up to
    int fieldworkCapacity() const { return std::min(3, heroEffects().fieldworks); }
    const std::map<std::string, int>& fieldworkStock() const { return cur().fieldworkStock; }
    std::optional<std::string> buyFieldwork(const std::string& kind);
    int tacticsRank() const { return heroEffects().tactics; }   // stacks ordered first (0–3)
    // Level-ups since the last drain, for the UI's pop-up. skill "" = choose a path.
    using LevelUp = Side::LevelUp;
    std::vector<LevelUp> drainLevelUps();

    // ── Special characters (see Specials.cpp) ────────────────────────────────
    // Companions are units of faction "companion" in units.json (name, title,
    // upkeep, lines). At most MAX_RIDING ride with the hero; others govern a
    // town (stationed) or wait (departed with waiting = true).
    struct Ability { int level; std::string name, text; };
    using Special = Side::Special;
    static constexpr int MAX_RIDING = ArmyRule::MAX_SPECIALS;   // 2 companions ride with the hero (the flexible slots)
    static constexpr int WOUND_DAYS = 3;   // a companion who falls in battle is out this long
    static constexpr int SULK_DAYS  = 3;   // unpaid this long: abilities stop
    static constexpr int LEAVE_DAYS = 7;   // unpaid this long: the SC leaves
    const std::vector<Special>& specials() const { return cur().specials; }
    // Gone for now with their progression: left (story "leave", unpaid) or waiting.
    const std::vector<Special>& departedSpecials() const { return cur().departedSpecials; }
    static std::vector<Ability> abilitiesOf(const std::string& id);
    static int xpForLevel(int level);      // total xp needed to reach 'level'
    static int companionXpForLevel(const std::string& id, int level);
    static int upkeepFor(int level);       // the standard wage table, gold per day
    // This companion's wage: the table scaled by its units.json "upkeep" (0 = none).
    int upkeepOf(const Special& sc) const;
    // What a companion says at a moment ("join", "unpaid", "paid", "leaves",
    // "wounded"): units.json "lines", else a neutral default ("join": none).
    std::string companionLine(const std::string& id, const std::string& moment) const;
    bool hasAbility(const std::string& abilityName) const;  // active on an SC travelling with the hero
    int  ridingCount() const;              // companions travelling with the hero (not stationed)
    // A companion joins (story "join"; a departed or waiting one comes back with
    // her progression). If that makes three riding, the story choice "Who stays
    // behind?" opens ({"id": "stay_behind", "kind": "party", "newcomer": id,
    // options: one per riding companion and the newcomer, essential companions
    // left out, each {"id": companion id, "then": [{"stay_behind": id}]}}).
    // Adventure waits for the answer; until then three ride, and battles field two.
    void joinSpecial(const std::string& id);
    void leaveSpecial(const std::string& id);  // retain progression for a later reunion
    // The companion stops riding: she governs the nearest town the player holds
    // (hex distance from the hero), else waits off the map (departed, waiting) until
    // the story brings her back. Pushes a "party" story event. False = no such rider.
    bool stayBehind(const std::string& id);
    void completeChapter(const std::string& returnTo = "");
    std::string departureRoute() const;
    bool rivalMobilized() const;
    bool isWounded(const Special& sc) const { return day() < sc.woundedUntil; }
    // Companions who ride into the hero's next battle: travelling, unwounded, paid;
    // at most MAX_RIDING of them (the earliest to join).
    // A class character also brings the branches it chose and its unpaid morale cut (percent).
    struct Companion { std::string id; int level = 1; std::vector<std::string> branches; int moraleCut = 0; };
    std::vector<Companion> battleCompanions() const;
    // After a battle: each fallen companion is wounded for WOUND_DAYS, or lost
    // for good if the battle was lost as well.
    void companionsFell(const std::vector<std::string>& fallen, bool battleLost);
    // stay=false recalls (refused while MAX_RIDING already ride). A class character
    // hired at a hall rides with the hero and governs nowhere.
    std::optional<std::string> station(const std::string& id, bool stay);
    int upkeepPerDay() const;

    // ── The hall: class characters for hire (sc_classes.json; Specials.cpp) ──
    // A town building with "hiresSpecials" (buildings.json) offers the classes of
    // the town's roster (townRoster()) to whoever holds the town. The hero stands
    // in the town to hire or revive; the character rides in a flexible slot
    // (ArmyRule: at most MAX_RIDING, troop stacks and characters at most SLOTS
    // together; in a skirmish the hero carries stackRoom() troop stacks). A side
    // has one character of each class at most; two sides may each have their own.
    // Every price is a resource pool. Hire: the class's "cost". Wage, a day:
    // wageOf(); paid at the turn of the day after the income (a skirmish; on a
    // story map at endDay() with the companions), in hire order, each in full or
    // not at all. Unpaid days in a row (sc_classes.json "hall", ScHallRules,
    // defaults by the user 2026-11-16): 1 → attack and defence -10% in battle,
    // 2 → -25%, 3 → it leaves for its hall and may be hired again at the full
    // price, with its level and choices. A paid day clears the count. A character
    // that falls in battle (or rides with a hero who is beaten) goes back to its
    // hall: it can be revived after reviveDays (3) for reviveFee() (by level),
    // keeping its level and choices. (Characters carry no gear on the map yet;
    // when they do, falling or leaving loses it.)
    struct HallOffer {
        enum class State { Available, Riding, Waiting, Ready };
        std::string  id, name, title, style;
        State        state = State::Available;
        int          level = 1;        // a character already hired before keeps its level
        ResourcePool price;            // Available: the hire price; Waiting, Ready: the revive fee
        ResourcePool wage;             // the day's wage at its level
        int          daysLeft = 0;     // Waiting: days until it may be revived
        int          unpaidDays = 0;   // Riding
        std::string  blocker;          // why the active side cannot take it now ("" = it can)
    };
    static const char* hallStateName(HallOffer::State state);
    bool hasHall(const HexCoord& town) const;       // a hall stands there and the active side holds it
    std::vector<HallOffer> hallOffer(const HexCoord& town) const;   // empty = no such hall
    std::optional<std::string> hireSpecial(const HexCoord& town, const std::string& classId);
    std::optional<std::string> reviveSpecial(const HexCoord& town, const std::string& classId);
    const std::vector<Special>& atHall() const { return cur().hall; }   // the active side's, fallen or left
    const Side::HallLedger& hallLedger(int side) const { return m_sides.at(side).hallLedger; }
    bool isClassCharacter(const std::string& id) const;
    ResourcePool wageOf(const Special& sc) const;   // a class character's day's wage (a companion's: upkeepOf() in gold)
    ResourcePool wagesPerDay() const;               // every riding character of the active side, by wageOf()
    ResourcePool reviveFee(const std::string& classId, int level) const;
    int moraleCut(const Special& sc) const;         // percent off attack and defence for unpaid days (0 = paid)
    // A class character's open choice: the two options of the first choice node at
    // or below its level that it has not answered (empty = none). Until it chooses,
    // it fights at the level below that node (fieldLevel(); 0 = cannot fight).
    std::vector<std::string> openChoice(const Special& sc) const;
    int fieldLevel(const Special& sc) const;
    std::optional<std::string> chooseBranch(const std::string& specialId, const std::string& branchId);
    // A class character's strength on the scale of power() (one figure, its level's growth).
    double specialPower(const std::string& classId, int level) const;
    // Troop stacks the active side's hero may carry: Hero::STORY_STACKS on a story
    // map; in a skirmish ArmyRule::stackRoom(characters riding).
    int stackRoom() const;

    // ── Combat tips (data/combat_tips.json, see combat/CombatTips.h) ────────
    // Tips already shown, once per campaign: saved, and carried map to map.
    const std::set<std::string>& shownTips() const { return m_shownTips; }
    void markTipShown(const std::string& tipId) { if (!tipId.empty()) m_shownTips.insert(tipId); }
    // The campaign map this session plays ("1.0"; "" = a map started on its own).
    const std::string& campaignMap() const { return m_campaignMap; }

    // ── Rivals (Shariw AI, see Rivals.cpp) ───────────────────────────────────
    struct Rival {
        int                id = 0;
        std::string        name;
        HexCoord           pos;
        HexCoord           home;
        std::vector<Stack> army;
        double             startPower = 0;
        bool               alive = true;
        std::string        goal;      // what it is doing, for debugging/tests
        bool               hunts = false;  // rides for the hero, whatever the odds (saved)
    };
    struct RivalMove { int id; std::vector<HexCoord> path; };
    static constexpr int RIVAL_START_DAY = 3;    // war-bands ride from this day
    static constexpr int SECOND_BAND_DAY = 10;
    const std::vector<Rival>&     rivals() const { return m_rivals; }
    const std::vector<RivalMove>& lastRivalMoves() const { return m_rivalMoves; }
    const Rival* rivalAt(const HexCoord& c) const;
    // True when the pending encounter is a war-band attacking the hero (hero defends).
    bool pendingIsAmbush() const { return m_pendingAmbush; }
    bool lost() const { return m_lost; }
    const std::string& lostReason() const { return m_lostReason; }
    // Battle strength estimate used by the AI to pick fights.
    double power(const std::vector<Stack>& army) const;
    struct AutoResult {
        bool attackerWon = false;
        std::vector<Stack> attacker, defender;
        std::vector<std::string> fallen;   // attacker companions who fell
        std::vector<std::string> defenderFallen;   // the defender's (autoResolve() only: autoBattle() gives it none)
    };
    // Resolves a battle with no player involvement (AI vs guards) using the real
    // engine; `companions` fight on the attacking side (at most MAX_RIDING, and
    // at most five troop stacks a side). `watch`, if set, sees the engine at the
    // start and after every turn (demo_bot's combat tips). `layout` is a
    // combat_layouts.json id (unknown or "field": the open field). The dice come
    // from the session seed and the number of auto-battles so far (saved), so a
    // seeded session replays the same battles.
    AutoResult autoBattle(const std::vector<Stack>& attacker, const std::vector<Stack>& defender,
                          const std::vector<Companion>& companions = {}, ArmyBonus attackerBonus = {},
                          const std::function<void(const CombatEngine&)>& watch = nullptr,
                          const std::string& layout = "field");
    // Runs the Shariw turn now (endDay calls this; exposed for tests).
    void runRivals();
    uint32_t seed() const { return m_seed; }   // the session's dice (start())

    // ── Save / load (SessionSave.cpp) ────────────────────────────────────────
    // Only sessions started from files can be saved (the save names them).
    Scenario::Json saveState() const;
    std::optional<std::string> loadState(const Scenario::Json& save);

    // ── Calendar ─────────────────────────────────────────────────────────────
    // Applies income, weekly growth, resets movement. Returns the event text ("" if none).
    // In a skirmish this is endTurn() (its event, or why it was refused).
    std::string endDay();
    int day()       const { return m_turns.day(); }
    int week()      const { return m_turns.week(); }
    int dayOfWeek() const { return m_turns.dayOfWeek(); }
    int month()     const { return m_turns.month(); }

    // ── State ────────────────────────────────────────────────────────────────
    const WorldMap&     map()       const { return m_map; }
    const HexCoord&     heroPos()   const { return cur().hero.pos; }
    float               moves()     const { return cur().moves; }
    float               movesMax()  const { return cur().movesMax; }
    const ResourcePool& treasury()  const { return treasury(m_active); }
    ResourcePool        dailyIncome() const { return dailyIncome(cur().faction); }   // the active side's
    ResourcePool        dailyIncome(int faction) const;
    int                 owner(const HexCoord& c) const;
    const ObjectControlMap& control() const { return m_control; }

    // ── Sides ────────────────────────────────────────────────────────────────
    // start() makes one side (index 0, Faction::Player). Each side's treasury
    // and sites are its faction's (TurnManager, control()). Outside a skirmish
    // there is no turn order: endDay() ends the active side's day and turns the
    // shared calendar.
    int         sideCount()  const { return static_cast<int>(m_sides.size()); }
    int         activeSide() const { return m_active; }
    const Side& side(int i)  const { return m_sides.at(i); }
    // false = no such side, or the side may not change now: a battle or a chest
    // is pending, or this is a skirmish (there the turn order decides: endTurn()).
    bool        setActiveSide(int i);
    // A further side: its own hero at 'start', a new faction with the first
    // side's starting treasury, and the roster it plays. Towns the map gives
    // its faction get their buildings and first recruits now. Returns its
    // index; the active side stays. Saved with the session.
    // -1 = not started, 'start' is off the map, or no data has that roster.
    int         addSide(const HexCoord& start, const std::string& roster = Side::DEFAULT_ROSTER);
    const ResourcePool& treasury(int side) const { return m_turns.faction(m_sides.at(side).faction).treasury; }
    std::vector<Stack>  army(int side) const;
    int                 sideOf(int faction) const;          // index of the side with that faction id, -1 = none

    // ── Versus (a skirmish: startSkirmish()) ─────────────────────────────────
    // Turn order: the sides act one after another in index order. endTurn()
    // hands over to the next side not defeated; when the last has ended, the day
    // turns once: every living side pays its wages and takes its income, the
    // calendar moves (weekly growth, the month's event), and every living side
    // gets its movement back and its bitten tended. Refused (error set, nothing
    // changes) while a battle or a chest choice is pending, and once there is a
    // winner. Outside a skirmish endTurn() is endDay().
    //
    // Fighting: the active side's hero attacks by travelling into another side's
    // hero, or into a town or mine another side holds with a garrison; that is a
    // pending encounter like any other (encounterAt() gives the defenders: the
    // hero's army and the garrison together; pendingDefender() says whose).
    // resolveEncounter(victory, defenders left) settles it: the attacker's own
    // losses come through setArmy() as ever. Won: the garrison is gone, a hero
    // there is beaten, the attacker moves in and takes the site. Lost (or broken
    // off): the defenders keep what was left and the attacker's hero is beaten.
    // A town's unhired troops defend it: the recruits waiting in a town or map
    // dwelling another side holds (its recruit pool, each unit at the count on
    // offer) fight beside the hero and garrison there, or alone; a site with
    // recruits is never walked into. Their survivors go back on offer; if the
    // defender falls they have died with it and the captor finds the pool empty
    // until the next weekly growth. Neutral sites keep no such guard.
    // A site of another side with no garrison and no recruits is taken by
    // walking in; a hero with no troops is beaten by walking onto it, and cannot attack.
    //
    // Both armies of a pending battle (pendingBattle()). The attacker is the
    // active side: its army, its battleCompanions() and its armyBonus(). A
    // defending side gets the same: where its hero stands in the fight, its
    // companions and its whole army bonus (buildings, skills, items); a garrison
    // alone has no commander, so only what its side's buildings give. Neutral
    // guards and war-bands (side -1) have neither.
    // Recruits alone fight as a garrison does: their side's buildings, no
    // commander. A battle fields ArmyRule::stackRoom(companions) troop stacks a
    // side. A hero, a garrison and the recruits together may hold more kinds of
    // soldier than that: the hero's and garrison's stacks first, then the
    // recruits'; within each the strongest (power(), then id) fight, the rest
    // are heldBack. If the defender wins they stand untouched; if it loses they
    // are lost with the garrison, the recruits and the hero. encounterAt() and
    // encounterXp() count only the stacks that fight.
    struct BattleSide {
        int                    side = -1;      // -1 = neutral guards or a war-band
        bool                   hero = false;   // its hero is in the fight
        std::vector<Stack>     army;           // the stacks that fight
        std::vector<Stack>     heldBack;       // a defending side's stacks beyond the battle's room
        std::vector<Companion> companions;
        ArmyBonus              bonus;
    };
    struct PendingBattle {
        HexCoord    cell;
        std::string layout = "field";
        BattleSide  attacker, defender;
    };
    std::optional<PendingBattle> pendingBattle() const;   // nullopt = no battle pending
    // The whole result of the pending battle in one call, whoever played it:
    // the attacker's survivors (as setArmy()), companions fallen on either side
    // (as companionsFell(): the loser's are lost), then resolveEncounter() with
    // the defenders left. A defending side whose hero stood there and won gains
    // the experience an attacker would have for beating that army (the attacker's
    // strength as the battle was joined; lastSpoils().defenderXp).
    struct BattleOutcome {
        bool attackerWon = false;
        std::vector<Stack> attacker, defender;                     // survivors of the stacks that fought
        std::vector<std::string> attackerFallen, defenderFallen;   // companions who fell
    };
    MineFind resolveBattle(const BattleOutcome& outcome);
    // Fights the pending battle here with autoBattle()'s engine and dice, both
    // sides with their companions and bonus, and settles it with resolveBattle().
    // nullopt = nothing pending, or its story choice is still open.
    std::optional<BattleOutcome> autoResolve();
    // A rehearsal: the same engine fights the two armies with dice drawn from the
    // session seed and `trial`, and nothing changes (no losses, and the count of
    // auto-battles, so the war's own dice, stands). How SideAI judges a fight:
    // power() misjudges many small soldiers against a few large beasts.
    AutoResult trialBattle(const BattleSide& attacker, const BattleSide& defender, uint32_t trial,
                           const std::string& layout = "field") const;
    // Who plays a side (set at startSkirmish(), saved). The session never moves
    // a side itself: SideAI (SideAI.h) plays the computer's turn through the
    // same calls a human makes, and a battle it raises against a human's side
    // stays pending until the human has played the defence (resolveBattle()).
    bool sideIsAI(int i) const { return m_sides.at(i).ai; }
    // Whose eyes a client should show the map through: the active side if a
    // human plays it; else the human defending the pending battle; else the last
    // human to have moved before the active side; the active side if no human plays.
    int  viewSide() const;
    // Calls fn() with `side` as the active side, then puts the turn back: a look
    // through another side's eyes (its fog, treasury, army). Read-only use.
    template <typename Fn> auto viewedBy(int side, Fn&& fn) const {
        struct Restore { int& slot; int was; ~Restore() { slot = was; } } restore{m_active, m_active};
        m_active = side;
        return fn();
    }

    // A beaten hero is off the map with no troops. At the start of its side's
    // next turn it stands in the first town (map order) the side holds; a side
    // with a beaten hero and no town is defeated and skipped from then on. The
    // last side not defeated is the winner(). won() and lost() are the story's
    // and stay false in a skirmish.
    bool versus() const { return m_versus; }
    struct TurnEnd {
        std::string error;       // "" = the turn ended
        std::string event;       // the new day's news, for the side now active ("" = none, or no new day)
        bool        newDay = false;
    };
    TurnEnd endTurn();
    bool sideDefeated(int i) const { return m_sides.at(i).defeated; }
    int  winner() const;                                    // side index; -1 = undecided, or no skirmish
    int  townsHeld(int faction) const;
    // The side defending the pending battle (-1 = none pending, or neutral guards or a war-band).
    int  pendingDefender() const;
    // What a side's hero musters at a skirmish start: one week's growth of every
    // troop of the roster that needs no building or only a starting one.
    std::vector<Stack> startingArmy(const std::string& roster) const;

    // ── Fog of war ───────────────────────────────────────────────────────────
    // A neutral guard camp or old mine as the active side last saw it: its guards
    // (the encounter file's JSON). Null = never seen, or seen to be gone. What a
    // player remembers of the fog; the truth is encounterAt().
    const std::string* campSeen(const HexCoord& c) const {
        auto it = cur().campsSeen.find(c);
        return it == cur().campsSeen.end() ? nullptr : &it->second;
    }
    // Another side's hero as the active side last saw it (null = never): Side::Sighting.
    const Side::Sighting* heroSeen(int side) const {
        auto it = cur().heroesSeen.find(side);
        return it == cur().heroesSeen.end() ? nullptr : &it->second;
    }
    // A site (town, mine, dwelling) another side held as the active side last saw it: its
    // defenders (defenceAt()) then. Null = never seen so, or seen since to be no
    // other side's. Kept while out of sight, renewed while in it.
    const Side::SiteSighting* siteSeen(const HexCoord& c) const {
        auto it = cur().sitesSeen.find(c);
        return it == cur().sitesSeen.end() ? nullptr : &it->second;
    }
    // Versus: who the active side would fight at 'c', with their companions and
    // bonus, as a battle there would field them (pendingBattle()'s defender; army
    // empty = nobody). The truth, as encounterAt() is: a fair caller asks only of a cell in sight.
    BattleSide defenceAt(const HexCoord& c) const { return defendersAt(c); }
    PoolCap poolCap() const { return m_poolCap; }   // the skirmish's SkirmishOptions::poolCap
    bool isVisible (const HexCoord& c) const { return cur().visible.count(c)  > 0; }
    bool isExplored(const HexCoord& c) const { return cur().explored.count(c) > 0; }
    const std::unordered_set<HexCoord>& visible()  const { return cur().visible; }
    const std::unordered_set<HexCoord>& explored() const { return cur().explored; }

private:
    Side&         cur()       { return m_sides[m_active]; }
    const Side&   cur() const { return m_sides[m_active]; }
    ResourcePool& coffers()   { return m_turns.faction(cur().faction).treasury; }   // the active side's treasury
    Scenario::Json sideJson(const Side& side) const;        // SessionSave.cpp: one side, in the save's own keys
    void loadSide(const Scenario::Json& saved);             // into the active side
    void loadSideMoves(const Scenario::Json& saved);        // last: needs the towns, the day and the company
    bool knownRoster(const std::string& roster) const;      // some unit or building of the data has it
    void settleRosters();                                   // several sides: a side's town keeps its roster from now on
    std::optional<std::string> startMap(WorldMap map, const std::string& dataDir, const std::string& encountersPath,
                                        uint32_t seed, const std::string& triggersPath, const CampaignState* carry,
                                        bool versus = false, const SkirmishOptions& options = {});
    // Versus (the active side's view): another side's hero standing at 'c' (-1 = none),
    // and the garrison of a site another side holds there (null = none; a war-band castle's too).
    int  enemyHeroAt(const HexCoord& c) const;
    const std::vector<Stack>* hostileGarrison(const HexCoord& c) const;
    // Versus: the recruits on offer in a town or dwelling another side holds that
    // defend it (m_poolCap), by id (empty = none, or no skirmish).
    std::vector<Stack> hostilePool(const HexCoord& c) const;
    // Versus: a site another side holds with a garrison or recruits to defend it.
    bool sideHeld(const HexCoord& c) const { return m_versus && (hostileGarrison(c) || !hostilePool(c).empty()); }
    BattleSide defendersAt(const HexCoord& c) const;       // who the active side would fight at 'c' (army empty = nobody)
    ArmyBonus  sideBonus(bool commander) const;            // the active side's buildings; with its commander, skills and items too
    AutoResult autoFight(const BattleSide& attacker, const BattleSide& defender, uint32_t dice,
                         const std::function<void(const CombatEngine&)>& watch, const std::string& layout) const;
    uint32_t nextBattleDice() { return (m_seed ^ 0xA511E9B3u) + 0x9E3779B9u * ++m_autoBattles; }
    void resolveSideBattle(const HexCoord& cell, bool victory, const std::optional<std::vector<Stack>>& enemySurvivors);
    void beatHero(int side, int witness);       // witness: the side that beat it, told so (Side::Sighting::beaten); -1 = none
    void settleDefeats();                        // a beaten hero and no town: defeated
    void passTurn(TurnEnd& out);                 // to the next living side; turns the day after the last
    std::string turnDay();                       // versus: the day's reckoning for every living side
    std::string tendBitten();                    // the active side's night in a town of its own ("" = none tended)
    void applyCarry(const CampaignState& carry);
    // The item leaves the hero (taken off if worn); a regalia piece goes to 'to' ("" = "lost").
    bool releaseItem(const std::string& id, const std::string& to);
    // Fills every regalia holder flag not yet set: "hero" if carried, else world.json's holder.
    void seedRegalia();
    void capXp();                                // enforce the level cap on the commander's experience
    std::optional<std::string> loadEncounters(const std::string& path);
    void growTown(const HexCoord& c);
    void ensureBuildings(const HexCoord& c);   // a town the player gains starts with the faction's starting set
    ResourcePool extraIncome(int faction) const; // beyond TurnManager's flat mine/town income
    void fireSightings(const std::vector<HexCoord>& revealed);
    void spawnRival(const HexCoord& town, int band);
    std::string visitSite(const HexCoord& cell);
    std::string collect(const HexCoord& cell, bool gold);
    void rivalTurn(Rival& r);
    void rivalRecruit(Rival& r);
    void rivalBuild();
    std::vector<HexCoord> rivalRoute(const Rival& r, const HexCoord& to) const;
    float rivalStepCost(const HexCoord& c) const;
    std::vector<Stack> guardsOf(const HexCoord& c) const;
    void report(const std::string& speaker, const std::string& text);
    std::string adviser() const;   // who reports news: Ushari once she rides with you
    void loadHeroTree(const std::string& path);
    // Puts the companion with the hero (from the departed/waiting list, else from
    // units.json): no line, no limit. Null if unknown or already riding.
    Special* addSpecial(const std::string& id);
    void askWhoStaysBehind(const std::string& newcomer);
    void payUpkeep();
    const SCClassDef* classOf(const std::string& id) const;
    // A class character leaves the company for its hall: fallen (wait, then revive) or left unpaid.
    void sendToHall(Side& side, std::vector<Special>::iterator it, bool fell);
    std::string hallBlocker(const HexCoord& town, const SCClassDef& cls, bool revive) const;
    float movesBonus() const;
    int   sightBonus() const;
    void recomputeVisibility();
    void revealFrom(const HexCoord& origin, int radius);
    std::string enter(const HexCoord& cell);

    WorldMap                         m_map;
    std::unique_ptr<ResourceManager> m_resources;
    bool                             m_started = false;   // see started()
    TurnManager                      m_turns;
    std::vector<Side>                m_sides = std::vector<Side>(1);   // never empty
    mutable int                      m_active = 0;       // index into m_sides (mutable: viewedBy() looks through another side and puts it back)
    bool                             m_versus = false;   // a skirmish: see startSkirmish()
    PoolCap                          m_poolCap = PoolCap::None;   // SkirmishOptions::poolCap
    ObjectControlMap                 m_control;
    TownStateMap                     m_towns;
    std::unordered_map<HexCoord, Encounter> m_encounters;  // uncleared only
    std::unordered_map<HexCoord, MineFind>  m_mineFinds;   // old mine contents
    std::optional<HexCoord>          m_pending;
    double                           m_pendingPower = 0;   // the attacker's power() as the pending battle was joined (saved in a skirmish)
    std::optional<HexCoord>          m_passage;
    bool                             m_won = false;
    Scenario                         m_scenario;
    std::unordered_set<HexCoord>     m_ruledOut;
    Spoils                           m_spoils;     // from the last resolveEncounter()
    std::unordered_set<HexCoord>     m_opened;     // tiles the story opened ("open")
    std::unordered_map<HexCoord, std::vector<Stack>> m_garrisons;
    std::set<std::string>            m_shownTips;    // combat tips shown this campaign
    std::string                      m_campaignMap;  // campaign map id ("" = none)
    int                              m_levelCap = MAX_HERO_LEVEL;
    Scenario::Json                   m_flags = Scenario::Json::object();
    std::vector<TreePath>            m_paths;
    TreePath                         m_wildcard;
    struct StartArgs { std::string map, data, encounters, triggers; uint32_t seed = 0; };
    std::optional<StartArgs>         m_startArgs;   // set when started from files
    uint32_t                         m_seed = 0;         // from start(): the session's dice
    uint32_t                         m_autoBattles = 0;  // autoBattle() calls so far; with m_seed, the next battle's seed
    std::vector<Rival>               m_rivals;
    std::vector<RivalMove>           m_rivalMoves;
    bool                             m_pendingAmbush = false;
    bool                             m_pendingZone = false;  // guard attacked from its zone of control
    bool                             m_lost = false;
    std::string                      m_lostReason;
    mutable Encounter                m_rivalEncounter;  // synthesized for encounterAt()
    std::unordered_map<HexCoord, Pickup> m_pickups;        // uncollected only
    std::unordered_map<HexCoord, int>    m_siteWeek;       // weekly sites: week last used
    std::optional<HexCoord>              m_pendingChest;
};
