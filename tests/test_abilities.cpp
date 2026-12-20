// test_abilities.cpp — abilities and special-character classes as data
// (src/combat/Ability.h): loading and its named errors, every effect
// primitive, cooldowns, the aura rule, the AI's use of them, both sides, a
// 13 x 7 field, determinism, the army rule and the balance bench.
//
// The fixture (tests/fixtures/abilities.json, sc_classes.json) is four classes,
// one per style, with small numbers:
//   fx_defender   Shieldbearer   guard_aura (+2 defence, radius 1); brace | rally
//   fx_changer    Field Engineer plant_stakes; raise_wall | clear_path
//   fx_booster    War Singer     war_drum (+2 attack, radius 1); incite | dirge
//   fx_displacer  Hookman        shove (push 2); hook (pull 2) | +2 attack
#include "test_runner.h"
#include "adventure/AdventureSession.h"
#include "combat/Ability.h"
#include "combat/ArmySpec.h"
#include "combat/BattleLab.h"
#include "combat/CombatAI.h"
#include "combat/CombatEngine.h"
#include "core/ResourceManager.h"
#include <algorithm>
#include <deque>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace {

std::string readFile(const std::string& path) {
    std::ifstream f(path);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

const CombatLayouts& layouts() {
    static CombatLayouts l;
    static bool loaded = false;
    if (!loaded) { CHECK(!parseCombatLayouts(readFile("tests/fixtures/skirmish_layouts.json"), l)); loaded = true; }
    return l;
}

const AbilityBook& book() {
    static AbilityBook b = AbilityBook::builtin();
    static bool loaded = false;
    if (!loaded) {
        CHECK(!parseAbilities(readFile("tests/fixtures/abilities.json"), "abilities.json", &layouts().kinds, b));
        loaded = true;
    }
    return b;
}

const std::map<std::string, SCClassDef>& classes() {
    static std::map<std::string, SCClassDef> c;
    static bool loaded = false;
    if (!loaded) { CHECK(!parseScClasses(readFile("tests/fixtures/sc_classes.json"), "sc_classes.json", book(), c)); loaded = true; }
    return c;
}

// The game's units with the fixture's abilities and classes on top.
const ResourceManager& registry() {
    static ResourceManager rm;
    static bool loaded = false;
    if (!loaded) {
        CHECK(!rm.load("data"));
        CHECK(!rm.loadAbilitiesFile("tests/fixtures/abilities.json"));
        CHECK(!rm.loadScClassesFile("tests/fixtures/sc_classes.json"));
        loaded = true;
    }
    return rm;
}

std::deque<UnitType> s_types;

// A plain troop type: attack 5 against defence 5, so damage is the roll itself.
const UnitType* troop(const std::string& name, int speed, int dmg, int hp, int moveRange = 3, int shots = 0,
                      std::vector<std::string> abilities = {}) {
    UnitType t;
    t.id = t.name = name;
    t.speed = speed; t.minDamage = t.maxDamage = dmg; t.hitPoints = hp;
    t.attack = 5; t.defense = 5; t.moveRange = moveRange; t.shots = shots;
    t.abilities = std::move(abilities);
    s_types.push_back(std::move(t));
    return &s_types.back();
}

CombatUnit sc(const std::string& cls, int level, std::vector<std::string> branches, bool player) {
    CombatUnit u;
    const auto error = buildScUnit(classes().at(cls), level, branches, player, book(), u);
    if (error) std::cerr << "  (fixture character: " << *error << ")\n";
    return u;
}

// Fixed initiative (speed alone), the fixture's abilities, seed 7.
CombatEngine battle(std::vector<CombatUnit> player, std::vector<CombatUnit> enemy,
                    const CombatLayout& layout = CombatLayout::field(), uint32_t seed = 7) {
    CombatArmy p, e;
    p.isPlayer = true;
    p.stacks = std::move(player);
    e.stacks = std::move(enemy);
    return CombatEngine(std::move(p), std::move(e), 0, seed, layout, &book());
}

bool contains(const std::vector<HexCoord>& v, HexCoord h) { return std::find(v.begin(), v.end(), h) != v.end(); }

HexCoord at(int col, int row) { return CombatMap::toHex(col, row); }

// h moved n hexes in direction dir.
HexCoord step(HexCoord h, int dir, int n = 1) {
    for (int i = 0; i < n; ++i) h = h.neighbor(dir);
    return h;
}

int count(const std::vector<CombatEvent>& events, CombatEvent::Type type) {
    int n = 0;
    for (const auto& e : events) n += e.type == type;
    return n;
}

CombatLayout fieldWith(std::vector<std::pair<HexCoord, std::string>> obstacles) {
    CombatLayout l = CombatLayout::field();
    l.id = "test";
    for (const auto& [cell, kind] : obstacles) {
        const ObstacleKind* k = layouts().kind(kind);
        l.obstacles.push_back({cell, kind, k ? k->hp : 30, k ? k->opaque : true});
    }
    return l;
}

// One ability with one effect, as abilities-file text.
std::string oneAbility(const std::string& fields, const std::string& effect) {
    return R"({"abilities": [{"id": "probe", "name": "Probe", )" + fields + R"(, "effects": [)" + effect + "]}]}";
}

std::string abilityError(const std::string& text) {
    AbilityBook b;
    const auto e = parseAbilities(text, "abilities.json", &layouts().kinds, b);
    return e ? *e : std::string{};
}

std::string classError(const std::string& text) {
    std::map<std::string, SCClassDef> out;
    const auto e = parseScClasses(text, "sc_classes.json", book(), out);
    return e ? *e : std::string{};
}

bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

} // namespace

// ── Loading ───────────────────────────────────────────────────────────────────

SUITE("Abilities — the fixture loads: eleven abilities, four classes, one per style") {
    CHECK_EQ((int)book().all().size(), 11 + 2);                 // and the two built-in ones
    CHECK_EQ((int)classes().size(), 4);
    const AbilityDef* brace = book().find("brace");
    REQUIRE(brace != nullptr);
    CHECK(brace->kind == AbilityDef::Kind::Active);
    CHECK(brace->target == AbilityDef::Target::Friend);
    CHECK_EQ(brace->range, 2);
    CHECK_EQ(brace->cooldown, 2);
    CHECK(brace->endsTurn);
    CHECK_EQ(brace->effects[0].mods.defense, 3);
    CHECK_EQ(brace->effects[0].rounds, 2);
    CHECK(!book().find("rally")->endsTurn);
    CHECK(book().find("hook")->unengaged);
    // An obstacle's hit points and opacity come from its kind.
    const AbilityEffect& stakes = book().find("plant_stakes")->effects[0];
    CHECK_EQ(stakes.hp, layouts().kind("stakes")->hp);
    CHECK(!stakes.opaque);
    CHECK_EQ(book().find("raise_wall")->effects[0].length, 3);

    std::vector<std::string> styles;
    for (const auto& [id, cls] : classes()) styles.push_back(cls.style);
    std::sort(styles.begin(), styles.end());
    CHECK(styles == (std::vector<std::string>{"booster", "changer", "defender", "displacer"}));
    const SCClassDef& changer = classes().at("fx_changer");
    CHECK(changer.faction == "symmachy");
    CHECK(changer.name == "Field Engineer");
    CHECK_EQ(changer.unit.cost[Resource::Gold], 500);
    CHECK_EQ(changer.unit.cost[Resource::Wood], 2);
    CHECK_EQ(changer.unit.upkeep, 100);
    CHECK_EQ(changer.maxLevel, 2);                              // the tree's highest level
    CHECK_EQ(classes().at("fx_defender").maxLevel, 5);          // "max_level"
    CHECK(changer.unit.isCompanion());                          // it fights as a companion does
}

SUITE("Abilities — a style is not a class: two classes may share one, in any faction") {
    std::map<std::string, SCClassDef> out;
    const std::string two = R"({"classes": [
        {"id": "a", "faction": "cruths", "style": "defender", "name": "A", "stats": {"hitPoints": 10}},
        {"id": "b", "faction": "symmachy", "style": "defender", "name": "B", "stats": {"hitPoints": 20}},
        {"id": "c", "faction": "cruths", "style": "defender", "name": "C", "stats": {"hitPoints": 30}}]})";
    CHECK(!parseScClasses(two, "sc_classes.json", book(), out));
    CHECK_EQ((int)out.size(), 3);
}

SUITE("Abilities — the built-in book holds the abilities units.json names by tag") {
    const AbilityDef* thread = AbilityBook::builtin().find("binding_thread");
    REQUIRE(thread != nullptr);
    CHECK_EQ(thread->range, CombatEngine::CURSE_RANGE);
    CHECK(thread->unengaged);
    CHECK_EQ(thread->rollDie, 6);
    CHECK_EQ(thread->rollSuccess, 3);
    CHECK_EQ(thread->effects[0].mods.damagePct, -25);
    CHECK_EQ(thread->effects[1].minLevel, CombatEngine::CURSE_SLOW_LEVEL);
    CHECK(AbilityBook::builtin().find("opportunity_strike")->has(AbilityEffect::Type::OpportunityStrike));
}

SUITE("Abilities — the game's data loads with or without the two files") {
    ResourceManager plain;
    CHECK(!plain.load("data"));
    CHECK(plain.abilities().find("binding_thread") != nullptr);

    // A data dir that has them: the game's own files plus the fixture's two.
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "raids_test_abilities_data";
    fs::remove_all(dir);
    fs::create_directories(dir);
    for (const auto& entry : fs::directory_iterator("data"))
        if (entry.is_regular_file() && entry.path().filename() != "abilities.json" && entry.path().filename() != "sc_classes.json")
            fs::copy_file(entry.path(), dir / entry.path().filename());
    ResourceManager without;
    CHECK(!without.load(dir.string()));                         // neither file: nothing breaks
    CHECK(without.scClasses().empty());
    fs::copy_file("tests/fixtures/abilities.json", dir / "abilities.json");
    fs::copy_file("tests/fixtures/sc_classes.json", dir / "sc_classes.json");
    ResourceManager with;
    CHECK(!with.load(dir.string()));
    REQUIRE(with.scClass("fx_displacer") != nullptr);
    CHECK(with.scClass("fx_displacer")->style == "displacer");
    CHECK(with.abilities().find("shove") != nullptr);
    CHECK(with.abilities().find("binding_thread") != nullptr);  // the built-in ones stay

    // A broken file stops the load and says where.
    { std::ofstream f(dir / "abilities.json"); f << oneAbility(R"("kind": "aura")", R"({"type": "aura", "radius": 0, "defense": 1})"); }
    ResourceManager broken;
    const auto error = broken.load(dir.string());
    REQUIRE(error.has_value());
    CHECK(has(*error, (dir / "abilities.json").string()));
    CHECK(has(*error, "abilities[0] 'probe': effects[0].radius"));
    // A class may not take a unit's id.
    { std::ofstream f(dir / "abilities.json"); f << R"({"abilities": []})"; }
    { std::ofstream f(dir / "sc_classes.json");
      f << R"({"classes": [{"id": "woad_runner", "faction": "cruths", "style": "booster", "name": "X", "stats": {"hitPoints": 5}}]})"; }
    const auto clash = broken.load(dir.string());
    REQUIRE(clash.has_value());
    CHECK(has(*clash, "'woad_runner'") && has(*clash, "already a unit"));
    fs::remove_all(dir);
}

