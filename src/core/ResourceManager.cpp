#include "ResourceManager.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <algorithm>
#include <iterator>
#include <cctype>

using json = nlohmann::json;

// JSON key names for each Resource enum slot (matches data/units.json).
static const char* kResourceKeys[] = {
    "Gold", "Wood", "Stone", "Obsidian", "Crystal"
};
static_assert(sizeof(kResourceKeys) / sizeof(kResourceKeys[0]) == RESOURCE_COUNT,
              "kResourceKeys must match RESOURCE_COUNT");

// ── Public ────────────────────────────────────────────────────────────────────

std::optional<std::string> ResourceManager::load(const std::string& dataDir) {
    m_units.clear();
    m_factionNames.clear();
    m_battleFactions.clear();
    m_spells.clear();
    m_items.clear();
    m_mineIncome.clear();
    m_buildings.clear();
    m_townDefs.clear();
    m_unitsByTier.clear();
    m_allSpells.clear();
    m_allItems.clear();
    m_combatTips.clear();
    m_combatLayouts = {};
    m_abilities = AbilityBook::builtin();
    m_scClasses.clear();
    m_scHallRules = {};
    m_world = {};
    m_loaded = false;

    if (auto err = loadUnits    (dataDir + "/units.json"))     return err;
    if (auto err = loadSpells   (dataDir + "/spells.json"))    return err;
    if (auto err = loadBuildings(dataDir + "/buildings.json")) return err;
    if (auto err = loadItems    (dataDir + "/items.json"))     return err;
    if (auto err = loadCombatTips(dataDir + "/combat_tips.json")) return err;
    if (auto err = loadCombatLayouts(dataDir + "/combat_layouts.json")) return err;
    if (auto err = loadWorld(dataDir + "/world.json")) return err;
    // Optional, and after the layouts (place_obstacle names their obstacle kinds).
    if (std::ifstream(dataDir + "/abilities.json").is_open())
        if (auto err = loadAbilitiesFile(dataDir + "/abilities.json")) return err;
    if (std::ifstream(dataDir + "/sc_classes.json").is_open())
        if (auto err = loadScClassesFile(dataDir + "/sc_classes.json")) return err;

    rebuildViews();
    // Older data sets without battle definitions offer each troop roster separately.
    std::map<std::string, std::string> rosters;
    for (const UnitType* u : m_unitsByTier) {
        const auto& id = u->faction;
        if (id.empty() || id == "neutral" || u->isCompanion() || u->cost[Resource::Gold] <= 0) continue;
        rosters[id] = id;
    }
    if (m_battleFactions.empty()) {
        for (auto& [id, name] : rosters) {
            name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
            if (const auto* called = factionName(id)) name = *called;
            m_battleFactions.push_back({id, name, "", "", "", {}});
        }
    }
    for (const auto& faction : m_battleFactions) {
        if (!rosters.count(faction.id)) return "No troops for battle faction '" + faction.id + "'";
        for (const auto& ally : faction.allies)
            if (!rosters.count(ally) || ally == faction.id)
                return "Invalid ally '" + ally + "' of battle faction '" + faction.id + "'";
    }
    m_loaded = true;
    return std::nullopt;
}

const UnitType* ResourceManager::unit(const std::string& id) const {
    auto it = m_units.find(id);
    return it != m_units.end() ? &it->second : nullptr;
}

const SpellDef* ResourceManager::spell(const std::string& id) const {
    auto it = m_spells.find(id);
    return it != m_spells.end() ? &it->second : nullptr;
}

const BuildingDef* ResourceManager::building(const std::string& id) const {
    for (const auto& b : m_buildings) if (b.id == id) return &b;
    return nullptr;
}

std::vector<const BuildingDef*> ResourceManager::buildingsFor(const std::string& faction) const {
    std::vector<const BuildingDef*> out;
    for (const auto& b : m_buildings) if (b.faction == faction) out.push_back(&b);
    return out;
}

const BuildingDef* ResourceManager::dwellingFor(const std::string& unitId) const {
    for (const auto& b : m_buildings) if (b.unlocks == unitId) return &b;
    return nullptr;
}

