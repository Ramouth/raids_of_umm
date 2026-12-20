#include "AdventureSession.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <queue>
#include <map>
#include <random>
#include <set>

namespace {

bool isCapturable(ObjType t) {
    switch (t) {
        case ObjType::Town:
        case ObjType::GoldMine:
        case ObjType::CrystalMine:
        case ObjType::Sawmill:
        case ObjType::Quarry:
        case ObjType::ObsidianVent:
        case ObjType::Dwelling:
            return true;
        default:
            return false;
    }
}

bool isEncounterType(ObjType t) {
    return t == ObjType::Guard || t == ObjType::OldMine;
}

bool blocksSight(Terrain t) {
    return t == Terrain::Mountain || t == Terrain::Wall;
}

// HoMM3-sized defaults; <map>.encounters.json "pickups" overrides them by name.
// Unlike HoMM3, experience is rare off the battlefield: chests hold gold, and
// only a "tome" (a war journal) teaches.
AdventureSession::Pickup defaultPickup(const MapObjectDef& obj) {
    AdventureSession::Pickup p;
    const std::string& k = obj.kind;
    if (obj.type == ObjType::Artifact) { p.item = k; return p; }
    if (k == "chest")         p.reward[Resource::Gold] = 1000;
    else if (k == "tome")     p.xp = AdventureSession::TOME_XP;
    else if (k == "campfire") { p.reward[Resource::Gold] = 400; p.reward[Resource::Wood] = 3; }
    else if (k == "wood")     p.reward[Resource::Wood] = 6;
    else if (k == "stone")    p.reward[Resource::Stone] = 6;
    else if (k == "obsidian") p.reward[Resource::Obsidian] = 3;
    else if (k == "crystal")  p.reward[Resource::Crystal] = 3;
    else                      p.reward[Resource::Gold] = 750;
    return p;
}

std::string describe(const ResourcePool& pool) {
    std::string out;
    for (int i = 0; i < RESOURCE_COUNT; ++i) {
        if (pool.amounts[i] <= 0) continue;
        if (!out.empty()) out += ", ";
        out += "+" + std::to_string(pool.amounts[i]) + " " + std::string(resourceName(static_cast<Resource>(i)));
    }
    return out;
}

} // namespace

std::optional<std::string> AdventureSession::start(const std::string& mapPath,
                                                   const std::string& dataDir,
                                                   const std::string& encountersPath,
                                                   uint32_t seed,
                                                   const std::string& triggersPath) {
    WorldMap map;
    if (auto err = map.loadJson(mapPath)) return err;
    auto err = startMap(std::move(map), dataDir, encountersPath, seed, triggersPath, nullptr);
    if (!err) m_startArgs = StartArgs{mapPath, dataDir, encountersPath, triggersPath, seed};
    return err;
}

std::optional<std::string> AdventureSession::start(WorldMap map, const std::string& dataDir,
                                                   const std::string& encountersPath,
                                                   uint32_t seed,
                                                   const std::string& triggersPath) {
    return startMap(std::move(map), dataDir, encountersPath, seed, triggersPath, nullptr);
}

std::optional<std::string> AdventureSession::start(const std::string& mapPath, const std::string& dataDir,
                                                   const std::string& encountersPath, uint32_t seed,
                                                   const std::string& triggersPath, const CampaignState& carry) {
    WorldMap map;
    if (auto err = map.loadJson(mapPath)) return err;
    auto err = startMap(std::move(map), dataDir, encountersPath, seed, triggersPath, &carry);
    if (!err) m_startArgs = StartArgs{mapPath, dataDir, encountersPath, triggersPath, seed};
    return err;
}

std::optional<std::string> AdventureSession::start(WorldMap map, const std::string& dataDir,
                                                   const std::string& encountersPath, uint32_t seed,
                                                   const std::string& triggersPath, const CampaignState& carry) {
    return startMap(std::move(map), dataDir, encountersPath, seed, triggersPath, &carry);
}

std::optional<std::string> AdventureSession::startSkirmish(const std::string& mapPath, const std::string& dataDir,
                                                           const std::string& encountersPath, uint32_t seed,
                                                           const SkirmishOptions& options) {
    WorldMap map;
    if (auto err = map.loadJson(mapPath)) return err;
    auto err = startMap(std::move(map), dataDir, encountersPath, seed, "", nullptr, true, options);
    if (!err) m_startArgs = StartArgs{mapPath, dataDir, encountersPath, "", seed};
    return err;
}

std::optional<std::string> AdventureSession::startSkirmish(WorldMap map, const std::string& dataDir,
                                                           const std::string& encountersPath, uint32_t seed,
                                                           const SkirmishOptions& options) {
    return startMap(std::move(map), dataDir, encountersPath, seed, "", nullptr, true, options);
}

std::optional<std::string> AdventureSession::startMap(WorldMap map, const std::string& dataDir,
                                                      const std::string& encountersPath, uint32_t seed,
                                                      const std::string& triggersPath, const CampaignState* carry,
                                                      bool versus, const SkirmishOptions& options) {
    m_started = false;
    auto resources = std::make_unique<ResourceManager>();
    if (auto err = resources->load(dataDir)) return err;

    m_map       = std::move(map);
    m_resources = std::move(resources);
    m_turns.init(STARTING_GOLD);
    m_control.clear();
    m_towns.clear();
    auto worn = std::move(m_sides.front().equipped);   // as before the sides: a restart never cleared it
    m_sides.assign(1, Side{});
    m_active = 0;
    m_versus = versus;
    m_poolCap = versus ? options.poolCap : PoolCap::None;
    std::vector<bool> computer;     // versus: who plays each side (options, else the map, else the default)
    if (versus) {                    // the map's sides: the first is side 0, the others join once the map stands
        const auto& sides = m_map.skirmishSides();
        if (sides.size() < 2) return "This map names no skirmish sides (\"skirmish\": two \"sides\" at least).";
        for (size_t i = 0; i < sides.size(); ++i) {
            const std::string who = "Skirmish side " + std::to_string(i + 1);
            std::string control = i < options.control.size() ? options.control[i] : std::string{};
            if (control.empty()) control = sides[i].control;
            if (!control.empty() && control != "human" && control != "ai")
                return who + ": control is \"human\" or \"ai\", not '" + control + "'.";
            computer.push_back(control.empty() ? i > 0 : control == "ai");
            if (!m_map.tileAt(sides[i].start)) return who + " starts off the map.";
            if (!knownRoster(sides[i].roster))
                return who + ": no units or buildings have the roster '" + sides[i].roster + "'.";
            for (size_t j = 0; j < i; ++j)
                if (sides[j].start == sides[i].start) return who + " starts where another side does.";
        }
        cur().roster = sides.front().roster;
    } else {
        cur().equipped = std::move(worn);
    }
    m_encounters.clear();
    m_mineFinds.clear();
    m_pending.reset();
    m_pendingPower = 0;
    m_passage.reset();
    m_won = false;
    m_ruledOut.clear();
    m_spoils = {};
    m_opened.clear();
    m_scenario = Scenario{};
    m_rivals.clear();
    m_rivalMoves.clear();
    m_garrisons.clear();
    m_shownTips.clear();
    m_campaignMap.clear();
    m_levelCap = MAX_HERO_LEVEL;
    m_flags = Scenario::Json::object();
    loadHeroTree(dataDir + "/hero_tree.json");   // no file: no paths
    m_startArgs.reset();
    m_seed = seed;
    m_autoBattles = 0;
    m_pendingAmbush = false;
    m_lost = false;
    m_lostReason.clear();
    m_pickups.clear();
    m_siteWeek.clear();
    m_pendingChest.reset();

    if (!triggersPath.empty())
        if (auto err = m_scenario.load(triggersPath)) return err;

    const MapObjectDef* spawn = nullptr;
    std::vector<HexCoord> oldMines;
    for (const auto& obj : m_map.objects()) {
        if (isEncounterType(obj.type)) m_encounters[obj.pos];
        if (obj.type == ObjType::OldMine) oldMines.push_back(obj.pos);
        if (isCapturable(obj.type)) {
            ObjectControl ctrl;
            ctrl.objType      = obj.type;
            ctrl.ownerFaction = obj.factionId;
            m_control[obj.pos] = ctrl;
        }
        if (obj.type == ObjType::Pickup || (obj.type == ObjType::Artifact && !obj.kind.empty()))
            m_pickups[obj.pos] = defaultPickup(obj);
        if (obj.type == ObjType::Dwelling) m_towns[obj.pos];
        if (obj.type == ObjType::Town) {
            if (!obj.kind.empty() && !knownRoster(obj.kind))
                return "Town " + obj.name + ": no units or buildings have the roster '" + obj.kind + "'.";
            m_towns[obj.pos];
            bool better = !spawn || (obj.factionId == cur().faction && spawn->factionId != cur().faction);
            if (better) spawn = &obj;
        }
    }
    if (versus) {
        cur().hero.pos = m_map.skirmishSides().front().start;
    } else if (m_map.start() && m_map.tileAt(*m_map.start())) {   // the author placed the hero
        cur().hero.pos = *m_map.start();
    } else if (spawn) {
        cur().hero.pos = spawn->pos;
    } else {
        for (const auto& coord : sortedCells(m_map)) {
            if (m_map.tileAt(coord)->passable) { cur().hero.pos = coord; break; }
        }
    }

    // One old mine hides the passage; the others alternate loot / collapse.
    if (!oldMines.empty()) {
        std::mt19937 rng(seed);
        size_t pick = std::uniform_int_distribution<size_t>(0, oldMines.size() - 1)(rng);
        if (!m_scenario.surveySite().empty()) {
            auto it = std::find_if(oldMines.begin(), oldMines.end(), [&](const HexCoord& c) {
                return m_map.objectAt(c)->name == m_scenario.surveySite();
            });
            if (it == oldMines.end()) return "The scenario's survey site is not an old mine on this map.";
            pick = std::distance(oldMines.begin(), it);
        }
        bool loot = true;
        for (size_t i = 0; i < oldMines.size(); ++i) {
            if (i == pick) { m_mineFinds[oldMines[i]] = MineFind::Passage; continue; }
            m_mineFinds[oldMines[i]] = loot ? MineFind::Loot : MineFind::Collapse;
            loot = !loot;
        }
        m_passage = oldMines[pick];
    }
    if (!encountersPath.empty())
        if (auto err = loadEncounters(encountersPath)) return err;
    for (auto& [coord, town] : m_towns) ensureBuildings(coord);
    for (auto& [coord, town] : m_towns) growTown(coord);  // first week's recruits
    for (const auto& obj : m_map.objects())      // a skirmish has no war-bands: its sides are the war
        if (!versus && obj.type == ObjType::Town && obj.factionId == Faction::AI) spawnRival(obj.pos, 1);

    // The expedition's commander rides from day 1 unless the story brings her in
    // later; on a carried campaign map the company rides in from the last map.
    if (carry) applyCarry(*carry);
    if (versus) {
        // No company and no story muster: every side gets the same start below.
    } else if (carry && carry->carried) {
        for (const auto& id : m_scenario.startCompanions().value_or(std::vector<std::string>{}))
            joinSpecial(id);
    } else {
        std::vector<Stack> army;                  // a fresh start: the map's own muster, if it names one
        for (const auto& st : m_scenario.startArmy()) army.push_back({st.value("id", ""), st.value("count", 0)});
        if (!army.empty()) setArmy(army);
        if (const auto& purse = m_scenario.startResources()) coffers() = *purse;
        for (const auto& id : m_scenario.startCompanions().value_or(std::vector<std::string>{"ushari"}))
            joinSpecial(id);
    }
    seedRegalia();   // carried flags keep who holds what
    cur().movesMax = DEFAULT_MOVES + movesBonus();
    cur().moves    = cur().movesMax;
    recomputeVisibility();
    m_scenario.fire(*this, "start");
    fireSightings(sortedCells(cur().explored));   // in a fixed order: "see" triggers fire in it
    m_started = true;
    if (versus) {
        const auto sides = m_map.skirmishSides();
        for (size_t i = 1; i < sides.size(); ++i)
            if (addSide(sides[i].start, sides[i].roster) < 0) {
                m_started = false;
                return "Skirmish side " + std::to_string(i + 1) + " cannot be placed.";
            }
        for (m_active = 0; m_active < sideCount(); ++m_active) {
            setArmy(startingArmy(cur().roster));
            cur().ai = computer[m_active];
        }
        m_active = 0;
    }
    return std::nullopt;
}