SUITE("Abilities — load errors name the file, the entry and the field") {
    const std::string active = R"("kind": "active", "targeting": "enemy")";
    CHECK(has(abilityError("{"), "abilities.json: not valid JSON"));
    CHECK(has(abilityError(R"({"abilities": 3})"), "abilities.json: abilities: must be a list"));
    CHECK(has(abilityError(R"({"abilities": [{"name": "X"}]})"), "abilities.json: abilities[0]: id: is missing"));
    CHECK(has(abilityError(oneAbility(R"("kind": "spell")", "{}")), "abilities[0] 'probe': kind: must be active, passive or aura"));
    CHECK(has(abilityError(oneAbility(R"("kind": "active", "targeting": "anyone")", "{}")), "'probe': targeting: must be"));
    CHECK(has(abilityError(oneAbility(active, R"({"type": "shout"})")), "'probe': effects[0].type: unknown effect 'shout'"));
    CHECK(has(abilityError(oneAbility(active, R"({"type": "push"})")), "'probe': effects[0].distance: must be 1 or more"));
    CHECK(has(abilityError(oneAbility(active, R"({"type": "status", "defense": 1})")), "effects[0].rounds: must be 1 or more"));
    CHECK(has(abilityError(oneAbility(active, R"({"type": "status", "rounds": 2})")), "effects[0].needs at least one of"));
    CHECK(has(abilityError(oneAbility(active, R"({"type": "status", "rounds": 2, "defense": "high"})")), "effects[0].defense: must be a whole number"));
    CHECK(has(abilityError(oneAbility(active, R"({"type": "aura", "radius": 1, "defense": 1})")), "effects[0].type: 'aura' needs kind aura"));
    CHECK(has(abilityError(oneAbility(active, R"({"type": "place_obstacle", "obstacle": "stakes"})")), "place_obstacle needs targeting empty_hex"));
    CHECK(has(abilityError(oneAbility(R"("kind": "active", "targeting": "empty_hex")", R"({"type": "place_obstacle", "obstacle": "moat"})")),
              "effects[0].obstacle: unknown obstacle kind 'moat'"));
    CHECK(has(abilityError(oneAbility(R"("kind": "active", "targeting": "empty_hex")", R"({"type": "place_obstacle", "obstacle": "stakes", "shape": "ring"})")),
              "effects[0].shape: must be single or line"));
    CHECK(has(abilityError(oneAbility(R"("kind": "active", "targeting": "none")", R"({"type": "status", "rounds": 1, "speed": 1})")), "effects[0].affects: is missing"));
    CHECK(has(abilityError(oneAbility(R"("kind": "aura", "range": 2)", R"({"type": "aura", "radius": 1, "defense": 1})")), "range: only an active ability has this"));
    CHECK(has(abilityError(oneAbility(active + R"(, "roll": {"die": 6, "success": 9})", R"({"type": "push", "distance": 1})")), "roll.success: must be between 1 and the die"));
    CHECK(has(abilityError(R"({"abilities": [{"id": "x", "name": "X", "kind": "passive", "effects": []}]})"), "'x': effects: needs at least one effect"));
    const std::string twice = R"({"id": "x", "name": "X", "kind": "passive", "effects": [{"type": "opportunity_strike"}]})";
    CHECK(has(abilityError(R"({"abilities": [)" + twice + "," + twice + "]}"), "abilities[1] 'x': id: is defined twice"));
    CHECK(abilityError(oneAbility(active, R"({"type": "push", "distance": 1})")).empty());

    auto cls = [](const std::string& rest) {
        return R"({"classes": [{"id": "probe", "faction": "cruths", "name": "Probe")" + rest + "}]}";
    };
    const std::string ok = R"(, "style": "booster", "stats": {"hitPoints": 10})";
    CHECK(classError(cls(ok)).empty());
    CHECK(has(classError(cls(R"(, "stats": {"hitPoints": 10})")), "sc_classes.json: classes[0] 'probe': style: is missing"));
    CHECK(has(classError(cls(R"(, "style": "wizard", "stats": {"hitPoints": 10})")), "'probe': style: must be defender, changer, booster or displacer"));
    CHECK(has(classError(cls(R"(, "style": "booster")")), "'probe': stats: is missing"));
    CHECK(has(classError(cls(R"(, "style": "booster", "stats": {"attack": 3})")), "'probe': stats.hitPoints: must be 1 or more"));
    CHECK(has(classError(cls(R"(, "style": "booster", "stats": {"hitPoints": 10, "mana": 3})")), "'probe': stats.mana: unknown stat"));
    CHECK(has(classError(cls(ok + R"(, "cost": {"Mithril": 3})")), "'probe': cost.Mithril: unknown resource"));
    CHECK(has(classError(cls(ok + R"(, "tree": [{"level": 1, "abilities": ["fireball"]}])")), "'probe': tree[0].abilities[0]: unknown ability 'fireball'"));
    CHECK(has(classError(cls(ok + R"(, "tree": [{"level": 0}])")), "'probe': tree[0].level: must be 1 or more"));
    CHECK(has(classError(cls(ok + R"(, "tree": [{"level": 2, "choice": [{"id": "a", "name": "A"}]}])")), "tree[0].choice: needs exactly two options"));
    CHECK(has(classError(cls(ok + R"(, "tree": [{"level": 2, "choice": [{"id": "a", "name": "A"}, {"id": "b"}]}])")), "tree[0].choice[1].name: is missing"));
    CHECK(has(classError(cls(ok + R"(, "tree": [{"level": 2, "requires": "nothing"}])")), "tree[0].requires: unknown branch 'nothing'"));
    CHECK(has(classError(cls(ok + R"(, "tree": [{"level": 1}, {"level": 1}])")), "tree[1].level: level 1 already has a node"));
    CHECK(has(classError(cls(ok + R"(, "tree": [{"level": 3}], "max_level": 2)")), "'probe': max_level: is below the tree's highest level"));
    CHECK(has(classError(cls(ok + R"(, "tree": [{"level": 1, "stats": {"luck": 1}}])")), "tree[0].stats.luck: unknown stat"));
}

// ── A class character in battle ───────────────────────────────────────────────

SUITE("Classes — a character is its class, its level and the branches chosen") {
    const SCClassDef& cls = classes().at("fx_defender");
    CombatUnit one;
    CHECK(!buildScUnit(cls, 1, {}, true, book(), one));
    CHECK(one.isSpecialCharacter);
    CHECK(one.scClass == "fx_defender");
    CHECK_EQ(one.count, 1);
    CHECK_EQ(one.maxHp(), 60);
    CHECK_EQ((int)one.abilities.size(), 1);
    CHECK(one.abilityIndex("guard_aura") == 0);

    CombatUnit bulwark;
    CHECK(!buildScUnit(cls, 3, {"bulwark"}, true, book(), bulwark));
    CHECK_EQ(bulwark.maxHp(), 60 + 2 * 6);                      // growth: 6 a level
    CHECK_EQ(bulwark.hpLeft, bulwark.maxHp());
    CHECK_EQ(bulwark.effectiveDefense(), 9 + 2 * 1 + 1);        // growth, and the level 3 node behind "bulwark"
    CHECK(bulwark.abilityIndex("brace") >= 0);
    CHECK(bulwark.abilityIndex("rally") < 0);
    CHECK(bulwark.scChosenBranches.at(2) == "bulwark");

    CombatUnit rallier;
    CHECK(!buildScUnit(cls, 3, {"rallier"}, true, book(), rallier));
    CHECK(rallier.abilityIndex("rally") >= 0);
    CHECK_EQ(rallier.effectiveDefense(), 9 + 2 * 1);            // the level 3 node needs the other branch

    CombatUnit bad;
    auto error = [&](int level, std::vector<std::string> branches) {
        const auto e = buildScUnit(cls, level, branches, true, book(), bad);
        return e ? *e : std::string{};
    };
    // A player reads these: the class and its paths by name, never by id.
    CHECK_EQ(error(2, {}), std::string("Shieldbearer at level 2 needs a path: Bulwark or Rallier."));
    CHECK_EQ(error(2, {"bulwark", "rallier"}), std::string("Shieldbearer at level 2 takes one path, not both: Bulwark or Rallier."));
    CHECK_EQ(error(1, {"bulwark"}), std::string("Shieldbearer at level 1 cannot take the path Bulwark."));
    CHECK_EQ(error(2, {"bulwark", "mourner"}), std::string("Shieldbearer at level 2 cannot take the path 'mourner'."));
    CHECK_EQ(error(6, {"bulwark"}), std::string("Shieldbearer has levels 1 to 5, not 6."));
    for (const auto& text : {error(2, {}), error(2, {"bulwark", "rallier"}), error(1, {"bulwark"}), error(6, {"bulwark"})}) {
        CHECK(!has(text, "fx_defender"));
        CHECK(!has(text, "bulwark"));
    }
    // The ids are still to be had, for a log.
    auto detail = [&](int level, std::vector<std::string> branches) {
        std::string ids;
        buildScUnit(cls, level, branches, true, book(), bad, &ids);
        return ids;
    };
    CHECK_EQ(detail(2, {}), std::string("class 'fx_defender': level 2 needs a branch: bulwark or rallier"));
    CHECK(has(detail(2, {"bulwark", "rallier"}), "takes one branch, not both"));
    CHECK(has(detail(1, {"bulwark"}), "branch 'bulwark' is not open at level 1"));
    CHECK(has(detail(6, {"bulwark"}), "level must be between 1 and 5"));
    CHECK(detail(2, {"bulwark"}).empty());
    CHECK_EQ(error(0, {}), std::string("Shieldbearer has levels 1 to 5, not 0."));
}

SUITE("Classes — a branch may give two abilities at once, an aura beside an active one") {
    // The shape of the game's Pathbreaker and Sapper: one choice grants an active ability, an aura and a stat.
    std::map<std::string, SCClassDef> made;
    REQUIRE(!parseScClasses(R"({"classes": [{"id": "two_gifts", "faction": "cruths", "style": "changer", "name": "Two Gifts",
        "description": "A branch with two abilities.",
        "stats": {"attack": 5, "defense": 5, "minDamage": 6, "maxDamage": 6, "hitPoints": 40, "speed": 6, "moveRange": 3},
        "growth": {"hitPoints": 5, "attack": 0, "defense": 0, "damage": 0},
        "cost": {"Gold": 500}, "upkeep": 100, "max_level": 3,
        "tree": [
          {"level": 1, "abilities": ["plant_stakes"]},
          {"level": 2, "choice": [
            {"id": "breaker", "name": "Breaker", "description": "Clears, and saps.", "abilities": ["clear_path", "dirge"], "stats": {"attack": 2}},
            {"id": "singer", "name": "Singer", "description": "Rouses.", "abilities": ["incite"]}]}
        ]}]})", "sc_classes.json", book(), made));
    const SCClassDef& cls = made.at("two_gifts");
    CombatUnit plain, breaker, singer;
    REQUIRE(!buildScUnit(cls, 1, {}, true, book(), plain));
    REQUIRE(!buildScUnit(cls, 2, {"breaker"}, true, book(), breaker));
    REQUIRE(!buildScUnit(cls, 2, {"singer"}, true, book(), singer));
    CHECK_EQ((int)plain.abilities.size(), 1);
    CHECK_EQ((int)breaker.abilities.size(), 3);                 // the signature, and both of the branch
    CHECK(breaker.abilityIndex("plant_stakes") >= 0);
    CHECK(breaker.abilityIndex("clear_path") >= 0);
    CHECK(breaker.abilityIndex("dirge") >= 0);
    CHECK(breaker.abilityIndex("incite") < 0);
    CHECK_EQ(breaker.cooldowns.size(), breaker.abilities.size());
    CHECK_EQ(breaker.effectiveAttack(), singer.effectiveAttack() + 2);   // the branch's stat comes with them
    CHECK_EQ((int)singer.abilities.size(), 2);
    CHECK(singer.abilityIndex("dirge") < 0);

    // In battle both work: the aura reaches the enemy next to him, and the active ability is his to use.
    const HexCoord c = at(3, 2);
    const UnitType* foe = troop("FoeTwoGifts", 1, 3, 10);
    CombatEngine eng = battle({breaker}, {CombatUnit::make(foe, 5, false)}, fieldWith({{step(c, 3, 2), "tree"}}));
    eng.teleportUnit(true, 0, c);
    eng.teleportUnit(false, 0, at(9, 0));
    CHECK_EQ(eng.enemyArmy().stacks[0].auraAttack, 0);
    eng.teleportUnit(false, 0, step(c, 0));
    CHECK_EQ(eng.enemyArmy().stacks[0].auraAttack, -1);         // Dirge, from a branch
    CHECK_EQ(eng.enemyArmy().stacks[0].effectiveAttack(), 5 - 1);
    CHECK(contains(eng.abilityTargets("clear_path"), step(c, 3, 2)));
    CHECK(eng.abilityTargets("dirge").empty());                 // an aura is never cast
    CHECK(!eng.useAbility("dirge", step(c, 0)));
    CHECK(eng.useAbility("clear_path", step(c, 3, 2)));
    CHECK(eng.obstacleAt(step(c, 3, 2)) == nullptr);
    CHECK_EQ(eng.enemyArmy().stacks[0].auraAttack, -1);         // the aura stands while the other ability rests
}