const TownDef* ResourceManager::townDef(const std::string& name) const {
    auto it = m_townDefs.find(name);
    return it != m_townDefs.end() ? &it->second : nullptr;
}

const WondrousItem* ResourceManager::item(const std::string& id) const {
    auto it = m_items.find(id);
    return it != m_items.end() ? &it->second : nullptr;
}

// ── Private ───────────────────────────────────────────────────────────────────

// Optional: a data dir without combat_tips.json has no tips. Every tip's "when"
// (and every key the file's when_keys documents) must be one the engine evaluates.
std::optional<std::string> ResourceManager::loadCombatTips(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) return std::nullopt;
    json root;
    try { root = json::parse(f); }
    catch (const json::exception& e) {
        return std::string("ResourceManager: JSON parse error in ") + path + ": " + e.what();
    }
    const auto& keys = combatTipWhenKeys();
    auto known = [&](const std::string& k) { return std::find(keys.begin(), keys.end(), k) != keys.end(); };
    const json documented = root.value("when_keys", json::object());
    for (const auto& [key, about] : documented.items())
        if (!known(key)) return path + ": when key '" + key + "' has no evaluator in the engine";
    const json tips = root.value("tips", json::array());
    for (const auto& j : tips) {
        CombatTip tip;
        tip.id      = j.value("id", "");
        tip.when    = j.value("when", "");
        tip.speaker = j.value("speaker", "");
        tip.text    = j.value("text", "");
        tip.maps    = j.value("maps", std::vector<std::string>{});
        tip.actor   = j.value("actor", "");
        tip.kind    = j.value("kind", "");
        if (tip.id.empty()) return path + ": a tip has no id";
        if (!known(tip.when)) return path + ": tip '" + tip.id + "' waits for unknown when '" + tip.when + "'";
        const std::string repeat = j.value("repeat", "campaign");
        if (repeat != "campaign" && repeat != "battle")
            return path + ": tip '" + tip.id + "' repeat must be \"campaign\" or \"battle\", not '" + repeat + "'";
        tip.perBattle = repeat == "battle";
        const json reply = j.value("reply", json::array());
        if (!reply.is_array() || reply.size() > 2) return path + ": tip '" + tip.id + "' has more than two reply lines";
        for (const auto& line : reply) {
            CombatTipLine said{line.value("speaker", ""), line.value("text", "")};
            if (said.speaker.empty() || said.text.empty())
                return path + ": tip '" + tip.id + "' has a reply line without a speaker or text";
            tip.reply.push_back(std::move(said));
        }
        m_combatTips.push_back(std::move(tip));
    }
    return std::nullopt;
}

// Optional: a data dir without combat_layouts.json fights every battle on the
// default field. Every layout is validated as it loads (see validateCombatLayout).
std::optional<std::string> ResourceManager::loadCombatLayouts(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) return std::nullopt;
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (auto err = parseCombatLayouts(text, m_combatLayouts)) return path + ": " + *err;
    return std::nullopt;
}

const std::string* ResourceManager::factionName(const std::string& id) const {
    auto it = m_factionNames.find(id);
    return it == m_factionNames.end() ? nullptr : &it->second;
}

const SCClassDef* ResourceManager::scClass(const std::string& id) const {
    auto it = m_scClasses.find(id);
    return it != m_scClasses.end() ? &it->second : nullptr;
}

std::optional<std::string> ResourceManager::loadAbilitiesFile(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) return "ResourceManager: cannot open " + path;
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return parseAbilities(text, path, &m_combatLayouts.kinds, m_abilities);
}

std::optional<std::string> ResourceManager::loadScClassesFile(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) return "ResourceManager: cannot open " + path;
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::map<std::string, SCClassDef> read;
    if (auto err = parseScClasses(text, path, m_abilities, read)) return err;
    if (auto err = parseScHallRules(text, path, m_scHallRules)) return err;
    for (auto& [id, cls] : read) {
        if (m_units.count(id)) return path + ": class '" + id + "': id: is already a unit in units.json";
        if (m_scClasses.count(id)) return path + ": class '" + id + "': id: is defined twice";
    }
    for (auto& [id, cls] : read) m_scClasses.emplace(id, std::move(cls));
    return std::nullopt;
}

