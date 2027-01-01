// test_skirmish.cpp — the battle skirmish (src/combat/Skirmish.h): a start
// zone that gives nothing (FieldSymmetry, the "symmetric" layout check, mirrored
// placement, the mirror match), the one price rule, the army check and the
// catalogue a setup screen shows.
#include "test_runner.h"
#include "combat/ArmySpec.h"
#include "combat/BattleLab.h"
#include "combat/CombatAI.h"
#include "combat/CombatEngine.h"
#include "combat/CombatLayout.h"
#include "combat/CombatMap.h"
#include "combat/Skirmish.h"
#include "combat/Playtest.h"
#include "core/ResourceManager.h"
#include <cmath>
#include <map>
#include <algorithm>
#include <set>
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

bool has(const std::optional<std::string>& text, const std::string& part) {
    return text && text->find(part) != std::string::npos;
}

const CombatLayouts& fixtureLayouts() {
    static CombatLayouts l;
    static bool loaded = false;
    if (!loaded) { CHECK(!parseCombatLayouts(readFile("tests/fixtures/skirmish_layouts.json"), l)); loaded = true; }
    return l;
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

// A width x height layout with two columns a side, the enemy zone the player's image.
CombatLayout imaged(int width, int height) {
    CombatLayout l;
    l.id = "t" + std::to_string(width) + "x" + std::to_string(height);
    l.width = width; l.height = height;
    l.playerZone.clear(); l.enemyZone.clear(); l.fieldworkZone.clear();
    for (int col : {0, 1})
        for (int row = 0; row < height; ++row) l.playerZone.push_back(CombatMap::toHex(col, row));
    for (const HexCoord& c : l.playerZone) l.enemyZone.push_back(FieldSymmetry::image(width, height, c));
    return l;
}

ArmySpec cruths(bool characters) {
    ArmySpec army;
    army.pieces = {ArmyPiece::stack("woad_runner", 40), ArmyPiece::stack("cruth_slinger", 16), ArmyPiece::stack("painted_blade", 8),
                   ArmyPiece::stack("gododdin_rider", 4), ArmyPiece::stack("teulu", 2)};
    if (characters) {
        army.pieces.push_back(ArmyPiece::character("fx_defender", 2, {"bulwark"}));
        army.pieces.push_back(ArmyPiece::character("fx_booster", 2, {"inciter"}));
    }
    return army;
}

} // namespace

// ── The field's symmetry ──────────────────────────────────────────────────────

SUITE("Field symmetry — every size has one: a mirror for odd widths, a half turn for even") {
    for (int width : {11, 12, 13, 14})
        for (int height : {5, 6, 7}) {
            const CombatMap map(width, height);
            bool ok = true, leftToRight = true;
            for (const HexCoord& c : map.allHexes()) {
                const HexCoord image = FieldSymmetry::image(width, height, c);
                ok = ok && map.inBounds(image) && FieldSymmetry::image(width, height, image) == c;
                int col, row, icol, irow;
                CombatMap::toOffset(c, col, row);
                CombatMap::toOffset(image, icol, irow);
                leftToRight = leftToRight && icol == width - 1 - col;
                // A symmetry of the grid: neighbours stay neighbours, each direction in its image.
                for (int dir = 0; dir < 6; ++dir)
                    ok = ok && FieldSymmetry::image(width, height, c.neighbor(dir)) == image.neighbor(FieldSymmetry::imageDir(width, dir));
            }
            CHECK(ok);
            CHECK(leftToRight);
        }
    // An odd width keeps the row; an even one cannot (its columns sit half a hex apart).
    CHECK(FieldSymmetry::image(13, 7, CombatMap::toHex(0, 2)) == CombatMap::toHex(12, 2));
    CHECK(FieldSymmetry::image(12, 7, CombatMap::toHex(0, 2)) == CombatMap::toHex(11, 4));
    bool plainMirrorOnEvenWidth = true;   // would column c <-> 11-c, same row, keep neighbours? no
    for (int dir = 0; dir < 6 && plainMirrorOnEvenWidth; ++dir) {
        const HexCoord c = CombatMap::toHex(3, 3), n = c.neighbor(dir);
        int col, row;
        CombatMap::toOffset(n, col, row);
        plainMirrorOnEvenWidth = CombatMap::toHex(8, 3).distanceTo(CombatMap::toHex(11 - col, row)) == 1;
    }
    CHECK(!plainMirrorOnEvenWidth);
}

SUITE("Symmetric layouts — the open field and the 13 x 7 fixture are their own images") {
    CHECK(!symmetryProblem(CombatLayout::field()));
    CHECK(CombatLayout::field().symmetric);
    const CombatLayout* wide = fixtureLayouts().find("skirmish_13x7");
    REQUIRE(wide != nullptr);
    CHECK(wide->symmetric);   // the file claims it, so loading checked it
    CHECK(!symmetryProblem(*wide));
    // The game's own "field", if the data defines one, must be as even as the built-in one.
    const ResourceManager& rm = registry();
    if (const CombatLayout* shipped = rm.combatLayouts().find("field")) CHECK(!symmetryProblem(*shipped));
    // Built by the rule, any size passes: mirror (odd) or half turn (even).
    for (int width : {11, 12, 13, 14})
        for (int height : {5, 6, 7}) CHECK(!symmetryProblem(imaged(width, height)));
}

SUITE("Symmetric layouts — what breaks the image is a named error") {
    CombatLayout l = imaged(13, 7);
    // Zones: hex for hex in the same order (placement goes by zone order).
    std::swap(l.enemyZone[0], l.enemyZone[1]);
    CHECK(has(symmetryProblem(l), "combat layout 't13x7': not symmetric: enemy_zone[0] is [12, 1]"));
    CHECK(has(symmetryProblem(l), "mirror image (column c <-> width-1-c, same row) of player_zone[0] [0, 0] is [12, 0]"));
    l = imaged(13, 7);
    l.enemyZone.pop_back();
    CHECK(has(symmetryProblem(l), "player_zone has 14 hexes and enemy_zone 13"));
    // An even width needs the half turn: a plain mirror of the zone is not its image.
    l = imaged(12, 7);
    l.enemyZone.clear();
    for (const HexCoord& c : l.playerZone) {
        int col, row;
        CombatMap::toOffset(c, col, row);
        l.enemyZone.push_back(CombatMap::toHex(11 - col, row));
    }
    CHECK(has(symmetryProblem(l), "half-turn image (column c <-> width-1-c, row r <-> height-1-r)"));
    // Obstacles: each has a twin of its kind on its image.
    l = imaged(13, 7);
    l.obstacles.push_back({CombatMap::toHex(4, 2), "tree"});
    CHECK(has(symmetryProblem(l), "the obstacle 'tree' on [4, 2] has no twin of its kind on [8, 2]"));
    l.obstacles.push_back({CombatMap::toHex(8, 2), "stakes"});
    CHECK(has(symmetryProblem(l), "no twin of its kind"));
    l.obstacles.back().kind = "tree";
    CHECK(!symmetryProblem(l));
    l.obstacles.push_back({CombatMap::toHex(6, 3), "tree"});   // the middle column is its own image
    CHECK(!symmetryProblem(l));
    // The fieldwork zone: its own image, or clear of its image; never half of each.
    l = imaged(13, 7);
    for (int row = 0; row < 7; ++row) l.fieldworkZone.push_back(CombatMap::toHex(3, row));
    CHECK(!symmetryProblem(l));                                  // the player side's own
    l.fieldworkZone.push_back(CombatMap::toHex(9, 0));
    CHECK(has(symmetryProblem(l), "fieldwork_zone has"));
    for (int row = 1; row < 7; ++row) l.fieldworkZone.push_back(CombatMap::toHex(9, row));
    CHECK(!symmetryProblem(l));                                  // shared ground
    // An ambush is not an even fight.
    l = imaged(13, 7);
    l.firstMove = CombatLayout::FirstMove::EnemyFirst;
    CHECK(has(symmetryProblem(l), "first_move must be normal"));
}

SUITE("Symmetric layouts — a file that claims \"symmetric\" and is not does not load") {
    nlohmann::json file = nlohmann::json::parse(readFile("tests/fixtures/skirmish_layouts.json"));
    CombatLayouts out;
    CHECK(!parseCombatLayouts(file.dump(), out));
    auto& layout = file["layouts"][0];
    CHECK(layout.value("symmetric", false));
    std::swap(layout["enemy_zone"][0], layout["enemy_zone"][3]);
    CHECK(has(parseCombatLayouts(file.dump(), out), "combat layout 'skirmish_13x7': not symmetric: enemy_zone[0]"));
    // Without the claim the same layout is merely uneven: it loads (campaign layouts are authored).
    layout["symmetric"] = false;
    CHECK(!parseCombatLayouts(file.dump(), out));
    CHECK(!out.layouts[0].symmetric);
    CHECK(symmetryProblem(out.layouts[0]).has_value());
    layout.erase("symmetric");
    CHECK(!parseCombatLayouts(file.dump(), out));
}

SUITE("Start zones — two like armies stand as each other's images, characters and all") {
    const ResourceManager& rm = registry();
    const CombatLayout field = CombatLayout::field();
    for (const CombatLayout* layout : {&field, fixtureLayouts().find("skirmish_13x7")}) {
        REQUIRE(layout != nullptr);
        for (bool characters : {false, true}) {
            CombatArmy a, b;
            CHECK(!buildArmy(cruths(characters), rm, true, a));
            CHECK(!buildArmy(cruths(characters), rm, false, b));
            CombatEngine engine(a, b, 6, 7u, *layout, &rm.abilities());
            bool imagedPlaces = true;
            for (size_t i = 0; i < engine.playerArmy().stacks.size(); ++i)
                imagedPlaces = imagedPlaces && engine.enemyArmy().stacks[i].pos
                               == FieldSymmetry::image(layout->width, layout->height, engine.playerArmy().stacks[i].pos);
            CHECK(imagedPlaces);
        }
    }
}

// ── The mirror match ──────────────────────────────────────────────────────────

SUITE("Start zones — a mirror match is even: the player zone wins 50% +- 10 points of 400 battles") {
    // Two like stacks a side tie on initiative all the time, so whoever owns the
    // ties owns the battle: under "the player side wins ties" the player zone won
    // 10% of these on the field and 26% on 13 x 7 (600 battles each). Now a coin
    // gives them. 400 battles: one standard deviation is 2.5 points, the band four.
    // The big-N numbers for whole armies come from `battle_sim <data> mirror ...`.
    const ResourceManager& rm = registry();
    ArmySpec army;
    army.pieces = {ArmyPiece::stack("woad_runner", 20), ArmyPiece::stack("woad_runner", 20)};
    const int runs = 400;
    const CombatLayout* wide = fixtureLayouts().find("skirmish_13x7");
    REQUIRE(wide != nullptr);
    const CombatLayout field = CombatLayout::field();
    for (const CombatLayout* layout : {&field, wide}) {
        std::string error;
        const MatchTally tally = BattleLab::playMatch(rm, army, army, *layout, runs, 1, &error);
        CHECK(error.empty());
        CHECK_EQ(tally.runs, runs);
        CHECK_EQ(tally.unfinished, 0);
        std::cerr << "  (mirror match, " << layout->width << " x " << layout->height << ", " << runs
                  << " battles: the player-zone side won " << tally.winRate() * 100 << "%)\n";
        CHECK_NEAR(tally.winRate(), 0.5, 0.10);
    }
}