void AdventureSession::applyCarry(const CampaignState& carry) {
    m_flags = carry.flags.is_object() ? carry.flags : Scenario::Json::object();
    m_levelCap = std::clamp(carry.levelCap, 1, MAX_HERO_LEVEL);
    m_shownTips = {carry.shownTips.begin(), carry.shownTips.end()};
    m_campaignMap = carry.map;
    std::vector<Scenario::Lore> lore;   // read on earlier maps: the codex remembers it
    for (const auto& [title, text] : carry.lore) lore.push_back({title, text});
    m_scenario.carryLore(lore);
    if (carry.carried) {
        cur().heroProgress = {carry.level, carry.xp};
        cur().path = carry.path;
        cur().learned = carry.learned;
        std::vector<Stack> stacks;
        for (const auto& st : carry.army) stacks.push_back({st.id, st.count, st.bitten});
        setArmy(stacks);   // an older campaign save with six or seven stacks keeps the first five kinds
        cur().items = {carry.items.begin(), carry.items.end()};
        cur().equipped = carry.equipped;
        coffers() = carry.treasury;
        for (const auto& c : carry.companions) {
            Special sc{c.id, c.name, c.title, c.level, c.xp, std::nullopt, 0};
            if ((int)cur().specials.size() < MAX_RIDING) {
                cur().specials.push_back(sc);
            } else {                          // an older save with three riding: the last one waits
                std::cerr << "[AdventureSession] " << MAX_RIDING << " companions ride at most: " << c.id << " waits\n";
                sc.waiting = true;
                cur().departedSpecials.push_back(sc);
            }
            m_scenario.setMorale(c.id, c.morale);
        }
        for (const auto& c : carry.departed) {
            cur().departedSpecials.push_back({c.id, c.name, c.title, c.level, c.xp, std::nullopt, 0});
            cur().departedSpecials.back().waiting = c.waiting;
            m_scenario.setMorale(c.id, c.morale);
        }
    }
    capXp();   // a carried commander may already stand at (or past) this map's cap
}

CampaignState AdventureSession::carryOut() const {
    CampaignState out;
    out.carried = true;
    out.level = cur().heroProgress.level;
    out.xp = cur().heroProgress.xp;
    out.path = cur().path;
    out.learned = cur().learned;
    for (const auto& st : army()) out.army.push_back({st.id, st.count, st.bitten});
    out.items = {cur().items.begin(), cur().items.end()};
    std::sort(out.items.begin(), out.items.end());
    out.equipped = cur().equipped;
    out.treasury = treasury();
    // Riders go on with the company; governors too while there is room (two
    // ride at most), else they wait for the story to send for them.
    for (const auto& sc : cur().specials)
        if (!sc.stationed) out.companions.push_back({sc.id, sc.name, sc.title, sc.level, sc.xp, m_scenario.morale(sc.id)});
    for (const auto& sc : cur().specials) {
        if (!sc.stationed) continue;
        CampaignState::Companion c{sc.id, sc.name, sc.title, sc.level, sc.xp, m_scenario.morale(sc.id)};
        if ((int)out.companions.size() < MAX_RIDING) out.companions.push_back(c);
        else { c.waiting = true; out.departed.push_back(c); }
    }
    for (const auto& sc : cur().departedSpecials) {
        out.departed.push_back({sc.id, sc.name, sc.title, sc.level, sc.xp, m_scenario.morale(sc.id)});
        out.departed.back().waiting = sc.waiting;
    }
    out.shownTips = {m_shownTips.begin(), m_shownTips.end()};
    for (const auto& l : m_scenario.lore()) out.lore.emplace_back(l.title, l.text);
    out.flags = m_flags;
    out.levelCap = m_levelCap;
    out.lastMap = {{"level_cap", m_levelCap}, {"cap_reached_day", cur().capReachedDay},
                   {"xp_lost_to_cap", cur().xpLostToCap}, {"days", day()}};
    return out;
}

// Format: { "defaults": { "guard": E, "old_mine": E }, "objects": { "<name>": E } }
// E = { "guards": [{"id","count"}...], "reward": {"Gold": 500, ..., "items": ["id", ...]}, "item": "id",
//       "layout": "corridor_ambush" (combat_layouts.json id; default "field") }
std::optional<std::string> AdventureSession::loadEncounters(const std::string& path) {
    using json = nlohmann::json;
    try {
        std::ifstream f(path);
        if (!f.is_open()) return "Cannot open encounters: " + path;
        json root = json::parse(f);
        auto parse = [](const json& e) {
            Encounter out;
            out.guardsJson = e.value("guards", json::array()).dump();
            const json reward = e.value("reward", json::object());
            for (const auto& [key, amount] : reward.items())
                for (int i = 0; i < RESOURCE_COUNT; ++i)
                    if (key == resourceName(static_cast<Resource>(i)))
                        out.reward.amounts[i] = amount.get<int>();
            out.item = e.value("item", "");
            for (const auto& id : reward.value("items", json::array())) out.items.push_back(id.get<std::string>());
            out.layout = e.value("layout", std::string("field"));
            return out;
        };
        const json defaults = root.value("defaults", json::object());
        const json objects  = root.value("objects",  json::object());
        for (auto& [cell, enc] : m_encounters) {
            const MapObjectDef* obj = m_map.objectAt(cell);
            if (!obj) continue;
            const char* typeKey = obj->type == ObjType::OldMine ? "old_mine" : "guard";
            if (objects.contains(obj->name))  enc = parse(objects.at(obj->name));
            else if (defaults.contains(typeKey)) enc = parse(defaults.at(typeKey));
        }
        // "pickups": { "<name>": { "reward": {...}, "item": "id", "xp": 500 } }
        const json pickups = root.value("pickups", json::object());
        for (auto& [cell, pickup] : m_pickups) {
            const MapObjectDef* obj = m_map.objectAt(cell);
            if (!obj || !pickups.contains(obj->name)) continue;
            const json& e = pickups.at(obj->name);
            Encounter parsed = parse(e);
            if (e.contains("reward")) pickup.reward = parsed.reward;
            if (e.contains("item"))   pickup.item = parsed.item;
            pickup.xp = e.value("xp", pickup.xp);
            pickup.chest = obj->kind == "chest" && pickup.xp > 0;   // a chest that offers a choice
        }
        return std::nullopt;
    } catch (const std::exception& e) {
        return std::string("Encounters parse error: ") + e.what();
    }
}

// ── Movement ──────────────────────────────────────────────────────────────────

std::vector<HexCoord> AdventureSession::route(const HexCoord& to) const {
    if (to == cur().hero.pos) return {};
    auto opened = [&](const HexCoord& c) { return m_opened.count(c) > 0; };
    // Prefer a route that skirts guard zones; if none exists, walk into one. In a
    // skirmish, only what the side knows of: what hides in the fog is run into.
    auto path = m_map.findPathWeighted(cur().hero.pos, to,
        [&](const HexCoord& c) { return c != to && (knownEncounter(c) || knownGuardZoneAt(c)); }, opened);
    if (path.size() < 2)
        path = m_map.findPathWeighted(cur().hero.pos, to,
            [&](const HexCoord& c) { return c != to && knownEncounter(c); }, opened);
    if (path.size() < 2) return {};
    path.erase(path.begin());
    return path;
}

float AdventureSession::stepCost(const HexCoord& cell) const {
    const MapTile* t = m_map.tileAt(cell);
    return t ? t->moveCost : 1.0f;
}

float AdventureSession::routeCost(const std::vector<HexCoord>& path) const {
    float total = 0.0f;
    for (const auto& c : path) total += stepCost(c);
    return total;
}

int AdventureSession::affordableSteps(const std::vector<HexCoord>& path) const {
    float left = cur().moves;
    int   n    = 0;
    for (const auto& c : path) {
        float cost = stepCost(c);
        if (cost > left + 1e-4f) break;
        left -= cost;
        ++n;
    }
    return n;
}

std::vector<AdventureSession::Step> AdventureSession::travel(const HexCoord& to) {
    std::vector<Step> steps;
    if (m_won || m_lost || m_scenario.blocksAdventure()) return steps;
    if (m_versus && (winner() >= 0 || cur().heroBeaten)) return steps;   // the war is over, or no hero to ride
    m_pending.reset();
    m_pendingZone = false;
    if (m_pendingChest) claimChest(true);  // walked away from the choice: take the gold
    auto path = route(to);
    int  n    = affordableSteps(path);
    for (int i = 0; i < n; ++i) {
        if (isEncounter(path[i])) {   // attack from the neighbouring hex
            const bool sideFight = enemyHeroAt(path[i]) >= 0 || sideHeld(path[i]);
            if (sideFight && cur().hero.armySize() == 0) break;   // no troops: no attack on another side
            m_pending = path[i];
            break;
        }
        cur().moves    = std::max(0.0f, cur().moves - stepCost(path[i]));
        cur().hero.pos = path[i];
        Step step{path[i], enter(path[i]), {}, {}};
        if (const int foe = enemyHeroAt(path[i]); foe >= 0) {   // a hero with no troops: ridden down
            beatHero(foe, m_active);
            settleDefeats();
        }
        step.found = visitSite(path[i]);
        auto before = cur().explored;
        recomputeVisibility();
        for (const auto& c : sortedCells(cur().explored))
            if (!before.count(c)) step.revealed.push_back(c);
        m_scenario.fire(*this, "enter_q", {{"q", path[i].q}});
        fireSightings(step.revealed);
        if (!step.capture.empty()) {
            m_scenario.fire(*this, "capture", {{"name", step.capture}});
            m_scenario.fire(*this, "mines_held", {{"count", minesHeld()}});
        }
        if (const MapObjectDef* obj = m_map.objectAt(path[i])) {
            m_scenario.fire(*this, "visit", {{"name", obj->name}});
            m_scenario.fire(*this, "mines_held", {{"count", minesHeld()}});  // gated triggers may now apply
        }
        steps.push_back(std::move(step));
        if (m_pending || m_pendingChest || m_scenario.blocksAdventure() || m_won) break;   // stop at decisions and chapter transitions
        if (winner() >= 0) break;
        if (auto guard = guardZoneAt(path[i])) {
            // Walking at the camp is an attack; passing by, the camp attacks you.
            m_pending     = *guard;
            m_pendingZone = *guard != to;
            break;
        }
    }
    if (m_pending) m_pendingPower = power(army());   // what a defending side's victory would be worth
    if (m_pending)                    // a fight is about to start: last words first
        if (const MapObjectDef* obj = m_map.objectAt(*m_pending))
            m_scenario.fire(*this, "engage", {{"name", obj->name}});
    return steps;
}

