// test_versus.cpp — a skirmish on the adventure map: the map's sides, the turn
// order, side against side, elimination and the winner. Uses the real data/
// registry and tests/fixtures/versus_map.json (two mirrored ends); numbers come
// from the data, battles from the session's seeded dice (autoBattle).
#include "test_runner.h"
#include "adventure/AdventureSession.h"
#include <algorithm>
#include <filesystem>
#include <iostream>

namespace {

using Json = Scenario::Json;
using Stack = AdventureSession::Stack;

const char* kMap = "tests/fixtures/versus_map.json";
const uint32_t kSeed = 7;

AdventureSession skirmish() {
    AdventureSession s;
    auto err = s.startSkirmish(kMap, "data", "", kSeed);
    if (err) std::cerr << "  " << *err << "\n";
    CHECK(!err);
    return s;
}

// A town of the side's own (the first in map order), and the cell of the first mine.
HexCoord townOf(const AdventureSession& s, int side) {
    for (const auto& obj : s.map().objects())
        if (obj.type == ObjType::Town && s.owner(obj.pos) == s.side(side).faction) return obj.pos;
    return {99, 99};
}

int count(const std::vector<Stack>& army) {
    int n = 0;
    for (const auto& st : army) n += st.count;
    return n;
}

bool sameArmy(const std::vector<Stack>& a, const std::vector<Stack>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].id != b[i].id || a[i].count != b[i].count) return false;
    return true;
}

std::vector<Stack> times(std::vector<Stack> army, int factor) {
    for (auto& st : army) st.count *= factor;
    return army;
}

// The active side buys every recruit on offer in its town (its hero stands
// there), so that no unhired troops are left to defend it. The gold is given.
void buyOut(AdventureSession& s, const HexCoord& town) {
    ResourcePool plenty;
    for (auto& n : plenty.amounts) n = 1000000;
    s.give(plenty);
    const auto pool = s.town(town)->recruitPool;
    for (const auto& [id, n] : pool)
        if (n > 0) CHECK(!s.recruit(town, id, n));
    bool empty = true;
    for (const auto& [id, n] : s.town(town)->recruitPool) empty &= n == 0;
    CHECK(empty);
}

// What a town has on offer, by id (none of zero).
std::vector<Stack> poolOf(const AdventureSession& s, const HexCoord& town) {
    std::vector<Stack> out;
    for (const auto& [id, n] : s.town(town)->recruitPool)
        if (n > 0) out.push_back({id, n});
    std::sort(out.begin(), out.end(), [](const Stack& a, const Stack& b) { return a.id < b.id; });
    return out;
}

std::vector<Stack> defendersAt(const AdventureSession& s, const HexCoord& c) {
    std::vector<Stack> out;
    if (const auto* enc = s.encounterAt(c))
        for (const auto& st : Json::parse(enc->guardsJson)) out.push_back({st.at("id"), st.at("count")});
    return out;
}

// Fights the pending battle with the session's own dice, as the battle screen
// would: the attacker's survivors through setArmy(), the defenders' through
// resolveEncounter().
struct Fought { bool fought = false, won = false; std::vector<Stack> attacker, defender; };
Fought fight(AdventureSession& s) {
    Fought out;
    if (!s.pendingEncounter()) return out;
    auto result = s.autoBattle(s.army(), defendersAt(s, *s.pendingEncounter()));
    out = {true, result.attackerWon, result.attacker, result.defender};
    s.setArmy(result.attacker);
    s.resolveEncounter(result.attackerWon, result.defender);
    return out;
}

// A save with its unordered lists (hash-set order) sorted, to compare two saves.
Json normalized(Json save) {
    for (const char* key : {"explored", "control", "towns", "encounters", "encounter_armies", "finds", "ruled_out",
                            "garrisons", "pickups", "site_weeks", "visited_once", "opened", "items"})
        if (save.contains(key)) std::sort(save[key].begin(), save[key].end());
    if (save.contains("sides"))
        for (auto& side : save["sides"]) side = normalized(side);
    return save;
}

// A companion the data gives a wage ("" = none has one).
std::string paidCompanion() {
    ResourceManager rm;
    if (rm.load("data")) return "";
    for (const UnitType* u : rm.unitsByTier()) {
        if (u->faction != "companion") continue;
        AdventureSession probe;
        if (probe.startSkirmish(kMap, "data", "", kSeed)) return "";
        probe.joinSpecial(u->id);
        if (probe.upkeepPerDay() > 0) return u->id;
    }
    return "";
}

// Three sides on a radius-6 field: the first and the last hold a town, the
// middle one has only its hero.
WorldMap threeSides() {
    WorldMap map;
    map.clear(6);
    map.placeObject({{-5, 0}, ObjType::Town, "West Hold", 1});
    map.placeObject({{5, 0},  ObjType::Town, "East Hold", 4});
    map.setSkirmishSides({{{-5, 0}, Side::DEFAULT_ROSTER}, {{0, 0}, Side::DEFAULT_ROSTER}, {{5, 0}, Side::DEFAULT_ROSTER}});
    return map;
}

// Two holds on a radius-6 field; the first side's hero starts three hexes from
// East Hold, the second side's hero far off in the fog unless `homeEast`. A
// neutral town of the Cruths stands at (0, 3). Written to a file: it is saved.
const HexCoord kEastHold{5, 0}, kNeutral{0, 3};
std::string atTheGates(bool homeEast = false) {
    WorldMap map;
    map.clear(6);
    map.placeObject({{-5, 0}, ObjType::Town, "West Hold", 1, ""});
    map.placeObject({kEastHold, ObjType::Town, "East Hold", 3, ""});
    map.placeObject({kNeutral, ObjType::Town, "Ford Town", 0, "cruths"});
    map.setSkirmishSides({{{2, 0}, "cruths"}, {homeEast ? kEastHold : HexCoord{0, -6}, "symmachy"}});
    const auto path = std::filesystem::temp_directory_path() / (homeEast ? "raids_versus_gates_home.json" : "raids_versus_gates.json");
    CHECK(!map.saveJson(path.string()));
    return path.string();
}

AdventureSession gates(bool homeEast = false) {
    AdventureSession s;
    auto err = s.startSkirmish(atTheGates(homeEast), "data", "", kSeed);
    if (err) std::cerr << "  " << *err << "\n";
    CHECK(!err);
    return s;
}

std::vector<Stack> byId(std::vector<Stack> army) {
    army.erase(std::remove_if(army.begin(), army.end(), [](const Stack& st) { return st.count <= 0; }), army.end());
    std::sort(army.begin(), army.end(), [](const Stack& a, const Stack& b) { return a.id < b.id; });
    return army;
}