// ── The price rule ────────────────────────────────────────────────────────────

SUITE("Skirmish price — count x gold for troops, hire price x (1 + 10% per level above 1) for characters") {
    const ResourceManager& rm = registry();
    const UnitType* runner = rm.unit("woad_runner");
    const UnitType* archer = rm.unit("desert_archer");
    const SCClassDef* defender = rm.scClass("fx_defender");
    const SCClassDef* changer = rm.scClass("fx_changer");
    REQUIRE(runner && archer && defender && changer);
    CHECK_NEAR(Skirmish::kLevelPremium, 0.1, 1e-9);
    CHECK_EQ(Skirmish::stackCost(*runner, 20), 20 * runner->skirmishGold);
    // Wood, stone and the rest are not charged: a skirmish has only gold.
    CHECK(archer->cost[Resource::Wood] > 0);
    CHECK_EQ(Skirmish::stackCost(*archer, 10), 10 * archer->skirmishGold);
    CHECK(changer->unit.cost[Resource::Wood] > 0);
    CHECK_EQ(Skirmish::characterCost(*changer, 1), changer->unit.cost[Resource::Gold]);
    const int hire = defender->unit.cost[Resource::Gold];
    CHECK_EQ(hire, 600);
    CHECK_EQ(Skirmish::characterCost(*defender, 1), 600);
    CHECK_EQ(Skirmish::characterCost(*defender, 2), 660);
    CHECK_EQ(Skirmish::characterCost(*defender, 3), 720);
    CHECK_EQ(Skirmish::characterCost(*defender, 5), 840);
    ArmySpec army;
    army.pieces = {ArmyPiece::stack("woad_runner", 20), ArmyPiece::stack("desert_archer", 10),
                   ArmyPiece::character("fx_defender", 2, {"bulwark"})};
    const int cost = 20 * runner->skirmishGold + 10 * archer->skirmishGold + 660;
    CHECK_EQ(Skirmish::armyCost(army, rm), cost);
    CHECK_EQ(army.gold(rm), cost);   // one rule: ArmySpec::gold is the same function
    CHECK_EQ(Skirmish::pieceCost(ArmyPiece::stack("no_such_unit", 3), rm), 0);
}

SUITE("Skirmish check — the army rule, the purse, and what is not for sale") {
    const ResourceManager& rm = registry();
    ArmySpec army;
    army.pieces = {ArmyPiece::stack("woad_runner", 20), ArmyPiece::character("fx_defender", 2, {"bulwark"})};
    const int cost = Skirmish::armyCost(army, rm);
    Skirmish::Check c = Skirmish::check(army, rm, cost);
    CHECK(c.ok);
    CHECK_EQ(c.cost, cost);
    CHECK_EQ(c.left, 0);
    CHECK(c.error.empty());
    c = Skirmish::check(army, rm, cost + 250);
    CHECK(c.ok);
    CHECK_EQ(c.left, 250);
    c = Skirmish::check(army, rm, cost - 1);
    CHECK(!c.ok);
    CHECK_EQ(c.cost, cost);
    CHECK_EQ(c.left, -1);
    CHECK(has(c.error, "1 more than the " + std::to_string(cost - 1)));
    // The army rule, in ArmyRule's own words.
    ArmySpec three = army;
    three.pieces.push_back(ArmyPiece::character("fx_booster", 1));
    three.pieces.push_back(ArmyPiece::character("fx_displacer", 1));
    c = Skirmish::check(three, rm, 100000);
    CHECK(!c.ok);
    CHECK_EQ(c.error, ArmyRule::problem(1, 3));
    ArmySpec none;
    none.pieces = {ArmyPiece::character("fx_defender", 1)};
    CHECK_EQ(Skirmish::check(none, rm, 100000).error, ArmyRule::problem(0, 1));
    ArmySpec eight;
    for (int i = 0; i < 8; ++i) eight.pieces.push_back(ArmyPiece::stack("woad_runner", 1));
    CHECK_EQ(Skirmish::check(eight, rm, 100000).error, ArmyRule::problem(8, 0));
    // A character must be buildable: a level in range, a branch at every choice.
    ArmySpec open = army;
    open.pieces[1].branches.clear();
    c = Skirmish::check(open, rm, 100000);
    CHECK(!c.ok);
    CHECK_EQ(c.error, std::string("Shieldbearer at level 2 needs a path: Bulwark or Rallier."));   // names for the player
    CHECK_EQ(c.detail, std::string("class 'fx_defender': level 2 needs a branch: bulwark or rallier"));   // ids for a log
    ArmySpec empty = army;
    empty.pieces[0].count = 0;
    c = Skirmish::check(empty, rm, 100000);
    CHECK(!c.ok);
    CHECK(has(c.error, rm.unit(army.pieces[0].id)->name));
    CHECK(!has(c.error, army.pieces[0].id));
    CHECK(has(c.detail, army.pieces[0].id));
    ArmySpec unknown;
    unknown.pieces = {ArmyPiece::stack("no_such_unit", 3)};
    CHECK(has(Skirmish::check(unknown, rm, 100000).error, "no_such_unit"));
    // Campaign companions are not for hire.
    ArmySpec named = army;
    named.pieces.push_back(ArmyPiece::companion("ushari", 3));
    c = Skirmish::check(named, rm, 100000);
    CHECK(!c.ok);
    CHECK(has(c.error, "not for hire in a skirmish"));
}

SUITE("Human playtests — every opponent, gold band and map, then the exact return game") {
    const auto& rm = registry();
    const auto cat = Skirmish::catalog(rm);
    const auto games = Playtest::series(cat);
    REQUIRE(games.size() == 80);
    CHECK(games == Playtest::series(cat));
    std::map<std::string, std::set<int>> bands;
    std::map<std::string, std::set<std::string>> maps;
    std::set<int> budgets, seeds;
    for (int i = 0; i < 80; ++i) {
        const auto& game = games[i];
        const auto& mirror = games[(i + 40) % 80];
        const int cap = game["budget"];
        const std::string a = game["factions"][0], b = game["factions"][1];
        CHECK(a != b);
        bands[a + "/" + b].insert(game["tier"].get<int>());
        maps[a + "/" + b].insert(game["layout"].get<std::string>());
        budgets.insert(cap);
        seeds.insert(game["seed"].get<int>());
        CHECK(cap >= 1000 && cap <= 20000);
        CHECK(game["budget"] == mirror["budget"]);
        CHECK(game["layout"] == mirror["layout"]);
        CHECK(game["seed"] == mirror["seed"]);
        REQUIRE(rm.combatLayouts().find(game["layout"].get<std::string>()));
        for (int side : {0, 1}) {
            CHECK(game["factions"][side] == mirror["factions"][1 - side]);
            CHECK(game["armies"][side] == mirror["armies"][1 - side]);
            ArmySpec army;
            for (const auto& piece : game["armies"][side]) {
                REQUIRE(piece.contains("id") && !piece.contains("class"));
                army.pieces.push_back(ArmyPiece::stack(piece["id"], piece["count"]));
            }
            const auto checked = Skirmish::check(army, rm, cap);
            CHECK(checked.ok);
            CHECK_EQ(checked.cost, cap);
        }
    }
    CHECK_EQ(bands.size(), size_t(20));
    CHECK_EQ(seeds.size(), size_t(40));
    CHECK(budgets.size() >= 30);
    for (const int cap : {1000, 5000, 10000, 20000}) CHECK(budgets.count(cap));
    for (const auto& pair : bands) {
        CHECK_EQ(pair.second.size(), size_t(4));
        CHECK_EQ(maps[pair.first].size(), size_t(4));
    }
}