// ── Adventure sites ───────────────────────────────────────────────────────────

const AdventureSession::Pickup* AdventureSession::pickupAt(const HexCoord& c) const {
    auto it = m_pickups.find(c);
    return it == m_pickups.end() ? nullptr : &it->second;
}

bool AdventureSession::siteUsed(const HexCoord& c) const {
    const MapObjectDef* obj = m_map.objectAt(c);
    if (!obj) return false;
    switch (obj->type) {
        case ObjType::Mill:     { auto it = m_siteWeek.find(c); return it != m_siteWeek.end() && it->second == week(); }
        case ObjType::Stables:  return cur().stablesWeek == week();
        case ObjType::Watchtower:
        case ObjType::Obelisk:
        case ObjType::LearningStone: return cur().visitedOnce.count(c) > 0;
        case ObjType::Pickup:
        case ObjType::Artifact: return !m_pickups.count(c);
        default:                return false;
    }
}

std::string AdventureSession::visitSite(const HexCoord& cell) {
    const MapObjectDef* obj = m_map.objectAt(cell);
    if (!obj) return "";
    switch (obj->type) {
        case ObjType::Pickup:
        case ObjType::Artifact: {
            auto it = m_pickups.find(cell);
            if (it == m_pickups.end()) return "";
            if (it->second.chest) { m_pendingChest = cell; return ""; }
            return collect(cell, true);
        }
        case ObjType::Mill: {
            if (siteUsed(cell)) return obj->name + ": nothing more until next week.";
            m_siteWeek[cell] = week();
            ResourcePool pay;
            if (obj->kind == "watermill") pay[Resource::Gold] = 500;
            else { pay[Resource::Wood] = 2; pay[Resource::Stone] = 2; }
            give(pay);
            return obj->name + ": " + describe(pay);
        }
        case ObjType::Stables:
            if (siteUsed(cell)) return obj->name + ": your horses are already fresh this week.";
            cur().stablesWeek = week();
            cur().movesMax += STABLES_BONUS;
            cur().moves    += STABLES_BONUS;
            return obj->name + ": fresh horses, +" + std::to_string((int)STABLES_BONUS) + " movement until the week ends.";
        case ObjType::Watchtower:
            if (!cur().visitedOnce.insert(cell).second) return "";
            revealArea(cell, WATCHTOWER_RADIUS);
            return obj->name + ": the land for leagues around is revealed.";
        case ObjType::Obelisk: {
            // HoMM3's puzzle map: each obelisk read shows where the passage is not.
            if (!cur().visitedOnce.insert(cell).second) return obj->name + ": the markings are the same as before. You are almost sure of it.";
            auto ruled = giveClue();
            return obj->name + (ruled ? ": the veins in the stone trace the tunnels below. The " + *ruled + " leads nowhere."
                                      : ": the veins in the stone point where you already know to look.");
        }
        case ObjType::LearningStone:
            if (!cur().visitedOnce.insert(cell).second) return obj->name + ": you have already read these runes.";
            grantXp(LEARNING_XP);
            return obj->name + ": the companions gain " + std::to_string(LEARNING_XP) + " experience.";
        default:
            return "";
    }
}

std::string AdventureSession::claimChest(bool gold) {
    if (!m_pendingChest) return "";
    HexCoord cell = *m_pendingChest;
    m_pendingChest.reset();
    return collect(cell, gold);
}

std::string AdventureSession::collect(const HexCoord& cell, bool gold) {
    auto it = m_pickups.find(cell);
    if (it == m_pickups.end()) return "";
    Pickup p = it->second;
    m_pickups.erase(it);
    const MapObjectDef* obj = m_map.objectAt(cell);
    std::string text = obj ? obj->name + ": " : std::string();
    if (p.chest && !gold) {
        grantXp(p.xp);
        text += "+" + std::to_string(p.xp) + " experience";
    } else {
        give(p.reward);
        text += describe(p.reward);
        if (!p.chest && p.xp > 0) {                  // a tome: read, and remembered
            grantXp(p.xp);
            text += (describe(p.reward).empty() ? "" : ", ") + std::string("+") + std::to_string(p.xp) + " experience";
        }
    }
    if (!p.item.empty()) {
        addItem(p.item);
        text += (text.back() == ' ' ? "" : ", ") + std::string("found ") + p.item;
    }
    return text;
}

bool AdventureSession::betray(const std::string& objectName, const std::string& bandName,
                              const std::vector<Stack>& army, bool hunts) {
    const MapObjectDef* obj = nullptr;
    for (const auto& o : m_map.objects()) if (o.name == objectName) { obj = &o; break; }
    if (!obj) return false;
    if (auto it = m_control.find(obj->pos); it != m_control.end()) {
        it->second.ownerFaction = Faction::AI;
        m_garrisons.erase(obj->pos);
        for (auto& sc : cur().specials)
            if (sc.stationed == obj->pos) sc.stationed.reset();   // the governor flees to the hero
        if (obj->type == ObjType::Town) { m_towns[obj->pos].recruitPool.clear(); growTown(obj->pos); }
    }
    HexCoord at = obj->pos;
    if (at == cur().hero.pos)                     // the band forms up beside the hero
        for (int d = 0; d < 6; ++d) {
            HexCoord nb = obj->pos.neighbor(d);
            if (passable(nb) && !isEncounter(nb) && !m_map.objectAt(nb)) { at = nb; break; }
        }
    Rival r;
    r.id   = static_cast<int>(m_rivals.size()) + 1;
    r.name = bandName;
    r.pos  = at;
    r.home = obj->pos;
    r.army = army;
    r.startPower = power(r.army);
    r.hunts = hunts;
    m_rivals.push_back(r);
    recomputeVisibility();
    return true;
}

bool AdventureSession::disband(const std::string& bandName) {
    bool gone = false;
    for (auto& r : m_rivals) {
        if (!r.alive || r.name != bandName) continue;
        r.alive = false;
        gone = true;
        if (m_pending == r.pos && !isEncounter(r.pos)) cancelEncounter();   // nobody left to fight there
    }
    if (gone) recomputeVisibility();
    return gone;
}

int AdventureSession::turncoats(const std::string& unitId, const std::string& bandName) {
    int count = 0;
    std::vector<Stack> loyal;
    for (const auto& st : army()) {
        if (st.id == unitId) count += st.count;
        else loyal.push_back(st);
    }
    setArmy(loyal);
    for (auto& [cell, held] : m_garrisons)
        for (auto it = held.begin(); it != held.end();)
            if (it->id == unitId) { count += it->count; it = held.erase(it); } else ++it;
    if (count == 0) return 0;
    HexCoord at = cur().hero.pos;
    for (int d = 0; d < 6; ++d) {
        HexCoord nb = cur().hero.pos.neighbor(d);
        if (passable(nb) && !isEncounter(nb) && !m_map.objectAt(nb) && !rivalAt(nb)) { at = nb; break; }
    }
    Rival r;
    r.id   = static_cast<int>(m_rivals.size()) + 1;
    r.name = bandName;
    r.pos  = at;
    r.home = at;
    r.army = {{unitId, count}};
    r.startPower = power(r.army);
    m_rivals.push_back(r);
    if (!m_pending) {                        // they fall on the camp at once
        m_pending       = r.pos;
        m_pendingAmbush = true;
    }
    return count;
}

std::string AdventureSession::enter(const HexCoord& cell) {
    auto it = m_control.find(cell);
    if (it == m_control.end() || it->second.ownerFaction == cur().faction) return "";
    const auto previousRoster = townRoster(cell);
    if (const int loser = m_versus ? sideOf(it->second.ownerFaction) : -1; loser >= 0) {
        for (auto& sc : m_sides[loser].specials)
            if (sc.stationed == cell) sc.stationed.reset();   // the governor flees to the hero
        // The loser hears whose the site is now (not with what it is held).
        m_sides[loser].sitesSeen[cell] = Side::SiteSighting{day(), cur().faction, {}, 0, 0, 0, false};
    }
    it->second.ownerFaction = cur().faction;
    if (it->second.objType == ObjType::Town) {
        settleRosters();
        ensureBuildings(cell);
        if (previousRoster != townRoster(cell)) {
            m_towns[cell].recruitPool.clear();
            growTown(cell);
        }
    }
    if (m_versus) settleDefeats();   // a side's last town may have been this one
    const MapObjectDef* obj = m_map.objectAt(cell);
    return obj ? obj->name : std::string(objTypeName(it->second.objType));
}

// ── Encounters ────────────────────────────────────────────────────────────────

std::optional<HexCoord> AdventureSession::guardZoneAt(const HexCoord& c) const {
    for (int d = 0; d < 6; ++d) {
        HexCoord nb = c.neighbor(d);
        if (!m_encounters.count(nb)) continue;
        if (const MapObjectDef* obj = m_map.objectAt(nb); obj && obj->type == ObjType::Guard) return nb;
    }
    return std::nullopt;
}

std::optional<HexCoord> AdventureSession::knownGuardZoneAt(const HexCoord& c) const {
    if (!m_versus) return guardZoneAt(c);
    for (int d = 0; d < 6; ++d) {
        const HexCoord nb = c.neighbor(d);
        const MapObjectDef* obj = m_map.objectAt(nb);
        if (!obj || obj->type != ObjType::Guard) continue;
        if (isVisible(nb) ? m_encounters.count(nb) > 0 : campSeen(nb) != nullptr) return nb;
    }
    return std::nullopt;
}

bool AdventureSession::encounterAwaitsChoice() const {
    if (!m_pending || !m_scenario.awaitingChoice()) return false;
    const MapObjectDef* obj = m_map.objectAt(*m_pending);
    return obj && m_scenario.engagedAt(m_scenario.choiceTrigger()) == obj->name;
}

bool AdventureSession::removeEncounter(const std::string& objectName) {
    for (const auto& obj : m_map.objects()) {
        if (obj.name != objectName || !m_encounters.count(obj.pos)) continue;
        m_encounters.erase(obj.pos);
        if (m_pending == obj.pos) cancelEncounter();
        return true;
    }
    return false;
}