// East Hold on day 7 (the first side to move) with two weeks of recruits unbought
// in four dwellings, tiers 1 to 4, and its hero away: the pool alone defends it,
// as options.poolCap allows. The second side builds the armoury and the riding
// ground on days 1 and 2 (each a week's recruits), then the week turns.
AdventureSession grownGates(AdventureSession::PoolCap cap) {
    AdventureSession s;
    AdventureSession::SkirmishOptions options;
    options.poolCap = cap;
    auto err = s.startSkirmish(atTheGates(true), "data", "", kSeed, options);
    if (err) std::cerr << "  " << *err << "\n";
    CHECK(!err);
    if (!s.started()) return s;
    ResourcePool plenty;
    for (auto& n : plenty.amounts) n = 1000000;
    for (const char* dwelling : {"sym_armoury", "sym_riding_ground"}) {
        CHECK(s.endTurn().error.empty());               // the second side's turn
        s.give(plenty);
        const auto why = s.build(kEastHold, dwelling);
        if (why) std::cerr << "  " << *why << "\n";
        CHECK(!why);
        CHECK(s.endTurn().newDay);
    }
    CHECK(s.endTurn().error.empty());
    s.travel({kEastHold.q, kEastHold.r - 4});          // the hero rides off
    CHECK(s.endTurn().newDay);
    while (s.dayOfWeek() != 7 && s.day() < 8) {
        CHECK(s.endTurn().error.empty());
        CHECK(s.endTurn().newDay);
    }
    CHECK_EQ(s.dayOfWeek(), 7);
    CHECK_EQ(s.activeSide(), 0);
    return s;
}

// What of East Hold's pool defends under each cap, from the data: at most a
// week's growth per dwelling (no fort: no growth bonus), tiers 1-3 only for WeekT3.
std::vector<Stack> cappedPool(const AdventureSession& s, AdventureSession::PoolCap cap) {
    using PoolCap = AdventureSession::PoolCap;
    std::vector<Stack> out;
    if (cap == PoolCap::Off) return out;
    for (const auto& st : poolOf(s, kEastHold)) {
        const UnitType* u = s.resources().unit(st.id);
        if (cap == PoolCap::None) { out.push_back(st); continue; }
        if (cap == PoolCap::WeekT3 && u->tier > 3) continue;
        out.push_back({st.id, std::min(st.count, u->weeklyGrowth)});
    }
    return out;
}

int buildingsAttack(const AdventureSession& s, const HexCoord& town) {   // the best attack bonus of its buildings (data)
    int best = 0;
    for (const auto& id : s.town(town)->buildings)
        if (const BuildingDef* b = s.resources().building(id)) best = std::max(best, b->attackBonus);
    return best;
}

} // namespace

SUITE("Versus — a town's unhired troops defend it: no walk-in, they fight alone with the buildings' bonus, and hold") {
    auto s = gates();
    if (!s.started()) return;
    const auto offered = poolOf(s, kEastHold);
    CHECK(!offered.empty());                          // a week's recruits from the start
    CHECK(s.garrison(kEastHold) == nullptr);
    CHECK(s.side(1).hero.pos != kEastHold);           // nobody stands in the town
    CHECK(!s.isVisible(s.side(1).hero.pos));
    CHECK(s.isEncounter(kEastHold));
    CHECK(s.encounterXp(kEastHold) > 0);
    CHECK(sameArmy(defendersAt(s, kEastHold), offered));
    s.setArmy({{s.army().front().id, 1}});            // a lone soldier rides at the gates
    s.travel(kEastHold);
    CHECK(s.pendingEncounter() == std::optional<HexCoord>(kEastHold));
    CHECK(s.heroPos() != kEastHold);                  // stopped outside: no walk-in
    CHECK_EQ(s.owner(kEastHold), s.side(1).faction);
    CHECK_EQ(s.pendingDefender(), 1);
    const auto battle = s.pendingBattle();
    REQUIRE(battle.has_value());
    CHECK_EQ(battle->defender.side, 1);
    CHECK(!battle->defender.hero);                    // no commander: no companions, the buildings' bonus only
    CHECK(battle->defender.companions.empty());
    CHECK(sameArmy(battle->defender.army, offered));
    CHECK(battle->defender.heldBack.empty());
    CHECK_EQ(battle->defender.bonus.attack, buildingsAttack(s, kEastHold));
    CHECK_EQ(battle->defender.bonus.defense, 0);
    CHECK_EQ(battle->defender.bonus.speed, 0);

    const int xp = s.side(1).heroProgress.xp;
    const auto outcome = s.autoResolve();
    REQUIRE(outcome.has_value());
    CHECK(!outcome->attackerWon);
    CHECK(s.side(0).heroBeaten);
    CHECK_EQ(s.owner(kEastHold), s.side(1).faction);
    CHECK(sameArmy(poolOf(s, kEastHold), byId(outcome->defender)));   // the survivors are on offer again
    CHECK(count(poolOf(s, kEastHold)) <= count(offered));
    CHECK(s.garrison(kEastHold) == nullptr);                           // and not turned into a garrison
    CHECK_EQ(s.side(1).heroProgress.xp, xp);                           // no commander there to learn
    CHECK_EQ(s.lastSpoils().defenderXp, 0);
}

SUITE("Versus — recruits that hold keep their survivors, also after a save; recruits that fall leave the captor none until the week turns") {
    auto s = gates();
    if (!s.started()) return;
    const auto offered = poolOf(s, kEastHold);
    s.setArmy(times(s.army(), 10));
    s.travel(kEastHold);
    CHECK(s.pendingEncounter() == std::optional<HexCoord>(kEastHold));

    // Saved in the middle of the battle: the recruits are still the defenders once loaded.
    const Json saved = s.saveState();
    CHECK(saved.contains("pending"));
    AdventureSession back;
    auto err = back.loadState(saved);
    if (err) std::cerr << "  " << *err << "\n";
    CHECK(!err);
    CHECK(back.pendingEncounter() == std::optional<HexCoord>(kEastHold));
    CHECK_EQ(back.pendingDefender(), 1);
    const auto again = back.pendingBattle();
    REQUIRE(again.has_value());
    CHECK(sameArmy(again->defender.army, offered));
    CHECK(!again->defender.hero);

    // In the loaded game they hold at half strength: those are on offer again, the rest are gone.
    std::vector<Stack> half;
    for (const auto& st : offered) half.push_back({st.id, st.count / 2});
    back.resolveBattle({false, {}, half, {}, {}});
    CHECK(sameArmy(poolOf(back, kEastHold), byId(half)));
    CHECK(count(poolOf(back, kEastHold)) < count(offered));
    CHECK_EQ(back.owner(kEastHold), back.side(1).faction);
    CHECK(back.side(0).heroBeaten);
    CHECK(normalized(back.saveState())["towns"] != normalized(saved)["towns"]);   // the losses are in the next save

    // In the first they fall: the town is taken, and nobody is left on offer.
    s.resolveBattle({true, s.army(), {}, {}, {}});
    CHECK(s.heroPos() == kEastHold);
    CHECK_EQ(s.owner(kEastHold), s.side(0).faction);
    CHECK(poolOf(s, kEastHold).empty());
    CHECK(s.garrison(kEastHold) == nullptr);
    CHECK(s.lastSpoils().xp > 0);
    CHECK_EQ(s.townRoster(kEastHold), s.side(1).roster);   // the town keeps its roster
    while (s.dayOfWeek() != 7) {                           // empty until the weekly growth
        CHECK(poolOf(s, kEastHold).empty());
        CHECK(s.endTurn().error.empty());
        if (s.day() > 8) break;
    }
    CHECK_EQ(s.dayOfWeek(), 7);
    CHECK(!poolOf(s, kEastHold).empty());
    CHECK(s.viewedBy(1, [&] { return s.isEncounter(kEastHold); }));   // and now it defends its new holder
}