SUITE("Skirmish catalogue — rule, factions with their troops and classes, layouts, budgets") {
    const ResourceManager& rm = registry();
    const nlohmann::json cat = Skirmish::catalog(rm);
    CHECK_EQ(cat["rule"]["slots"].get<int>(), ArmyRule::SLOTS);
    CHECK_EQ(cat["rule"]["max_specials"].get<int>(), ArmyRule::MAX_SPECIALS);
    const nlohmann::json* cruthsFaction = nullptr;
    const nlohmann::json* symmachy = nullptr;
    bool offersOthers = false, sorted = true;
    for (const auto& faction : cat["factions"]) {
        if (faction["id"] == "cruths") cruthsFaction = &faction;
        if (faction["id"] == "symmachy") symmachy = &faction;
        offersOthers = offersOthers || faction["id"] == "companion" || faction["id"] == "neutral" || faction["id"] == "";
        CHECK(!faction["units"].empty());
        for (size_t i = 1; i < faction["units"].size(); ++i)
            sorted = sorted && faction["units"][i - 1]["tier"].get<int>() <= faction["units"][i]["tier"].get<int>();
        for (const auto& unit : faction["units"]) {
            const UnitType* type = rm.unit(unit["id"].get<std::string>());
            REQUIRE(type != nullptr);
            CHECK(type->faction == faction["id"].get<std::string>() || (faction["id"] == "symmachy" && (type->faction == "shariw" || type->faction == "tombs")));
        }
    }
    CHECK(!offersOthers);
    CHECK(sorted);
    REQUIRE(cruthsFaction && symmachy);
    CHECK_EQ((*cruthsFaction)["name"].get<std::string>(), std::string("Cruths"));
    CHECK_EQ((*cruthsFaction)["units"].size(), size_t(6));
    const auto& runner = (*cruthsFaction)["units"][0];
    const UnitType* type = rm.unit("woad_runner");
    CHECK_EQ(runner["id"].get<std::string>(), std::string("woad_runner"));
    CHECK_EQ(runner["cost_gold"].get<int>(), type->skirmishGold);
    CHECK_EQ(runner["hitPoints"].get<int>(), type->hitPoints);
    CHECK_EQ(runner["attack"].get<int>(), type->attack);
    CHECK_EQ(runner["defense"].get<int>(), type->defense);
    CHECK_EQ(runner["minDamage"].get<int>(), type->minDamage);
    CHECK_EQ(runner["maxDamage"].get<int>(), type->maxDamage);
    CHECK_EQ(runner["speed"].get<int>(), type->speed);
    CHECK_EQ(runner["shots"].get<int>(), type->shots);
    CHECK_EQ(runner["name"].get<std::string>(), type->name);
    CHECK_EQ(runner["description"].get<std::string>(), type->description);
    // Classes sit with their faction: the fixture's defender and booster are Cruths.
    const nlohmann::json* defender = nullptr;
    for (const auto& cls : (*cruthsFaction)["classes"]) if (cls["id"] == "fx_defender") defender = &cls;
    REQUIRE(defender != nullptr);
    // (the fixture's two per faction, beside whatever classes the game's data has)
    size_t fixtureClasses = 0;
    for (const auto* faction : {cruthsFaction, symmachy})
        for (const auto& cls : (*faction)["classes"]) {
            const SCClassDef* known = rm.scClass(cls["id"].get<std::string>());
            REQUIRE(known != nullptr);
            CHECK(known->faction == (*faction)["id"].get<std::string>());
            fixtureClasses += cls["id"].get<std::string>().rfind("fx_", 0) == 0;
        }
    CHECK_EQ(fixtureClasses, size_t(4));
    CHECK_EQ((*defender)["style"].get<std::string>(), std::string("defender"));
    CHECK_EQ((*defender)["max_level"].get<int>(), 5);
    CHECK((*defender)["cost_gold_by_level"] == nlohmann::json({600, 660, 720, 780, 840}));
    CHECK((*defender)["stats"]["hitPoints"].get<int>() > 0);
    // The tree says what a level and a branch give: ability id, name and description.
    const SCClassDef* def = rm.scClass("fx_defender");
    CHECK_EQ((*defender)["tree"].size(), def->tree.size());
    const auto& first = (*defender)["tree"][0];
    CHECK_EQ(first["level"].get<int>(), 1);
    REQUIRE(!first["abilities"].empty());
    const AbilityDef* aura = rm.abilities().find(first["abilities"][0]["id"].get<std::string>());
    REQUIRE(aura != nullptr);
    CHECK_EQ(first["abilities"][0]["name"].get<std::string>(), aura->name);
    CHECK_EQ(first["abilities"][0]["description"].get<std::string>(), aura->description);
    const auto& second = (*defender)["tree"][1];
    CHECK_EQ(second["choice"].size(), size_t(2));
    CHECK_EQ(second["choice"][0]["id"].get<std::string>(), std::string("bulwark"));
    CHECK(second["choice"][0].contains("abilities") && second["choice"][0].contains("stats"));
    CHECK_EQ((*defender)["tree"][2]["requires"].get<std::string>(), std::string("bulwark"));
    // An aura says what it gives (at the level the tree grants it) and whom; an active ability has no such entry.
    REQUIRE(first["abilities"][0]["kind"] == "aura");
    CHECK(first["abilities"][0]["aura"] == nlohmann::json({{"attack", 0}, {"defense", 2}, {"speed", 0}, {"damage_pct", 0},
                                                           {"radius", 1}, {"affects", "friends"}}));
    CHECK(second["choice"][0]["abilities"][0]["kind"] == "active");
    CHECK(!second["choice"][0]["abilities"][0].contains("aura"));
    // Layouts with what they are; the open field is always there and even.
    bool field = false;
    for (const auto& layout : cat["layouts"])
        if (layout["id"] == "field") {
            field = true;
            CHECK_EQ(layout["width"].get<int>(), 11);
            CHECK_EQ(layout["height"].get<int>(), 5);
            CHECK(layout["symmetric"].get<bool>());
        }
    CHECK(field);
    CHECK(!cat["budgets"].empty());
    for (const auto& gold : cat["budgets"]) CHECK(gold.get<int>() > 0);
}

SUITE("Skirmish catalogue — a layout and a faction are called what the data calls them") {
    // combat_layouts.json may give a layout a "name"; without one the catalogue shows the id.
    nlohmann::json layouts = nlohmann::json::parse(readFile("tests/fixtures/skirmish_layouts.json"));
    REQUIRE(!layouts["layouts"].empty());
    const std::string renamed = layouts["layouts"][0]["id"].get<std::string>(), plain = "unnamed";
    layouts["layouts"][0]["name"] = "The Long Meadow";
    layouts["layouts"].push_back(layouts["layouts"][0]);
    layouts["layouts"][1]["id"] = plain;
    layouts["layouts"][1].erase("name");
    CombatLayouts named;
    REQUIRE(!parseCombatLayouts(layouts.dump(), named));
    REQUIRE(named.find(renamed) != nullptr && named.find(plain) != nullptr);
    CHECK_EQ(named.find(renamed)->name, std::string("The Long Meadow"));
    CHECK(named.find(plain)->name.empty());
    // units.json may name its factions ("factions": [{"id", "name"}]); without that, the id capitalised.
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "umm_skirmish_names";
    fs::remove_all(dir);
    fs::create_directories(dir);
    for (const auto& entry : fs::directory_iterator("data"))
        if (entry.is_regular_file()) fs::copy_file(entry.path(), dir / entry.path().filename());
    nlohmann::json units = nlohmann::json::parse(readFile("data/units.json"));
    units["factions"] = {{{"id", "cruths"}, {"name", "The Cruth Warbands"}}};
    std::ofstream(dir / "units.json") << units.dump();
    std::ofstream(dir / "combat_layouts.json") << layouts.dump();
    ResourceManager rm;
    REQUIRE(!rm.load(dir.string()));
    REQUIRE(rm.factionName("cruths") != nullptr);
    CHECK(rm.factionName("symmachy") == nullptr);
    const nlohmann::json cat = Skirmish::catalog(rm);
    bool cruths = false, symmachy = false, meadow = false, others = false;
    for (const auto& faction : cat["factions"]) {
        cruths |= faction["id"] == "cruths" && faction["name"] == "The Cruth Warbands";
        symmachy |= faction["id"] == "symmachy" && faction["name"] == "Symmachy";
    }
    for (const auto& layout : cat["layouts"]) {
        if (layout["id"] == renamed) meadow = layout["name"] == "The Long Meadow";
        else if (layout["id"] == plain) others = layout["name"] == plain;
    }
    CHECK(cruths);
    CHECK(symmachy);
    CHECK(meadow);
    CHECK(others);
    fs::remove_all(dir);
}

SUITE("Skirmish suggest — a legal army that spends the gold, by ArmyRule, and not always the same one") {
    const ResourceManager& rm = registry();
    for (const auto& roster : rm.battleFactions()) {
        const auto& faction = roster.id;
        for (int budget : Skirmish::kBudgets) {
            std::set<std::string> different;
            for (uint32_t seed = 1; seed <= 30; ++seed) {
                const Skirmish::Suggestion made = Skirmish::suggest(rm, faction, budget, seed);
                REQUIRE(made.check.ok);
                CHECK(made.check.cost <= budget);
                CHECK_EQ(made.check.cost, Skirmish::armyCost(made.army, rm));
                CHECK(ArmyRule::legal(made.army.stacks(), made.army.specials()));
                // It spends the gold: what is left would not buy one more of its cheapest troop.
                int cheapest = 0, characters = 0;
                std::string key;
                bool specialsLast = true, seenSpecial = false;
                for (const ArmyPiece& piece : made.army.pieces) {
                    key += piece.id + ":" + std::to_string(piece.count) + " ";
                    if (piece.special()) {
                        seenSpecial = true;
                        REQUIRE(piece.kind == ArmyPiece::Kind::ClassCharacter);
                        const SCClassDef* cls = rm.scClass(piece.id);
                        REQUIRE(cls != nullptr);
                        CHECK_EQ(cls->faction, faction);
                        CHECK(piece.level >= 1 && piece.level <= cls->maxLevel);
                        characters += Skirmish::pieceCost(piece, rm);
                        continue;
                    }
                    specialsLast = specialsLast && !seenSpecial;
                    const UnitType* unit = rm.unit(piece.id);
                    REQUIRE(unit != nullptr);
                    CHECK(roster.includes(unit->faction));
                    CHECK(piece.count >= 1);
                    const int price = Skirmish::stackCost(*unit, 1);
                    cheapest = cheapest ? std::min(cheapest, price) : price;
                }
                CHECK(specialsLast);
                CHECK(made.check.left < cheapest);
                CHECK(characters <= budget * Skirmish::kSuggestCharacterShare);
                // The same call, the same army.
                const Skirmish::Suggestion again = Skirmish::suggest(rm, faction, budget, seed);
                std::string same;
                for (const ArmyPiece& piece : again.army.pieces) same += piece.id + ":" + std::to_string(piece.count) + " ";
                CHECK_EQ(same, key);
                different.insert(key);
            }
            // Even the smallest purse should vary. It buys at most five giants.
            CHECK(different.size() >= (faction == "giantkin" && budget == 2000 ? 5u : 10u));
        }
    }
    // Both factions with classes do bring characters, and not always the same ones.
    std::set<std::string> hired;
    for (uint32_t seed = 1; seed <= 30; ++seed)
        for (const ArmyPiece& piece : Skirmish::suggest(rm, "cruths", 3500, seed).army.pieces)
            if (piece.special()) hired.insert(piece.id);
    CHECK(hired.size() >= 3);
    // A purse too small for a character still buys troops; one too small for a troop buys nothing, and says so.
    // (Both purses come from the prices loaded, not from numbers written here.)
    int cheapestTroop = 0, cheapestHire = 0;
    for (const UnitType* unit : rm.unitsByTier())
        if (unit->faction == "cruths") cheapestTroop = cheapestTroop ? std::min(cheapestTroop, Skirmish::stackCost(*unit, 1)) : Skirmish::stackCost(*unit, 1);
    for (const auto& [id, cls] : rm.scClasses())
        if (cls.faction == "cruths") cheapestHire = cheapestHire ? std::min(cheapestHire, Skirmish::characterCost(cls, 1)) : Skirmish::characterCost(cls, 1);
    REQUIRE(cheapestTroop > 1 && cheapestHire > cheapestTroop);
    const Skirmish::Suggestion poor = Skirmish::suggest(rm, "cruths", cheapestHire - 1, 1);
    CHECK(poor.check.ok);
    CHECK_EQ(poor.army.specials(), 0);
    const Skirmish::Suggestion broke = Skirmish::suggest(rm, "cruths", cheapestTroop - 1, 1);
    CHECK(!broke.check.ok);
    CHECK(broke.army.pieces.empty());
    CHECK(has(broke.check.error, std::to_string(cheapestTroop - 1) + " gold buys no troops"));
    for (const std::string nobody : {"no_such_faction", "companion", ""}) {
        const Skirmish::Suggestion none = Skirmish::suggest(rm, nobody, 3500, 1);
        CHECK(!none.check.ok);
        CHECK(none.army.pieces.empty());
        CHECK(!none.check.error.empty());
    }
}