// ── Auras ─────────────────────────────────────────────────────────────────────

SUITE("Auras — friends in the radius, never the source; the strongest applies, they do not add up") {
    const UnitType* levy = troop("Levy", 2, 3, 10);
    UnitType captainType;                                       // a unit with units.json "aura": {radius 1, defense 3}
    captainType.id = captainType.name = "Captain";
    captainType.hitPoints = 30; captainType.auraRadius = 1; captainType.auraDefense = 3;
    s_types.push_back(captainType);
    const UnitType* captain = &s_types.back();
    const HexCoord a = at(3, 2);
    CombatEngine eng = battle({sc("fx_defender", 1, {}, true), CombatUnit::make(levy, 5, true),
                               sc("fx_defender", 1, {}, true), CombatUnit::make(captain, 1, true)},
                              {CombatUnit::make(troop("Foe", 1, 3, 10), 5, false)});
    const auto& p = eng.playerArmy().stacks;
    eng.teleportUnit(true, 0, step(a, 3));                      // defender, west of the levy
    eng.teleportUnit(true, 1, a);
    eng.teleportUnit(true, 2, at(0, 0));                        // second defender, far off
    eng.teleportUnit(true, 3, at(0, 4));                        // captain, far off
    CHECK_EQ(p[1].auraBonus, 2);
    CHECK_EQ(p[1].effectiveDefense(), 5 + 2);
    CHECK_EQ(p[0].auraBonus, 0);                                // not its own source
    eng.teleportUnit(true, 2, step(a, 0));                      // a second Guard on the levy
    CHECK_EQ(p[1].auraBonus, 2);                                // still 2, not 4
    CHECK_EQ(p[0].auraBonus, 0);                                // two hexes from the other defender
    eng.teleportUnit(true, 3, step(a, 1));                      // the captain's 3 is stronger
    CHECK_EQ(p[1].auraBonus, 3);
    CHECK(p[3].abilityIndex("unit_aura") >= 0);                 // the unit's aura field is an aura ability
    eng.teleportUnit(true, 1, at(9, 0));
    CHECK_EQ(p[1].auraBonus, 0);
}

SUITE("Auras — attack for friends, a penalty for foes; a bonus and a penalty both count") {
    const UnitType* levy = troop("Levy2", 2, 3, 10);
    const HexCoord a = at(4, 2);
    CombatEngine eng = battle({sc("fx_booster", 2, {"mourner"}, true), CombatUnit::make(levy, 5, true)},
                              {CombatUnit::make(levy, 5, false), sc("fx_booster", 1, {}, false)});
    eng.teleportUnit(true, 0, a);                               // War Drum (+2 attack) and Dirge (-1 attack to foes)
    eng.teleportUnit(true, 1, step(a, 3));
    eng.teleportUnit(false, 0, step(a, 0));
    eng.teleportUnit(false, 1, at(10, 0));
    CHECK_EQ(eng.playerArmy().stacks[1].auraAttack, 2);
    CHECK_EQ(eng.playerArmy().stacks[1].effectiveAttack(), 5 + 2);
    CHECK_EQ(eng.enemyArmy().stacks[0].auraAttack, -1);
    CHECK_EQ(eng.enemyArmy().stacks[0].effectiveAttack(), 5 - 1);
    eng.teleportUnit(false, 1, step(a, 0, 2));                  // their own War Singer beside them
    CHECK_EQ(eng.enemyArmy().stacks[0].auraAttack, 2 - 1);
    CHECK_EQ(eng.playerArmy().stacks[1].auraAttack, 2);         // an enemy's drum is not ours
}

// ── Statuses and cooldowns ────────────────────────────────────────────────────

SUITE("Status — Brace: +3 defence for two of the friend's turns; a cooldown of 2 sits out two turns") {
    const UnitType* levy = troop("Levy3", 3, 3, 10);
    const HexCoord a = at(2, 2);
    CombatEngine eng = battle({sc("fx_defender", 2, {"bulwark"}, true), CombatUnit::make(levy, 5, true)},
                              {CombatUnit::make(troop("Foe3", 1, 3, 10), 5, false)});
    eng.teleportUnit(true, 0, a);
    eng.teleportUnit(true, 1, step(a, 0, 2));                   // two hexes: in range, outside the Guard aura
    const auto& p = eng.playerArmy().stacks;
    REQUIRE(eng.currentTurn().isPlayer && eng.currentTurn().stackIndex == 0);
    CHECK(eng.abilityBlocked("brace").empty());
    const auto targets = eng.abilityTargets("brace");
    CHECK_EQ((int)targets.size(), 1);                           // the friend, not the caster
    CHECK(contains(targets, p[1].pos));
    CHECK(!eng.canUseAbility("brace", eng.enemyArmy().stacks[0].pos));
    CHECK(!eng.useAbility("brace", a));                         // not on itself: nothing happens
    CHECK(eng.currentTurn().stackIndex == 0);
    CHECK(!eng.canUseAbility("guard_aura", a));                 // an aura is not something to use
    CHECK(!eng.abilityBlocked("guard_aura").empty());
    CHECK(!eng.abilityBlocked("shove").empty());                // not its ability
    eng.drainEvents();
    CHECK(eng.useAbility("brace", p[1].pos));
    const auto events = eng.drainEvents();
    CHECK_EQ(count(events, CombatEvent::Type::AbilityUsed), 1);
    CHECK_EQ(count(events, CombatEvent::Type::StatusApplied), 1);
    CHECK(events[0].abilityId == "brace");
    CHECK(events[0].isPlayer && events[0].stackIndex == 0 && events[0].targetIsPlayer && events[0].targetIndex == 1);
    CHECK(eng.currentTurn().isPlayer && eng.currentTurn().stackIndex == 1);   // it took the turn
    CHECK_EQ(p[1].effectiveDefense(), 5 + 3);
    CHECK_EQ(p[0].cooldowns[p[0].abilityIndex("brace")], 2);

    eng.doDefend(); eng.doDefend();                             // the levy (one turn of Brace gone), the foe
    CHECK_EQ(eng.roundNumber(), 2);
    CHECK_EQ(p[1].effectiveDefense(), 5 + 3);
    CHECK(has(eng.abilityBlocked("brace"), "ready again in 2 turns"));
    CHECK(eng.abilityTargets("brace").empty());
    CHECK(!eng.useAbility("brace", p[1].pos));
    eng.doDefend(); eng.doDefend(); eng.doDefend();
    CHECK_EQ(eng.roundNumber(), 3);
    CHECK(p[1].statuses.empty());                               // two of its own turns: over
    CHECK_EQ(p[1].effectiveDefense(), 5);
    CHECK(has(eng.abilityBlocked("brace"), "ready again in 1 turn."));
    eng.doDefend(); eng.doDefend(); eng.doDefend();
    CHECK_EQ(eng.roundNumber(), 4);
    CHECK(eng.abilityBlocked("brace").empty());                 // sat out rounds 2 and 3
    CHECK(eng.useAbility("brace", p[1].pos));
}

SUITE("Status — Incite: 25% more damage; cast again it refreshes, it never stacks") {
    const UnitType* brute = troop("Brute", 1, 10, 50);
    const HexCoord a = at(2, 2);
    CombatEngine eng = battle({sc("fx_booster", 2, {"inciter"}, true), sc("fx_booster", 2, {"inciter"}, true),
                               CombatUnit::make(brute, 1, true)},
                              {CombatUnit::make(troop("Foe4", 1, 3, 100), 1, false)});
    eng.teleportUnit(true, 0, a);
    eng.teleportUnit(true, 1, step(step(a, 0, 2), 2, 2));
    eng.teleportUnit(true, 2, step(a, 0, 2));                   // two hexes from the first singer...
    const auto& p = eng.playerArmy().stacks;
    const auto& foe = eng.enemyArmy().stacks[0];
    CHECK(p[2].pos.distanceTo(p[1].pos) == 2);                  // ...and from the second: no War Drum on it
    CHECK_EQ(CombatEngine::damageRange(p[2], foe).min, 10);
    CHECK(eng.useAbility("incite", p[2].pos));
    CHECK_EQ(CombatEngine::damageRange(p[2], foe).min, 12);     // 10 × 1.25, rounded down
    CHECK_EQ(CombatEngine::damageRange(p[2], foe).max, 12);
    REQUIRE(eng.currentTurn().isPlayer && eng.currentTurn().stackIndex == 1);
    CHECK(eng.useAbility("incite", p[2].pos));                  // the second singer, on the same friend
    CHECK_EQ((int)p[2].statuses.size(), 1);
    CHECK_EQ(p[2].statuses[0].turns, 2);
    CHECK_EQ(CombatEngine::damageRange(p[2], foe).min, 12);     // not 15
    // The real blow agrees with the forecast.
    eng.teleportUnit(false, 0, step(p[2].pos, 0));
    REQUIRE(eng.currentTurn().isPlayer && eng.currentTurn().stackIndex == 2);
    eng.doAttack(0);
    CHECK_EQ(eng.enemyArmy().stacks[0].totalHp(), 100 - 12);
}

SUITE("Status — Rally needs no target, lands on the friends around, and leaves the turn open") {
    const UnitType* levy = troop("Levy5", 3, 3, 10);
    const HexCoord a = at(2, 2);
    CombatEngine eng = battle({sc("fx_defender", 2, {"rallier"}, true), CombatUnit::make(levy, 5, true), CombatUnit::make(levy, 5, true)},
                              {CombatUnit::make(troop("Foe5", 1, 3, 10), 5, false)});
    eng.teleportUnit(true, 0, a);
    eng.teleportUnit(true, 1, step(a, 0));
    eng.teleportUnit(true, 2, step(a, 0, 3));                   // outside the radius
    const auto& p = eng.playerArmy().stacks;
    CHECK(contains(eng.abilityTargets("rally"), a));            // "none": offered on the caster's own hex
    CHECK(eng.useAbility("rally", at(9, 4)));                   // whatever hex is given
    CHECK(eng.currentTurn().isPlayer && eng.currentTurn().stackIndex == 0);   // still its turn
    CHECK_EQ(p[1].effectiveSpeed(), 3 + 1);
    CHECK_EQ(p[2].effectiveSpeed(), 3);
    CHECK_EQ(p[0].effectiveSpeed(), 5 + 1);                     // the caster stands in its own radius
    CHECK(!eng.abilityBlocked("rally").empty());                // once a turn at most
    CHECK(!eng.useAbility("rally", a));
    eng.doDefend();                                             // and it still acts
    CHECK(eng.currentTurn().stackIndex == 1);
    CHECK_EQ(p[0].cooldowns[p[0].abilityIndex("rally")], 3);
    eng.doDefend();
    CHECK_EQ(p[1].effectiveSpeed(), 3);                         // one turn: gone after it acted
    CHECK_EQ(p[0].effectiveSpeed(), 5 + 1);                     // the caster's own lasts through its next turn
}

// ── Obstacles ─────────────────────────────────────────────────────────────────