SUITE("Versus — the hero, the garrison and the recruits fight together; recruits take the battle's room last") {
    // The hero away: a garrison and the recruits stand together, and share the survivors as they stood.
    {
        auto s = gates(true);
        if (!s.started()) return;
        CHECK(s.endTurn().error.empty());
        CHECK(s.heroPos() == kEastHold);
        const std::string guard = "armoured_warrior";
        CHECK(s.resources().unit(guard) != nullptr);
        auto army = s.army();
        army.push_back({guard, 6});
        s.setArmy(army);
        CHECK(!s.transfer(kEastHold, guard, 6, true));
        s.travel({kEastHold.q, kEastHold.r - 4});          // the hero rides off
        CHECK(s.endTurn().newDay);
        const auto offered = poolOf(s, kEastHold);
        CHECK(!offered.empty());
        CHECK(s.isEncounter(kEastHold));
        s.setArmy(times(s.army(), 10));
        s.travel(kEastHold);
        const auto battle = s.pendingBattle();
        REQUIRE(battle.has_value());
        CHECK(!battle->defender.hero);
        auto both = offered;
        both.push_back({guard, 6});
        CHECK(sameArmy(battle->defender.army, byId(both)));
        std::vector<Stack> half;
        for (const auto& st : battle->defender.army) half.push_back({st.id, st.count / 2});
        s.resolveBattle({false, {}, half, {}, {}});
        REQUIRE(s.garrison(kEastHold) != nullptr);
        CHECK(sameArmy(*s.garrison(kEastHold), {{guard, 3}}));   // each its own share back
        std::vector<Stack> offeredHalf;
        for (const auto& st : offered) offeredHalf.push_back({st.id, st.count / 2});
        CHECK(sameArmy(poolOf(s, kEastHold), byId(offeredHalf)));
    }
    // Seven weak stacks of the hero and garrison take the whole room; the stronger recruits wait, and stand if it holds.
    for (const bool defenderWins : {true, false}) {
        auto s = gates(true);
        if (!s.started()) return;
        CHECK(s.endTurn().error.empty());
        std::vector<Stack> hero, walls;
        for (const UnitType* u : s.resources().unitsByTier()) {
            if (u->faction == "cruths" && hero.size() < 5) hero.push_back({u->id, 1});
            if (u->faction == "symmachy" && walls.size() < 2 && !s.town(kEastHold)->recruitPool.count(u->id)) walls.push_back({u->id, 1});
        }
        CHECK_EQ((int)hero.size(), 5);
        CHECK_EQ((int)walls.size(), 2);
        auto first = walls;
        first.push_back(hero.front());
        s.setArmy(first);
        for (const auto& st : walls) CHECK(!s.transfer(kEastHold, st.id, st.count, true));
        s.setArmy(hero);                                   // the hero stays in the town
        CHECK(s.endTurn().newDay);
        const auto offered = poolOf(s, kEastHold);
        CHECK(!offered.empty());
        for (const auto& st : offered) CHECK(s.power({st}) > s.power({hero.front()}));   // stronger than a lone soldier
        s.setArmy(times(s.army(), 10));
        s.travel(kEastHold);
        const auto battle = s.pendingBattle();
        REQUIRE(battle.has_value());
        CHECK(battle->defender.hero);
        const int room = ArmyRule::stackRoom(0);
        CHECK_EQ(room, 7);
        CHECK_EQ((int)battle->defender.army.size(), room);
        auto standing = hero;
        standing.insert(standing.end(), walls.begin(), walls.end());
        CHECK(sameArmy(byId(battle->defender.army), byId(standing)));   // the hero's and the garrison's first
        CHECK(sameArmy(byId(battle->defender.heldBack), offered));      // the recruits wait
        if (defenderWins) {
            s.resolveBattle({false, {}, battle->defender.army, {}, {}});
            CHECK(sameArmy(poolOf(s, kEastHold), offered));             // untouched
            CHECK_EQ(s.owner(kEastHold), s.side(1).faction);
        } else {
            s.resolveBattle({true, s.army(), {}, {}, {}});
            CHECK(poolOf(s, kEastHold).empty());                        // held back or not, they fell with the town
            CHECK(s.side(1).heroBeaten);
            CHECK_EQ(s.owner(kEastHold), s.side(0).faction);
        }
    }
}

SUITE("Versus — recruits defend only a side's own sites: a neutral town and a story map's towns are walked into") {
    auto s = gates();
    if (!s.started()) return;
    CHECK(!poolOf(s, kNeutral).empty());              // the map gives it a roster: it grows recruits
    CHECK(!s.isEncounter(kNeutral));
    s.travel(kNeutral);
    CHECK(s.heroPos() == kNeutral);
    CHECK(!s.pendingEncounter().has_value());
    CHECK_EQ(s.owner(kNeutral), s.side(0).faction);
    CHECK(!poolOf(s, kNeutral).empty());              // its recruits are the captor's to hire

    AdventureSession story;                           // the same map played as a story: no sides, no such guard
    WorldMap map;
    CHECK(!map.loadJson(atTheGates()));
    map.placeObject({{-2, 0}, ObjType::Town, "Near Hold", 3, "symmachy"});
    CHECK(!story.start(std::move(map), "data"));
    if (!story.started()) return;
    const HexCoord near{-2, 0};
    CHECK(!poolOf(story, near).empty());
    CHECK(!story.isEncounter(near));
    story.travel(near);
    CHECK(story.heroPos() == near);
    CHECK(!story.pendingEncounter().has_value());
    CHECK_EQ(story.owner(near), (int)Faction::Player);
}

SUITE("Versus — pool cap none (the default): the whole unhired pool defends, two weeks of it") {
    using PoolCap = AdventureSession::PoolCap;
    CHECK(AdventureSession::SkirmishOptions{}.poolCap == PoolCap::None);
    auto s = grownGates(PoolCap::None);
    if (!s.started()) return;
    CHECK(s.poolCap() == PoolCap::None);
    const auto pool = poolOf(s, kEastHold);
    CHECK_EQ((int)pool.size(), 4);                                   // four dwellings, tiers 1-4
    CHECK_EQ(count(pool), 2 * count(cappedPool(s, PoolCap::Week)));  // two weeks unbought
    CHECK(sameArmy(defendersAt(s, kEastHold), pool));
    CHECK(sameArmy(s.defenceAt(kEastHold).army, pool));              // as the computer judges it
    CHECK(!s.saveState().contains("pool_cap"));                     // a default save as before
}