// The game's own abilities.json and sc_classes.json, nothing from the fixtures:
// what a player's opponent really fights with. Nothing below names a price, a
// range or a bonus: what a class should carry is read from the tree loaded.
SUITE("Shipped classes — every class builds at every level, down every path, with all its tree grants") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    int built = 0;
    for (const auto& [id, cls] : rm.scClasses()) {
        // A later fork is reachable only from its selected parent. Enumerate
        // legal builds through level 12, then exercise both choices at each
        // revisit without multiplying mutually exclusive siblings.
        std::vector<std::vector<std::string>> builds(1);
        for (int level = 1; level <= cls.maxLevel; ++level) {
            for (const auto& node : cls.tree) {
                if (node.level != level || node.choice.empty()) continue;
                size_t size = builds.size();
                for (size_t i = 0; i < size; ++i) {
                    const auto& path = builds[i];
                    if (!node.needsBranch.empty() && std::find(path.begin(), path.end(), node.needsBranch) == path.end()) continue;
                    if (level <= 12) {
                        auto other = path;
                        other.push_back(node.choice[1].id);
                        builds.push_back(std::move(other));
                    }
                    builds[i].push_back(node.choice[level <= 12 ? 0 : (i+level)%2].id);
                }
            }
            for (const auto& branches : builds) {
                std::set<std::string> expected;
                for (const auto& node : cls.tree)
                    for (const auto& opt : node.choice)
                        if (std::find(branches.begin(), branches.end(), opt.id) != branches.end())
                            expected.insert(opt.grant.abilities.begin(), opt.grant.abilities.end());
                for (const auto& node : cls.tree) {
                    if (node.level > level) continue;
                    if (!node.needsBranch.empty() && std::find(branches.begin(), branches.end(), node.needsBranch) == branches.end()) continue;
                    expected.insert(node.grant.abilities.begin(), node.grant.abilities.end());
                }
                CombatUnit unit;
                const auto error = buildScUnit(cls, level, branches, true, rm.abilities(), unit);
                if (error) std::cerr << "  (" << id << " level " << level << ": " << *error << ")\n";
                REQUIRE(!error);
                ++built;
                // Every ability the tree gives on this path, each once, and no other.
                size_t modes = 0;
                for (const auto* a : unit.abilities) {
                    if (expected.count(a->id)) continue;
                    ++modes;
                    const auto base = a->id.substr(0, a->id.rfind('_'));
                    REQUIRE(expected.count(base));
                    const auto* skill = unit.abilities.at(unit.abilityIndex(base));
                    CHECK((a->sharedUse == base && skill->has(AbilityEffect::Type::Pull)) ||
                          (a->id == base + "_basic" && skill->basicCast));
                }
                CHECK_EQ(unit.abilities.size(), expected.size() + modes);
                CHECK_EQ(unit.cooldowns.size(), unit.abilities.size());
                for (const std::string& ability : expected) {
                    const AbilityDef* def = rm.abilities().find(ability);
                    REQUIRE(def != nullptr);
                    CHECK(unit.abilityIndex(ability) >= 0);
                    // An aura reaches somebody at this level, wherever in the tree it was granted.
                    if (def->kind == AbilityDef::Kind::Aura) CHECK(auraSummary(*def, level).radius >= 1);
                }
                // It can be hired: the check takes it for exactly its price beside one troop.
                ArmySpec army;
                army.pieces = {ArmyPiece::stack("woad_runner", 1), ArmyPiece::character(id, level, branches)};
                const int cost = Skirmish::armyCost(army, rm);
                CHECK(Skirmish::check(army, rm, cost).ok);
                CHECK(!Skirmish::check(army, rm, cost - 1).ok);
            }
        }
    }
    CHECK(built > 0);
}

SUITE("Shipped classes — the AI uses every level-1 active ability in skirmish battles") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    const CombatLayout* wide = rm.combatLayouts().find("skirmish_13x7");
    REQUIRE(wide != nullptr);
    // Abilities known to lie unused as authored go here with the reason: the test then says so instead of
    // failing, until the data changes. None now (drag_out left the list when it got range 6 and its -3 defence).
    const std::set<std::string> dormant = {};
    const int battles = 20;   // each way
    // A plausible purse of troops for each faction that has classes (about 3,000 gold).
    std::map<std::string, ArmySpec> troops;
    troops["cruths"].pieces = {ArmyPiece::stack("woad_runner", 12), ArmyPiece::stack("cruth_slinger", 8),
                               ArmyPiece::stack("painted_blade", 4), ArmyPiece::stack("gododdin_rider", 1)};
    troops["symmachy"].pieces = {ArmyPiece::stack("levy_spearman", 12), ArmyPiece::stack("desert_archer", 8),
                                 ArmyPiece::stack("armoured_warrior", 4), ArmyPiece::stack("rider_archer", 1)};
    troops["giantkin"].pieces = {ArmyPiece::stack("hill_giant", 4)};
    troops["below"].pieces = {ArmyPiece::stack("vein_grub", 16), ArmyPiece::stack("vein_feeder", 4),
                             ArmyPiece::stack("vein_spitter", 6), ArmyPiece::stack("vein_hunter", 1)};
    troops["reedfolk"].pieces = {ArmyPiece::stack("reed_poler", 20)};
    int actives = 0;
    for (const auto& [id, cls] : rm.scClasses()) {
        if (cls.retired) continue;
        REQUIRE(troops.count(cls.faction));   // a new faction's classes need an army here
        // The class beside its faction's troops, against the other faction's.
        ArmySpec own = troops.at(cls.faction);
        const ArmySpec& foe = troops.at(cls.faction == "cruths" ? "symmachy" : "cruths");
        own.pieces.push_back(ArmyPiece::character(id, 1));
        std::string error;
        const AbilityTally asPlayer = BattleLab::abilityUse(rm, own, foe, *wide, battles, 1, &error);
        const AbilityTally asEnemy  = BattleLab::abilityUse(rm, foe, own, *wide, battles, 1, &error);
        REQUIRE(error.empty());
        for (const auto& [ability, use] : asPlayer.byId) {
            ++actives;
            const int used = use.battles[0] + asEnemy.byId.at(ability).battles[1];
            const int uses = use.uses[0] + asEnemy.byId.at(ability).uses[1];
            std::cerr << "  (" << cls.name << ", " << ability << ": used in " << used << " of " << 2 * battles << " battles, "
                      << uses << " uses"
                      << (dormant.count(ability) ? "; known to lie unused as authored" : "") << ")\n";
            if (dormant.count(ability)) continue;
            CHECK(used >= 2);
        }
    }
    CHECK(actives >= 3);   // the level-1 signatures that are not auras
}

SUITE("Veined — a shot enables a target-specific rush, with Grubs amplifying the first hit") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    for (bool explicitRoute : {false, true}) {
        CombatArmy a, b;
        a.isPlayer = true;
        b.isPlayer = false;
        for (auto id : {"vein_spitter", "vein_hunter", "vein_grub", "vein_grub"})
            a.stacks.push_back(CombatUnit::make(rm.unit(id), 2, true));
        a.stacks[0].speedBonus = 10;
        for (int i = 0; i < 2; ++i)
            b.stacks.push_back(CombatUnit::make(rm.unit("hill_giant"), 4, false));
        CombatEngine fight(a, b, 0, 7, CombatLayout::field(), &rm.abilities());
        const auto start = CombatMap::toHex(1, 2), prey = CombatMap::toHex(8, 2);
        const auto landing = prey.neighbor(3);
        fight.teleportUnit(true, 0, CombatMap::toHex(1, 0));
        fight.teleportUnit(true, 1, start);
        fight.teleportUnit(true, 2, prey.neighbor(2));
        fight.teleportUnit(true, 3, prey.neighbor(1));
        fight.teleportUnit(false, 0, prey);
        fight.teleportUnit(false, 1, prey.neighbor(5));
        const auto& victim = fight.enemyArmy().stacks[0];
        CHECK_EQ(victim.effectiveMove(), 3);  // two Grubs still cost just one hex
        REQUIRE(fight.canAttack(0));
        fight.doAttack(0);
        REQUIRE(victim.scented() && !victim.mark() && !victim.ancestralMark());
        REQUIRE(fight.activeUnit().pos == start);
        CHECK_EQ(fight.activeUnit().effectiveMove(), 4);
        CHECK_EQ(fight.activeUnit().strikeMoveAgainst(victim), 6);
        CHECK(!fight.canMoveTo(landing));
        fight.doMove(landing);
        REQUIRE(fight.activeUnit().pos == start);
        CHECK(!fight.canAttackFrom(landing, 1)); // same approach, wrong prey
        REQUIRE(fight.canAttackFrom(landing, 0));
        const auto route = fight.routeTo(landing);
        REQUIRE(route.size() == 6);
        CHECK(!fight.doMoveAlong(route));
        CHECK(!fight.doAttackAlong(route, 1));
        auto hindered = fight.activeUnit();
        hindered.statuses.push_back({"test", {}, 1});
        hindered.statuses.back().conditions = kSlowed;
        CHECK_EQ(hindered.strikeMoveAgainst(victim), kSlowedMove);
        for (unsigned condition : {kDazed, kImmobilized, kFrozen}) {
            hindered.statuses.back().conditions = condition;
            CHECK_EQ(hindered.strikeMoveAgainst(victim), 0);
        }
        fight.teleportUnit(true, 3, CombatMap::toHex(0, 0));
        CHECK_EQ(victim.effectiveMove(), 3);
        fight.teleportUnit(true, 2, CombatMap::toHex(0, 1));
        CHECK_EQ(victim.effectiveMove(), 4);
        const auto unassisted = fight.previewAttack(0, landing);
        REQUIRE(unassisted.valid && !unassisted.pinned);
        CHECK_EQ(unassisted.comboPct, 0);
        fight.teleportUnit(true, 2, prey.neighbor(2));
        const auto preview = fight.previewAttack(0, landing);
        REQUIRE(preview.valid && !preview.pinned);
        CHECK_EQ(preview.comboPct, 20);
        CHECK_EQ(preview.damage.min, unassisted.damage.min * 120 / 100);
        CHECK_EQ(preview.damage.max, unassisted.damage.max * 120 / 100);
        fight.drainEvents();
        const int before = victim.totalHp();
        REQUIRE(explicitRoute ? fight.doAttackAlong(route, 0) : fight.doAttackFrom(landing, 0));
        CHECK(!victim.scented());
        CHECK(before - victim.totalHp() >= preview.damage.min && before - victim.totalHp() <= preview.damage.max);
        int rushes = 0;
        for (const auto& event : fight.drainEvents())
            if (event.type == CombatEvent::Type::UnitAttacked && event.abilityId == "predatory_rush") {
                CHECK_EQ(event.comboPct, 20);
                ++rushes;
            }
        CHECK_EQ(rushes, 1);
    }
}

SUITE("Veined — scent expires when the Spitter acts again or dies") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    for (bool kill : {false, true}) {
        CombatArmy a, b;
        a.isPlayer = true;
        b.isPlayer = false;
        a.stacks.push_back(CombatUnit::make(rm.unit("vein_spitter"), 1, true));
        a.stacks.push_back(CombatUnit::make(rm.unit("vein_feeder"), 1, true));
        a.stacks[0].speedBonus = 20;
        b.stacks.push_back(CombatUnit::make(rm.unit("reed_hunter"), 50, false));
        b.stacks[0].speedBonus = 10;
        CombatEngine fight(a, b, 0, 7, CombatLayout::field(), &rm.abilities());
        const auto& prey = fight.enemyArmy().stacks[0];
        fight.doAttack(0);
        REQUIRE(prey.scented());
        if (kill) {
            fight.doAttack(0);
            REQUIRE(fight.playerArmy().stacks[0].isDead());
        } else {
            fight.doDefend();
            CHECK(prey.scented()); // the prey's own turn does not remove it
            fight.doDefend();
            CHECK_EQ(fight.roundNumber(), 2);
        }
        CHECK(!prey.scented());
    }
}