SUITE("Obstacles — Plant Stakes: an empty hex in range, with the kind's hit points") {
    const UnitType* levy = troop("Levy6", 2, 3, 10);
    const HexCoord c = at(3, 2);
    CombatEngine eng = battle({sc("fx_changer", 1, {}, true), CombatUnit::make(levy, 5, true)},
                              {CombatUnit::make(troop("Foe6", 1, 3, 10), 5, false)},
                              fieldWith({{at(4, 1), "tree"}}));
    eng.teleportUnit(true, 0, c);
    eng.teleportUnit(true, 1, step(c, 3));
    const auto targets = eng.abilityTargets("plant_stakes");
    CHECK(contains(targets, step(c, 0)));
    CHECK(contains(targets, step(c, 0, 2)));                    // range 2
    CHECK(!contains(targets, step(c, 0, 3)));
    CHECK(!contains(targets, c));                               // not under itself
    CHECK(!contains(targets, step(c, 3)));                      // not under a stack
    CHECK(!contains(targets, at(4, 1)));                        // not on an obstacle
    for (const HexCoord& h : targets) CHECK(eng.map().inBounds(h));
    CHECK(!eng.useAbility("plant_stakes", step(c, 0, 3)));      // out of range: nothing happens
    CHECK(!eng.useAbility("plant_stakes", at(4, 1)));
    CHECK(eng.currentTurn().stackIndex == 0);
    const int before = (int)eng.obstacles().size();
    eng.drainEvents();
    CHECK(eng.useAbility("plant_stakes", step(c, 0, 2)));
    CHECK_EQ((int)eng.obstacles().size(), before + 1);
    const auto* stakes = eng.obstacleAt(step(c, 0, 2));
    REQUIRE(stakes != nullptr);
    CHECK(stakes->kind == "stakes");
    CHECK_EQ(stakes->hp, 20);
    CHECK(!stakes->opaque);
    CHECK(!stakes->fieldwork);
    const auto events = eng.drainEvents();
    CHECK_EQ(count(events, CombatEvent::Type::ObstaclePlaced), 1);
    CHECK(!contains(eng.reachableTiles(), step(c, 0, 2)));      // it blocks movement like any obstacle
    CHECK(eng.currentTurn().stackIndex == 1);                   // and it took the turn
    eng.teleportUnit(true, 1, step(c, 0));
    CHECK(eng.canAttackObstacle(step(c, 0, 2)));                // and can be broken like any other
}

SUITE("Obstacles — Raise Wall: three hexes down the column, skipping what is held") {
    const UnitType* levy = troop("Levy7", 2, 3, 10);
    for (bool held : {false, true}) {
        CombatEngine eng = battle({sc("fx_changer", 2, {"waller"}, true), CombatUnit::make(levy, 5, true)},
                                  {CombatUnit::make(troop("Foe7", 1, 3, 10), 5, false)});
        eng.teleportUnit(true, 0, at(3, 2));
        eng.teleportUnit(true, 1, held ? at(5, 3) : at(0, 0));
        const AbilityEffect& wall = book().find("raise_wall")->effects[0];
        const auto cells = eng.obstacleCells(wall, at(5, 2));
        CHECK_EQ((int)cells.size(), 3);
        CHECK(cells[0] == at(5, 2));                            // the target first
        if (!held) { CHECK(cells[1] == at(5, 3)); CHECK(cells[2] == at(5, 1)); }   // then below, then above
        else       { CHECK(cells[1] == at(5, 1)); CHECK(cells[2] == at(5, 4)); }   // (5,3) is held: on to the next
        eng.drainEvents();
        CHECK(eng.useAbility("raise_wall", at(5, 2)));
        CHECK_EQ(count(eng.drainEvents(), CombatEvent::Type::ObstaclePlaced), 3);
        for (const HexCoord& h : cells) {
            REQUIRE(eng.obstacleAt(h) != nullptr);
            CHECK(eng.obstacleAt(h)->kind == "barricade");
            CHECK_EQ(eng.obstacleAt(h)->hp, 40);
            CHECK(eng.obstacleAt(h)->opaque);
        }
        CHECK(!eng.clearTerrainSight(at(3, 2), at(8, 2)));      // a barricade blocks shots
    }
    // At the edge of the field the wall is as long as the column allows.
    CombatEngine edge = battle({sc("fx_changer", 2, {"waller"}, true)}, {CombatUnit::make(troop("Foe7b", 1, 3, 10), 5, false)});
    edge.teleportUnit(true, 0, at(3, 0));
    const auto top = edge.obstacleCells(book().find("raise_wall")->effects[0], at(5, 0));
    CHECK_EQ((int)top.size(), 3);
    CHECK(top[1] == at(5, 1) && top[2] == at(5, 2));
}

SUITE("Obstacles — Clear Path removes an obstacle in range, whatever its hit points") {
    const HexCoord c = at(3, 2);
    CombatEngine eng = battle({sc("fx_changer", 2, {"sapper"}, true)}, {CombatUnit::make(troop("Foe8", 1, 3, 10), 5, false)},
                              fieldWith({{at(5, 2), "tree"}, {at(8, 2), "tree"}}));
    eng.teleportUnit(true, 0, c);
    const auto targets = eng.abilityTargets("clear_path");
    CHECK_EQ((int)targets.size(), 1);                           // the tree two hexes off, not the far one
    CHECK(contains(targets, at(5, 2)));
    CHECK(!eng.useAbility("clear_path", at(4, 2)));             // no obstacle there
    eng.drainEvents();
    CHECK(eng.useAbility("clear_path", at(5, 2)));
    CHECK(eng.obstacleAt(at(5, 2)) == nullptr);
    CHECK(eng.obstacleAt(at(8, 2)) != nullptr);
    const auto events = eng.drainEvents();
    CHECK_EQ(count(events, CombatEvent::Type::ObstacleCleared), 1);
}

// ── Push and pull ─────────────────────────────────────────────────────────────

SUITE("Push — two hexes straight back along the line from the caster") {
    const HexCoord g = at(3, 2);
    for (int dir = 0; dir < 6; ++dir) {
        CombatEngine eng = battle({sc("fx_displacer", 1, {}, true)}, {CombatUnit::make(troop("Foe9", 1, 3, 10), 5, false)});
        eng.teleportUnit(true, 0, g);
        eng.teleportUnit(false, 0, step(g, dir));
        if (!eng.map().inBounds(step(g, dir, 3))) continue;
        CHECK(contains(eng.abilityTargets("shove"), step(g, dir)));
        eng.drainEvents();
        CHECK(eng.useAbility("shove", step(g, dir)));
        CHECK(eng.enemyArmy().stacks[0].pos == step(g, dir, 3));
        const auto events = eng.drainEvents();
        REQUIRE(count(events, CombatEvent::Type::UnitShoved) == 1);
        for (const auto& ev : events) {
            if (ev.type != CombatEvent::Type::UnitShoved) continue;
            CHECK(!ev.isPlayer && ev.stackIndex == 0);
            CHECK(ev.from == step(g, dir) && ev.to == step(g, dir, 3));
            CHECK_EQ((int)ev.path.size(), 2);
            CHECK(!ev.pull && !ev.stoppedShort);
        }
        CHECK_EQ(eng.enemyArmy().stacks[0].totalHp(), 50);      // nothing is damaged
        CHECK(!eng.currentTurn().isPlayer);                     // it took the turn
    }
}

SUITE("Push — it stops at an obstacle, a stack or the edge; one that cannot move is not a target") {
    const UnitType* foe = troop("Foe10", 1, 3, 10);
    const HexCoord g = at(3, 2);
    {   // an obstacle two hexes behind: one hex, and the event says it stopped short
        CombatEngine eng = battle({sc("fx_displacer", 1, {}, true)}, {CombatUnit::make(foe, 5, false)},
                                  fieldWith({{step(g, 0, 3), "tree"}}));
        eng.teleportUnit(true, 0, g);
        eng.teleportUnit(false, 0, step(g, 0));
        eng.drainEvents();
        CHECK(eng.useAbility("shove", step(g, 0)));
        CHECK(eng.enemyArmy().stacks[0].pos == step(g, 0, 2));
        bool stopped = false;
        for (const auto& ev : eng.drainEvents()) stopped |= ev.type == CombatEvent::Type::UnitShoved && ev.stoppedShort;
        CHECK(stopped);
        CHECK(eng.obstacleAt(step(g, 0, 3))->hp == 60);         // the tree is not hurt either
    }
    {   // a stack (of either side) right behind: it cannot move at all
        CombatEngine eng = battle({sc("fx_displacer", 1, {}, true), CombatUnit::make(foe, 5, true)},
                                  {CombatUnit::make(foe, 5, false), CombatUnit::make(foe, 5, false)});
        eng.teleportUnit(true, 0, g);
        eng.teleportUnit(false, 0, step(g, 0));
        eng.teleportUnit(false, 1, step(g, 0, 2));
        eng.teleportUnit(true, 1, at(0, 0));
        CHECK(eng.shovePath(g, eng.enemyArmy().stacks[0], 2, false).empty());
        CHECK(!contains(eng.abilityTargets("shove"), step(g, 0)));
        CHECK(!eng.useAbility("shove", step(g, 0)));
        CHECK(eng.currentTurn().isPlayer && eng.currentTurn().stackIndex == 0);   // the turn is not spent
        eng.teleportUnit(false, 1, step(g, 0, 3));              // one hex of room
        CHECK(eng.useAbility("shove", step(g, 0)));
        CHECK(eng.enemyArmy().stacks[0].pos == step(g, 0, 2));
    }
    {   // the edge of the field
        CombatEngine eng = battle({sc("fx_displacer", 1, {}, true)}, {CombatUnit::make(foe, 5, false)});
        const HexCoord near = at(8, 2);
        REQUIRE(eng.map().inBounds(step(near, 0, 2)) && !eng.map().inBounds(step(near, 0, 3)));
        eng.teleportUnit(true, 0, near);
        eng.teleportUnit(false, 0, step(near, 0));
        CHECK_EQ((int)eng.shovePath(near, eng.enemyArmy().stacks[0], 2, false).size(), 1);
        eng.teleportUnit(true, 0, step(near, 0));
        eng.teleportUnit(false, 0, step(near, 0, 2));           // its back to the edge
        CHECK(eng.abilityTargets("shove").empty());
    }
}

SUITE("Push — forced movement draws no opportunity strike and no reaction shot") {
    const UnitType* guardian = troop("Guardian", 2, 7, 100, 3, 0, {"opportunity_strike"});
    const UnitType* watcher = troop("Watcher", 2, 5, 20, 3, 5);
    const HexCoord g = at(4, 2);
    // The enemy Hookman shoves our raider away from their guardian and toward their watchful archers.
    CombatArmy p, e;
    p.isPlayer = true;
    p.stacks.push_back(CombatUnit::make(troop("Raider", 1, 3, 10), 5, true));
    e.stacks.push_back(sc("fx_displacer", 1, {}, false));
    e.stacks.push_back(CombatUnit::make(guardian, 1, false));
    e.stacks.push_back(CombatUnit::make(watcher, 5, false));
    e.stacks.back().readiedShot = true;
    CombatEngine eng(std::move(p), std::move(e), 0, 7u, CombatLayout::field(), &book());
    eng.teleportUnit(false, 0, g);
    eng.teleportUnit(true, 0, step(g, 0));
    eng.teleportUnit(false, 1, step(step(g, 0), 2));            // the guardian, next to the raider
    eng.teleportUnit(false, 2, step(g, 0, 6));                  // the archers, further down the line
    REQUIRE(!eng.currentTurn().isPlayer && eng.currentTurn().stackIndex == 0);
    CHECK(CombatEngine::hasOpportunityStrike(eng.enemyArmy().stacks[1]));
    CHECK(eng.useAbility("shove", step(g, 0)));
    CHECK(eng.playerArmy().stacks[0].pos == step(g, 0, 3));
    CHECK_EQ(eng.playerArmy().stacks[0].totalHp(), 50);
    CHECK(!eng.enemyArmy().stacks[1].hasReacted);
    CHECK_EQ(eng.enemyArmy().stacks[2].shotsLeft, 5);
}