// Optional: a data dir without world.json has no realms and no regalia. Every
// regalia piece must name an item loaded from items.json (see parseWorldDef).
std::optional<std::string> ResourceManager::loadWorld(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) return std::nullopt;
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    auto known = [this](const std::string& id) { return m_items.count(id) > 0; };
    if (auto err = parseWorldDef(text, known, m_world)) { m_world = {}; return path + ": " + *err; }
    return std::nullopt;
}

std::optional<std::string> ResourceManager::loadItems(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open())
        return "ResourceManager: cannot open " + path;

    json root;
    try { root = json::parse(f); }
    catch (const json::exception& e) {
        return std::string("ResourceManager: JSON parse error in ") + path + ": " + e.what();
    }

    for (const auto& j : root.value("items", json::array())) {
        WondrousItem it;
        it.id          = j.value("id",          "");
        it.name        = j.value("name",        "");
        it.description = j.value("description", "");
        it.kind        = j.value("kind",        "");
        it.power       = j.value("power", "");
        if (!it.power.empty() && (it.isKeepsake() || (it.power != "item_march" && it.power != "item_ward" && it.power != "item_rally")))
            return path + ": invalid power for " + it.id;
        it.slot        = j.value("slot",        "");
        it.cursed      = j.value("cursed",      false);

        it.text        = j.value("text",        "");

        if (j.contains("passiveEffects") && j["passiveEffects"].is_array()) {
            for (const auto& ej : j["passiveEffects"]) {
                ItemEffect e;
                e.stat   = ej.value("stat",   "");
                e.amount = ej.value("amount", 0);
                it.passiveEffects.push_back(std::move(e));
            }
        }

        if (it.isKeepsake()) { it.slot.clear(); it.passiveEffects.clear(); }   // read, never worn

        if (!it.id.empty())
            m_items.emplace(it.id, std::move(it));
    }
    return std::nullopt;
}

bool BattleFaction::includes(const std::string& roster) const {
    return id == roster || std::find(allies.begin(), allies.end(), roster) != allies.end();
}