SUITE("Veined — a Spitter in melee cannot scent prey and killing a Grub restores movement") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    CombatArmy a, b;
    a.isPlayer = true;
    b.isPlayer = false;
    a.stacks.push_back(CombatUnit::make(rm.unit("vein_spitter"), 10, true));
    a.stacks.push_back(CombatUnit::make(rm.unit("vein_grub"), 1, true));
    a.stacks[0].speedBonus = 20;
    b.stacks.push_back(CombatUnit::make(rm.unit("hill_giant"), 10, false));
    b.stacks[0].speedBonus = 10;
    CombatEngine fight(a, b, 0, 7, CombatLayout::field(), &rm.abilities());
    const auto c = CombatMap::toHex(4, 2);
    fight.teleportUnit(true, 0, c.neighbor(0));
    fight.teleportUnit(true, 1, c.neighbor(2));
    fight.teleportUnit(false, 0, c);
    const auto& prey = fight.enemyArmy().stacks[0];
    REQUIRE(prey.infested);
    REQUIRE(!fight.previewAttack(0).ranged);
    fight.doAttack(0);
    CHECK(!prey.scented());
    CHECK_EQ(prey.effectiveMove(), 3);
    fight.doAttack(1);
    CHECK(fight.playerArmy().stacks[1].isDead());
    CHECK(!prey.infested);
    CHECK_EQ(prey.effectiveMove(), 4);
}

SUITE("Veined — allied kills refresh Feeding Stride without stacking") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    CombatArmy a, b;
    a.isPlayer = true;
    b.isPlayer = false;
    for (int i = 0; i < 2; ++i) {
        a.stacks.push_back(CombatUnit::make(rm.unit("vein_spitter"), 30, true));
        a.stacks.back().speedBonus = 10;
        b.stacks.push_back(CombatUnit::make(rm.unit("reed_poler"), 1, false));
    }
    a.stacks.push_back(CombatUnit::make(rm.unit("vein_feeder"), 1, true));
    b.stacks.push_back(CombatUnit::make(rm.unit("hill_giant"), 1, false));
    CombatEngine fight(a, b, 0, 7, CombatLayout::field(), &rm.abilities());
    const auto c = CombatMap::toHex(5, 2);
    fight.teleportUnit(true, 2, c);
    const auto& feeder = fight.playerArmy().stacks[2];
    for (int i = 0; i < 2; ++i) {
        fight.teleportUnit(false, i, c.neighbor(i));
        REQUIRE(fight.canAttack(i));
        fight.doAttack(i);
        CHECK(fight.enemyArmy().stacks[i].isDead());
        CHECK_EQ(feeder.effectiveMove(), 5);
        CHECK_EQ(feeder.effectiveAttack(), 12);
    }
    REQUIRE(fight.currentTurn().isPlayer && fight.currentTurn().stackIndex == 2);
    fight.doDefend();
    CHECK_EQ(feeder.effectiveMove(), 4);
    CHECK_EQ(feeder.effectiveAttack(), 9);
}

SUITE("Battle factions — the Veined feed only beside a fallen enemy, through their next turn") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    CombatArmy a, b;
    a.isPlayer = true;
    b.isPlayer = false;
    for (int i = 0; i < 2; ++i) {
        a.stacks.push_back(CombatUnit::make(rm.unit("vein_feeder"), 10, true));
        b.stacks.push_back(CombatUnit::make(rm.unit("levy_spearman"), 1, false));
    }
    CombatEngine engine(a, b, 0, 7, CombatLayout::field(), &rm.abilities());
    const int first = engine.currentTurn().stackIndex;
    const auto at = CombatMap::toHex(4, 2);
    engine.teleportUnit(true, first, at);
    engine.teleportUnit(false, 0, at.neighbor(0));
    const auto& feeders = engine.playerArmy().stacks;
    int base = feeders[first].effectiveAttack();
    engine.doAttack(0);
    REQUIRE(engine.enemyArmy().stacks[0].isDead());
    CHECK_EQ(feeders[first].effectiveAttack(), base + 3);
    CHECK_EQ(feeders[1-first].effectiveAttack(), base);
    CHECK_EQ(feeders[first].effectiveMove(), 5);
    CHECK_EQ(feeders[1-first].effectiveMove(), 4);
    for (int i = 0; i < 2; ++i) engine.doDefend();
    CHECK_EQ(feeders[first].effectiveAttack(), base + 3);
    engine.doDefend();
    CHECK_EQ(feeders[first].effectiveAttack(), base);
    CHECK_EQ(feeders[first].effectiveMove(), 4);
}

SUITE("Giantkin — Crushing Blow previews a clear push, an obstacle, a stack and the edge") {
    const auto& rm = registry();
    const auto* skill = rm.abilities().find("crushing_blow");
    REQUIRE(skill && rm.unit("frost_giant") && rm.unit("hill_giant"));
    for (int i = 0; i < 4; ++i) {
        CombatArmy a, b;
        a.isPlayer = true;
        b.isPlayer = false;
        a.stacks.push_back(CombatUnit::make(rm.unit("frost_giant"), 1, true));
        b.stacks.push_back(CombatUnit::make(rm.unit("hill_giant"), 3, false));
        if (i == 2) b.stacks.push_back(CombatUnit::make(rm.unit("hill_giant"), 1, false));
        auto map = CombatLayout::field();
        const auto at = CombatMap::toHex(i == 3 ? CombatMap::DEFAULT_W - 2 : 4, 2);
        const auto victim = at.neighbor(0);
        if (i == 1) map.obstacles.push_back({victim.neighbor(0).neighbor(0), "tree", 60, true});
        CombatEngine engine(a, b, 0, 7, map, &rm.abilities());
        REQUIRE(engine.setOpeningOrder({0}, 1));
        engine.teleportUnit(true, 0, i == 0 ? at.neighbor(3) : at);
        engine.teleportUnit(false, 0, victim);
        if (i == 2) engine.teleportUnit(false, 1, victim.neighbor(0));
        const int index = engine.activeUnit().abilityIndex(skill->id);
        REQUIRE(index >= 0);
        const auto& target = engine.enemyArmy().stacks[0];
        const int before = target.totalHp();
        const auto ordinary = engine.previewAttack(0, at);
        const auto blow = engine.previewAttackUnchecked(0, at, CombatEngine::StrikeMode::Melee, skill);
        REQUIRE(ordinary.valid && blow.valid);
        const int pct = i == 0 ? 0 : 25;
        CHECK_EQ(ordinary.collisionPct, 0);
        CHECK_EQ(blow.collisionPct, pct);
        CHECK_EQ(blow.damage.min, CombatEngine::comboDamage(ordinary.damage.min, pct));
        CHECK_EQ(blow.damage.max, CombatEngine::comboDamage(ordinary.damage.max, pct));
        REQUIRE(engine.useAbilityFrom(skill->id, at, victim));
        CHECK(engine.playerArmy().stacks[0].spent[index]);
        CHECK_EQ(victim.distanceTo(target.pos), i == 0 ? 2 : i == 1 ? 1 : 0);
        CHECK(before - target.totalHp() >= blow.damage.min && before - target.totalHp() <= blow.damage.max);
        int strikes = 0, counters = 0;
        for (const auto& event : engine.pendingEvents()) {
            if (event.type != CombatEvent::Type::UnitAttacked) continue;
            CHECK(!event.isOpportunity);
            if (event.isRetaliation) ++counters;
            if (event.abilityId == skill->id) {
                ++strikes;
                CHECK_EQ(event.collisionPct, pct);
            }
        }
        CHECK_EQ(strikes, 1);
        CHECK_EQ(counters, 1);
    }
}

SUITE("Arena — ordinary troop stacks can use each signature once, with no free weapon strike") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    const auto* mummy = rm.unit("tomb_mummy");
    REQUIRE(mummy != nullptr);
    for (const std::string id : {"wind_djinn", "vein_caller"}) {
        const auto* troop = rm.unit(id);
        REQUIRE(troop != nullptr);
        CombatArmy a, b;
        a.isPlayer = true;
        b.isPlayer = false;
        a.stacks.push_back(CombatUnit::make(troop, 2, true));
        b.stacks.push_back(CombatUnit::make(mummy, 4, false));
        CombatEngine engine(a, b, 0, 7, CombatLayout::field(), &rm.abilities());
        REQUIRE(engine.setOpeningOrder({0}, 1));
        REQUIRE(engine.currentTurn().isPlayer);
        const HexCoord at = CombatMap::toHex(4, 2), victim = at.neighbor(0);
        engine.teleportUnit(true, 0, at);
        engine.teleportUnit(false, 0, victim);
        const auto& target = engine.enemyArmy().stacks[0];
        CHECK(CombatEngine::hasOpportunityStrike(target));
        const int before = target.totalHp();
        const std::string ability = id == "wind_djinn" ? "desert_wind" : "blight";
        const int index = engine.activeUnit().abilityIndex(ability);
        REQUIRE(index >= 0);
        if (ability == "desert_wind") {
            REQUIRE(engine.useAbility(ability, victim, victim.neighbor(1)));
            CHECK(target.pos == victim.neighbor(1));
        } else {
            REQUIRE(engine.useAbility(ability, victim));
            REQUIRE(engine.zones().size() == 1);
            CHECK_EQ(engine.zones().front().cells.size(), size_t(3));
        }
        CHECK_EQ(before - target.totalHp(), ability == "blight" ? 12 : 0);
        CHECK(engine.playerArmy().stacks[0].spent[index]);
        CHECK(!engine.currentTurn().isPlayer);
    }
}