int AdventureSession::enemyHeroAt(const HexCoord& c) const {
    if (!m_versus) return -1;
    for (int i = 0; i < sideCount(); ++i)
        if (i != m_active && !m_sides[i].heroBeaten && !m_sides[i].defeated && m_sides[i].hero.pos == c) return i;
    return -1;
}

const std::vector<AdventureSession::Stack>* AdventureSession::hostileGarrison(const HexCoord& c) const {
    const int holder = owner(c);
    const bool hostile = holder == Faction::AI || (m_versus && holder != cur().faction && sideOf(holder) >= 0);
    return hostile ? garrison(c) : nullptr;
}

std::vector<AdventureSession::Stack> AdventureSession::hostilePool(const HexCoord& c) const {
    std::vector<Stack> out;
    if (!m_versus) return out;
    const int holder = owner(c);
    if (holder == cur().faction || sideOf(holder) < 0) return out;
    const TownState* t = town(c);
    if (!t || m_poolCap == PoolCap::Off) return out;
    const double growth = m_poolCap == PoolCap::None ? 0.0   // the holder's, as its growth comes
                        : viewedBy(sideOf(holder), [&] { return growthBonus(c); });
    for (const auto& [id, n] : t->recruitPool) {
        const UnitType* u = m_resources->unit(id);
        if (n <= 0 || !u) continue;
        int defends = n;
        if (m_poolCap != PoolCap::None) {    // at most a week's growth of each dwelling (as growTown() adds it)
            if (m_poolCap == PoolCap::WeekT3 && u->tier > 3) continue;
            defends = std::min(n, static_cast<int>(u->weeklyGrowth * (1.0 + growth) + 0.5));
        }
        if (defends > 0) out.push_back({id, defends});
    }
    std::sort(out.begin(), out.end(), [](const Stack& a, const Stack& b) { return a.id < b.id; });
    return out;
}

bool AdventureSession::isEncounter(const HexCoord& c) const {
    if (m_encounters.count(c) > 0 || rivalAt(c) != nullptr || hostileGarrison(c) || !hostilePool(c).empty()) return true;
    const int foe = enemyHeroAt(c);
    return foe >= 0 && m_sides[foe].hero.armySize() > 0;   // a hero with no troops is no fight
}

bool AdventureSession::knownEncounter(const HexCoord& c) const {
    if (!m_versus || isVisible(c)) return isEncounter(c);
    if (campSeen(c)) return true;
    const Side::SiteSighting* site = siteSeen(c);
    return site && !site->army.empty();
}

int AdventureSession::pendingDefender() const {
    if (!m_versus || !m_pending) return -1;
    if (const int foe = enemyHeroAt(*m_pending); foe >= 0) return foe;
    return sideHeld(*m_pending) ? sideOf(owner(*m_pending)) : -1;
}

// A war-band, another side's hero (with the garrison and recruits of the site it
// stands in), a hostile garrison or a side's town with recruits at 'c'. In a
// skirmish the battle's room limits what a side fields.
AdventureSession::BattleSide AdventureSession::defendersAt(const HexCoord& c) const {
    BattleSide out;
    const Rival* r = rivalAt(c);
    const auto* held = hostileGarrison(c);
    const auto pool = hostilePool(c);          // the town's unhired troops (versus only)
    const int foe = enemyHeroAt(c);            // another side's hero fights with the garrison it stands in
    const bool hero = foe >= 0 && m_sides[foe].hero.armySize() > 0;
    if (!r && !held && !hero && pool.empty()) return out;
    std::map<std::string, int> combined;
    std::set<std::string> standing;            // ids a hero, band or garrison holds: these take the room first
    if (r) for (const auto& s : r->army) { combined[s.id] += s.count; standing.insert(s.id); }
    if (hero) for (const auto& s : army(foe)) { combined[s.id] += s.count; standing.insert(s.id); }
    if (held) for (const auto& s : *held) { combined[s.id] += s.count; standing.insert(s.id); }
    for (const auto& s : pool) combined[s.id] += s.count;
    for (const auto& [id, count] : combined) out.army.push_back({id, count});
    if (!m_versus) return out;
    out.side = hero ? foe : sideOf(owner(c));
    out.hero = hero;
    if (out.side >= 0)
        viewedBy(out.side, [&] {
            if (hero) out.companions = battleCompanions();
            out.bonus = sideBonus(hero);
            return 0;
        });
    const size_t room = ArmyRule::stackRoom(static_cast<int>(out.companions.size()));
    if (out.army.size() > room) {              // the strongest stacks fight (recruits after the rest); the others are held back
        std::vector<Stack> ranked = out.army;
        std::stable_sort(ranked.begin(), ranked.end(), [&](const Stack& a, const Stack& b) {
            const bool sa = standing.count(a.id) > 0, sb = standing.count(b.id) > 0;
            if (sa != sb) return sa;
            return power({a}) > power({b});    // equal: by id, as they stood
        });
        std::set<std::string> fights;
        for (size_t i = 0; i < room; ++i) fights.insert(ranked[i].id);
        std::vector<Stack> fielded;
        for (const auto& st : out.army) (fights.count(st.id) ? fielded : out.heldBack).push_back(st);
        out.army = fielded;
    }
    return out;
}

const AdventureSession::Encounter* AdventureSession::encounterAt(const HexCoord& c) const {
    if (const BattleSide who = defendersAt(c); !who.army.empty()) {
        Scenario::Json army = Scenario::Json::array();
        for (const auto& st : who.army) army.push_back({{"id", st.id}, {"count", st.count}});
        m_rivalEncounter = Encounter{army.dump(), {}, ""};
        return &m_rivalEncounter;
    }
    auto it = m_encounters.find(c);
    return it == m_encounters.end() ? nullptr : &it->second;
}

std::optional<AdventureSession::PendingBattle> AdventureSession::pendingBattle() const {
    if (!m_pending) return std::nullopt;
    PendingBattle out;
    out.cell = *m_pending;
    if (const Encounter* enc = encounterAt(out.cell)) out.layout = enc->layout;
    out.attacker.side = m_active;
    out.attacker.hero = !cur().heroBeaten;
    out.attacker.army = army();
    out.attacker.companions = battleCompanions();
    out.attacker.bonus = armyBonus();
    out.defender = defendersAt(out.cell);
    if (out.defender.army.empty()) out.defender.army = guardsOf(out.cell);   // neutral guards, an old mine
    return out;
}

AdventureSession::MineFind AdventureSession::resolveBattle(const BattleOutcome& outcome) {
    if (!m_pending || encounterAwaitsChoice()) { m_spoils = {}; return MineFind::None; }
    const int defender = pendingDefender();
    setArmy(outcome.attacker);
    companionsFell(outcome.attackerFallen, !outcome.attackerWon);
    if (defender >= 0 && !outcome.defenderFallen.empty()) {
        const int attacker = m_active;
        m_active = defender;
        companionsFell(outcome.defenderFallen, outcome.attackerWon);
        m_active = attacker;
    }
    return resolveEncounter(outcome.attackerWon, outcome.defender);
}

std::optional<AdventureSession::BattleOutcome> AdventureSession::autoResolve() {
    const auto battle = pendingBattle();
    if (!battle || encounterAwaitsChoice()) return std::nullopt;
    const AutoResult fight = autoFight(battle->attacker, battle->defender, nextBattleDice(), nullptr, battle->layout);
    BattleOutcome out{fight.attackerWon, fight.attacker, fight.defender, fight.fallen, fight.defenderFallen};
    resolveBattle(out);
    return out;
}

int AdventureSession::viewSide() const {
    if (!m_versus || !cur().ai) return m_active;
    if (const int defender = pendingDefender(); defender >= 0 && !m_sides[defender].ai) return defender;
    for (const bool standing : {true, false})          // a human still in the war first
        for (int back = 1; back < sideCount(); ++back) {
            const int i = (m_active - back + sideCount()) % sideCount();
            if (!m_sides[i].ai && (!standing || !m_sides[i].defeated)) return i;
        }
    return m_active;
}

AdventureSession::MineFind AdventureSession::resolveEncounter(bool victory, const std::optional<std::vector<Stack>>& enemySurvivors) {
    m_spoils = {};
    if (!m_pending || encounterAwaitsChoice()) return MineFind::None;   // answer the engage choice first
    HexCoord cell = *m_pending;
    if (m_versus && (enemyHeroAt(cell) >= 0 || sideHeld(cell))) {   // side against side
        resolveSideBattle(cell, victory, enemySurvivors);
        return MineFind::None;
    }
    const int xpBefore = cur().heroProgress.xp;   // what the victory gives, after the level cap
    // Count-only persistence matches player armies. Bound every surviving stack
    // by its pre-battle count, then divide combined castle survivors between the
    // field army and garrison in their original proportions.
    if (!victory && enemySurvivors) {
        std::map<std::string, int64_t> remaining;
        for (const auto& st : *enemySurvivors) if (st.count > 0) remaining[st.id] += st.count;
        Rival* band = nullptr;
        for (auto& r : m_rivals) if (r.alive && r.pos == cell) { band = &r; break; }
        std::vector<Stack>* held = owner(cell) == Faction::AI && garrison(cell) ? &m_garrisons[cell] : nullptr;
        if (band || held) {
            std::map<std::string, int> totals, field;
            if (band) for (const auto& st : band->army) { totals[st.id] += st.count; field[st.id] += st.count; }
            if (held) for (const auto& st : *held) totals[st.id] += st.count;
            std::vector<Stack> fieldSurvivors, heldSurvivors;
            for (const auto& [id, total] : totals) {
                int count = static_cast<int>(std::min<int64_t>(total, remaining[id]));
                int inField = total > 0 ? static_cast<int>(static_cast<int64_t>(count) * field[id] / total) : 0;
                if (inField) fieldSurvivors.push_back({id, inField});
                if (count > inField) heldSurvivors.push_back({id, count - inField});
            }
            if (band) { band->army = fieldSurvivors; band->alive = !band->army.empty(); }
            if (held) *held = heldSurvivors;
        } else if (auto it = m_encounters.find(cell); it != m_encounters.end()) {
            Scenario::Json survivors = Scenario::Json::array();
            for (const auto& st : Scenario::Json::parse(it->second.guardsJson)) {
                const std::string id = st.at("id");
                int count = static_cast<int>(std::min<int64_t>(st.at("count").get<int>(), remaining[id]));
                remaining[id] -= count;
                if (count > 0) survivors.push_back({{"id", id}, {"count", count}});
            }
            it->second.guardsJson = survivors.dump();
        }
    }
    bool ambush = m_pendingAmbush;
    bool zone   = m_pendingZone;
    m_pending.reset();
    m_pendingAmbush = false;
    m_pendingZone   = false;
    if (auto it = std::find_if(m_rivals.begin(), m_rivals.end(),
            [&](const Rival& r) { return r.alive && r.pos == cell; }); it != m_rivals.end()) {
        if (victory) {
            grantXp(encounterXp(cell));
            m_spoils.xp = cur().heroProgress.xp - xpBefore;
            it->alive = false;
            m_garrisons.erase(cell);
            m_scenario.fire(*this, "rival_beaten", {{"name", it->name}});
            report(adviser(), "We have broken the " + it->name + ". The land is quieter tonight.");
            if (!ambush) {
                cur().moves    = std::max(0.0f, cur().moves - stepCost(cell));
                cur().hero.pos = cell;
                const auto captured = enter(cell);
                if (!captured.empty()) m_scenario.fire(*this, "capture", {{"name", captured}});
                if (const auto* obj = m_map.objectAt(cell)) m_scenario.fire(*this, "visit", {{"name", obj->name}});
                recomputeVisibility();
            }
        }
        return MineFind::None;
    }
    if (!victory) return MineFind::None;

    // A castle garrison is a persistent army, not a neutral encounter definition.
    const int victoryXp = encounterXp(cell);
    m_garrisons.erase(cell);
    ResourcePool reward = m_encounters[cell].reward;
    if (hasAbility("Warlord")) reward[Resource::Gold] += reward[Resource::Gold] / 2;
    coffers() += reward;
    m_spoils.resources = reward;
    grantXp(victoryXp);
    m_spoils.xp = cur().heroProgress.xp - xpBefore;   // story xp from encounter_won is not the battle's
    std::vector<std::string> found = m_encounters[cell].items;
    if (!m_encounters[cell].item.empty()) found.insert(found.begin(), m_encounters[cell].item);
    m_encounters.erase(cell);
    for (const auto& id : found)
        if (!id.empty() && !hasItem(id)) {
            m_spoils.items.push_back(id);
            addItem(id);
        }
    if (const MapObjectDef* obj = m_map.objectAt(cell)) {
        m_scenario.fire(*this, "encounter_won", {{"name", obj->name}});
        m_scenario.fire(*this, "cleared");
    }
    if (!zone) {   // attacked in the camp's zone: the hero holds its ground
        cur().moves    = std::max(0.0f, cur().moves - stepCost(cell));
        cur().hero.pos = cell;
        const auto captured = enter(cell);
        if (!captured.empty()) m_scenario.fire(*this, "capture", {{"name", captured}});
        if (const auto* obj = m_map.objectAt(cell)) m_scenario.fire(*this, "visit", {{"name", obj->name}});
    }
    recomputeVisibility();

    auto find = m_mineFinds.find(cell);
    if (find == m_mineFinds.end()) return MineFind::None;
    MineFind result = find->second;
    if (result == MineFind::Loot) {
        ResourcePool loot;
        loot[Resource::Gold]     = 1500;
        loot[Resource::Obsidian] = 2;
        loot[Resource::Crystal]  = 2;
        coffers() += loot;
        m_spoils.resources += loot;
    }
    if (result == MineFind::Passage) {
        if (m_versus) {}                       // a skirmish is won by the last side standing
        else if (m_scenario.passageEndsScenario()) m_won = true;
        else m_scenario.fire(*this, "passage_found");
    }
    m_mineFinds.erase(find);
    return result;
}