SUITE("Versus — pool cap week: a week's growth per dwelling defends, the rest stays on offer; losses and a fall as before") {
    using PoolCap = AdventureSession::PoolCap;
    auto s = grownGates(PoolCap::Week);
    if (!s.started()) return;
    const auto pool = poolOf(s, kEastHold);
    const auto week = cappedPool(s, PoolCap::Week);
    CHECK_EQ((int)week.size(), 4);
    CHECK_EQ(2 * count(week), count(pool));                          // half of the two weeks
    CHECK(sameArmy(defendersAt(s, kEastHold), week));
    CHECK(sameArmy(s.defenceAt(kEastHold).army, week));              // the computer sees the same cap
    CHECK(s.isEncounter(kEastHold));
    s.setArmy(times(s.army(), 10));
    s.travel(kEastHold);
    REQUIRE(s.pendingEncounter() == std::optional<HexCoord>(kEastHold));
    const auto battle = s.pendingBattle();
    REQUIRE(battle.has_value());
    CHECK(sameArmy(battle->defender.army, week));

    // Saved with the battle pending: the cap comes back, and so do the capped defenders.
    const Json saved = s.saveState();
    CHECK_EQ(saved.value("pool_cap", std::string{}), std::string("week"));
    AdventureSession back;
    auto err = back.loadState(saved);
    if (err) std::cerr << "  " << *err << "\n";
    CHECK(!err);
    CHECK(back.poolCap() == PoolCap::Week);
    const auto again = back.pendingBattle();
    REQUIRE(again.has_value());
    CHECK(sameArmy(again->defender.army, week));

    // They hold at half strength: the fallen leave the pool, what stayed out is still on offer.
    std::vector<Stack> half, left;
    for (const auto& st : week) half.push_back({st.id, st.count / 2});
    for (size_t i = 0; i < pool.size(); ++i) left.push_back({pool[i].id, pool[i].count - week[i].count + half[i].count});
    back.resolveBattle({false, {}, half, {}, {}});
    CHECK(sameArmy(poolOf(back, kEastHold), byId(left)));
    CHECK_EQ(back.owner(kEastHold), back.side(1).faction);

    // They fall: the town is taken and its whole pool is gone, as without a cap.
    s.resolveBattle({true, s.army(), {}, {}, {}});
    CHECK_EQ(s.owner(kEastHold), s.side(0).faction);
    CHECK(poolOf(s, kEastHold).empty());
}

SUITE("Versus — pool cap week_t3: a week's growth of tiers 1-3 defends; tier 4 and up does not") {
    using PoolCap = AdventureSession::PoolCap;
    auto s = grownGates(PoolCap::WeekT3);
    if (!s.started()) return;
    const auto pool = poolOf(s, kEastHold);
    const auto t3 = cappedPool(s, PoolCap::WeekT3);
    CHECK_EQ((int)t3.size(), 3);                                     // the riding ground's tier 4 stays home
    for (const auto& st : t3) CHECK(s.resources().unit(st.id)->tier <= 3);
    CHECK(count(t3) < count(cappedPool(s, PoolCap::Week)));
    CHECK(sameArmy(defendersAt(s, kEastHold), t3));
    CHECK(sameArmy(s.defenceAt(kEastHold).army, t3));
    CHECK(sameArmy(poolOf(s, kEastHold), pool));                     // asking takes nothing from the pool
    AdventureSession back;
    CHECK(!back.loadState(s.saveState()));
    CHECK(back.poolCap() == PoolCap::WeekT3);
}

SUITE("Versus — pool cap off: unhired troops do not defend; the town is walked into") {
    using PoolCap = AdventureSession::PoolCap;
    auto s = grownGates(PoolCap::Off);
    if (!s.started()) return;
    CHECK(!poolOf(s, kEastHold).empty());
    CHECK(!s.isEncounter(kEastHold));
    CHECK(s.defenceAt(kEastHold).army.empty());
    s.travel(kEastHold);
    CHECK(!s.pendingEncounter().has_value());
    CHECK(s.heroPos() == kEastHold);
    CHECK_EQ(s.owner(kEastHold), s.side(0).faction);
}

SUITE("Versus — a skirmish starts the map's sides as equals") {
    WorldMap map;
    CHECK(!map.loadJson(kMap));
    const auto wanted = map.skirmishSides();
    CHECK_EQ((int)wanted.size(), 2);
    auto s = skirmish();
    if (!s.started() || wanted.size() != 2) return;
    CHECK(s.versus());
    CHECK_EQ(s.sideCount(), 2);
    CHECK_EQ(s.activeSide(), 0);
    CHECK_EQ(s.day(), 1);
    for (int i = 0; i < 2; ++i) {
        CHECK(s.side(i).hero.pos == wanted[i].start);
        CHECK_EQ(s.side(i).roster, wanted[i].roster);
        CHECK(sameArmy(s.army(i), s.startingArmy(wanted[i].roster)));   // the same rule for each, from the data
        CHECK(!s.army(i).empty());
        CHECK(s.side(i).specials.empty());                                // no companion rides in
        CHECK(s.side(i).items.empty());
        CHECK_EQ(s.side(i).heroProgress.level, 1);
        CHECK(!s.sideDefeated(i));
        CHECK_EQ(s.townRoster(townOf(s, i)), wanted[i].roster);         // its own town builds its own roster
        CHECK(!s.town(townOf(s, i))->buildings.empty());
        CHECK(s.side(i).explored.count(wanted[i].start) == 1);
        CHECK(s.side(i).explored.count(wanted[1 - i].start) == 0);        // its own end of the map only
    }
    CHECK(s.treasury(0).amounts == s.treasury(1).amounts);
    CHECK_EQ(s.treasury(0)[Resource::Gold], AdventureSession::STARTING_GOLD);
    CHECK(s.side(0).moves == s.side(1).moves);
    CHECK_EQ(s.side(0).roster, std::string(Side::DEFAULT_ROSTER));
    CHECK(s.side(0).roster != s.side(1).roster);
    CHECK(s.side(0).faction != s.side(1).faction);
    // No war-bands, no story, no cap below the game's.
    CHECK(s.rivals().empty());
    CHECK(s.scenario().quests().empty());
    CHECK(s.scenario().drainStory().empty());
    CHECK_EQ(s.levelCap(), AdventureSession::MAX_HERO_LEVEL);
    CHECK(!s.won());
    CHECK(!s.lost());
    CHECK_EQ(s.winner(), -1);
    CHECK_EQ(s.pendingDefender(), -1);

    // Two sides of one roster muster the very same army.
    WorldMap twins;
    CHECK(!twins.loadJson(kMap));
    twins.setSkirmishSides({{wanted[0].start, wanted[0].roster}, {wanted[1].start, wanted[0].roster}});
    AdventureSession t;
    CHECK(!t.startSkirmish(std::move(twins), "data"));
    CHECK(sameArmy(t.army(0), t.army(1)));
}