SUITE("Cruths — save Poisoned Shot, spend one stone and set up Ride Down for two ticks") {
    const auto& rm = registry();
    const auto* ordinary = rm.unit("cruth_slinger");
    const auto* venom = rm.unit("cruth_venom_slinger");
    REQUIRE(ordinary && venom);
    CHECK_EQ(Skirmish::stackCost(*ordinary, 1), 145);
    CHECK_EQ(Skirmish::stackCost(*venom, 1), 160);
    CHECK(!ordinary->hasAbility("poisoned_shot"));
    REQUIRE(venom->hasAbility("poisoned_shot"));
    CombatArmy a, b;
    a.isPlayer = true;
    b.isPlayer = false;
    a.stacks.push_back(CombatUnit::make(venom, 4, true));
    a.stacks.push_back(CombatUnit::make(rm.unit("gododdin_rider"), 2, true));
    b.stacks.push_back(CombatUnit::make(rm.unit("hill_giant"), 10, false));
    CombatEngine fight(a, b, 0, 1, CombatLayout::field(), &rm.abilities());
    fight.teleportUnit(true, 0, CombatMap::toHex(0, 2));
    fight.teleportUnit(true, 1, CombatMap::toHex(6, 1));
    fight.teleportUnit(false, 0, CombatMap::toHex(10, 2));
    const auto& slingers = fight.playerArmy().stacks[0];
    const auto& target = fight.enemyArmy().stacks[0];
    REQUIRE(fight.setOpeningOrder({0, 1}, 2));
    REQUIRE(fight.canUseAbility("poisoned_shot", target.pos));
    REQUIRE(fight.canAttack(0));
    fight.doAttack(0);
    CHECK(!target.hasCondition(kPoisoned));
    CHECK_EQ(slingers.shotsLeft, venom->shots - 1);
    fight.doDefend();  // Riders
    fight.doDefend();  // Hill Giants
    fight.doDefend();  // Riders act first from round two.
    REQUIRE(fight.canUseAbility("poisoned_shot", target.pos));
    const auto expected = fight.previewAttack(0).damage;
    const int hp = target.totalHp();
    REQUIRE(fight.useAbility("poisoned_shot", target.pos));
    REQUIRE(!fight.currentTurn().isPlayer);
    CHECK_EQ(slingers.shotsLeft, venom->shots - 2);
    const int shot = hp - target.totalHp() - 5;
    CHECK(shot >= expected.min && shot <= expected.max);
    CHECK(target.hasCondition(kPoisoned));
    fight.doDefend();
    REQUIRE(fight.previewAttack(0).valid);
    CHECK_EQ(fight.previewAttack(0).comboPct, 25);
    fight.doDefend();
    CHECK(!fight.canUseAbility("poisoned_shot", target.pos));
    CHECK(fight.canAttack(0));
    fight.doDefend();
    CHECK_EQ(target.totalHp(), hp - shot - 10);
    CHECK(!target.hasCondition(kPoisoned));
    fight.doDefend();
    CHECK_EQ(fight.previewAttack(0).comboPct, 0);
    fight.doDefend();
    fight.doDefend();
    CHECK_EQ(target.totalHp(), hp - shot - 10);

    a.stacks[0].shotsLeft = 0;
    CombatEngine empty(a, b, 0, 1, CombatLayout::field(), &rm.abilities());
    REQUIRE(empty.setOpeningOrder({0}, 1));
    CHECK(!empty.canUseAbility("poisoned_shot", empty.enemyArmy().stacks[0].pos));
}

SUITE("Arena — Poisoned Shot sets up a Rider attack against Giantkin") {
    const auto& rm = registry();
    const auto trials = nlohmann::json::parse(readFile("data/arena.json"));
    const auto& armies = trials.at("armies");
    const auto* field = rm.combatLayouts().find("field");
    REQUIRE(field);
    CombatArmy a, b;
    for (bool player : {true, false}) {
        const auto& entries = player ? armies.at("cruths").at("venom") : armies.at("giantkin").at("balanced");
        ArmySpec spec;
        for (const auto& entry : entries)
            spec.pieces.push_back(ArmyPiece::stack(entry.at("id"), entry.at("count")));
        CHECK_EQ(Skirmish::armyCost(spec, rm), 5000);
        REQUIRE(!buildArmy(spec, rm, player, player ? a : b));
    }
    int setups = 0;
    for (unsigned seed = 1; seed <= 20; ++seed) {
        CombatEngine engine(a, b, 6, seed, *field, &rm.abilities());
        int prey = -1;
        bool linked = false;
        for (int turn = 0; turn < 200 && !engine.isOver() && !linked; ++turn) {
            CombatAI::takeTurn(engine);
            for (const auto& e : engine.drainEvents()) {
                if (e.type == CombatEvent::Type::StatusApplied && e.abilityId == "poisoned_shot" && !e.isPlayer)
                    prey = e.stackIndex;
                if (e.type == CombatEvent::Type::UnitAttacked && e.isPlayer && prey >= 0 &&
                    e.targetIndex == prey && e.comboPct == 25 &&
                    engine.playerArmy().stacks[e.stackIndex].type->id == "gododdin_rider")
                    linked = true;
            }
        }
        if (linked) ++setups;
    }
    CHECK(setups > 0);
}

SUITE("CombatAI — Hill Giants screen an armed Stone Slinger in the opening") {
    const auto& rm = registry();
    const auto* field = rm.combatLayouts().find("field");
    REQUIRE(field);
    ArmySpec giants;
    giants.pieces = {ArmyPiece::stack("hill_giant", 2), ArmyPiece::stack("giant_slinger", 1)};
    for (bool outgunned : {false, true}) {
        ArmySpec enemies;
        enemies.pieces = {outgunned ? ArmyPiece::stack("desert_archer", 12)
                                   : ArmyPiece::stack("woad_runner", 16)};
        int nearby = 0;
        for (unsigned seed = 1; seed <= 16; ++seed) {
            CombatArmy a, b;
            REQUIRE(!buildArmy(giants, rm, true, a));
            REQUIRE(!buildArmy(enemies, rm, false, b));
            CombatEngine engine(a, b, 6, seed, *field, &rm.abilities());
            for (int turn = 0; turn < 10 && !engine.isOver() && engine.roundNumber() == 1; ++turn)
                CombatAI::takeTurn(engine);
            REQUIRE(engine.roundNumber() > 1 || engine.isOver());
            const auto& stacks = engine.playerArmy().stacks;
            if (stacks[0].pos.distanceTo(stacks[1].pos) <= 2) ++nearby;
        }
        CHECK(outgunned ? nearby <= 4 : nearby >= 12);
    }
}

SUITE("Arena — Giantkin field six or seven heavyweights at equal gold") {
    const auto& rm = registry();
    const auto trials = nlohmann::json::parse(readFile("data/arena.json"));
    const auto& armies = trials.at("armies").at("giantkin");
    for (const std::string name : {"balanced", "focused", "combo"}) {
        const auto& preset = armies.at(name);
        int count = 0, cost = 0;
        for (const auto& piece : preset) {
            const auto* u = rm.unit(piece.at("id"));
            REQUIRE(u && u->faction == "giantkin");
            CHECK(u->speed <= 3);
            const bool mobile = u->id == "hill_giant" || u->id == "giant_mauler";
            CHECK_EQ(u->moveRange, mobile ? 4 : 2);
            CHECK(u->hitPoints >= 40 && u->minDamage >= 5);
            count += piece.at("count").get<int>();
            cost += Skirmish::stackCost(*u, piece.at("count"));
        }
        CHECK_EQ(count, name == "balanced" ? 7 : 6);
        CHECK(cost == trials.at("budget"));
    }
}

SUITE("Hold the Crossing follows the Pilot, hits each entrant and leaves retaliation available") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    CombatArmy a, b;
    a.isPlayer = true;
    b.isPlayer = false;
    a.stacks.push_back(CombatUnit::make(rm.unit("reed_pilot"), 3, true));
    for (int i = 0; i < 2; ++i)
        b.stacks.push_back(CombatUnit::make(rm.unit("hill_giant"), 3, false));
    b.stacks[0].speedBonus = 1;
    CombatEngine fight(a, b, 0, 7, CombatLayout::field(), &rm.abilities());
    const auto c = CombatMap::toHex(4, 2);
    const auto near = c.neighbor(0), far = near.neighbor(0);
    const auto other = c.neighbor(3);
    fight.teleportUnit(true, 0, c.neighbor(2));
    fight.teleportUnit(false, 0, far);
    fight.teleportUnit(false, 1, other.neighbor(3));
    REQUIRE(fight.useAbility("hold_the_crossing", c.neighbor(2)));
    CHECK(!fight.useAbility("hold_the_crossing", c.neighbor(2)));
    fight.doMove(c);
    REQUIRE(fight.playerArmy().stacks[0].pos == c);
    const auto preview = fight.reactionsTo(near);
    REQUIRE(preview.size() == 1 && preview.front().opportunity);
    const auto normal = CombatEngine::meleeRange(fight.playerArmy().stacks[0], fight.activeUnit());
    CHECK_EQ(preview.front().damage.min, normal.min * 75 / 100);
    CHECK_EQ(preview.front().damage.max, normal.max * 75 / 100);
    fight.drainEvents();
    REQUIRE(fight.doAttackFrom(near, 0));
    std::vector<CombatEvent> attacks;
    for (const auto& e : fight.drainEvents())
        if (e.type == CombatEvent::Type::UnitAttacked) attacks.push_back(e);
    REQUIRE(attacks.size() == 3);
    CHECK(attacks[0].isOpportunity && attacks[0].abilityId == "hold_the_crossing");
    CHECK(!attacks[1].isPlayer && !attacks[1].isRetaliation);
    CHECK(attacks[2].isPlayer && attacks[2].isRetaliation);
    REQUIRE(fight.reactionsTo(other).size() == 1);
    fight.doMove(other);
    CHECK_EQ(fight.roundNumber(), 2);
    fight.doDefend();
    CHECK(fight.reactionsTo(c.neighbor(1)).empty()); // already in reach
    CHECK(fight.reactionsTo(far).empty());           // leaving
    fight.teleportUnit(false, 0, far);
    REQUIRE(fight.reactionsTo(near).size() == 1);   // fresh round
    fight.doMove(near);
    fight.doDefend();
    CHECK_EQ(fight.roundNumber(), 3);
    fight.doDefend();
    fight.teleportUnit(false, 0, far);
    CHECK(fight.reactionsTo(near).empty());
}

SUITE("Hold the Crossing stops a lethal approach at the first entry and never hits twice on a route") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    for (int pilots : {1, 20}) {
        CombatArmy a, b;
        a.isPlayer = true;
        b.isPlayer = false;
        a.stacks.push_back(CombatUnit::make(rm.unit("reed_pilot"), pilots, true));
        b.stacks.push_back(CombatUnit::make(rm.unit("hill_giant"), 1, false));
        CombatEngine fight(a, b, 0, 7, CombatLayout::field(), &rm.abilities());
        const auto c = CombatMap::toHex(4, 2);
        const auto first = c.neighbor(0), last = c.neighbor(1);
        fight.teleportUnit(true, 0, c);
        fight.teleportUnit(false, 0, first.neighbor(0));
        REQUIRE(fight.useAbility("hold_the_crossing", c));
        fight.doDefend();
        fight.drainEvents();
        REQUIRE(fight.doAttackAlong({first, first.neighbor(1), last}, 0));
        int strikes = 0, attacks = 0;
        for (const auto& e : fight.drainEvents()) {
            if (e.isOpportunity) ++strikes;
            if (e.type == CombatEvent::Type::UnitAttacked && !e.isPlayer) ++attacks;
        }
        CHECK_EQ(strikes, 1);
        CHECK_EQ(attacks, pilots == 1 ? 1 : 0);
        CHECK(fight.enemyArmy().stacks[0].pos == (pilots == 1 ? last : first));
    }
}