SUITE("Pull — toward the caster, stopping next to it; Hook cannot be used while engaged") {
    const UnitType* foe = troop("Foe11", 1, 3, 10);
    const HexCoord g = at(3, 2);
    CombatEngine eng = battle({sc("fx_displacer", 2, {"grappler"}, true)},
                              {CombatUnit::make(foe, 5, false), CombatUnit::make(foe, 5, false)});
    eng.teleportUnit(true, 0, g);
    eng.teleportUnit(false, 0, step(g, 0, 3));
    eng.teleportUnit(false, 1, step(g, 0, 4));                  // range 3: out of reach
    const auto targets = eng.abilityTargets("hook");
    CHECK(contains(targets, step(g, 0, 3)));
    CHECK(!contains(targets, step(g, 0, 4)));
    eng.drainEvents();
    CHECK(eng.useAbility("hook", step(g, 0, 3)));
    CHECK(eng.enemyArmy().stacks[0].pos == step(g, 0));         // two hexes closer
    for (const auto& ev : eng.drainEvents())
        if (ev.type == CombatEvent::Type::UnitShoved) { CHECK(ev.pull); CHECK(!ev.stoppedShort); }

    CombatEngine close = battle({sc("fx_displacer", 2, {"grappler"}, true)},
                                {CombatUnit::make(foe, 5, false), CombatUnit::make(foe, 5, false)});
    close.teleportUnit(true, 0, g);
    close.teleportUnit(false, 0, step(g, 0, 2));
    close.teleportUnit(false, 1, at(10, 0));
    CHECK_EQ((int)close.shovePath(g, close.enemyArmy().stacks[0], 2, true).size(), 1);   // it stops beside the caster
    close.teleportUnit(false, 1, step(g, 3));                   // an enemy next to the caster
    CHECK(has(close.abilityBlocked("hook"), "cannot be used with an enemy next to the caster"));
    CHECK(close.abilityTargets("hook").empty());
    CHECK(!close.useAbility("hook", step(g, 0, 2)));
    CHECK(close.abilityBlocked("shove").empty());               // Shove has no such rule
}

// ── The abilities that were hard-coded ────────────────────────────────────────

SUITE("One system — Binding Thread and Opportunity Strike obey their definitions") {
    // The same tags, redefined: a thread of range 2 that always lands, and a
    // second name for the guardian's strike.
    AbilityBook own = AbilityBook::builtin();
    CHECK(!parseAbilities(R"({"abilities": [
        {"id": "binding_thread", "name": "Short Thread", "kind": "active", "targeting": "enemy", "range": 2,
         "effects": [{"type": "status", "rounds": 3, "damage_pct": -50}]},
        {"id": "riposte", "name": "Riposte", "kind": "passive", "effects": [{"type": "opportunity_strike"}]}]})",
        "abilities.json", nullptr, own));
    const UnitType* witch = troop("Witch", 9, 4, 30, 3, 0, {"binding_thread"});
    const UnitType* fencer = troop("Fencer", 1, 7, 100, 3, 0, {"riposte"});
    const UnitType* raider = troop("Raider2", 5, 10, 10, 4);
    CombatArmy p, e;
    p.isPlayer = true;
    p.stacks.push_back(CombatUnit::make(witch, 1, true));
    p.stacks.push_back(CombatUnit::make(fencer, 1, true));
    e.stacks.push_back(CombatUnit::make(raider, 5, false));
    CombatEngine eng(p, e, 0, 3u, CombatLayout::field(), &own);
    const HexCoord w = at(2, 2);
    eng.teleportUnit(true, 0, w);
    eng.teleportUnit(true, 1, at(6, 0));
    eng.teleportUnit(false, 0, step(w, 0, 3));
    CHECK(!eng.canCurse(0));                                    // three hexes: beyond the redefined range
    eng.teleportUnit(false, 0, step(w, 0, 2));
    CHECK(eng.canCurse(0));
    CHECK(eng.doCurse(0));                                      // no roll in this definition: it lands
    CHECK_EQ(eng.enemyArmy().stacks[0].curseTurns(), 3);
    CHECK_EQ(CombatEngine::damageRange(eng.enemyArmy().stacks[0], eng.playerArmy().stacks[0]).min, 25);   // 5 × 10 halved
    // The fencer's "riposte" is an opportunity strike by another name.
    CHECK(CombatEngine::hasOpportunityStrike(eng.playerArmy().stacks[1]));
    const HexCoord f = eng.playerArmy().stacks[1].pos;
    eng.teleportUnit(false, 0, step(f, 3));
    REQUIRE(!eng.currentTurn().isPlayer);
    CHECK_EQ((int)eng.opportunityStrikers(step(f, 3, 2)).size(), 1);
    eng.doMove(step(f, 3, 2));
    CHECK_EQ(eng.enemyArmy().stacks[0].totalHp(), 50 - 7);
    // With the built-in book the tag means what it always did.
    CombatEngine old(p, e, 0, 3u);
    old.teleportUnit(true, 0, w);
    old.teleportUnit(false, 0, step(w, 0, 4));
    CHECK(old.canCurse(0));
    CHECK(!CombatEngine::hasOpportunityStrike(old.playerArmy().stacks[1]));   // "riposte" is not in it
}

// ── The AI ────────────────────────────────────────────────────────────────────

SUITE("AI — shoves an enemy off our shooter; never shoves one onto it") {
    const UnitType* archer = troop("Archer", 2, 40, 20, 3, 8);
    const UnitType* brute  = troop("Ogre", 1, 20, 1000);
    const HexCoord b = at(5, 2);
    // Player side and enemy side alike.
    for (bool side : {true, false}) {
        std::vector<CombatUnit> own = {sc("fx_displacer", 1, {}, side), CombatUnit::make(archer, 5, side)};
        std::vector<CombatUnit> foes = {CombatUnit::make(brute, 1, !side)};
        CombatEngine eng = side ? battle(own, foes) : battle(foes, own);
        eng.teleportUnit(!side, 0, b);                          // the ogre
        eng.teleportUnit(side, 0, step(b, 3));                  // the hookman, west of it
        eng.teleportUnit(side, 1, step(b, 2));                  // the archers, north-west of it: engaged
        REQUIRE(eng.currentTurn().isPlayer == side && eng.currentTurn().stackIndex == 0);
        const auto& archers = (side ? eng.playerArmy() : eng.enemyArmy()).stacks[1];
        CHECK(!eng.canShoot(archers));
        const auto choice = CombatAI::chooseAction(eng);
        CHECK(choice.kind == CombatAI::Candidate::Kind::Ability);
        CHECK(choice.ability == "shove");
        CHECK(choice.hex == b);
        CombatAI::takeTurn(eng);
        CHECK((side ? eng.enemyArmy() : eng.playerArmy()).stacks[0].pos == step(b, 0, 2));
        CHECK(eng.canShoot(archers));                           // free to shoot again
    }
    // The archers stand where the shove would land the ogre: no such candidate.
    CombatEngine eng = battle({sc("fx_displacer", 1, {}, true), CombatUnit::make(archer, 5, true)},
                              {CombatUnit::make(brute, 1, false)});
    eng.teleportUnit(false, 0, b);
    eng.teleportUnit(true, 0, step(b, 3));
    eng.teleportUnit(true, 1, step(b, 0, 3));
    for (const auto& c : CombatAI::scoreActions(eng)) CHECK(c.kind != CombatAI::Candidate::Kind::Ability);
    CombatAI::takeTurn(eng);
    CHECK(eng.enemyArmy().stacks[0].pos == b);
}

SUITE("AI — hooks an enemy shooter into our reach") {
    const UnitType* archer = troop("Bowmen", 1, 40, 20, 3, 8);
    const UnitType* guard  = troop("Guard", 2, 5, 50);
    const HexCoord g = at(4, 2);
    CombatEngine eng = battle({sc("fx_displacer", 2, {"grappler"}, true), CombatUnit::make(guard, 5, true)},
                              {CombatUnit::make(archer, 20, false)});
    eng.teleportUnit(true, 0, g);
    eng.teleportUnit(true, 1, step(g, 2));
    eng.teleportUnit(false, 0, step(g, 0, 3));
    const auto choice = CombatAI::chooseAction(eng);
    CHECK(choice.kind == CombatAI::Candidate::Kind::Ability);
    CHECK(choice.ability == "hook");
    CombatAI::takeTurn(eng);
    CHECK(eng.enemyArmy().stacks[0].pos == step(g, 0));
    CHECK(!eng.canShoot(eng.enemyArmy().stacks[0]));            // engaged: no more shooting
}

SUITE("AI — incites the friend that hits hardest; braces nobody twice") {
    const UnitType* brute = troop("Champion", 1, 100, 100);
    const UnitType* runt  = troop("Runt", 1, 2, 10);
    const HexCoord a = at(2, 2);
    CombatEngine eng = battle({sc("fx_booster", 2, {"inciter"}, true), CombatUnit::make(runt, 3, true), CombatUnit::make(brute, 1, true)},
                              {CombatUnit::make(troop("Wall", 1, 5, 1000), 1, false)});
    eng.teleportUnit(true, 0, a);
    eng.teleportUnit(true, 1, step(a, 2, 2));
    eng.teleportUnit(true, 2, step(a, 4, 2));
    eng.teleportUnit(false, 0, at(10, 2));
    const auto choice = CombatAI::chooseAction(eng);
    CHECK(choice.kind == CombatAI::Candidate::Kind::Ability);
    CHECK(choice.ability == "incite");
    CHECK(choice.hex == eng.playerArmy().stacks[2].pos);
    CombatAI::takeTurn(eng);
    CHECK(eng.playerArmy().stacks[2].hasStatus("incite"));
    // A stack that already carries it is not offered again.
    CombatEngine again = battle({sc("fx_booster", 2, {"inciter"}, true), CombatUnit::make(brute, 1, true)},
                                {CombatUnit::make(troop("Wall2", 1, 5, 1000), 1, false)});
    again.teleportUnit(true, 0, a);
    again.teleportUnit(true, 1, step(a, 4, 2));
    again.teleportUnit(false, 0, at(10, 2));
    CombatAI::takeTurn(again);
    REQUIRE(again.playerArmy().stacks[1].hasStatus("incite"));
    for (int n = 0; n < 2; ++n) again.doDefend();               // the champion, the wall
    REQUIRE(again.currentTurn().isPlayer && again.currentTurn().stackIndex == 0);
    for (const auto& c : CombatAI::scoreActions(again)) CHECK(c.kind != CombatAI::Candidate::Kind::Ability);
}

SUITE("AI — plugs the one lane to our shooters; builds nothing where it shuts nobody out") {
    const UnitType* archer = troop("Slingers", 2, 30, 20, 3, 8);
    const UnitType* brute  = troop("Charger", 1, 50, 1000, 3);
    // Column 5 is trees but for its middle hex.
    const CombatLayout lane = fieldWith({{at(5, 0), "tree"}, {at(5, 1), "tree"}, {at(5, 3), "tree"}, {at(5, 4), "tree"}});
    CombatEngine eng = battle({sc("fx_changer", 1, {}, true), CombatUnit::make(archer, 5, true)},
                              {CombatUnit::make(brute, 1, false)}, lane);
    eng.teleportUnit(true, 0, at(4, 2));
    eng.teleportUnit(true, 1, at(3, 2));
    eng.teleportUnit(false, 0, at(7, 2));
    const auto choice = CombatAI::chooseAction(eng);
    CHECK(choice.kind == CombatAI::Candidate::Kind::Ability);
    CHECK(choice.ability == "plant_stakes");
    CHECK(choice.hex == at(5, 2));
    CombatAI::takeTurn(eng);
    CHECK(eng.obstacleAt(at(5, 2)) != nullptr);
    // A wall buys time: the side that is out-shot gains nothing by waiting behind one.
    CombatEngine outshot = battle({sc("fx_changer", 1, {}, true), CombatUnit::make(archer, 5, true)},
                                  {CombatUnit::make(brute, 1, false), CombatUnit::make(archer, 50, false)}, lane);
    outshot.teleportUnit(true, 0, at(4, 2));
    outshot.teleportUnit(true, 1, at(3, 2));
    outshot.teleportUnit(false, 0, at(7, 2));
    outshot.teleportUnit(false, 1, at(10, 2));
    for (const auto& c : CombatAI::scoreActions(outshot)) CHECK(c.kind != CombatAI::Candidate::Kind::Ability);
    // Nor does it shut its own melee out of the fight: here the plug would stop our raiders too.
    CombatEngine ours = battle({sc("fx_changer", 1, {}, true), CombatUnit::make(archer, 1, true),
                                CombatUnit::make(troop("Raiders", 3, 60, 100, 4), 5, true)},
                               {CombatUnit::make(brute, 1, false)}, lane);
    ours.teleportUnit(true, 0, at(4, 2));
    ours.teleportUnit(true, 1, at(3, 2));
    ours.teleportUnit(true, 2, at(4, 3));
    ours.teleportUnit(false, 0, at(7, 2));
    for (const auto& c : CombatAI::scoreActions(ours)) CHECK(c.kind != CombatAI::Candidate::Kind::Ability);
    // On the open field a single stake shuts nobody out: it is not built.
    CombatEngine open = battle({sc("fx_changer", 1, {}, true), CombatUnit::make(archer, 5, true)},
                               {CombatUnit::make(brute, 1, false)});
    open.teleportUnit(true, 0, at(4, 2));
    open.teleportUnit(true, 1, at(3, 2));
    open.teleportUnit(false, 0, at(7, 2));
    for (const auto& c : CombatAI::scoreActions(open)) CHECK(c.kind != CombatAI::Candidate::Kind::Ability);
    const int before = (int)open.obstacles().size();
    CombatAI::takeTurn(open);
    CHECK_EQ((int)open.obstacles().size(), before);
}