// A battle between the active side (the attacker) and another side's hero,
// garrison and/or a town's recruits at 'cell'. The attacker's own survivors come
// through setArmy().
void AdventureSession::resolveSideBattle(const HexCoord& cell, bool victory,
                                         const std::optional<std::vector<Stack>>& enemySurvivors) {
    const int foe = enemyHeroAt(cell);
    const int xpBefore  = cur().heroProgress.xp;
    const int victoryXp = encounterXp(cell);
    const BattleSide stood = defendersAt(cell);   // as the battle was joined
    const auto recruits = hostilePool(cell);
    m_pending.reset();
    m_pendingAmbush = false;
    m_pendingZone   = false;
    if (!victory) {
        // As for a war-band in its castle: every surviving stack is bounded by what
        // stood there, and divided between the hero, the recruits and the garrison
        // as they stood (the hero's and the recruits' shares rounded down, the
        // garrison takes the rest; what it cannot hold goes back on offer).
        if (enemySurvivors) {
            std::map<std::string, int64_t> remaining;
            for (const auto& st : *enemySurvivors) if (st.count > 0) remaining[st.id] += st.count;
            std::vector<Stack>* held = hostileGarrison(cell) ? &m_garrisons[cell] : nullptr;
            std::map<std::string, int> totals, field, offered;
            if (foe >= 0) for (const auto& st : army(foe)) { totals[st.id] += st.count; field[st.id] += st.count; }
            if (held) for (const auto& st : *held) totals[st.id] += st.count;
            for (const auto& st : recruits) { totals[st.id] += st.count; offered[st.id] += st.count; }
            for (const auto& st : stood.heldBack) remaining[st.id] = st.count;   // never fought: untouched
            std::vector<Stack> fieldSurvivors, heldSurvivors;
            std::map<std::string, int> poolSurvivors;
            for (const auto& [id, total] : totals) {
                const int count = static_cast<int>(std::min<int64_t>(total, remaining[id]));
                int inField = total > 0 ? static_cast<int>(static_cast<int64_t>(count) * field[id] / total) : 0;
                int inPool  = total > 0 ? static_cast<int>(static_cast<int64_t>(count) * offered[id] / total) : 0;
                const int room = total - field[id] - offered[id];   // what the garrison had
                int inGarrison = count - inField - inPool;
                if (inGarrison > room) {
                    int over = inGarrison - room;
                    inGarrison = room;
                    const int back = std::min(over, offered[id] - inPool);
                    inPool += back;
                    inField += over - back;
                }
                if (inField) fieldSurvivors.push_back({id, inField, foe >= 0 && m_sides[foe].bitten.count(id) > 0});
                if (inGarrison) heldSurvivors.push_back({id, inGarrison});
                if (offered[id]) poolSurvivors[id] = inPool;
            }
            if (foe >= 0) {
                const int attacker = m_active;
                m_active = foe;
                setArmy(fieldSurvivors);
                m_active = attacker;
            }
            if (held) *held = heldSurvivors;
            for (const auto& [id, n] : poolSurvivors)   // with what a capped pool kept out of the fight
                m_towns[cell].recruitPool[id] += n - offered[id];
        }
        if (stood.hero) {            // the defending commander held: an attacker's experience for that army
            const int attacker = m_active;
            m_active = foe;
            const int before = cur().heroProgress.xp;
            grantXp(std::max(40, static_cast<int>(m_pendingPower / 3)));
            m_spoils.defenderXp = cur().heroProgress.xp - before;
            m_active = attacker;
        }
        beatHero(m_active, stood.side);
    } else {
        grantXp(victoryXp);
        m_spoils.xp = cur().heroProgress.xp - xpBefore;
        m_garrisons.erase(cell);
        if (!recruits.empty()) m_towns[cell].recruitPool.clear();   // they died defending it: none on offer until the next growth
        if (foe >= 0) beatHero(foe, m_active);
        cur().moves    = std::max(0.0f, cur().moves - stepCost(cell));
        cur().hero.pos = cell;
        enter(cell);
        recomputeVisibility();
    }
    settleDefeats();
    if (cur().defeated && winner() < 0) {   // the attacker is out and the war goes on: the next side's turn
        TurnEnd handOver;
        passTurn(handOver);
    }
}

void AdventureSession::beatHero(int side, int witness) {
    Side& s = m_sides[side];
    if (witness >= 0 && witness != side)        // the side that beat it knows; the others see it gone, or hear nothing
        m_sides[witness].heroesSeen[side] = Side::Sighting{s.hero.pos, day(), {}, true};
    s.heroBeaten = true;
    s.hero.army = {};
    s.bitten.clear();
    for (auto it = s.specials.begin(); it != s.specials.end();)   // the hall's characters fall with their hero
        if (classOf(it->id) && !it->stationed) { sendToHall(s, it, true); it = s.specials.begin(); }
        else ++it;
    if (side == m_active) recomputeVisibility();
}

void AdventureSession::settleDefeats() {
    for (Side& s : m_sides)
        if (s.heroBeaten && townsHeld(s.faction) == 0) s.defeated = true;
}

int AdventureSession::townsHeld(int faction) const {
    int n = 0;
    for (const auto& [coord, ctrl] : m_control)
        if (ctrl.ownerFaction == faction && ctrl.objType == ObjType::Town) ++n;
    return n;
}

int AdventureSession::winner() const {
    if (!m_versus) return -1;
    int last = -1, standing = 0;
    for (int i = 0; i < sideCount(); ++i)
        if (!m_sides[i].defeated) { last = i; ++standing; }
    return standing == 1 ? last : -1;
}

std::vector<AdventureSession::Stack> AdventureSession::startingArmy(const std::string& roster) const {
    std::vector<Stack> out;
    for (const UnitType* u : m_resources->unitsByTier()) {
        if (u->faction != roster || u->weeklyGrowth <= 0) continue;
        const BuildingDef* dwelling = m_resources->dwellingFor(u->id);
        if (!dwelling || dwelling->starting) out.push_back({u->id, u->weeklyGrowth});
    }
    return out;
}

// ── Story ─────────────────────────────────────────────────────────────────────

void AdventureSession::fireSightings(const std::vector<HexCoord>& revealed) {
    for (const auto& c : revealed) {
        const MapObjectDef* obj = m_map.objectAt(c);
        if (!obj) continue;
        m_scenario.fire(*this, "see", {{"name", obj->name}});
        std::string type = obj->type == ObjType::OldMine ? "old_mine"
                         : obj->type == ObjType::QuestGiver ? "quest_giver"
                         : obj->type == ObjType::Town ? "town"
                         : obj->type == ObjType::Obelisk ? "obelisk" : "other";
        m_scenario.fire(*this, "see_type", {{"type", type}});
    }
}

void AdventureSession::revealArea(const HexCoord& center, int radius) {
    for (const auto& [coord, tile] : m_map)
        if (coord.distanceTo(center) <= radius) cur().explored.insert(coord);
}

void AdventureSession::give(const ResourcePool& resources) {
    coffers() += resources;
}

std::optional<std::string> AdventureSession::giveClue() {
    // Prefer mines the player has not searched yet, in map order for stable clues.
    for (const auto& obj : m_map.objects()) {
        if (obj.type != ObjType::OldMine || m_passage == obj.pos) continue;
        if (m_ruledOut.count(obj.pos) || !m_mineFinds.count(obj.pos)) continue;
        m_ruledOut.insert(obj.pos);
        return obj.name;
    }
    return std::nullopt;
}

void AdventureSession::addItem(const std::string& id) {
    if (id.empty() || !cur().items.insert(id).second) return;
    if (const auto* piece = m_resources->world().pieceForItem(id)) m_flags[WorldDef::holderFlag(piece->id)] = "hero";
    // Story queue: the item in the order it came (a keepsake shows what it reads).
    const WondrousItem* item = m_resources->item(id);
    m_scenario.pushStory({{"kind", "item"}, {"id", id}, {"name", item && !item->name.empty() ? item->name : id},
                          {"item_kind", item ? (item->isKeepsake() ? "keepsake" : "commander") : ""},
                          {"text", item ? (item->isKeepsake() ? item->text : item->description) : ""}});
    m_scenario.fire(*this, "item", {{"item", id}});
}