SUITE("Hold the Crossing ignores forced pulls and granted free steps") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    CombatArmy a, b;
    a.isPlayer = true;
    b.isPlayer = false;
    a.stacks.push_back(CombatUnit::make(rm.unit("reed_pilot"), 2, true));
    for (int i = 0; i < 3; ++i)
        b.stacks.push_back(CombatUnit::make(rm.unit("hill_giant"), 2, false));
    const auto* pull = rm.abilities().find("drag_out");
    const auto* rally = rm.abilities().find("rally_blast");
    REQUIRE(pull && rally);
    a.stacks[0].grant(pull);
    b.stacks[0].grant(rally);
    b.stacks[0].speedBonus = 1;
    CombatEngine fight(a, b, 0, 7, CombatLayout::field(), &rm.abilities());
    const auto c = CombatMap::toHex(4, 2);
    const auto near = c.neighbor(0), far = near.neighbor(0);
    const auto target = c.neighbor(3).neighbor(3).neighbor(3).neighbor(3);
    fight.teleportUnit(true, 0, c);
    fight.teleportUnit(false, 0, far.neighbor(0));
    fight.teleportUnit(false, 1, far);
    fight.teleportUnit(false, 2, target);
    REQUIRE(fight.useAbility("hold_the_crossing", c));
    REQUIRE(fight.useAbility("drag_out", target));
    CHECK(fight.enemyArmy().stacks[2].pos == c.neighbor(3));
    REQUIRE(fight.useAbility("rally_blast", far.neighbor(0)));
    REQUIRE(fight.doFreeStep(1, near));
    CHECK(fight.enemyArmy().stacks[1].pos == near);
    for (const auto& event : fight.drainEvents())
        CHECK(!event.isOpportunity);
}

SUITE("Arena — Reedfolk screen an open lane and cut it open again") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    CombatArmy a, b;
    a.isPlayer = true;
    b.isPlayer = false;
    a.stacks.push_back(CombatUnit::make(rm.unit("reed_weaver"), 1, true));
    a.stacks[0].speedBonus = 30;
    const auto* cls = rm.scClass("reedfolk_pilot");
    REQUIRE(cls);
    CombatUnit ferrier;
    REQUIRE(!buildScUnit(*cls, 2, {"guide"}, true, rm.abilities(), ferrier));
    ferrier.speedBonus = 20;
    a.stacks.push_back(ferrier);
    b.stacks.push_back(CombatUnit::make(rm.unit("hill_giant"), 1, false));
    CombatEngine engine(a, b, 0, 7, CombatLayout::field(), &rm.abilities());
    const HexCoord c = CombatMap::toHex(4, 2);
    engine.teleportUnit(true, 0, c.neighbor(3));
    engine.teleportUnit(true, 1, c.neighbor(4));
    REQUIRE(engine.useAbility("reed_screen", c));
    REQUIRE(engine.obstacleAt(c));
    CHECK(engine.obstacleAt(c)->opaque && engine.obstacleAt(c)->hp == 25);
    REQUIRE(engine.useAbility("cut_channel", c));
    CHECK(!engine.obstacleAt(c));
}

SUITE("Arena — Shatterstone rolls one landing, damages both sides once and previews without rolling") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    const auto* def = rm.abilities().find("shatterstone");
    REQUIRE(def && def->effects.size() == 1);
    const auto& effect = def->effects.front();
    const auto aim = CombatMap::toHex(5, 2);
    auto battle = [&](uint32_t seed, CombatLayout layout = CombatLayout::field()) {
        CombatArmy a, b;
        a.isPlayer = true;
        b.isPlayer = false;
        a.stacks.push_back(CombatUnit::make(rm.unit("giant_slinger"), 2, true));
        a.stacks.push_back(CombatUnit::make(rm.unit("frost_giant"), 1, true));
        for (int i = 0; i < 2; ++i) b.stacks.push_back(CombatUnit::make(rm.unit("giant_guard"), 1, false));
        return CombatEngine(a, b, 0, seed, layout, &rm.abilities());
    };
    auto engine = battle(1);
    const auto start = engine.activeUnit().pos;
    CHECK(!engine.canUseAbility(def->id, start.neighbor(0)));
    CHECK(!engine.canUseAbility(def->id, CombatMap::toHex(10, 2)));
    engine.teleportUnit(false, 0, start.neighbor(0));
    CHECK(engine.abilityTargets(def->id).empty());
    const auto pattern = engine.scatter(effect, aim);
    REQUIRE(pattern.landings.size() == 7);
    CHECK(pattern.direct == 14 && pattern.splash == 8);
    int total = 0;
    for (const auto& landing : pattern.landings) {
        CHECK(landing.weight == (landing.centre == aim ? 6 : 1));
        total += landing.weight;
    }
    CHECK_EQ(total, pattern.faces);

    std::set<std::pair<int,int>> landed;
    for (uint32_t seed = 1; seed <= 120; ++seed) {
        auto fight = battle(seed);
        fight.teleportUnit(false, 0, aim);
        fight.teleportUnit(false, 1, aim.neighbor(0));
        fight.teleportUnit(true, 1, aim.neighbor(3));
        auto same = fight;
        for (int i = 0; i < 3; ++i) fight.scatter(effect, aim);
        REQUIRE(!fight.useAbility(def->id, start));
        REQUIRE(fight.useAbility(def->id, aim));
        REQUIRE(same.useAbility(def->id, aim));
        auto events = fight.drainEvents();
        REQUIRE(!events.empty() && events.front().impact);
        const auto impact = *events.front().impact;
        CHECK(same.drainEvents().front().impact == impact);
        CHECK(impact.distanceTo(aim) <= 1);
        landed.emplace(impact.q, impact.r);
        const auto damage = [&](HexCoord h) { return h == impact ? 14 : h.distanceTo(impact) == 1 ? 8 : 0; };
        for (auto* army : {&fight.playerArmy(), &fight.enemyArmy()})
            for (const auto& u : army->stacks)
                CHECK_EQ(u.maxHp() - u.hpLeft, damage(u.pos));
        CHECK_EQ(fight.stats().playerDamage, damage(aim) + damage(aim.neighbor(0)));
        CHECK_EQ(fight.stats().enemyDamage, 0);
        CHECK(fight.playerArmy().stacks[0].spent.front());
    }
    CHECK_EQ(landed.size(), size_t(7));

    auto blocked = CombatLayout::field();
    blocked.obstacles.push_back({aim.neighbor(0), "tree", 60, true});
    auto edge = battle(3, blocked);
    const auto wall = edge.scatter(effect, aim);
    CHECK(wall.landings[1].cells.empty());
    CHECK(!edge.canUseAbility(def->id, aim.neighbor(0)));
    const auto border = edge.scatter(effect, CombatMap::toHex(4, 0));
    CHECK(std::any_of(border.landings.begin(), border.landings.end(), [](const auto& l) { return l.cells.empty(); }));
}

SUITE("Thorn Lash skips two caster turns and leaves a turn of unrestricted movement at level five") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    const auto* cls = rm.scClass("below_caller");
    REQUIRE(cls);
    CombatArmy a, b;
    a.isPlayer = true;
    b.isPlayer = false;
    CombatUnit caller;
    REQUIRE(!buildScUnit(*cls, 5, {"spores", "train_blight_1", "train_thorn_lash_1"}, true, rm.abilities(), caller));
    a.stacks.push_back(caller);
    b.stacks.push_back(CombatUnit::make(rm.unit("giant_guard"), 10, false));
    CombatEngine fight(a, b, 0, 7, CombatLayout::field(), &rm.abilities());
    const auto target = CombatMap::toHex(5, 2);
    fight.teleportUnit(true, 0, CombatMap::toHex(1, 2));
    fight.teleportUnit(false, 0, target);
    REQUIRE(fight.useAbility("thorn_lash", target));
    int slowEvents = 0, shots = 0;
    for (const auto& event : fight.drainEvents()) {
        if (event.type == CombatEvent::Type::UnitAttacked && event.abilityId == "thorn_lash") {
            ++shots;
            CHECK(event.ranged);
        }
        if (event.type != CombatEvent::Type::StatusApplied || event.abilityId != "thorn_lash") continue;
        ++slowEvents;
        CHECK_EQ(event.turns, 2);
    }
    CHECK_EQ(slowEvents, 1);
    CHECK_EQ(shots, 1);
    for (int left : {2, 1, 0}) {
        REQUIRE(!fight.currentTurn().isPlayer);
        CHECK(fight.activeUnit().hasCondition(kSlowed) == (left > 0));
        fight.doDefend();
        REQUIRE(fight.currentTurn().isPlayer);
        const auto& caster = fight.activeUnit();
        CHECK_EQ(caster.cooldowns.at(caster.abilityIndex("thorn_lash")), left);
        if (left > 0) {
            CHECK(!fight.useAbility("thorn_lash", target));
            fight.doDefend();
        }
    }
    CHECK(fight.useAbility("thorn_lash", target));
}

SUITE("Skill training is local to the caster and Flow preserves the chosen upgrade") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    const auto* cls = rm.scClass("below_caller");
    REQUIRE(cls);
    const auto& book = rm.abilities();
    CombatUnit early, flow, reach;
    REQUIRE(!buildScUnit(*cls, 3, {"spores", "train_blight_1"}, true, book, early));
    CHECK(early.abilityIndex("thorn_lash") < 0);
    CHECK_EQ(early.abilities.at(early.abilityIndex("blight"))->effects.front().damage, 15);
    std::vector<std::string> choices{"spores", "train_blight_2", "train_thorn_lash_1",
                                     "train_grasping_roots_1", "train_drag_out_1"};
    REQUIRE(!buildScUnit(*cls, 10, choices, true, book, flow));
    choices[2] = "train_thorn_lash_2";
    REQUIRE(!buildScUnit(*cls, 10, choices, true, book, reach));
    auto lash = [](const CombatUnit& u) { return u.abilities.at(u.abilityIndex("thorn_lash")); };
    CHECK_EQ(lash(flow)->cooldown, 0);
    CHECK_EQ(lash(flow)->effects.front().rounds, 1);
    CHECK_EQ(lash(flow)->effects.back().mods.speed, -1);
    CHECK_EQ(lash(reach)->range, 5);
    CHECK_EQ(lash(reach)->effects.size(), size_t(1));
    CHECK_EQ(book.find("thorn_lash")->cooldown, 2);
    CHECK_EQ(flow.abilities.at(flow.abilityIndex("blight"))->effects.front().damage, 12);
    auto copy = flow;
    flow = CombatUnit{};
    CHECK_EQ(lash(copy)->range, 4);
    choices.push_back("train_paean_1");
    choices.push_back("train_blood_scent_1");
    CombatUnit veteran;
    REQUIRE(!buildScUnit(*cls, 12, choices, true, book, veteran));
    CHECK_EQ(veteran.abilities.size(), copy.abilities.size());
    CHECK_EQ(veteran.abilities.at(veteran.abilityIndex("paean"))->effects.front().mods.damagePct, 35);
}