SUITE("Versus — the same map without the skirmish is a story map; a map without sides is no skirmish") {
    AdventureSession story;
    CHECK(!story.start(kMap, "data"));
    CHECK(!story.versus());
    CHECK_EQ(story.sideCount(), 1);
    CHECK_EQ(story.winner(), -1);

    WorldMap bare;
    bare.clear(4);
    AdventureSession none;
    CHECK(none.startSkirmish(std::move(bare), "data").has_value());
    CHECK(!none.started());

    WorldMap offMap;
    offMap.clear(4);
    offMap.setSkirmishSides({{{0, 0}, Side::DEFAULT_ROSTER}, {{40, 40}, Side::DEFAULT_ROSTER}});
    CHECK(none.startSkirmish(std::move(offMap), "data").has_value());

    WorldMap noRoster;
    noRoster.clear(4);
    noRoster.setSkirmishSides({{{0, 0}, Side::DEFAULT_ROSTER}, {{2, 0}, "no_such_roster"}});
    CHECK(none.startSkirmish(std::move(noRoster), "data").has_value());

    // The map's sides survive its own save and load.
    WorldMap map;
    CHECK(!map.loadJson(kMap));
    const std::string copy = (std::filesystem::temp_directory_path() / "raids_test_versus_copy.json").string();
    CHECK(!map.saveJson(copy));
    WorldMap again;
    CHECK(!again.loadJson(copy));
    CHECK_EQ(again.skirmishSides().size(), map.skirmishSides().size());
    CHECK(again.skirmishSides().back().start == map.skirmishSides().back().start);
    CHECK_EQ(again.skirmishSides().back().roster, map.skirmishSides().back().roster);
    CHECK_EQ(again.clone().skirmishSides().size(), map.skirmishSides().size());
}

SUITE("Versus — a turn passes to the next side; the day turns after the last, once") {
    auto s = skirmish();
    if (!s.started()) return;
    const std::string companion = paidCompanion();
    CHECK(!companion.empty());
    s.joinSpecial(companion);                         // the first side has a wage to pay
    const int wage = s.upkeepPerDay();
    CHECK(wage > 0);
    const ResourcePool westIncome = s.dailyIncome();
    CHECK(westIncome[Resource::Gold] > 0);
    const auto west0 = s.treasury(0).amounts, east0 = s.treasury(1).amounts;

    auto army = s.army();
    army.front().bitten = true;                       // and a bitten stack, at home
    s.setArmy(army);
    const HexCoord home = s.heroPos();
    CHECK_EQ((int)s.travel({home.q + 2, home.r}).size(), 2);
    CHECK_EQ((int)s.travel(home).size(), 2);
    const float spent = s.movesMax() - s.moves();
    CHECK(spent > 0);

    CHECK(!s.setActiveSide(1));                       // the turn order decides, not the caller
    auto first = s.endTurn();
    CHECK(first.error.empty());
    CHECK(!first.newDay);
    CHECK_EQ(s.activeSide(), 1);
    CHECK_EQ(s.day(), 1);                             // the day has not turned
    CHECK(s.treasury(0).amounts == west0);            // and nobody was paid
    CHECK(s.treasury(1).amounts == east0);
    CHECK(s.side(0).moves == s.side(0).movesMax - spent);
    CHECK(s.side(0).bitten.size() == 1);

    const ResourcePool eastIncome = s.dailyIncome();  // the second side's, while it is active
    CHECK(eastIncome[Resource::Gold] > 0);
    CHECK_EQ((int)s.travel({s.heroPos().q - 1, s.heroPos().r}).size(), 1);
    auto second = s.endTurn();
    CHECK(second.error.empty());
    CHECK(second.newDay);
    CHECK_EQ(s.activeSide(), 0);
    CHECK_EQ(s.day(), 2);
    for (int i = 0; i < RESOURCE_COUNT; ++i) {        // each side: one day's income, one day's wages
        const int wages = i == (int)Resource::Gold ? wage : 0;
        CHECK_EQ(s.treasury(0).amounts[i] - west0[i], westIncome.amounts[i] - wages);
        CHECK_EQ(s.treasury(1).amounts[i] - east0[i], eastIncome.amounts[i]);
    }
    CHECK(s.side(0).moves == s.side(0).movesMax);     // both ride again
    CHECK(s.side(1).moves == s.side(1).movesMax);
    CHECK(s.side(0).bitten.empty());                  // tended at home that night
    CHECK(!s.tendedIn().empty());
    CHECK(s.side(1).tendedIn.empty());

    // A second day pays once more, not twice.
    const auto west1 = s.treasury(0).amounts, east1 = s.treasury(1).amounts;
    CHECK(s.endTurn().error.empty());
    CHECK(s.treasury(0).amounts == west1);
    CHECK(s.endDay().empty());                        // endDay() is the turn's end here: day 3 has no news
    CHECK_EQ(s.day(), 3);
    CHECK_EQ(s.activeSide(), 0);
    CHECK_EQ(s.treasury(0)[Resource::Gold] - west1[(int)Resource::Gold], westIncome[Resource::Gold] - wage);
    CHECK_EQ(s.treasury(1)[Resource::Gold] - east1[(int)Resource::Gold], eastIncome[Resource::Gold]);
}

SUITE("Versus — weekly growth comes once, when the last side ends the sixth day") {
    auto s = skirmish();
    if (!s.started()) return;
    const HexCoord west = townOf(s, 0), east = townOf(s, 1);
    const auto westPool = s.town(west)->recruitPool, eastPool = s.town(east)->recruitPool;
    CHECK(!westPool.empty());
    while (s.day() < 6) CHECK(s.endTurn().error.empty());
    CHECK_EQ(s.activeSide(), 0);
    CHECK(s.endTurn().error.empty());                 // the first side ends day 6: nothing grows yet
    CHECK(s.town(west)->recruitPool == westPool);
    CHECK(s.endTurn().newDay);
    CHECK_EQ(s.dayOfWeek(), 7);
    auto grown = [&](const HexCoord& town, const std::string& id) {   // AdventureSession::growTown's sum
        return static_cast<int>(s.resources().unit(id)->weeklyGrowth * (1.0 + s.growthBonus(town)) + 0.5);
    };
    for (const auto& [id, n] : westPool) CHECK_EQ(s.town(west)->recruitPool.at(id), n + grown(west, id));
    for (const auto& [id, n] : eastPool) CHECK_EQ(s.town(east)->recruitPool.at(id), n + grown(east, id));
}