bool AdventureSession::releaseItem(const std::string& id, const std::string& to) {
    if (!cur().items.erase(id)) return false;
    for (auto it = cur().equipped.begin(); it != cur().equipped.end();)
        it = it->second == id ? cur().equipped.erase(it) : std::next(it);
    if (const auto* piece = m_resources->world().pieceForItem(id))
        m_flags[WorldDef::holderFlag(piece->id)] = to.empty() ? "lost" : to;
    return true;
}

void AdventureSession::seedRegalia() {
    for (const auto& piece : m_resources->world().regalia) {
        const std::string flag = WorldDef::holderFlag(piece.id);
        if (!m_flags.contains(flag)) m_flags[flag] = hasItem(piece.item) ? "hero" : piece.holder;
    }
}

int AdventureSession::regaliaCarried() const {
    const auto& regalia = m_resources->world().regalia;
    return (int)std::count_if(regalia.begin(), regalia.end(), [&](const WorldDef::Regalia& p) { return hasItem(p.item); });
}

bool AdventureSession::takeItem(const std::string& id, const std::string& to) {
    if (!releaseItem(id, to)) return false;
    const WondrousItem* item = m_resources->item(id);
    m_scenario.pushStory({{"kind", "item_lost"}, {"id", id}, {"name", item && !item->name.empty() ? item->name : id}});
    return true;
}

std::vector<const WondrousItem*> AdventureSession::keepsakes() const {
    std::vector<const WondrousItem*> out;
    for (const auto& id : cur().items)
        if (const WondrousItem* item = m_resources->item(id); item && item->isKeepsake()) out.push_back(item);
    std::sort(out.begin(), out.end(), [](const WondrousItem* a, const WondrousItem* b) { return a->id < b->id; });
    return out;
}

void AdventureSession::completeChapter(const std::string& returnTo) {
    for (const auto& object : m_map.objects())
        if (!returnTo.empty() && object.name == returnTo) { cur().hero.pos = object.pos; break; }
    m_won = true;
    m_pending.reset();
    recomputeVisibility();
}

std::optional<std::string> AdventureSession::acceptOffer(const std::string& id) {
    if (m_won || m_lost || m_scenario.blocksAdventure()) return "Resolve the story first.";
    Scenario::Offer* offer = m_scenario.offer(id);
    if (!offer || offer->taken) return "That offer is no longer open.";
    const MapObjectDef* here = m_map.objectAt(cur().hero.pos);
    if (!here || here->name != offer->at) return "You must be at " + offer->at + ".";
    ResourcePool& treasury = coffers();
    if (!treasury.canAfford(offer->cost)) return "You cannot afford it.";
    if (!offer->item.empty() && !hasItem(offer->item)) return "You do not carry what is asked for.";
    treasury -= offer->cost;
    if (!offer->item.empty()) releaseItem(offer->item, "");   // a regalia piece paid away is lost to the hero
    offer->taken = true;
    Scenario::Json then = offer->then;
    if (!offer->quest.empty()) then.push_back({{"quest_done", offer->quest}});
    m_scenario.run(*this, then);
    return std::nullopt;
}

int AdventureSession::minesHeld(int faction) const {
    int n = 0;
    for (const auto& [coord, ctrl] : m_control)
        if (ctrl.ownerFaction == faction && ctrl.objType != ObjType::Town && ctrl.objType != ObjType::Dwelling) ++n;
    return n;
}

// ── Calendar ──────────────────────────────────────────────────────────────────

AdventureSession::TurnEnd AdventureSession::endTurn() {
    TurnEnd out;
    if (!m_versus) {                 // one side, or sides with no turn order: the day is the turn
        out.event  = endDay();
        out.newDay = true;
        return out;
    }
    if (winner() >= 0)       out.error = "The war is over.";
    else if (m_pending)      out.error = "Fight the battle, or call it off, before the turn ends.";
    else if (m_pendingChest) out.error = "Choose what to take from the chest before the turn ends.";
    if (out.error.empty()) passTurn(out);
    return out;
}

void AdventureSession::passTurn(TurnEnd& out) {
    m_spoils = {};                   // the last battle's spoils were the side's that fought it
    int next = m_active + 1;
    while (next < sideCount() && m_sides[next].defeated) ++next;
    if (next >= sideCount()) {       // the last side has ended: the day turns, once
        out.event  = turnDay();
        out.newDay = true;
        next = 0;
        while (next < sideCount() && m_sides[next].defeated) ++next;
    }
    m_active = next < sideCount() ? next : 0;
    Side& s = cur();
    if (s.heroBeaten)                // the fallen hero is back, alone, in a town of its own
        for (const auto& obj : m_map.objects())
            if (obj.type == ObjType::Town && owner(obj.pos) == s.faction) {
                s.hero.pos   = obj.pos;
                s.heroBeaten = false;
                break;
            }
    recomputeVisibility();
    if (out.newDay && !s.tendedIn.empty()) {
        const std::string note = "The bitten are tended in " + s.tendedIn + ".";
        out.event = out.event.empty() ? note : out.event + " " + note;
    }
}

// Each living side in turn order: its income; the calendar once; then the
// wages (after the day's income: the hall's characters, decided 2026-11-16),
// growth, movement and tending. The active side is switched to each in turn,
// so a side's own governors, skills and stables count for it.
std::string AdventureSession::turnDay() {
    for (m_active = 0; m_active < sideCount(); ++m_active) {
        if (cur().defeated) continue;
        coffers() += extraIncome(cur().faction);   // halls, governors, the commander's skills
    }
    m_active = 0;
    TownStateMap none;               // weekly growth is per-roster here, as in endDay()
    m_turns.nextDay(cur().hero, m_control, *m_resources, none);   // mines and towns pay every holder; the day moves on
    for (m_active = 0; m_active < sideCount(); ++m_active)
        if (!cur().defeated) payUpkeep();
    m_active = 0;
    if (dayOfWeek() == 7)
        for (const auto& obj : m_map.objects()) {
            if (!m_towns.count(obj.pos)) continue;
            const int holder = sideOf(owner(obj.pos));
            m_active = holder >= 0 ? holder : 0;   // its holder's growth bonus
            growTown(obj.pos);
        }
    for (m_active = 0; m_active < sideCount(); ++m_active) {
        if (cur().defeated) continue;
        cur().movesMax = DEFAULT_MOVES + movesBonus();
        cur().moves    = cur().movesMax;
        tendBitten();
    }
    m_active = 0;
    std::string event = m_turns.lastEvent();
    if (event.empty() && dayOfWeek() == 7)
        event = "Recruits gather in the towns for the coming week.";
    return event;
}

// A night under a roof of your own cures the bitten.
std::string AdventureSession::tendBitten() {
    cur().tendedIn.clear();
    const MapObjectDef* here = m_map.objectAt(cur().hero.pos);
    if (cur().bitten.empty() || cur().heroBeaten || !here || here->type != ObjType::Town
            || owner(cur().hero.pos) != cur().faction) return "";
    cur().bitten.clear();
    cur().tendedIn = here->name;
    return "The bitten are tended in " + here->name + ".";
}

std::string AdventureSession::endDay() {
    if (m_versus) {
        const TurnEnd turn = endTurn();
        return turn.error.empty() ? turn.event : turn.error;
    }
    if (m_won || m_lost || m_scenario.blocksAdventure()) return "The expedition awaits your decision.";
    const bool mobilized = rivalMobilized();
    const ResourcePool restingTreasury = m_turns.faction(Faction::AI).treasury;
    runRivals();
    TownStateMap none;  // weekly growth is per-roster here, not TurnManager's all-units tick
    payUpkeep();
    for (const Side& s : m_sides)              // halls; the active side's governors
        m_turns.faction(s.faction).treasury += extraIncome(s.faction);
    m_turns.faction(Faction::AI).treasury += extraIncome(Faction::AI);
    m_turns.nextDay(cur().hero, m_control, *m_resources, none);
    if (!mobilized) m_turns.faction(Faction::AI).treasury = restingTreasury;
    cur().movesMax = DEFAULT_MOVES + movesBonus();
    if (dayOfWeek() == 7)
        for (auto& [coord, town] : m_towns)
            if (owner(coord) != Faction::AI || mobilized) growTown(coord);
    cur().moves = cur().movesMax;
    std::string event = m_turns.lastEvent();
    // TurnManager ticks weekly growth on day 7, 14, 21 …
    if (event.empty() && dayOfWeek() == 7)
        event = "Recruits gather in the towns for the coming week.";
    if (const std::string note = tendBitten(); !note.empty())
        event = event.empty() ? note : event + " " + note;
    m_scenario.fire(*this, "night", {{"day", day()}});
    m_scenario.fire(*this, "day", {{"day", day()}});
    return event;
}

// ── Army ──────────────────────────────────────────────────────────────────────

std::vector<AdventureSession::Stack> AdventureSession::army() const { return army(m_active); }

std::vector<AdventureSession::Stack> AdventureSession::army(int side) const {
    const Side& s = m_sides.at(side);
    std::vector<Stack> out;
    for (const auto& slot : s.hero.army)
        if (!slot.isEmpty()) out.push_back({slot.unitType->id, slot.count, s.bitten.count(slot.unitType->id) > 0});
    return out;
}

std::vector<AdventureSession::Stack> AdventureSession::setArmy(const std::vector<Stack>& stacks) {
    cur().hero.stackRoom = stackRoom();
    cur().hero.army = {};
    cur().bitten.clear();   // a stack that died out (or left) loses its mark
    std::vector<Stack> left;
    for (const auto& s : stacks) {
        const UnitType* u = m_resources->unit(s.id);
        if (!u || s.count <= 0) continue;
        if (!cur().hero.addUnit(u, s.count)) {   // a sixth kind of soldier: no room in the column
            auto it = std::find_if(left.begin(), left.end(), [&](const Stack& l) { return l.id == s.id; });
            if (it == left.end()) left.push_back(s); else it->count += s.count;
            continue;
        }
        if (s.bitten) cur().bitten.insert(s.id);
    }
    for (const auto& s : left)
        std::cerr << "[AdventureSession] the army holds " << cur().hero.stackRoom << " stacks at most: "
                  << s.count << " " << s.id << " left out\n";
    return left;
}

std::string AdventureSession::unitName(const std::string& unitId) const {
    const UnitType* u = m_resources ? m_resources->unit(unitId) : nullptr;
    return u && !u->name.empty() ? u->name : unitId;
}

// ── Garrisons ─────────────────────────────────────────────────────────────────

const std::vector<AdventureSession::Stack>* AdventureSession::garrison(const HexCoord& c) const {
    auto it = m_garrisons.find(c);
    return it == m_garrisons.end() || it->second.empty() ? nullptr : &it->second;
}