std::optional<std::string> ResourceManager::loadUnits(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open())
        return "ResourceManager: cannot open " + path;

    json root;
    try { root = json::parse(f); }
    catch (const json::exception& e) {
        return std::string("ResourceManager: JSON parse error in ") + path + ": " + e.what();
    }

    try {
        for (const auto& j : root.value("factions", json::array())) {
            const std::string id = j.value("id", ""), name = j.value("name", "");
            if (id.empty() || name.empty() || !m_factionNames.emplace(id, name).second)
                return path + ": missing or duplicate faction name/id for '" + id + "'";
            if (!j.contains("battle")) continue;
            const auto& b = j.at("battle");
            m_battleFactions.push_back({id, b.value("name", name), b.at("land"), b.at("job"), b.at("counter"),
                                        b.value("allies", std::vector<std::string>{})});
        }
    } catch (const json::exception& e) {
        return path + ": invalid faction: " + e.what();
    }
    for (const auto& j : root.value("units", json::array())) {
        UnitType u;
        u.id          = j.value("id",          "");
        u.name        = j.value("name",        "");
        u.description = j.value("description", "");
        u.tier        = j.value("tier",        1);
        u.faction     = j.value("faction",     "");
        u.title       = j.value("title",       "");
        u.upkeep      = std::max(0, j.value("upkeep", 100));
        if (j.contains("lines") && j["lines"].is_object())
            for (const auto& [moment, text] : j["lines"].items())
                if (text.is_string()) u.lines[moment] = text.get<std::string>();
        u.attack      = j.value("attack",      1);
        u.defense     = j.value("defense",     1);
        u.resistance  = std::clamp(j.value("resistance", 0), 0, 50);
        u.minDamage   = j.value("minDamage",   1);
        u.maxDamage   = j.value("maxDamage",   1);
        u.hitPoints   = j.value("hitPoints",   1);
        u.speed       = j.value("speed",       4);
        u.moveRange   = j.value("moveRange",   3);
        u.shots       = j.value("shots",       0);
        u.skirmishGold = j.value("skirmishGold", 0);
        u.weeklyGrowth= j.value("weeklyGrowth",0);

        {
            std::string at = j.value("attackType", "physical");
            if      (at == "piercing") { u.attackType = AttackType::Piercing; u.defBypassRatio = 0.5f; }
            else if (at == "magical")  { u.attackType = AttackType::Magical;  u.defBypassRatio = 1.0f; }
            else                       { u.attackType = AttackType::Physical; u.defBypassRatio = 0.0f; }
            // Allow JSON to override the default bypass ratio for fine-tuning.
            if (j.contains("defBypassRatio"))
                u.defBypassRatio = j.value("defBypassRatio", u.defBypassRatio);
        }
        if (j.contains("aura") && j["aura"].is_object()) {
            u.auraRadius  = j["aura"].value("radius",  0);
            u.auraDefense = j["aura"].value("defense", 0);
        }
        if (j.contains("levelGrowth") && j["levelGrowth"].is_object()) {
            const auto& g = j["levelGrowth"];
            u.levelGrowth = {g.value("hitPoints", 0), g.value("attack", 0),
                             g.value("defense", 0), g.value("damage", 0)};
        }
        u.meshId      = j.value("meshId",      "");
        u.textureId   = j.value("textureId",   "");

        if (j.contains("abilities") && j["abilities"].is_array())
            u.abilities = j["abilities"].get<std::vector<std::string>>();

        if (j.contains("cost") && j["cost"].is_object()) {
            const auto& c = j["cost"];
            for (int i = 0; i < RESOURCE_COUNT; ++i)
                u.cost[static_cast<Resource>(i)] = c.value(kResourceKeys[i], 0);
        }

        if (!u.id.empty())
            m_units.emplace(u.id, std::move(u));
    }
    return std::nullopt;
}

std::optional<std::string> ResourceManager::loadSpells(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open())
        return "ResourceManager: cannot open " + path;

    json root;
    try { root = json::parse(f); }
    catch (const json::exception& e) {
        return std::string("ResourceManager: JSON parse error in ") + path + ": " + e.what();
    }

    for (const auto& j : root.value("spells", json::array())) {
        SpellDef s;
        s.id          = j.value("id",          "");
        s.name        = j.value("name",        "");
        s.school      = j.value("school",      "");
        s.level       = j.value("level",       1);
        s.manaCost    = j.value("manaCost",    0);
        s.targeting   = j.value("targeting",   "");
        s.radius      = j.value("radius",      0);
        s.description = j.value("description", "");

        if (j.contains("effects") && j["effects"].is_array()) {
            for (const auto& ej : j["effects"]) {
                SpellEffect e;
                e.type     = ej.value("type",     "");
                e.stat     = ej.value("stat",     "");
                e.amount   = ej.value("amount",   0);
                e.duration = ej.value("duration", 0);
                e.unitId   = ej.value("unitId",   "");
                e.formula  = ej.value("formula",  "");
                e.mode     = ej.value("mode",     "");
                s.effects.push_back(std::move(e));
            }
        }

        if (!s.id.empty())
            m_spells.emplace(s.id, std::move(s));
    }
    return std::nullopt;
}