SUITE("AI — removes the obstacle that walls our melee in; never the one that keeps a brute off us") {
    const UnitType* raiders = troop("Reavers", 3, 60, 100, 4);
    const UnitType* slow    = troop("Hulk", 1, 20, 1000, 1);
    // Column 5 is trees from top to bottom.
    const CombatLayout wall = fieldWith({{at(5, 0), "tree"}, {at(5, 1), "tree"}, {at(5, 2), "tree"}, {at(5, 3), "tree"}, {at(5, 4), "tree"}});
    CombatEngine eng = battle({sc("fx_changer", 2, {"sapper"}, true), CombatUnit::make(raiders, 5, true)},
                              {CombatUnit::make(slow, 1, false)}, wall);
    eng.teleportUnit(true, 0, at(4, 1));
    eng.teleportUnit(true, 1, at(3, 2));
    eng.teleportUnit(false, 0, at(7, 2));
    REQUIRE(eng.currentTurn().isPlayer && eng.currentTurn().stackIndex == 0);
    const auto choice = CombatAI::chooseAction(eng);
    CHECK(choice.kind == CombatAI::Candidate::Kind::Ability);
    CHECK(choice.ability == "clear_path");
    CHECK(eng.obstacleAt(choice.hex) != nullptr);
    CombatAI::takeTurn(eng);
    CHECK_EQ((int)eng.obstacles().size(), 4);
    bool used = false;
    for (const auto& ev : eng.drainEvents()) used |= ev.type == CombatEvent::Type::AbilityUsed && ev.abilityId == "clear_path";
    CHECK(used);                                                // removed, not hacked at
    // Stakes (shot over) between our archers and a fast brute: opening them only lets it in.
    const UnitType* archer = troop("Longbows", 2, 30, 20, 3, 8);
    const UnitType* brute  = troop("Stampede", 1, 50, 1000, 6);
    const CombatLayout stakes = fieldWith({{at(5, 0), "stakes"}, {at(5, 1), "stakes"}, {at(5, 2), "stakes"}, {at(5, 3), "stakes"}, {at(5, 4), "stakes"}});
    CombatEngine shut = battle({sc("fx_changer", 2, {"sapper"}, true), CombatUnit::make(archer, 5, true)},
                               {CombatUnit::make(brute, 1, false)}, stakes);
    shut.teleportUnit(true, 0, at(4, 1));
    shut.teleportUnit(true, 1, at(3, 2));
    shut.teleportUnit(false, 0, at(7, 2));
    for (const auto& c : CombatAI::scoreActions(shut)) CHECK(c.ability != "clear_path");
}

SUITE("AI — calls a shooter away from the enemy next to it; never calls one into an enemy's reach") {
    // A friend-pull, which the fixture classes do not have: granted by hand.
    static AbilityBook extra;
    static bool loaded = false;
    if (!loaded) {
        CHECK(!parseAbilities(R"({"abilities": [{"id": "recall", "name": "Recall", "kind": "active", "targeting": "friend",
            "range": 4, "cooldown": 2, "effects": [{"type": "pull", "distance": 2}]}]})", "recall.json", nullptr, extra));
        loaded = true;
    }
    const UnitType* archer = troop("Crossbows", 2, 40, 20, 3, 8);
    const UnitType* brute  = troop("Giant", 1, 20, 1000);
    const HexCoord g = at(3, 2);
    auto caller = [] {
        CombatUnit u = sc("fx_displacer", 1, {}, true);
        u.grant(extra.find("recall"));
        return u;
    };
    CombatEngine eng = battle({caller(), CombatUnit::make(archer, 5, true)}, {CombatUnit::make(brute, 1, false)});
    eng.teleportUnit(true, 0, g);
    eng.teleportUnit(true, 1, step(g, 0, 3));                   // the crossbows, three hexes east
    eng.teleportUnit(false, 0, step(g, 0, 4));                  // the giant next to them
    REQUIRE(eng.currentTurn().isPlayer && eng.currentTurn().stackIndex == 0);
    CHECK(!eng.canShoot(eng.playerArmy().stacks[1]));
    const auto choice = CombatAI::chooseAction(eng);
    CHECK(choice.kind == CombatAI::Candidate::Kind::Ability);
    CHECK(choice.ability == "recall");
    CHECK(choice.hex == step(g, 0, 3));
    CombatAI::takeTurn(eng);
    CHECK(eng.playerArmy().stacks[1].pos == step(g, 0, 1));
    CHECK(eng.canShoot(eng.playerArmy().stacks[1]));            // free to shoot again
    // Crossbows that stand free, and a giant waiting where the call would bring them: not called.
    CombatEngine free = battle({caller(), CombatUnit::make(archer, 5, true)}, {CombatUnit::make(brute, 1, false)});
    free.teleportUnit(true, 0, g);
    free.teleportUnit(true, 1, step(g, 0, 3));
    free.teleportUnit(false, 0, step(step(g, 0, 1), 1));        // next to the hex they would be pulled to
    REQUIRE(free.playerArmy().stacks[1].pos.distanceTo(free.enemyArmy().stacks[0].pos) > 1);
    for (const auto& c : CombatAI::scoreActions(free)) CHECK(c.ability != "recall");
}

SUITE("AI — a wall that leaves an enemy shooter nobody to shoot at is worth building; one it shoots past is not") {
    const UnitType* archer = troop("Marksmen", 2, 30, 20, 3, 8);
    const UnitType* guard  = troop("Pikes", 1, 5, 50);
    // The field engineer and the pikes in one row, the marksmen at the far end of it.
    CombatEngine eng = battle({sc("fx_changer", 2, {"waller"}, true), CombatUnit::make(guard, 5, true)},
                              {CombatUnit::make(archer, 10, false)});
    eng.teleportUnit(true, 0, at(3, 2));
    eng.teleportUnit(true, 1, at(2, 2));
    eng.teleportUnit(false, 0, at(9, 2));
    REQUIRE(eng.currentTurn().isPlayer && eng.currentTurn().stackIndex == 0);
    bool offered = false;
    for (const auto& c : CombatAI::scoreActions(eng)) {
        if (c.ability != "raise_wall") continue;
        offered = true;
        // Every wall offered does hide both from the marksmen.
        CombatEngine built = eng;
        REQUIRE(built.useAbility("raise_wall", c.hex));
        CHECK(!built.clearTerrainSight(at(9, 2), at(3, 2)));
        CHECK(!built.clearTerrainSight(at(9, 2), at(2, 2)));
    }
    CHECK(offered);
    // A third stack of ours beyond any wall: the marksmen would shoot that one instead.
    CombatEngine seen = battle({sc("fx_changer", 2, {"waller"}, true), CombatUnit::make(guard, 5, true), CombatUnit::make(guard, 5, true)},
                               {CombatUnit::make(archer, 10, false)});
    seen.teleportUnit(true, 0, at(3, 2));
    seen.teleportUnit(true, 1, at(2, 2));
    seen.teleportUnit(true, 2, at(8, 0));
    seen.teleportUnit(false, 0, at(9, 2));
    for (const auto& c : CombatAI::scoreActions(seen)) CHECK(c.ability != "raise_wall");
}

SUITE("Aura summary — what an aura gives at a level, and whom") {
    AbilityBook own;
    REQUIRE(!parseAbilities(R"({"abilities": [
        {"id": "ward", "name": "Ward", "kind": "aura", "effects": [
            {"type": "aura", "radius": 2, "affects": "friends", "defense": 2},
            {"type": "aura", "radius": 2, "affects": "friends", "defense": 3, "min_level": 3}]},
        {"id": "dread", "name": "Dread", "kind": "aura", "effects": [
            {"type": "aura", "radius": 1, "affects": "foes", "attack": -2, "damage_pct": -10}]}]})", "auras.json", nullptr, own));
    const AuraSummary low = auraSummary(*own.find("ward"), 1), high = auraSummary(*own.find("ward"), 3);
    CHECK_EQ(low.mods.defense, 2);
    CHECK_EQ(high.mods.defense, 3);                             // the strongest applies, they do not add up
    CHECK_EQ(low.radius, 2);
    CHECK_EQ(std::string(low.affects()), std::string("friends"));
    CHECK_EQ(low.mods.attack, 0);
    const AuraSummary dread = auraSummary(*own.find("dread"), 1);
    CHECK_EQ(dread.mods.attack, -2);
    CHECK_EQ(dread.mods.damagePct, -10);
    CHECK_EQ(dread.radius, 1);
    CHECK_EQ(std::string(dread.affects()), std::string("foes"));
}

SUITE("AI — a carrier of an aura ends its move beside the friends it helps") {
    const UnitType* brute = troop("Veteran", 1, 60, 100);
    const HexCoord a = at(1, 2);
    CombatEngine eng = battle({sc("fx_booster", 1, {}, true), CombatUnit::make(brute, 1, true)},
                              {CombatUnit::make(troop("Wall3", 1, 5, 1000), 1, false)});
    eng.teleportUnit(true, 0, a);
    eng.teleportUnit(true, 1, step(a, 0, 3));
    eng.teleportUnit(false, 0, at(10, 2));
    // Of two hexes equally far from the enemy, the one next to the veteran scores higher.
    double beside = -1e9, apart = -1e9;
    for (const auto& c : CombatAI::scoreActions(eng)) {
        if (c.kind != CombatAI::Candidate::Kind::Move) continue;
        if (c.hex == step(a, 0, 2)) beside = c.score;           // next to the veteran
        if (c.hex == step(step(a, 0), 1)) apart = c.score;      // as far east, two hexes from it
    }
    CHECK(beside > -1e8 && apart > -1e8);
    CHECK(beside > apart);
}

// ── The AI: combos (one stack sets up, the others follow) ─────────────────────

// Abilities the fixture classes do not have, granted by hand in the combo tests:
// a slow (like Hamstring) and a free haste for the friends around (like Fleet Call).
static const AbilityDef* comboAbility(const std::string& id) {
    static AbilityBook extra;
    static bool loaded = false;
    if (!loaded) {
        CHECK(!parseAbilities(R"({"abilities": [
            {"id": "hobble", "name": "Hobble", "kind": "active", "targeting": "enemy", "range": 3, "cooldown": 2,
             "effects": [{"type": "status", "rounds": 2, "speed": -2, "move": -2}]},
            {"id": "hasten", "name": "Hasten", "kind": "active", "targeting": "none", "cooldown": 3, "ends_turn": false,
             "effects": [{"type": "status", "rounds": 1, "radius": 2, "affects": "friends", "speed": 2, "move": 1}]}]})",
                              "combo.json", nullptr, extra));
        loaded = true;
    }
    return extra.find(id);
}