SUITE("Versus — no turn ends while a battle is pending") {
    auto s = skirmish();
    if (!s.started()) return;
    const HexCoord enemy = s.side(1).hero.pos;
    s.travel(enemy);                                  // a day's ride: the fight is on at the gates
    CHECK(s.pendingEncounter().has_value());
    CHECK(s.pendingEncounter() == std::optional<HexCoord>(enemy));
    CHECK_EQ(s.pendingDefender(), 1);
    auto refused = s.endTurn();
    CHECK(!refused.error.empty());
    CHECK(!refused.newDay);
    CHECK_EQ(s.activeSide(), 0);
    CHECK_EQ(s.day(), 1);
    CHECK(s.pendingEncounter().has_value());
    CHECK(!s.endDay().empty());                       // endDay() says why, and changes nothing
    CHECK_EQ(s.activeSide(), 0);
    s.cancelEncounter();
    CHECK_EQ(s.pendingDefender(), -1);
    CHECK(s.endTurn().error.empty());
    CHECK_EQ(s.activeSide(), 1);
}

SUITE("Versus — hero against hero: losses stand on both sides, the beaten hero comes back alone") {
    auto s = skirmish();
    if (!s.started()) return;
    CHECK(s.endTurn().error.empty());
    const HexCoord eastTown = s.heroPos();
    const HexCoord field{eastTown.q - 3, eastTown.r};
    CHECK_EQ((int)s.travel(field).size(), 3);         // the second side rides out of its town
    const auto eastArmy = s.army();
    CHECK(s.endTurn().newDay);

    // The first side attacks with the same muster: a fair fight, somebody falls.
    const auto westArmy = s.army();
    const int xpBefore = s.heroProgress().xp;
    s.travel(field);
    CHECK(s.pendingEncounter() == std::optional<HexCoord>(field));
    CHECK_EQ(s.pendingDefender(), 1);
    CHECK(sameArmy(defendersAt(s, field), [&] {      // the defenders are that hero's army (by unit id, as combined)
        auto sorted = eastArmy;
        std::sort(sorted.begin(), sorted.end(), [](const Stack& a, const Stack& b) { return a.id < b.id; });
        return sorted;
    }()));
    CHECK(s.encounterXp(field) > 0);
    const auto fought = fight(s);
    CHECK(fought.fought);
    CHECK(!s.pendingEncounter().has_value());
    const int winnerSide = fought.won ? 0 : 1, loserSide = 1 - winnerSide;
    CHECK(s.side(loserSide).heroBeaten);
    CHECK(s.army(loserSide).empty());
    CHECK(!s.side(winnerSide).heroBeaten);
    CHECK(sameArmy(s.army(winnerSide), fought.won ? fought.attacker : fought.defender));
    CHECK(count(s.army(winnerSide)) < count(fought.won ? westArmy : eastArmy));   // the victor bled too
    CHECK(!s.army(winnerSide).empty());
    CHECK(!s.sideDefeated(0));                        // both still hold a town
    CHECK(!s.sideDefeated(1));
    CHECK_EQ(s.winner(), -1);
    if (fought.won) {
        CHECK(s.heroPos() == field);                  // the victor takes the ground
        CHECK(s.heroProgress().xp > xpBefore);
        CHECK(s.lastSpoils().xp > 0);
    } else {
        CHECK(s.side(1).hero.pos == field);
        CHECK(s.travel(eastTown).empty());            // no hero to ride
        CHECK(s.recruit(townOf(s, 0), s.startingArmy(s.side(0).roster).front().id, 1).has_value());
    }
    CHECK(!s.isEncounter(s.side(loserSide).hero.pos) || loserSide == 0);

    // The beaten hero stands in its town again when its side's turn starts.
    while (s.activeSide() != loserSide || s.side(loserSide).heroBeaten) {
        CHECK(s.endTurn().error.empty());
        if (s.day() > 4) break;
    }
    CHECK_EQ(s.activeSide(), loserSide);
    CHECK(!s.side(loserSide).heroBeaten);
    CHECK(s.heroPos() == townOf(s, loserSide));
    CHECK(s.army().empty());                          // with no troops
    CHECK(s.isVisible(s.heroPos()));
}

SUITE("Versus — a stronger attacker beats the hero; a hero with no troops is ridden down and cannot attack") {
    auto s = skirmish();
    if (!s.started()) return;
    CHECK(s.endTurn().error.empty());
    const HexCoord eastTown = s.heroPos();
    const HexCoord field{eastTown.q - 3, eastTown.r};
    s.travel(field);
    CHECK(s.endTurn().newDay);
    s.setArmy(times(s.army(), 10));
    const auto strong = s.army();
    s.travel(field);
    const auto fought = fight(s);
    CHECK(fought.won);
    CHECK(s.side(1).heroBeaten);
    CHECK(s.heroPos() == field);
    CHECK(count(s.army()) <= count(strong));
    CHECK(sameArmy(s.army(), fought.attacker));
    CHECK(s.travel({field.q - 2, field.r}).size() == 2);   // back off, out of the town's reach
    CHECK(s.endTurn().error.empty());

    // The second side's hero is back in its town with nobody: it cannot attack.
    CHECK_EQ(s.activeSide(), 1);
    CHECK(s.heroPos() == eastTown);
    CHECK(s.army().empty());
    const HexCoord foe = s.side(0).hero.pos;
    s.travel(foe);
    CHECK(!s.pendingEncounter().has_value());
    CHECK(s.heroPos() != foe);
    CHECK(!s.side(0).heroBeaten);
    CHECK(s.travel(eastTown).size() > 0);             // home again
    CHECK(s.heroPos() == eastTown);
    CHECK(s.endTurn().newDay);

    // The first side storms the town: the lone hero adds nothing, the town's
    // unhired troops fight alone; the victory beats the hero and takes the town.
    const auto offered = poolOf(s, eastTown);
    CHECK(!offered.empty());
    CHECK(s.isEncounter(eastTown));
    s.travel(eastTown);
    CHECK(s.pendingEncounter() == std::optional<HexCoord>(eastTown));
    CHECK_EQ(s.pendingDefender(), 1);
    CHECK(sameArmy(defendersAt(s, eastTown), offered));
    CHECK(fight(s).won);
    CHECK(s.heroPos() == eastTown);
    CHECK_EQ(s.owner(eastTown), s.side(0).faction);
    CHECK(s.side(1).heroBeaten);
    CHECK(s.sideDefeated(1));
    CHECK_EQ(s.winner(), 0);
}