std::optional<std::string> ResourceManager::loadBuildings(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open())
        return "ResourceManager: cannot open " + path;

    json root;
    try { root = json::parse(f); }
    catch (const json::exception& e) {
        return std::string("ResourceManager: JSON parse error in ") + path + ": " + e.what();
    }

    // String → ObjType lookup table.
    static const std::unordered_map<std::string, ObjType> kObjTypeMap = {
        { "GoldMine",     ObjType::GoldMine     },
        { "CrystalMine",  ObjType::CrystalMine  },
        { "Town",         ObjType::Town         },
        { "Dungeon",      ObjType::Dungeon      },
        { "Artifact",     ObjType::Artifact     },
        { "Sawmill",      ObjType::Sawmill      },
        { "Quarry",       ObjType::Quarry       },
        { "ObsidianVent", ObjType::ObsidianVent },
    };

    for (const auto& j : root.value("mineIncome", json::array())) {
        std::string typeName = j.value("type", "");
        auto typeIt = kObjTypeMap.find(typeName);
        if (typeIt == kObjTypeMap.end()) continue;

        ResourcePool pool;
        if (j.contains("dailyIncome") && j["dailyIncome"].is_object()) {
            const auto& inc = j["dailyIncome"];
            for (int i = 0; i < RESOURCE_COUNT; ++i)
                pool[static_cast<Resource>(i)] = inc.value(kResourceKeys[i], 0);
        }
        m_mineIncome[static_cast<int>(typeIt->second)] = pool;
    }

    for (const auto& j : root.value("buildings", json::array())) {
        BuildingDef b;
        b.id          = j.value("id", "");
        b.name        = j.value("name", "");
        b.description = j.value("description", "");
        b.faction     = j.value("faction", "");
        if (j.contains("cost") && j["cost"].is_object())
            for (int i = 0; i < RESOURCE_COUNT; ++i)
                b.cost[static_cast<Resource>(i)] = j["cost"].value(kResourceKeys[i], 0);
        b.requires    = j.value("requires", std::vector<std::string>{});
        b.income      = j.value("income", 0);
        b.growth      = j.value("growth", 0.0);
        b.unlocks     = j.value("unlocks", "");
        b.market      = j.value("market", false);
        b.attackBonus = j.value("attackBonus", 0);
        b.readiedShot = j.value("readiedShot", false);
        b.starting    = j.value("starting", false);
        b.hiresSpecials = j.value("hiresSpecials", false);
        if (b.id.empty()) continue;
        for (const auto& other : m_buildings)
            if (other.id == b.id) return "ResourceManager: duplicate building " + b.id;
        m_buildings.push_back(std::move(b));
    }
    for (const auto& b : m_buildings)
        for (const auto& need : b.requires)
            if (!building(need)) return "ResourceManager: building " + b.id + " requires unknown " + need;
    const json towns = root.value("towns", json::object());   // keep alive: items() refers into it
    for (const auto& [name, j] : towns.items()) {
        TownDef t;
        t.title    = j.value("title", "");
        t.art      = j.value("art", "");
        t.starting = j.value("starting", std::vector<std::string>{});
        for (const auto& id : t.starting)
            if (!building(id)) return "ResourceManager: town " + name + " starts with unknown " + id;
        m_townDefs[name] = std::move(t);
    }
    return std::nullopt;
}

ResourcePool ResourceManager::mineIncome(ObjType type) const {
    auto it = m_mineIncome.find(static_cast<int>(type));
    return it != m_mineIncome.end() ? it->second : ResourcePool{};
}

void ResourceManager::rebuildViews() {
    m_unitsByTier.clear();
    for (const auto& kv : m_units)
        m_unitsByTier.push_back(&kv.second);
    std::sort(m_unitsByTier.begin(), m_unitsByTier.end(),
        [](const UnitType* a, const UnitType* b) {
            if (a->tier != b->tier) return a->tier < b->tier;
            return a->name < b->name;
        });

    m_allSpells.clear();
    for (const auto& kv : m_spells)
        m_allSpells.push_back(&kv.second);
    std::sort(m_allSpells.begin(), m_allSpells.end(),
        [](const SpellDef* a, const SpellDef* b) {
            if (a->level != b->level) return a->level < b->level;
            return a->name < b->name;
        });

    m_allItems.clear();
    for (const auto& kv : m_items)
        m_allItems.push_back(&kv.second);
    std::sort(m_allItems.begin(), m_allItems.end(),
        [](const WondrousItem* a, const WondrousItem* b) {
            return a->name < b->name;
        });
}