SUITE("AI — a friend steps into the line beside a radius-1 aura when it costs nothing") {
    // A shieldbearer (+2 defence to friends next to him) ahead of the hoplites;
    // the enemy far off. Every hex three steps east is as good a walk.
    const UnitType* hoplite = troop("Hoplites", 6, 10, 30, 3);
    CombatEngine eng = battle({sc("fx_defender", 1, {}, true), CombatUnit::make(hoplite, 5, true)},
                              {CombatUnit::make(troop("Far Wall", 1, 5, 1000), 1, false)});
    const HexCoord carrier = at(4, 0);
    eng.teleportUnit(true, 0, carrier);
    eng.teleportUnit(true, 1, at(2, 2));
    eng.teleportUnit(false, 0, at(10, 2));
    REQUIRE(eng.currentTurn().isPlayer && eng.currentTurn().stackIndex == 1);
    const auto choice = CombatAI::chooseAction(eng);
    CHECK(choice.kind == CombatAI::Candidate::Kind::Move);
    CHECK_EQ(choice.hex.distanceTo(carrier), 1);                // beside him: in the aura
    CombatAI::takeTurn(eng);
    CHECK_EQ(eng.playerArmy().stacks[1].pos.distanceTo(carrier), 1);
    CHECK_EQ(eng.playerArmy().stacks[1].auraBonus, 2);
}

SUITE("AI — pulls an enemy onto a friend that strikes it next; not when no friend can") {
    // The hookman pulls the bull from three hexes east to the hex next to him;
    // the axemen (one hex of walking) stand next to that hex, and act before the bull.
    const UnitType* axe  = troop("Axemen", 3, 30, 40, 1);
    const UnitType* bull = troop("Bull", 1, 20, 200, 3);
    const HexCoord g = at(3, 2), lands = step(g, 0), bull0 = step(g, 0, 3);
    const HexCoord axemen = step(lands, 2);
    REQUIRE(axemen.distanceTo(lands) == 1);
    REQUIRE(axemen.distanceTo(bull0) - 1 > 1);                  // out of their walk where it stands
    CombatEngine eng = battle({sc("fx_displacer", 2, {"grappler"}, true), CombatUnit::make(axe, 5, true)},
                              {CombatUnit::make(bull, 1, false)});
    eng.teleportUnit(true, 0, g);
    eng.teleportUnit(true, 1, axemen);
    eng.teleportUnit(false, 0, bull0);
    REQUIRE(eng.currentTurn().isPlayer && eng.currentTurn().stackIndex == 0);
    const auto choice = CombatAI::chooseAction(eng);
    CHECK(choice.kind == CombatAI::Candidate::Kind::Ability);
    CHECK(choice.ability == "hook");
    CombatAI::takeTurn(eng);
    CHECK(eng.enemyArmy().stacks[0].pos == lands);
    REQUIRE(eng.currentTurn().isPlayer && eng.currentTurn().stackIndex == 1);
    const auto follow = CombatAI::chooseAction(eng);              // the axemen strike it
    CHECK(follow.kind == CombatAI::Candidate::Kind::Attack);
    // The axemen far behind: nobody strikes it where it would land, so it is left where it is.
    CombatEngine alone = battle({sc("fx_displacer", 2, {"grappler"}, true), CombatUnit::make(axe, 5, true)},
                                {CombatUnit::make(bull, 1, false)});
    alone.teleportUnit(true, 0, g);
    alone.teleportUnit(true, 1, at(0, 4));
    alone.teleportUnit(false, 0, bull0);
    for (const auto& c : CombatAI::scoreActions(alone)) CHECK(c.ability != "hook");
}

SUITE("AI — slows the enemy that would reach our shooters, not the one that would not") {
    // Two bulls alike, both in reach of the slow; only one can walk to the slingers.
    const UnitType* sling = troop("Slingmen", 2, 25, 20, 3, 8);
    const UnitType* bull  = troop("Ox", 1, 20, 200, 4);
    const HexCoord g = at(5, 2), slingers = at(1, 2), near = at(5, 4), far = at(8, 2);
    REQUIRE(near.distanceTo(slingers) - 1 <= 4 && near.distanceTo(slingers) - 1 > 2);   // a walk of 4 reaches, of 2 does not
    REQUIRE(far.distanceTo(slingers) - 1 > 4);
    REQUIRE(near.distanceTo(g) <= 3 && far.distanceTo(g) <= 3);
    auto slower = [] {
        CombatUnit u = sc("fx_displacer", 1, {}, true);
        u.grant(comboAbility("hobble"));
        return u;
    };
    CombatEngine eng = battle({slower(), CombatUnit::make(sling, 10, true)},
                              {CombatUnit::make(bull, 1, false), CombatUnit::make(bull, 1, false)});
    eng.teleportUnit(true, 0, g);
    eng.teleportUnit(true, 1, slingers);
    eng.teleportUnit(false, 0, near);
    eng.teleportUnit(false, 1, far);
    REQUIRE(eng.currentTurn().isPlayer && eng.currentTurn().stackIndex == 0);
    double onNear = -1e9, onFar = -1e9;
    for (const auto& c : CombatAI::scoreActions(eng)) {
        if (c.ability != "hobble") continue;
        if (c.hex == near) onNear = c.score;
        if (c.hex == far) onFar = c.score;
    }
    CHECK(onNear > -1e8 && onFar > -1e8);
    CHECK(onNear > onFar);
    const auto choice = CombatAI::chooseAction(eng);
    CHECK(choice.ability == "hobble");
    CHECK(choice.hex == near);
}

SUITE("AI — a free haste is worth the charge it enables this turn") {
    // The singer hastens the friends within 2 (+1 hex of walking, for a turn);
    // the raiders walk 3, the enemy stands 5 hexes off: only the haste lets them strike now.
    const UnitType* raider = troop("Fleet Raiders", 4, 30, 40, 3);
    const UnitType* prey   = troop("Prey", 1, 10, 60, 3);
    auto singer = [] {
        CombatUnit u = sc("fx_booster", 1, {}, true);
        u.grant(comboAbility("hasten"));
        return u;
    };
    auto setup = [&](HexCoord enemy) {
        CombatEngine eng = battle({singer(), CombatUnit::make(raider, 5, true)}, {CombatUnit::make(prey, 3, false)});
        eng.teleportUnit(true, 0, at(1, 1));
        eng.teleportUnit(true, 1, at(2, 2));
        eng.teleportUnit(false, 0, enemy);
        return eng;
    };
    auto hasteScore = [](const CombatEngine& eng) {
        for (const auto& c : CombatAI::scoreActions(eng)) if (c.ability == "hasten") return c.score;
        return 0.0;
    };
    const HexCoord inStride = at(7, 2), beyond = at(10, 2);
    REQUIRE(inStride.distanceTo(at(2, 2)) - 1 == 4);
    REQUIRE(beyond.distanceTo(at(2, 2)) - 1 > 4);
    CombatEngine eng = setup(inStride);
    REQUIRE(eng.currentTurn().isPlayer && eng.currentTurn().stackIndex == 0);
    const double enabling = hasteScore(eng), idle = hasteScore(setup(beyond));
    CHECK(enabling > 0);
    CHECK(enabling > 3 * idle);                                 // the charge, not a speed point
    CombatAI::takeTurn(eng);
    CHECK(eng.playerArmy().stacks[1].hasStatus("hasten"));
    while (!(eng.currentTurn().isPlayer && eng.currentTurn().stackIndex == 1)) eng.doDefend();
    CHECK(eng.canAttack(0));
    const auto charge = CombatAI::chooseAction(eng);
    CHECK(charge.kind == CombatAI::Candidate::Kind::Attack);
}

SUITE("AI — battles with special characters on both sides end, on the field and on 13 x 7") {
    const ResourceManager& rm = registry();
    ArmySpec a, b;
    a.pieces = {ArmyPiece::stack("woad_runner", 20), ArmyPiece::stack("cruth_slinger", 10), ArmyPiece::stack("painted_blade", 5),
                ArmyPiece::character("fx_defender", 2, {"rallier"}), ArmyPiece::character("fx_displacer", 2, {"grappler"})};
    b.pieces = {ArmyPiece::stack("levy_spearman", 20), ArmyPiece::stack("desert_archer", 10), ArmyPiece::stack("armoured_warrior", 5),
                ArmyPiece::character("fx_changer", 2, {"waller"}), ArmyPiece::character("fx_booster", 2, {"inciter"})};
    std::string error;
    const MatchTally field = BattleLab::playMatch(rm, a, b, CombatLayout::field(), 12, 1, &error);
    CHECK(error.empty());
    CHECK_EQ(field.runs, 12);
    CHECK_EQ(field.unfinished, 0);
    const MatchTally wide = BattleLab::playMatch(rm, a, b, *layouts().find("skirmish_13x7"), 12, 1, &error);
    CHECK(error.empty());
    CHECK_EQ(wide.unfinished, 0);
    std::cerr << "  (fixture armies: field " << field.wins << "/12 in " << field.avgRounds() << " rounds, 13x7 "
              << wide.wins << "/12 in " << wide.avgRounds() << " rounds)\n";
}

// ── A 13 x 7 field ────────────────────────────────────────────────────────────

SUITE("Field size — a 13 x 7 layout: seven pieces a side deploy, move, and use abilities in bounds") {
    const CombatLayout* wide = layouts().find("skirmish_13x7");
    REQUIRE(wide != nullptr);
    CHECK_EQ(wide->width, 13);
    CHECK_EQ(wide->height, 7);
    CHECK((int)wide->playerZone.size() >= ArmyRule::SLOTS);
    CHECK((int)wide->enemyZone.size() >= ArmyRule::SLOTS);
    const UnitType* levy = troop("Levy13", 3, 3, 10, 4);
    auto army = [&](bool player) {
        std::vector<CombatUnit> out;
        for (int i = 0; i < 5; ++i) out.push_back(CombatUnit::make(levy, 5, player));
        out.push_back(sc("fx_displacer", 1, {}, player));
        out.push_back(sc("fx_changer", 2, {"waller"}, player));
        return out;
    };
    CombatEngine eng = battle(army(true), army(false), *wide);
    CHECK_EQ(eng.map().width(), 13);
    CHECK_EQ(eng.map().height(), 7);
    CHECK_EQ(eng.map().cellCount(), 91);
    // Everybody stands on a hex of their own zone, nobody shares one.
    std::vector<HexCoord> seen;
    for (bool side : {true, false}) {
        const auto& zone = side ? eng.deployZone() : eng.enemyZone();
        for (const auto& u : (side ? eng.playerArmy() : eng.enemyArmy()).stacks) {
            CHECK(contains(zone, u.pos));
            CHECK(!contains(seen, u.pos));
            seen.push_back(u.pos);
        }
    }
    CHECK_EQ((int)seen.size(), 14);
    // The player may still rearrange within the zone, onto its far corner too.
    CHECK(eng.placeUnit(0, at(1, 6)));
    CHECK(!eng.canPlaceUnit(0, at(2, 6)));
    for (const HexCoord& h : eng.reachableTiles()) CHECK(eng.map().inBounds(h));
    // Abilities reach the rows and columns an 11 x 5 field does not have.
    eng.teleportUnit(true, 6, at(10, 5));                       // our engineer, deep in the wide field
    const auto cells = eng.obstacleCells(book().find("raise_wall")->effects[0], at(8, 6));
    CHECK_EQ((int)cells.size(), 3);
    CHECK(cells[1] == at(8, 5) && cells[2] == at(8, 4));        // row 7 does not exist: both go up
    // A shove along the bottom row stops at column 12.
    eng.teleportUnit(true, 5, at(10, 6));
    eng.teleportUnit(false, 0, step(at(10, 6), 0));
    const auto path = eng.shovePath(at(10, 6), eng.enemyArmy().stacks[0], 2, false);
    for (const HexCoord& h : path) CHECK(eng.map().inBounds(h));
    CHECK((int)path.size() <= 1);
    // And a whole battle plays out on it.
    CombatEngine whole = battle(army(true), army(false), *wide, 21);
    int turns = 0;
    for (; turns < 4000 && !whole.isOver(); ++turns) {
        CombatAI::takeTurn(whole);
        for (const auto* side : {&whole.playerArmy(), &whole.enemyArmy()})
            for (const auto& u : side->stacks) if (!u.isDead() && !whole.map().inBounds(u.pos)) { CHECK(false); turns = 4000; }
    }
    CHECK(whole.isOver());
}