SUITE("Versus — a garrisoned town is a battle; its garrison's losses stand, and a win takes the town") {
    auto s = skirmish();
    if (!s.started()) return;
    CHECK(s.endTurn().error.empty());
    const HexCoord eastTown = s.heroPos();
    buyOut(s, eastTown);                                            // no unhired troops: the garrison alone holds it
    const auto eastArmy = s.army();
    CHECK(eastArmy.size() >= 1);
    const Stack left{eastArmy.front().id, eastArmy.front().count - 1};
    CHECK(left.count > 0);
    CHECK(!s.transfer(eastTown, left.id, left.count, true));       // all but one stay behind the walls
    const HexCoord away{eastTown.q - 1, eastTown.r + 1};
    CHECK_EQ((int)s.travel(away).size(), 1);
    CHECK(s.endTurn().newDay);

    // A lone soldier attacks the walls and loses: the hero is beaten, the garrison keeps its survivors.
    const auto westArmy = s.army();
    s.setArmy({{westArmy.front().id, 1}});
    CHECK(s.isEncounter(eastTown));
    s.travel(eastTown);
    CHECK(s.pendingEncounter() == std::optional<HexCoord>(eastTown));
    CHECK_EQ(s.pendingDefender(), 1);
    CHECK(sameArmy(defendersAt(s, eastTown), {left}));             // the garrison only: its hero is elsewhere
    auto lost = fight(s);
    CHECK(lost.fought && !lost.won);
    CHECK(s.side(0).heroBeaten);
    CHECK_EQ(s.owner(eastTown), s.side(1).faction);
    CHECK(s.garrison(eastTown) != nullptr);
    if (s.garrison(eastTown)) CHECK(sameArmy(*s.garrison(eastTown), lost.defender));
    CHECK(count(lost.defender) <= left.count);
    CHECK(!s.side(1).heroBeaten);
    CHECK_EQ(s.winner(), -1);                                       // the first side still holds its town

    // Back at home with nobody; a new host takes the town the next day.
    CHECK(s.endTurn().error.empty());                               // (the second side waits)
    CHECK(s.endTurn().newDay);
    CHECK_EQ(s.activeSide(), 0);
    CHECK(s.heroPos() == townOf(s, 0));
    s.setArmy(times(westArmy, 10));
    s.travel(eastTown);
    if (!s.pendingEncounter()) {                                    // a day's ride short: finish it tomorrow
        CHECK(s.endTurn().error.empty());
        CHECK(s.endTurn().newDay);
        s.travel(eastTown);
    }
    CHECK(s.pendingEncounter() == std::optional<HexCoord>(eastTown));
    auto won = fight(s);
    CHECK(won.fought && won.won);
    CHECK(s.heroPos() == eastTown);
    CHECK_EQ(s.owner(eastTown), s.side(0).faction);
    CHECK(s.garrison(eastTown) == nullptr);
    CHECK(!s.isEncounter(eastTown));
    CHECK_EQ(s.townsHeld(s.side(1).faction), 0);
    CHECK(!s.side(1).heroBeaten);                                   // its hero was not there
    CHECK(!s.sideDefeated(1));                                      // no town, but a hero in the field
    CHECK_EQ(s.winner(), -1);
    CHECK_EQ(s.townRoster(eastTown), s.side(1).roster);            // the town keeps the roster it was settled with
}

SUITE("Versus — an undefended town is taken by walking in; the last town and the hero lost is defeat") {
    auto s = skirmish();
    if (!s.started()) return;
    CHECK(s.endTurn().error.empty());
    const HexCoord eastTown = s.heroPos();
    const HexCoord away{eastTown.q - 1, eastTown.r + 1};
    CHECK(s.isEncounter(eastTown) == false);          // its own town is no fight for itself
    buyOut(s, eastTown);                              // every recruit hired: nobody is left to defend it
    s.travel(away);                                   // the second side leaves its town open
    CHECK(s.endTurn().newDay);
    s.setArmy(times(s.army(), 10));
    CHECK(!s.isEncounter(eastTown));
    auto steps = s.travel(eastTown);
    if (s.heroPos() != eastTown) {                    // a day's ride short
        CHECK(s.endTurn().error.empty());
        CHECK(s.endTurn().newDay);
        steps = s.travel(eastTown);
    }
    CHECK(s.heroPos() == eastTown);
    CHECK(!s.pendingEncounter().has_value());
    CHECK(!steps.empty() && !steps.back().capture.empty());
    CHECK_EQ(s.owner(eastTown), s.side(0).faction);
    CHECK_EQ(s.townsHeld(s.side(1).faction), 0);
    CHECK(!s.sideDefeated(1));                        // its hero still rides
    CHECK_EQ(s.winner(), -1);
    CHECK(s.endTurn().error.empty());
    CHECK_EQ(s.activeSide(), 1);                      // and it still has its turn
    CHECK(s.endTurn().newDay);

    // Its hero beaten with no town left: defeated, and the other side has won.
    s.travel(away);
    CHECK(s.pendingEncounter() == std::optional<HexCoord>(away));
    const auto fought = fight(s);
    CHECK(fought.won);
    CHECK(s.side(1).heroBeaten);
    CHECK(s.sideDefeated(1));
    CHECK(!s.sideDefeated(0));
    CHECK_EQ(s.winner(), 0);
    CHECK(!s.won());                                  // the story's flags stay out of it
    CHECK(!s.lost());
    const int day = s.day();
    CHECK(!s.endTurn().error.empty());                // the war is over
    CHECK_EQ(s.day(), day);
    CHECK_EQ(s.activeSide(), 0);
    CHECK(s.travel(townOf(s, 0)).empty());
}

SUITE("Versus — an attacker with no town who loses is defeated at once") {
    auto s = skirmish();
    if (!s.started()) return;
    CHECK(s.endTurn().error.empty());
    const HexCoord eastTown = s.heroPos();
    const auto eastArmy = s.army();
    CHECK(!s.transfer(eastTown, eastArmy.front().id, eastArmy.front().count - 1, true));
    s.setArmy({{eastArmy.front().id, 1}});            // a lone scout rides west, the rest hold the town
    const HexCoord westTown = townOf(s, 0);
    CHECK(s.endTurn().newDay);
    const HexCoord aside{westTown.q + 1, westTown.r - 1};
    buyOut(s, westTown);
    s.travel(aside);                                  // the first side leaves its own town open
    CHECK(s.endTurn().error.empty());
    s.travel(westTown);
    if (s.heroPos() != westTown) {
        CHECK(s.endTurn().newDay);
        CHECK(s.endTurn().error.empty());
        s.travel(westTown);
    }
    CHECK(s.heroPos() == westTown);                   // the scout takes it
    CHECK_EQ(s.townsHeld(s.side(0).faction), 0);
    CHECK(s.endTurn().newDay);
    CHECK_EQ(s.activeSide(), 0);
    s.setArmy({{s.army().front().id, 1}});            // one man storms his old town, held by one scout
    s.travel(westTown);
    CHECK(s.pendingEncounter() == std::optional<HexCoord>(westTown));
    s.setArmy({});                                    // and falls
    s.resolveEncounter(false, std::vector<Stack>{{eastArmy.front().id, 1}});
    CHECK(s.side(0).heroBeaten);
    CHECK(s.sideDefeated(0));
    CHECK_EQ(s.winner(), 1);
    CHECK(sameArmy(s.army(1), {{eastArmy.front().id, 1}}));
}

