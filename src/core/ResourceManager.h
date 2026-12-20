#pragma once
#include "world/UnitType.h"
#include "world/SpellDef.h"
#include "world/WondrousItem.h"
#include "world/MapObject.h"
#include "world/BuildingDef.h"
#include "world/CombatTip.h"
#include "world/WorldDef.h"
#include "world/Resources.h"
#include "combat/Ability.h"
#include "combat/CombatLayout.h"
#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <optional>

// Battle alliances group troop and character rosters without changing town ownership.
struct BattleFaction {
    std::string id, name, land, job, counter;
    std::vector<std::string> allies;
    bool includes(const std::string& roster) const;
};

/*
 * ResourceManager — central registry for all data loaded from JSON.
 *
 * Owns the UnitType and SpellDef tables. All other systems hold
 * const pointers into these tables; they never copy or own the data.
 *
 * Lifetime: must outlive any CombatUnit, ArmySlot, or Hero that
 * references its pointers.
 *
 * Usage:
 *   ResourceManager res;
 *   if (auto err = res.load("data")) { LOG_ERROR(*err); }
 *   const UnitType* u = res.unit("skeleton_warrior");  // nullptr if missing
 */
class ResourceManager {
public:
    // Load units.json and spells.json from dataDir.
    // Returns nullopt on success, error string on failure.
    std::optional<std::string> load(const std::string& dataDir);

    // Point lookups — return nullptr if id not found.
    const UnitType*      unit (const std::string& id) const;
    const SpellDef*      spell(const std::string& id) const;
    const WondrousItem*  item (const std::string& id) const;

    // Town buildings (buildings.json "buildings"), in file order.
    const BuildingDef* building(const std::string& id) const;
    std::vector<const BuildingDef*> buildingsFor(const std::string& faction) const;
    // The dwelling that unlocks recruiting `unitId`, or nullptr if none is needed.
    const BuildingDef* dwellingFor(const std::string& unitId) const;
    // A named town's own identity, or nullptr (then faction defaults apply).
    const TownDef* townDef(const std::string& name) const;

    // Returns daily income for a capturable mine type (empty pool if unknown).
    ResourcePool mineIncome(ObjType type) const;

    // What a faction is called (units.json "factions": [{"id", "name"}], optional),
    // or nullptr when the data does not say.
    const std::string* factionName(const std::string& id) const;
    const std::vector<BattleFaction>& battleFactions() const { return m_battleFactions; }

    // Ordered views for UI (palette, spellbook).
    // unitsByTier() is sorted ascending by tier, then alphabetically by name.
    const std::vector<const UnitType*>&     unitsByTier() const { return m_unitsByTier; }
    const std::vector<const SpellDef*>&     allSpells()   const { return m_allSpells; }
    const std::vector<const WondrousItem*>& allItems()    const { return m_allItems; }

    // Companion lines in battle (combat_tips.json, optional), in file order.
    const std::vector<CombatTip>& combatTips() const { return m_combatTips; }

    // Battlefield layouts and obstacle kinds (combat_layouts.json, optional:
    // without it every battle is the default CombatLayout::field()).
    const CombatLayouts& combatLayouts() const { return m_combatLayouts; }

    // Abilities (abilities.json, optional) on top of AbilityBook::builtin(), and
    // special-character classes (sc_classes.json, optional). Schema: Ability.h.
    // A class's unit (SCClassDef::unit) lives here like any UnitType.
    const AbilityBook& abilities() const { return m_abilities; }
    const SCClassDef* scClass(const std::string& id) const;
    const std::map<std::string, SCClassDef>& scClasses() const { return m_scClasses; }
    // How a town's hall hires, pays and revives them (sc_classes.json "hall", else the defaults).
    const ScHallRules& scHallRules() const { return m_scHallRules; }
    // Read one more file of either kind (after load(); a balance run or a test
    // with its own set). Abilities redefine by id; a class id may not repeat.
    std::optional<std::string> loadAbilitiesFile(const std::string& path);
    std::optional<std::string> loadScClassesFile(const std::string& path);

    // The world's realms, the King's regalia and its history (world.json,
    // optional: without it there are no realms and no regalia ledger).
    const WorldDef& world() const { return m_world; }

    bool loaded() const { return m_loaded; }

private:
    std::vector<CombatTip>                        m_combatTips;
    CombatLayouts                                 m_combatLayouts;
    AbilityBook                                   m_abilities = AbilityBook::builtin();
    std::map<std::string, SCClassDef>             m_scClasses;
    ScHallRules                                   m_scHallRules;
    WorldDef                                      m_world;
    std::unordered_map<std::string, UnitType>     m_units;
    std::map<std::string, std::string>            m_factionNames;
    std::vector<BattleFaction>                    m_battleFactions;
    std::unordered_map<std::string, SpellDef>     m_spells;
    std::unordered_map<std::string, WondrousItem> m_items;
    std::vector<BuildingDef>                      m_buildings;
    std::unordered_map<std::string, TownDef>      m_townDefs;

    // Stable pointer views (point into m_units / m_spells / m_items after load).
    std::vector<const UnitType*>     m_unitsByTier;
    std::vector<const SpellDef*>     m_allSpells;
    std::vector<const WondrousItem*> m_allItems;

    bool m_loaded = false;

    std::optional<std::string> loadUnits    (const std::string& path);
    std::optional<std::string> loadSpells   (const std::string& path);
    std::optional<std::string> loadBuildings(const std::string& path);
    std::optional<std::string> loadItems    (const std::string& path);
    std::optional<std::string> loadCombatTips(const std::string& path);
    std::optional<std::string> loadCombatLayouts(const std::string& path);
    std::optional<std::string> loadWorld(const std::string& path);   // after loadItems
    void rebuildViews();

    // Keyed by ObjType cast to int; populated by loadBuildings().
    std::unordered_map<int, ResourcePool> m_mineIncome;
};