std::optional<std::string> AdventureSession::transfer(const HexCoord& site, const std::string& unitId,
                                                      int count, bool toGarrison) {
    if (owner(site) != cur().faction) return "You can only garrison mines and towns you hold.";
    if (cur().heroBeaten)               return "Your hero has fallen.";
    if (cur().hero.pos != site)             return "Your hero must be there to move troops.";
    if (count <= 0)                     return "Choose how many to move.";
    auto& held = m_garrisons[site];
    auto inGarrison = std::find_if(held.begin(), held.end(), [&](const Stack& s) { return s.id == unitId; });
    if (toGarrison) {
        ArmySlot* slot = cur().hero.findStack(unitId);
        cur().hero.stackRoom = stackRoom();
        if (!slot || slot->count < count) return "Your army does not have that many.";
        if (cur().hero.armySize() == 1 && slot->count == count) return "The hero cannot travel without an army.";
        if (inGarrison == held.end() && (int)held.size() >= 5) return "The garrison has no free slot.";
        slot->count -= count;
        if (slot->count == 0) { *slot = ArmySlot{}; cur().bitten.erase(unitId); }
        if (inGarrison == held.end()) held.push_back({unitId, count});
        else inGarrison->count += count;
    } else {
        if (inGarrison == held.end() || inGarrison->count < count) return "The garrison does not have that many.";
        const UnitType* u = m_resources->unit(unitId);
        if (!u) return "Unknown unit.";
        cur().hero.stackRoom = stackRoom();
        if (!cur().hero.findStack(unitId) && cur().hero.armyFull()) return "Your army has no free slot.";
        cur().hero.addUnit(u, count);
        inGarrison->count -= count;
        if (inGarrison->count == 0) held.erase(inGarrison);
    }
    return std::nullopt;
}

// ── Towns ─────────────────────────────────────────────────────────────────────

std::string AdventureSession::rosterFor(int owner) {
    switch (owner) {
        case Faction::Player: return Side::DEFAULT_ROSTER;
        case Faction::AI:     return "shariw";
        default:              return "";
    }
}

std::string AdventureSession::rosterOf(int owner) const {
    const int side = sideOf(owner);
    return side < 0 ? rosterFor(owner) : m_sides[side].roster;
}

bool AdventureSession::knownRoster(const std::string& roster) const {
    if (roster.empty()) return false;
    if (!m_resources->buildingsFor(roster).empty()) return true;
    for (const UnitType* u : m_resources->unitsByTier())
        if (u->faction == roster) return true;
    return false;
}

std::string AdventureSession::townRoster(const HexCoord& c) const {
    const auto* obj = m_map.objectAt(c);
    if (obj && obj->type == ObjType::Town) {
        if (!obj->kind.empty()) return obj->kind;
        if (const TownState* t = town(c); t && !t->roster.empty()) return t->roster;
        if (!m_scenario.rivalLord().empty()) return rosterFor(Faction::Player);   // a lord's war: every town is the first side's people
    }
    return rosterOf(owner(c));
}

// On a map of several sides a town with no roster of its own takes that of the
// first side to hold it, and drops what another roster had built there.
void AdventureSession::settleRosters() {
    if (sideCount() < 2) return;
    for (auto& [c, t] : m_towns) {
        const MapObjectDef* obj = m_map.objectAt(c);
        const int side = sideOf(owner(c));
        if (!obj || obj->type != ObjType::Town || !obj->kind.empty() || !t.roster.empty() || side < 0) continue;
        t.roster = m_sides[side].roster;
        for (auto it = t.buildings.begin(); it != t.buildings.end();) {
            const BuildingDef* b = m_resources->building(*it);
            it = b && b->faction != t.roster ? t.buildings.erase(it) : std::next(it);
        }
    }
}

void AdventureSession::growTown(const HexCoord& c) {
    if (const MapObjectDef* obj = m_map.objectAt(c); obj && obj->type == ObjType::Dwelling) {
        if (const UnitType* u = m_resources->unit(obj->kind)) m_towns[c].recruitPool[u->id] += u->weeklyGrowth;
        return;
    }
    std::string roster = townRoster(c);
    if (roster.empty()) return;
    auto& pool = m_towns[c].recruitPool;
    const double bonus = growthBonus(c);
    for (const UnitType* u : m_resources->unitsByTier())
        if (u->faction == roster && canRecruitHere(c, u->id))
            pool[u->id] += static_cast<int>(u->weeklyGrowth * (1.0 + bonus) + 0.5);
}

void AdventureSession::ensureBuildings(const HexCoord& c) {
    const MapObjectDef* obj = m_map.objectAt(c);
    if (!obj || obj->type != ObjType::Town) return;
    std::string roster = townRoster(c);
    if (roster.empty() && owner(c) == Faction::Neutral) roster = m_sides.front().roster;   // unheld: the first side's kind of town
    auto& built = m_towns[c].buildings;
    for (const BuildingDef* b : m_resources->buildingsFor(roster))
        if (built.count(b->id)) return;           // already has this faction's buildings
    const TownDef* own = m_resources->townDef(obj->name);
    bool any = false;                            // the town's own starting set, if it has one for this faction
    if (own)
        for (const auto& id : own->starting)
            if (const BuildingDef* b = m_resources->building(id); b && b->faction == roster) { built.insert(id); any = true; }
    if (any) return;
    for (const BuildingDef* b : m_resources->buildingsFor(roster))
        if (b->starting) built.insert(b->id);
}

bool AdventureSession::canRecruitHere(const HexCoord& c, const std::string& unitId) const {
    if (const MapObjectDef* obj = m_map.objectAt(c); obj && obj->type == ObjType::Dwelling)
        return obj->kind == unitId;               // a map dwelling is its own building
    const BuildingDef* dwelling = m_resources->dwellingFor(unitId);
    if (!dwelling) return true;
    const TownState* t = town(c);
    return t && t->buildings.count(dwelling->id);
}

double AdventureSession::growthBonus(const HexCoord& c) const {
    double best = 0;
    if (const TownState* t = town(c))
        for (const auto& id : t->buildings)
            if (const BuildingDef* b = m_resources->building(id)) best = std::max(best, b->growth);
    if (owner(c) == cur().faction) best += heroEffects().growth;   // Quartermaster: Supply Lines
    return best;
}

int AdventureSession::townGold(const HexCoord& c) const {
    int best = 0;
    if (const TownState* t = town(c))
        for (const auto& id : t->buildings)
            if (const BuildingDef* b = m_resources->building(id)) best = std::max(best, b->income);
    return best > 0 ? best : m_resources->mineIncome(ObjType::Town)[Resource::Gold];
}

bool AdventureSession::hasMarket() const {
    for (const auto& [c, t] : m_towns) {
        if (owner(c) != cur().faction) continue;
        for (const auto& id : t.buildings)
            if (const BuildingDef* b = m_resources->building(id); b && b->market) return true;
    }
    return false;
}

AdventureSession::ArmyBonus AdventureSession::armyBonus() const { return sideBonus(true); }

AdventureSession::ArmyBonus AdventureSession::sideBonus(bool commander) const {
    ArmyBonus out;
    for (const auto& [c, t] : m_towns) {
        if (owner(c) != cur().faction) continue;
        for (const auto& id : t.buildings)
            if (const BuildingDef* b = m_resources->building(id)) {
                out.attack = std::max(out.attack, b->attackBonus);
                out.readiedShot |= b->readiedShot;
            }
    }
    if (!commander) return out;                     // a garrison alone: the buildings only
    const HeroEffects skills = heroEffects();       // the commander's path
    out.attack  += skills.attack;
    out.defense += skills.defense;
    out.readiedShot |= skills.readiedShot;
    for (const auto& [slot, id] : cur().equipped)
        if (const WondrousItem* item = m_resources->item(id)) {
            const auto* power = m_resources->abilities().find(item->power);
            if (power && power->armyItem && std::find(out.itemPowers.begin(), out.itemPowers.end(), item->power) == out.itemPowers.end())
                out.itemPowers.push_back(item->power);
            for (const auto& e : item->passiveEffects) {
                if (e.stat == "attack")       out.attack  += e.amount;
                else if (e.stat == "defense") out.defense += e.amount;
                else if (e.stat == "speed")   out.speed   += e.amount;
            }
        }
    return out;
}

std::optional<std::string> AdventureSession::useItem(const std::string& id) {
    if (!started() || m_pending || m_pendingChest || m_won || m_lost || cur().heroBeaten || m_scenario.blocksAdventure())
        return "Finish the current encounter or decision first.";
    const auto* item = m_resources->item(id);
    if (!item || item->power.empty() || !hasItem(id)) return "No usable item.";
    const auto& worn = cur().equipped;
    if (std::none_of(worn.begin(), worn.end(), [&](const auto& slot) { return slot.second == id; }))
        return "Equip this item first.";
    if (itemUsedToday()) return "Your commander can use another item tomorrow.";
    if (item->power == "item_march") {
        cur().moves += 2;
        cur().movesMax += 2;
    } else if (item->power == "item_ward") {
        const auto before = cur().explored.size();
        revealArea(cur().hero.pos, 7);
        if (cur().explored.size() == before) return "All terrain within 7 hexes is already charted.";
    } else if (item->power == "item_rally") {
        ResourcePool supplies;
        supplies[Resource::Wood] = supplies[Resource::Stone] = 1;
        give(supplies);
    } else return "No map effect.";
    cur().mapPower = item->power;
    cur().itemDay = day();
    return std::nullopt;
}

const std::vector<std::string>& AdventureSession::equipSlots() {
    static const std::vector<std::string> slots = {"helm", "amulet", "armor", "weapon", "boots", "trinket1", "trinket2"};
    return slots;
}