SUITE("Versus — a defeated side is skipped in the turn order") {
    AdventureSession s;
    CHECK(!s.startSkirmish(threeSides(), "data", "", kSeed));
    if (!s.started()) return;
    CHECK_EQ(s.sideCount(), 3);
    CHECK_EQ(s.owner({5, 0}), s.side(2).faction);
    CHECK_EQ(s.townsHeld(s.side(1).faction), 0);
    CHECK(s.treasury(0).amounts == s.treasury(2).amounts);
    CHECK(s.treasury(1).amounts == s.treasury(2).amounts);
    CHECK(s.endTurn().error.empty());
    CHECK_EQ(s.activeSide(), 1);                      // everyone has a turn while everyone stands
    CHECK(s.endTurn().error.empty());
    CHECK_EQ(s.activeSide(), 2);
    CHECK(s.endTurn().newDay);
    CHECK_EQ(s.activeSide(), 0);

    s.setArmy(times(s.army(), 10));
    const HexCoord middle = s.side(1).hero.pos;
    s.travel(middle);
    CHECK(s.pendingEncounter() == std::optional<HexCoord>(middle));
    CHECK(fight(s).won);
    CHECK(s.sideDefeated(1));                         // no town to come back to
    CHECK_EQ(s.winner(), -1);                         // the third side still stands
    const int day = s.day();
    const auto goneTreasury = s.treasury(1).amounts;
    CHECK(s.endTurn().error.empty());
    CHECK_EQ(s.activeSide(), 2);                      // past the defeated side
    CHECK_EQ(s.day(), day);
    CHECK(s.endTurn().newDay);
    CHECK_EQ(s.activeSide(), 0);
    CHECK_EQ(s.day(), day + 1);
    CHECK(s.side(1).heroBeaten);                      // and it does not come back
    CHECK(s.treasury(1).amounts == goneTreasury);
}

SUITE("Versus — a save in the middle of a day resumes with the next side and pays once") {
    auto s = skirmish();
    if (!s.started()) return;
    const HexCoord home = s.heroPos();
    CHECK_EQ((int)s.travel({home.q + 3, home.r}).size(), 3);
    const ResourcePool westIncome = s.dailyIncome();
    CHECK(s.endTurn().error.empty());
    const ResourcePool eastIncome = s.dailyIncome();
    const Json saved = s.saveState();
    CHECK(saved.value("versus", false));
    CHECK_EQ(saved.value("active_side", -1), 1);
    CHECK(!saved.contains("hero_beaten"));
    CHECK(!saved.contains("defeated"));

    AdventureSession back;
    auto err = back.loadState(saved);
    if (err) std::cerr << "  " << *err << "\n";
    CHECK(!err);
    CHECK(back.versus());
    CHECK_EQ(back.sideCount(), 2);
    CHECK_EQ(back.activeSide(), 1);                   // the second side's turn, the same day
    CHECK_EQ(back.day(), s.day());
    CHECK(back.treasury(0).amounts == s.treasury(0).amounts);
    CHECK(back.treasury(1).amounts == s.treasury(1).amounts);
    CHECK(back.side(0).hero.pos == s.side(0).hero.pos);
    CHECK(back.side(0).moves == s.side(0).moves);     // the first side's spent day stays spent
    CHECK(sameArmy(back.army(0), s.army(0)));
    CHECK(sameArmy(back.army(1), s.army(1)));
    CHECK_EQ(back.side(1).roster, s.side(1).roster);
    CHECK(normalized(back.saveState()) == normalized(saved));

    const auto west = back.treasury(0).amounts, east = back.treasury(1).amounts;
    CHECK(back.endTurn().newDay);
    CHECK_EQ(back.day(), s.day() + 1);
    CHECK_EQ(back.activeSide(), 0);
    for (int i = 0; i < RESOURCE_COUNT; ++i) {        // one day's income each, as if never saved
        CHECK_EQ(back.treasury(0).amounts[i] - west[i], westIncome.amounts[i]);
        CHECK_EQ(back.treasury(1).amounts[i] - east[i], eastIncome.amounts[i]);
    }
    CHECK(back.side(0).moves == back.side(0).movesMax);
}

SUITE("Versus — a beaten hero and a defeated side survive the save") {
    auto s = skirmish();
    if (!s.started()) return;
    CHECK(s.endTurn().error.empty());
    const HexCoord eastTown = s.heroPos();
    const HexCoord field{eastTown.q - 3, eastTown.r};
    s.travel(field);
    CHECK(s.endTurn().newDay);
    s.setArmy(times(s.army(), 10));
    s.travel(field);
    CHECK(fight(s).won);
    CHECK(s.side(1).heroBeaten);

    Json saved = s.saveState();                       // the second side's hero is off the map, its turn not yet come
    CHECK(saved.at("sides").at(0).value("hero_beaten", false));
    CHECK(!saved.at("sides").at(0).contains("defeated"));
    AdventureSession back;
    CHECK(!back.loadState(saved));
    CHECK(back.side(1).heroBeaten);
    CHECK(!back.sideDefeated(1));
    CHECK_EQ(back.activeSide(), 0);
    CHECK(!back.isEncounter(field));                  // nobody stands where it fell
    CHECK(back.endTurn().error.empty());
    CHECK(!back.side(1).heroBeaten);                  // back in its town on its turn
    CHECK(back.heroPos() == eastTown);
    CHECK(back.army().empty());

    // On: the town's recruits fall, the lone hero with them, and the save remembers who is out.
    CHECK(back.endTurn().newDay);
    back.travel(eastTown);
    if (!back.pendingEncounter()) {
        CHECK(back.endTurn().error.empty());
        CHECK(back.endTurn().newDay);
        back.travel(eastTown);
    }
    CHECK(back.pendingEncounter() == std::optional<HexCoord>(eastTown));
    CHECK(fight(back).won);
    CHECK_EQ(back.winner(), 0);
    saved = back.saveState();
    CHECK(saved.at("sides").at(0).value("defeated", false));
    AdventureSession over;
    CHECK(!over.loadState(saved));
    CHECK(over.sideDefeated(1));
    CHECK_EQ(over.winner(), 0);
    CHECK(!over.endTurn().error.empty());
}

SUITE("Versus — a story session's save has none of the skirmish keys") {
    AdventureSession story;
    CHECK(!story.start(kMap, "data"));
    story.endDay();
    const Json saved = story.saveState();
    for (const char* key : {"versus", "sides", "active_side", "hero_beaten", "defeated"})
        CHECK(!saved.contains(key));
    AdventureSession back;
    CHECK(!back.loadState(saved));
    CHECK(!back.versus());
    CHECK_EQ(back.sideCount(), 1);
    CHECK_EQ(back.day(), 2);
}

SUITE("Versus — the same seed and the same steps give the same war") {
    auto play = [] {
        auto s = skirmish();
        if (!s.started()) return Json();
        s.endTurn();
        const HexCoord eastTown = s.heroPos();
        const HexCoord field{eastTown.q - 3, eastTown.r};
        s.travel(field);
        s.endTurn();
        s.travel(field);
        fight(s);
        s.endTurn();
        return normalized(s.saveState());
    };
    const Json first = play(), second = play();
    CHECK(!first.is_null());
    CHECK(first == second);
}