// ── Determinism ───────────────────────────────────────────────────────────────

SUITE("Determinism — a seeded battle with abilities on both sides replays exactly") {
    const ResourceManager& rm = registry();
    ArmySpec a, b;
    a.pieces = {ArmyPiece::stack("woad_runner", 20), ArmyPiece::stack("cruth_slinger", 10),
                ArmyPiece::character("fx_displacer", 2, {"grappler"}), ArmyPiece::character("fx_booster", 2, {"inciter"})};
    b.pieces = {ArmyPiece::stack("levy_spearman", 20), ArmyPiece::stack("desert_archer", 10),
                ArmyPiece::character("fx_changer", 2, {"waller"}), ArmyPiece::companion("ushari", 3)};
    auto play = [&](uint32_t seed, int* abilities) {
        CombatArmy p, e;
        CHECK(!buildArmy(a, rm, true, p));
        CHECK(!buildArmy(b, rm, false, e));
        CombatEngine engine(std::move(p), std::move(e), 6, seed, CombatLayout::field(), &rm.abilities());
        std::ostringstream log;
        for (int n = 0; n < 4000 && !engine.isOver(); ++n) {
            CombatAI::takeTurn(engine);
            for (const auto& ev : engine.drainEvents()) {
                log << static_cast<int>(ev.type) << ':' << ev.isPlayer << ev.stackIndex << '>' << ev.targetIsPlayer << ev.targetIndex
                    << ' ' << ev.abilityId << ' ' << ev.curseRoll << ' ' << ev.damage << ' ' << ev.to.q << ',' << ev.to.r << '|';
                if (abilities && ev.type == CombatEvent::Type::AbilityUsed) ++*abilities;
            }
        }
        log << static_cast<int>(engine.result()) << '@' << engine.roundNumber();
        return log.str();
    };
    int used = 0, total = 0;
    for (uint32_t seed : {3u, 11u, 2024u}) {
        used = 0;
        const std::string first = play(seed, &used);
        CHECK(first == play(seed, nullptr));
        total += used;
    }
    CHECK(total > 0);                                           // the battles did use abilities
    CHECK(play(3u, nullptr) != play(4u, nullptr));
}

// ── Army rule ─────────────────────────────────────────────────────────────────

SUITE("Army rule — seven slots: five for stacks, two for a character or a stack each") {
    CHECK_EQ(ArmyRule::SLOTS, 7);
    CHECK_EQ(ArmyRule::MAX_SPECIALS, 2);
    CHECK_EQ(CombatLayout::MAX_STACKS, ArmyRule::SLOTS);        // every zone holds a whole army
    CHECK_EQ(AdventureSession::MAX_RIDING, ArmyRule::MAX_SPECIALS);
    CHECK_EQ(Hero::SC_SLOTS, ArmyRule::MAX_SPECIALS);
    CHECK(ArmyRule::legal(7, 0));
    CHECK(ArmyRule::legal(6, 1));
    CHECK(ArmyRule::legal(5, 2));
    CHECK(ArmyRule::legal(1, 0));
    CHECK(!ArmyRule::legal(6, 2));
    CHECK(!ArmyRule::legal(8, 0));
    CHECK(!ArmyRule::legal(5, 3));
    CHECK(!ArmyRule::legal(0, 2));

    const ResourceManager& rm = registry();
    // Characters of either kind count alike: a class character, a named companion.
    auto build = [&](int stacks, int specials) {
        ArmySpec spec;
        for (int i = 0; i < stacks; ++i) spec.pieces.push_back(ArmyPiece::stack("woad_runner", 5));
        const ArmyPiece who[] = {ArmyPiece::character("fx_defender", 1), ArmyPiece::companion("drest", 1),
                                 ArmyPiece::character("fx_booster", 1)};
        for (int i = 0; i < specials; ++i) spec.pieces.push_back(who[i % 3]);
        CombatArmy army;
        const auto error = buildArmy(spec, rm, true, army);
        if (!error) { CHECK_EQ((int)army.stacks.size(), stacks + specials); }
        return error ? *error : std::string{};
    };
    CHECK(build(7, 0).empty());
    CHECK(build(6, 1).empty());
    CHECK(build(5, 2).empty());
    CHECK(has(build(6, 2), "at most 5 troop stacks beside 2 special characters"));
    CHECK(has(build(8, 0), "An army has 7 slots"));
    CHECK(has(build(5, 3), "at most 2 special characters"));
    CHECK(has(build(0, 1), "at least one troop stack"));
    // The deployment zones take all seven, on the open field too.
    for (auto [stacks, specials] : {std::pair{7, 0}, std::pair{6, 1}, std::pair{5, 2}}) {
        ArmySpec spec;
        for (int i = 0; i < stacks; ++i) spec.pieces.push_back(ArmyPiece::stack("woad_runner", 5));
        for (int i = 0; i < specials; ++i) spec.pieces.push_back(ArmyPiece::character(i ? "fx_booster" : "fx_defender", 1));
        CombatArmy p, e;
        CHECK(!buildArmy(spec, rm, true, p));
        CHECK(!buildArmy(spec, rm, false, e));
        CombatEngine eng(std::move(p), std::move(e), 0, 5u, CombatLayout::field(), &rm.abilities());
        std::vector<HexCoord> seen;
        for (const auto* side : {&eng.playerArmy(), &eng.enemyArmy()})
            for (const auto& u : side->stacks) {
                CHECK(contains(u.isPlayer ? eng.deployZone() : eng.enemyZone(), u.pos));
                CHECK(!contains(seen, u.pos));
                seen.push_back(u.pos);
            }
        CHECK_EQ((int)seen.size(), 14);
    }
}

SUITE("Army rule — an auto-battle fields seven stacks, or five beside two companions") {
    WorldMap map;
    map.clear(4);
    for (const auto& [c, t] : map) map.setTile(c, makeTile(Terrain::Grass));
    map.placeObject({{-2, 0}, ObjType::Town, "Home", 1});
    AdventureSession s;
    CHECK(!s.start(std::move(map), "data"));
    std::vector<AdventureSession::Stack> eight;
    for (int i = 0; i < 8; ++i) eight.push_back({"woad_runner", 3});
    const std::vector<AdventureSession::Stack> foes = {{"grey_wolf", 1}};
    int stacks = -1, specials = -1, defenders = -1;
    auto watch = [&](const CombatEngine& e) {
        if (stacks >= 0) return;
        stacks = specials = 0;
        for (const auto& u : e.playerArmy().stacks) (u.isSpecialCharacter ? specials : stacks) += 1;
        defenders = (int)e.enemyArmy().stacks.size();
    };
    s.autoBattle(eight, foes, {}, {}, watch);
    CHECK_EQ(stacks, 7);                                        // the eighth stays out
    CHECK_EQ(specials, 0);
    stacks = -1;
    s.autoBattle(eight, foes, {{"drest", 1}}, {}, watch);
    CHECK_EQ(stacks, 6);
    CHECK_EQ(specials, 1);
    stacks = -1;
    s.autoBattle(eight, foes, {{"drest", 1}, {"ushari", 1}, {"maerwen", 1}}, {}, watch);
    CHECK_EQ(stacks, 5);
    CHECK_EQ(specials, 2);                                      // a third companion does not fight
    stacks = -1;
    s.autoBattle(foes, eight, {}, {}, watch);
    CHECK_EQ(defenders, 7);                                     // the defender's side follows the same rule
}

// ── The balance bench ─────────────────────────────────────────────────────────

SUITE("BattleLab — a mirror match is 50% combined; the start zone's edge is measured, not assumed") {
    const ResourceManager& rm = registry();
    ArmySpec army;
    army.pieces = {ArmyPiece::stack("woad_runner", 20), ArmyPiece::stack("cruth_slinger", 10), ArmyPiece::stack("painted_blade", 6),
                   ArmyPiece::character("fx_defender", 2, {"bulwark"}), ArmyPiece::character("fx_displacer", 1)};
    std::string error;
    const int runs = 30;
    const SideSwap mirror = BattleLab::playBothSides(rm, army, army, CombatLayout::field(), runs, 1, &error);
    CHECK(error.empty());
    CHECK_EQ(mirror.asPlayer.runs, runs);
    CHECK_EQ(mirror.asEnemy.runs, runs);
    // The same seeds from the other zone are the same battles: what one half wins the other loses.
    CHECK_EQ(mirror.asPlayer.wins, mirror.asEnemy.losses);
    CHECK_EQ(mirror.asPlayer.losses, mirror.asEnemy.wins);
    CHECK_NEAR(mirror.combined(), 0.5, 1e-9);
    CHECK(mirror.playerSideRate() >= 0.0 && mirror.playerSideRate() <= 1.0);
    std::cerr << "  (mirror match, " << runs << " battles: the player-zone side won "
              << mirror.playerSideRate() * 100 << "%)\n";
    // The same call gives the same numbers.
    const SideSwap again = BattleLab::playBothSides(rm, army, army, CombatLayout::field(), runs, 1, &error);
    CHECK_EQ(again.asPlayer.wins, mirror.asPlayer.wins);
    // A clearly bigger army wins from either zone.
    ArmySpec big = BattleLab::withExtraGold(rm, army, army.gold(rm));
    const SideSwap lopsided = BattleLab::playBothSides(rm, big, army, CombatLayout::field(), 10, 5, &error);
    CHECK(lopsided.asPlayer.winRate() > 0.8);
    CHECK(lopsided.asEnemy.winRate() > 0.8);
    // An army that breaks the rule is an error, not a result.
    ArmySpec three = army;
    three.pieces.push_back(ArmyPiece::character("fx_booster", 1));
    const SideSwap none = BattleLab::playBothSides(rm, three, army, CombatLayout::field(), 2, 1, &error);
    CHECK(has(error, "at most 2 special characters"));
    CHECK_EQ(none.asPlayer.runs, 0);
}

SUITE("BattleLab — extra gold grows the army's own stacks; worth() prices a character in troops") {
    const ResourceManager& rm = registry();
    ArmySpec base;
    base.pieces = {ArmyPiece::stack("woad_runner", 20), ArmyPiece::stack("painted_blade", 5)};
    const int price = 20 * rm.unit("woad_runner")->skirmishGold + 5 * rm.unit("painted_blade")->skirmishGold;
    CHECK_EQ(base.gold(rm), price);
    int spent = 0;
    const ArmySpec more = BattleLab::withExtraGold(rm, base, 1000, &spent);
    CHECK(more.pieces[0].count > 20 && more.pieces[1].count > 5);
    CHECK(spent <= 1000 && spent > 1000 - rm.unit("woad_runner")->skirmishGold);   // within one of the cheapest troop
    CHECK_EQ(more.gold(rm), price + spent);
    CHECK_EQ(BattleLab::withExtraGold(rm, base, 0, &spent).pieces[0].count, 20);
    CHECK_EQ(spent, 0);

    std::string error;
    const WorthResult w = BattleLab::worth(rm, base, ArmyPiece::character("fx_displacer", 1), CombatLayout::field(), 10, 1, &error);
    CHECK(error.empty());
    CHECK(w.gold > 0);                                          // a character beside the army is worth some troops
    CHECK(w.battles >= 40);
    CHECK(w.opponent.gold(rm) == price + w.gold);
    std::cerr << "  (fx_displacer level 1 beside " << price << " gold of troops: about " << w.gold
              << " gold at 10 battles each way per step)\n";
    BattleLab::worth(rm, base, ArmyPiece::character("no_such_class", 1), CombatLayout::field(), 2, 1, &error);
    CHECK(has(error, "Unknown special character class"));
}