std::vector<std::string> AdventureSession::backpack() const {
    std::vector<std::string> out;
    for (const auto& id : cur().items) {
        if (const WondrousItem* item = m_resources->item(id); item && item->isKeepsake()) continue;
        bool worn = false;
        for (const auto& [slot, w] : cur().equipped) worn |= w == id;
        if (!worn) out.push_back(id);
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::optional<std::string> AdventureSession::equip(const std::string& itemId) {
    if (!cur().items.count(itemId)) return "You do not carry that.";
    for (const auto& [slot, w] : cur().equipped) if (w == itemId) return "Already worn.";
    const WondrousItem* item = m_resources->item(itemId);
    if (!item) return "Unknown item.";
    if (item->isKeepsake()) return item->name + " is a keepsake: it is kept, not worn.";
    std::vector<std::string> fits;
    if (item->slot == "trinket") fits = {"trinket1", "trinket2"};
    else fits = {item->slot};
    for (const auto& slot : fits)
        if (!cur().equipped.count(slot)) { cur().equipped[slot] = itemId; return std::nullopt; }
    // Full: swap with the first slot, unless what is there is cursed.
    const std::string& slot = fits.front();
    const WondrousItem* worn = m_resources->item(cur().equipped[slot]);
    if (worn && worn->cursed) return worn->name + " is cursed and will not come off.";
    cur().equipped[slot] = itemId;
    return std::nullopt;
}

std::optional<std::string> AdventureSession::unequip(const std::string& slot) {
    auto it = cur().equipped.find(slot);
    if (it == cur().equipped.end()) return "Nothing is worn there.";
    const WondrousItem* worn = m_resources->item(it->second);
    if (worn && worn->cursed) return worn->name + " is cursed and will not come off.";
    cur().equipped.erase(it);
    return std::nullopt;
}

std::string AdventureSession::buildBlocker(const HexCoord& c, const std::string& id) const {
    const TownState* t = town(c);
    const MapObjectDef* obj = m_map.objectAt(c);
    if (!t || !obj || obj->type != ObjType::Town) return "There is no town here.";
    if (owner(c) != cur().faction) return "This town does not answer to you.";
    const BuildingDef* b = m_resources->building(id);
    if (!b || b->faction != townRoster(c)) return "Unknown building.";
    if (t->buildings.count(id)) return "Already built.";
    for (const auto& need : b->requires)
        if (!t->buildings.count(need)) {
            const BuildingDef* n = m_resources->building(need);
            return "Needs " + (n ? n->name : need) + ".";
        }
    if (t->builtOnDay == day()) {
        const BuildingDef* today = m_resources->building(t->lastBuilt);
        return "Tomorrow: " + (today ? today->name : std::string("a building")) + " went up here today.";
    }
    if (!treasury().canAfford(b->cost)) return "You cannot afford it.";
    return "";
}

std::optional<std::string> AdventureSession::build(const HexCoord& c, const std::string& id) {
    if (std::string why = buildBlocker(c, id); !why.empty()) return why;
    const BuildingDef* b = m_resources->building(id);
    TownState& t = m_towns[c];
    coffers() -= b->cost;
    t.buildings.insert(id);
    t.builtOnDay = day();
    t.lastBuilt = id;
    if (!b->unlocks.empty())                     // a new dwelling: its first week's recruits
        if (const UnitType* u = m_resources->unit(b->unlocks))
            t.recruitPool[u->id] += static_cast<int>(u->weeklyGrowth * (1.0 + growthBonus(c)) + 0.5);
    return std::nullopt;
}

namespace {
// Marketplace value of one unit of each resource, in gold.
int resourceValue(Resource r) {
    switch (r) {
        case Resource::Gold:     return 1;
        case Resource::Wood:     case Resource::Stone:   return 150;
        default:                 return 400;
    }
}
}

int AdventureSession::tradeQuote(Resource give, Resource get, int amount) {
    if (give == get || amount <= 0) return 0;
    // The market buys at half value and sells at one and a half; gold is gold.
    const double sold = amount * (give == Resource::Gold ? 1.0 : 0.5 * resourceValue(give));
    const double price = get == Resource::Gold ? 1.0 : 1.5 * resourceValue(get);
    return static_cast<int>(sold / price);
}

AdventureSession::TradeResult AdventureSession::trade(Resource give, Resource get, int amount) {
    if (!hasMarket()) return {0, "You need a Marketplace in a town you hold."};
    ResourcePool& treasury = coffers();
    if (amount <= 0 || treasury[give] < amount) return {0, "You do not have that much to trade."};
    const int received = tradeQuote(give, get, amount);
    if (received <= 0) return {0, "That is not enough to buy even one."};
    treasury[give] -= amount;
    treasury[get] += received;
    return {received, ""};
}

ResourcePool AdventureSession::extraIncome(int faction) const {
    ResourcePool extra;

    const int flat = m_resources->mineIncome(ObjType::Town)[Resource::Gold];
    for (const auto& [c, ctrl] : m_control)
        if (ctrl.objType == ObjType::Town && ctrl.ownerFaction == faction)
            extra[Resource::Gold] += townGold(c) - flat;       // halls beyond the flat town income
    if (faction != cur().faction) return extra;   // the rest is the active side's own
    for (const auto& sc : cur().specials)   // governors
        if (sc.stationed && owner(*sc.stationed) == cur().faction && sc.unpaidDays < SULK_DAYS)
            extra[Resource::Gold] += 100 * sc.level;
    extra[Resource::Gold] += heroEffects().gold;   // Quartermaster: Requisition
    return extra;
}

const TownState* AdventureSession::town(const HexCoord& c) const {
    auto it = m_towns.find(c);
    return it == m_towns.end() ? nullptr : &it->second;
}

std::optional<std::string> AdventureSession::recruit(const HexCoord& at, const std::string& unitId, int count) {
    auto it = m_towns.find(at);
    if (it == m_towns.end())            return "There is no town here.";
    if (owner(at) != cur().faction)     return "This town does not answer to you.";
    if (cur().heroBeaten)               return "Your hero has fallen.";
    if (cur().hero.pos != at)               return "Your hero must be in the town to recruit.";
    const UnitType* u = m_resources->unit(unitId);
    if (!u || count <= 0)               return "Unknown unit.";
    if (!canRecruitHere(at, unitId)) {
        const BuildingDef* d = m_resources->dwellingFor(unitId);
        return "Build the " + (d ? d->name : std::string("dwelling")) + " to recruit them.";
    }
    int& available = it->second.recruitPool[unitId];
    if (count > available)              return "Not enough recruits available this week.";
    ResourcePool cost;
    for (int i = 0; i < RESOURCE_COUNT; ++i) cost.amounts[i] = u->cost.amounts[i] * count;
    ResourcePool& treasury = coffers();
    if (!treasury.canAfford(cost))      return "You cannot afford that many.";
    cur().hero.stackRoom = stackRoom();
    if (!cur().hero.findStack(unitId) && cur().hero.armyFull()) return "Your army has no free slot.";
    cur().hero.addUnit(u, count);
    treasury -= cost;
    available -= count;
    return std::nullopt;
}

// ── State ─────────────────────────────────────────────────────────────────────

ResourcePool AdventureSession::dailyIncome(int faction) const {
    ResourcePool total;
    for (const auto& [coord, ctrl] : m_control)
        if (ctrl.ownerFaction == faction)
            total += m_resources->mineIncome(ctrl.objType);
    total += extraIncome(faction);
    return total;
}

bool AdventureSession::openTile(const HexCoord& c) {
    if (!m_map.tileAt(c)) return false;
    m_opened.insert(c);
    return true;
}

bool AdventureSession::passable(const HexCoord& c) const {
    const MapTile* t = m_map.tileAt(c);
    return t && (t->passable || m_opened.count(c) > 0);
}

int AdventureSession::owner(const HexCoord& c) const {
    auto it = m_control.find(c);
    return it == m_control.end() ? Faction::Neutral : it->second.ownerFaction;
}

// ── Sides ─────────────────────────────────────────────────────────────────────

bool AdventureSession::setActiveSide(int i) {
    if (i < 0 || i >= sideCount()) return false;
    if (i == m_active) return true;
    if (m_versus || m_pending || m_pendingChest) return false;   // the turn order's, or an action in flight
    m_active = i;
    return true;
}

int AdventureSession::sideOf(int faction) const {
    for (int i = 0; i < sideCount(); ++i)
        if (m_sides[i].faction == faction) return i;
    return -1;
}

int AdventureSession::addSide(const HexCoord& start, const std::string& roster) {
    if (!m_started || !m_map.tileAt(start) || !knownRoster(roster)) return -1;
    Side s;
    s.faction = m_turns.addFaction("Side " + std::to_string(sideCount() + 1), STARTING_GOLD);
    s.roster  = roster;
    s.hero.factionId = s.faction;
    s.hero.pos = start;
    std::vector<HexCoord> bare;      // the map gave this faction towns: no roster until now
    for (const auto& [c, t] : m_towns)
        if (owner(c) == s.faction && townRoster(c).empty()) bare.push_back(c);
    m_sides.push_back(std::move(s));
    settleRosters();
    for (const auto& c : bare) { ensureBuildings(c); growTown(c); }
    const int index = sideCount() - 1, was = m_active;
    m_active = index;            // its first look at the map
    recomputeVisibility();
    m_active = was;
    return index;
}

// ── Fog of war ────────────────────────────────────────────────────────────────

void AdventureSession::recomputeVisibility() {
    cur().visible.clear();
    if (!cur().heroBeaten) revealFrom(cur().hero.pos, SIGHT_RADIUS + sightBonus());
    for (const auto& [coord, ctrl] : m_control)
        if (ctrl.ownerFaction == cur().faction)
            revealFrom(coord, OWNED_SIGHT_RADIUS);
    cur().explored.insert(cur().visible.begin(), cur().visible.end());
    if (m_versus)                                      // other heroes in sight: where, when, how strong
        for (int i = 0; i < sideCount(); ++i) {
            const Side& other = m_sides[i];
            if (i == m_active || other.heroBeaten || other.defeated || !cur().visible.count(other.hero.pos)) continue;
            Side::Sighting seen{other.hero.pos, day(), {}};
            for (const auto& st : army(i)) seen.army.emplace_back(st.id, st.count);
            cur().heroesSeen[i] = seen;
        }
    for (const auto& [cell, enc] : m_encounters)       // camps in sight: remembered as they stand
        if (cur().visible.count(cell)) cur().campsSeen[cell] = enc.guardsJson;
    for (auto it = cur().campsSeen.begin(); it != cur().campsSeen.end();)
        it = cur().visible.count(it->first) && !m_encounters.count(it->first) ? cur().campsSeen.erase(it) : std::next(it);
    if (!m_versus) return;
    for (const auto& [cell, ctrl] : m_control) {       // other sides' sites in sight: whose, and who defends them
        if (!cur().visible.count(cell)) continue;
        const int holder = ctrl.ownerFaction;
        if (holder == cur().faction || sideOf(holder) < 0) { cur().sitesSeen.erase(cell); continue; }
        const BattleSide who = defendersAt(cell);
        Side::SiteSighting seen{day(), holder, {}, who.bonus.attack, who.bonus.defense, who.bonus.speed, who.bonus.readiedShot};
        for (const auto& st : who.army) seen.army.emplace_back(st.id, st.count);
        cur().sitesSeen[cell] = seen;
    }
}

// BFS out to 'radius'. Mountains and walls are seen but block sight past them.
void AdventureSession::revealFrom(const HexCoord& origin, int radius) {
    std::unordered_set<HexCoord> seen{origin};
    std::queue<std::pair<HexCoord, int>> frontier;
    frontier.push({origin, 0});
    cur().visible.insert(origin);
    while (!frontier.empty()) {
        auto [coord, dist] = frontier.front();
        frontier.pop();
        if (dist >= radius) continue;
        for (int d = 0; d < 6; ++d) {
            HexCoord nb = coord.neighbor(d);
            const MapTile* t = m_map.tileAt(nb);
            if (!t || !seen.insert(nb).second) continue;
            cur().visible.insert(nb);
            if (!blocksSight(t->terrain)) frontier.push({nb, dist + 1});
        }
    }
}

std::string AdventureSession::departureRoute() const {
    for (const auto& obj : m_map.objects())
        if (obj.name == m_scenario.rivalLord().value("home", "") && owner(obj.pos) == Faction::Player)
            return "castle_road";
    if (m_scenario.firedOn("escort_orders") >= 0) return "patrol_cut";
    if (m_scenario.firedOn("southern_route") >= 0 || m_scenario.firedOn("southern_route_visit") >= 0)
        return "southern_track";
    return "";
}

bool AdventureSession::rivalMobilized() const {
    const auto& lord = m_scenario.rivalLord();
    return lord.empty() || m_scenario.firedOn(lord.value("mobilize_after", "")) >= 0;
}