SUITE("Rescue shares Drag Out's use and never hits or dazes a friendly brawler") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    const auto* cls = rm.scClass("cruth_defender");
    REQUIRE(cls);
    CombatArmy a, b;
    a.isPlayer = true;
    b.isPlayer = false;
    CombatUnit caster;
    REQUIRE(!buildScUnit(*cls, 2, {"bramble_ring"}, true, rm.abilities(), caster));
    caster.speedBonus = 20;
    a.stacks.push_back(caster);
    a.stacks.push_back(CombatUnit::make(rm.unit("giant_mauler"), 2, true));
    b.stacks.push_back(CombatUnit::make(rm.unit("giant_guard"), 2, false));
    CombatEngine fight(a, b, 0, 7, CombatLayout::field(), &rm.abilities());
    fight.teleportUnit(true, 0, CombatMap::toHex(1, 2));
    fight.teleportUnit(true, 1, CombatMap::toHex(5, 2));
    fight.teleportUnit(false, 0, CombatMap::toHex(6, 2));
    const auto& ally = fight.playerArmy().stacks[1];
    const int hp = ally.totalHp();
    REQUIRE(fight.useAbility("drag_out_ally", ally.pos));
    CHECK_EQ(ally.totalHp(), hp);
    CHECK(!ally.hasCondition(kDazed));
    CHECK_EQ(ally.pos.distanceTo(fight.playerArmy().stacks[0].pos), 1);
    const auto& actor = fight.playerArmy().stacks[0];
    CHECK(actor.spent.at(actor.abilityIndex("drag_out")));
    CHECK(actor.spent.at(actor.abilityIndex("drag_out_ally")));
    for (const auto& event : fight.drainEvents()) CHECK(!event.isOpportunity);
}

SUITE("Mage blasts share their landing odds with previews and need a screen") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    for (const auto& [id, accuracy] : std::map<std::string, int>{
            {"wind_djinn", 50}, {"vein_caller", 40}, {"storm_caller", 65}, {"kharim", 75}, {"pharaoh_lich", 100}}) {
        CombatArmy a, b;
        a.isPlayer = true;
        b.isPlayer = false;
        a.stacks.push_back(CombatUnit::make(rm.unit(id), 1, true));
        b.stacks.push_back(CombatUnit::make(rm.unit("giant_guard"), 5, false));
        CombatEngine fight(a, b, 0, 7, CombatLayout::field(), &rm.abilities());
        REQUIRE(fight.currentTurn().isPlayer);
        const auto& mage = fight.activeUnit();
        const auto aim = CombatMap::toHex(5, 2);
        fight.teleportUnit(true, 0, CombatMap::toHex(1, 2));
        const auto* blast = rm.abilities().find(mage.type->abilities.front());
        REQUIRE(blast && blast->has(AbilityEffect::Type::Scatter));
        REQUIRE(fight.canUseAbility(blast->id, aim));
        const auto pattern = fight.scatter(blast->effects.front(), aim);
        CHECK_EQ(pattern.landings.front().weight * 100, accuracy * pattern.faces);
        int sum = 0;
        for (const auto& landing : pattern.landings) sum += landing.weight;
        CHECK_EQ(sum, pattern.faces);
        fight.teleportUnit(false, 0, mage.pos.neighbor(0));
        CHECK(!fight.canUseAbility(blast->id, aim));
    }
}

SUITE("Black Sun damages both sides at turn start, including its caster, and expires") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    CombatArmy a, b;
    a.isPlayer = true;
    b.isPlayer = false;
    a.stacks.push_back(CombatUnit::make(rm.unit("pharaoh_lich"), 1, true));
    a.stacks.push_back(CombatUnit::make(rm.unit("giant_guard"), 5, true));
    b.stacks.push_back(CombatUnit::make(rm.unit("giant_guard"), 5, false));
    CombatEngine fight(a, b, 0, 7, CombatLayout::field(), &rm.abilities());
    const auto aim = CombatMap::toHex(5, 2);
    fight.teleportUnit(true, 0, CombatMap::toHex(1, 2));
    fight.teleportUnit(true, 1, aim.neighbor(0));
    fight.teleportUnit(false, 0, aim);
    const int hp = fight.enemyArmy().stacks[0].totalHp();
    REQUIRE(fight.useAbility("black_sun", aim));
    REQUIRE(fight.zones().size() == 1);
    CHECK_EQ(fight.zones()[0].cells.size(), size_t(7));
    for (bool side : {false, true}) {
        CHECK_EQ(fight.hazardAt(side, aim).damage, 25);
        CHECK_EQ(fight.hazardAlong(side, aim.neighbor(0).neighbor(0), {aim.neighbor(0)}).damage, 0);
    }
    fight.teleportUnit(true, 0, aim.neighbor(3));
    const int lich = fight.playerArmy().stacks[0].totalHp();
    CHECK_EQ(fight.playerArmy().stacks[0].type->resistance, 20);
    const int resistedCloud = 20;  // 25 base damage against the Lich's 20% Resistance.
    fight.doDefend();
    fight.doDefend();
    CHECK_EQ(fight.playerArmy().stacks[0].totalHp(), lich - resistedCloud);
    CHECK_EQ(fight.playerArmy().stacks[1].totalHp(), hp - 48 - 25);
    CHECK_EQ(fight.enemyArmy().stacks[0].totalHp(), hp - 95 - 25);
    for (int i = 0; i < 3; ++i) fight.doDefend();
    CHECK(fight.zones().empty());
    CHECK_EQ(fight.playerArmy().stacks[0].totalHp(), lich - resistedCloud);
}

SUITE("Tomb Courts — bind holds a stack for two gas ticks and allies breathe the same gas") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    CombatArmy a, b;
    a.isPlayer = true;
    b.isPlayer = false;
    for (const char* id : {"scorpion_rider", "tomb_mummy", "tomb_mummy"})
        a.stacks.push_back(CombatUnit::make(rm.unit(id), 3, true));
    b.stacks.push_back(CombatUnit::make(rm.unit("giant_guard"), 3, false));
    CombatEngine fight(a, b, 0, 7, CombatLayout::field(), &rm.abilities());
    const auto aim = CombatMap::toHex(5, 2);
    fight.teleportUnit(true, 0, CombatMap::toHex(1, 2));
    fight.teleportUnit(true, 1, CombatMap::toHex(2, 2));
    fight.teleportUnit(true, 2, aim.neighbor(0));
    fight.teleportUnit(false, 0, aim);
    const auto& ally = fight.playerArmy().stacks[2];
    const auto& foe = fight.enemyArmy().stacks[0];
    const int friendHp = ally.totalHp(), foeHp = foe.totalHp();
    REQUIRE(fight.setOpeningOrder({0, 1, 2}, 3));
    REQUIRE(fight.useAbility("venom_gas", aim));
    CHECK_EQ(foe.totalHp(), foeHp);
    CHECK_EQ(ally.totalHp(), friendHp);
    REQUIRE(fight.useAbility("grave_bind", aim));
    CHECK_EQ(ally.totalHp(), friendHp - 8);
    CHECK(ally.hasCondition(kWeakened));
    CHECK(!fight.canUseAbility("grave_bind", aim));
    fight.doDefend();
    REQUIRE(!fight.currentTurn().isPlayer);
    CHECK(foe.hasCondition(kWeakened));
    CHECK(fight.reachableTiles().empty());
    CHECK(fight.canAttack(2));
    CHECK_EQ(foe.totalHp(), foeHp - 8);
    fight.doDefend();
    CHECK(!foe.hasCondition(kImmobilized));
    CHECK(!foe.hasCondition(kWeakened));
    for (int i = 0; i < 3; ++i) fight.doDefend();
    CHECK_EQ(foe.totalHp(), foeHp - 16 - 5);
    CHECK(!fight.reachableTiles().empty());
    fight.doDefend();
    CHECK(fight.zones().empty());
    CHECK(foe.hasCondition(kPoisoned));
    fight.drainEvents();
    for (int tick = 1; tick <= 4; ++tick) {
        for (int i = 0; i < 3; ++i) fight.doDefend();
        REQUIRE(!fight.currentTurn().isPlayer);
        CHECK_EQ(foe.totalHp(), foeHp - 21 - 5 * std::min(tick, 3));
        CHECK(foe.hasCondition(kPoisoned) == (tick < 3));
        int ticks = 0;
        for (const auto& event : fight.drainEvents())
            if (event.type == CombatEvent::Type::PoisonTick && !event.isPlayer) ++ticks;
        CHECK_EQ(ticks, tick <= 3 ? 1 : 0);
        fight.doDefend();
    }
}

SUITE("Venom — walking out avoids fresh gas but lethal poison ends combat before orders") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    CombatArmy a, b;
    a.isPlayer = true;
    b.isPlayer = false;
    a.stacks.push_back(CombatUnit::make(rm.unit("scorpion_rider"), 2, true));
    b.stacks.push_back(CombatUnit::make(rm.unit("desert_archer"), 1, false));
    CombatEngine fight(a, b, 0, 7, CombatLayout::field(), &rm.abilities());
    fight.teleportUnit(true, 0, CombatMap::toHex(1, 2));
    fight.teleportUnit(false, 0, CombatMap::toHex(5, 2));
    REQUIRE(fight.useAbility("venom_gas", CombatMap::toHex(5, 2)));
    REQUIRE(fight.enemyArmy().stacks[0].totalHp() == 2);
    const auto safe = CombatMap::toHex(7, 2);
    fight.doMove(safe);
    REQUIRE(fight.enemyArmy().stacks[0].pos == safe);
    REQUIRE(fight.currentTurn().isPlayer);
    fight.doDefend();
    CHECK(fight.isOver());
    CHECK(fight.enemyArmy().stacks[0].isDead());
}

SUITE("Skirmish — ready armies can invest in advanced paths or keep the gold for troops") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    for (const auto& faction : rm.battleFactions()) {
        bool veteran = false, regulars = false;
        for (uint32_t seed = 1; seed <= 60; ++seed) {
            const auto draft = Skirmish::suggest(rm, faction.id, 5000, seed);
            REQUIRE(draft.check.ok);
            regulars |= draft.army.specials() == 0;
            for (const auto& piece : draft.army.pieces)
                if (piece.special() && piece.level >= 4 && !piece.branches.empty()) veteran = true;
        }
        CHECK(veteran);
        CHECK(regulars);
    }
    const auto* keeper = rm.scClass("giantkin_keeper");
    REQUIRE(keeper);
    CHECK_EQ(keeper->unit.cost[Resource::Gold], 1500);
    CHECK_EQ(Skirmish::characterCost(*keeper, 1), 1000);
    CHECK_EQ(Skirmish::characterCost(*keeper, 10), 1900);
}
