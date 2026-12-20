// test_side_ai.cpp — the computer plays a skirmish side (SideAI) by the rules a
// human has, and the battles that follow: both armies of a side battle, the
// defender's bonus, companions and experience, a defence a human must play, and
// defenders beyond the battle's room. Real data/ registry; maps are built here
// or tests/fixtures/versus_map.json; unit, building and item ids come from the data.
#include "test_runner.h"
#include "adventure/SideAI.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>

namespace {

using Json = Scenario::Json;
using Stack = AdventureSession::Stack;
using Options = AdventureSession::SkirmishOptions;

const char* kFixture = "tests/fixtures/versus_map.json";
const HexCoord kWest{-5, 0}, kEast{5, 0};

std::string tempDir() {
    const auto dir = std::filesystem::temp_directory_path() / "umm_side_ai";
    std::filesystem::create_directories(dir);
    return dir.string();
}

// Two holds at the ends of a radius-6 field. The heroes set out from `a` and `b`.
WorldMap field(const HexCoord& a = kWest, const HexCoord& b = kEast) {
    WorldMap map;
    map.clear(6);
    map.placeObject({kWest, ObjType::Town, "West Hold", 1, ""});
    map.placeObject({kEast, ObjType::Town, "East Hold", 3, ""});
    map.setSkirmishSides({{a, "cruths"}, {b, "symmachy"}});
    return map;
}

// The same field cut in two by a wall of mountains down the middle: the sides never meet.
WorldMap walled() {
    WorldMap map = field();
    for (int r = -6; r <= 6; ++r)
        if (map.tileAt({0, r})) map.setTile({0, r}, MapTile{Terrain::Mountain, false});
    map.placeObject({{-3, -1}, ObjType::GoldMine, "West Mine", 0, ""});
    map.placeObject({{3, 1}, ObjType::GoldMine, "East Mine", 0, ""});
    return map;
}

AdventureSession started(WorldMap map, uint32_t seed = 7, const Options& options = {}, const std::string& encounters = "") {
    AdventureSession s;
    auto err = s.startSkirmish(std::move(map), "data", encounters, seed, options);
    if (err) std::cerr << "  " << *err << "\n";
    CHECK(!err);
    return s;
}

Options allAI() { return Options{{"ai", "ai"}}; }

std::vector<Stack> times(std::vector<Stack> army, int factor) {
    for (auto& st : army) st.count *= factor;
    return army;
}

// `army` at k eighths of its numbers (at least one of each): finer steps than
// times(), for a window between two judgements narrower than a whole army.
std::vector<Stack> eighths(std::vector<Stack> army, int k) {
    for (auto& st : army) st.count = std::max(1, st.count * k / 8);
    return army;
}

bool sameArmy(std::vector<Stack> a, std::vector<Stack> b) {
    auto byId = [](const Stack& x, const Stack& y) { return x.id < y.id; };
    std::sort(a.begin(), a.end(), byId);
    std::sort(b.begin(), b.end(), byId);
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].id != b[i].id || a[i].count != b[i].count) return false;
    return true;
}

// The session's own turn for a side the test plays by hand: `act` with that side active.
template <typename Fn> void asSide(AdventureSession& s, int side, Fn&& act) {
    for (int n = 0; n < 4 && s.activeSide() != side; ++n) s.endTurn();
    act();
}

bool purseSound(const AdventureSession& s) {
    for (int i = 0; i < s.sideCount(); ++i)
        for (int amount : s.treasury(i).amounts)
            if (amount < 0) return false;
    return true;
}

// A neutral unit of the data (no roster of its own), for guard camps.
std::string neutralUnit(const AdventureSession& s) {
    for (const UnitType* u : s.resources().unitsByTier())
        if (u->faction.empty() && u->weeklyGrowth >= 0 && u->hitPoints > 0 && !u->isCompanion()) return u->id;
    return s.resources().unitsByTier().front()->id;
}

// What a finished (or timed-out) war looks like, for comparing two of them.
std::string summary(const AdventureSession& s) {
    Json out = {{"winner", s.winner()}, {"day", s.day()}, {"active", s.activeSide()}};
    for (int i = 0; i < s.sideCount(); ++i) {
        Json army = Json::array();
        for (const auto& st : s.army(i)) army.push_back({st.id, st.count});
        out["sides"].push_back({{"army", army}, {"hero", {s.side(i).hero.pos.q, s.side(i).hero.pos.r}},
                                {"gold", s.treasury(i)[Resource::Gold]}, {"xp", s.side(i).heroProgress.xp},
                                {"towns", s.townsHeld(s.side(i).faction)}, {"mines", s.minesHeld(s.side(i).faction)}});
    }
    for (const auto& c : sortedCells(s.control())) out["owners"].push_back({c.q, c.r, s.owner(c)});
    return out.dump();
}

std::string war(uint32_t seed, int dayLimit) {
    AdventureSession s;
    if (s.startSkirmish(kFixture, "data", "", seed, allAI())) return "no start";
    for (int turns = 0; s.winner() < 0 && s.day() <= dayLimit && turns < dayLimit * 2 + 4; ++turns) SideAI::runTurn(s);
    return summary(s);
}

} // namespace

SUITE("SideAI — who plays a side: the default, the map's word, the start's, and the save") {
    auto plain = started(field());
    CHECK(!plain.sideIsAI(0));                       // the first side a human, the others the computer
    CHECK(plain.sideIsAI(1));
    CHECK_EQ(plain.viewSide(), 0);
    auto both = started(field(), 7, allAI());
    CHECK(both.sideIsAI(0) && both.sideIsAI(1));
    auto swapped = started(field(), 7, Options{{"ai", "human"}});
    CHECK(swapped.sideIsAI(0) && !swapped.sideIsAI(1));

    WorldMap named = field();                        // the map's own word, kept by the map file
    auto sides = named.skirmishSides();
    sides[0].control = "ai";
    sides[1].control = "human";
    named.setSkirmishSides(sides);
    const std::string path = tempDir() + "/named.json";
    CHECK(!named.saveJson(path));
    WorldMap reread;
    CHECK(!reread.loadJson(path));
    CHECK_EQ(reread.skirmishSides()[0].control, std::string("ai"));
    AdventureSession fromMap;
    CHECK(!fromMap.startSkirmish(path, "data", "", 7));
    CHECK(fromMap.sideIsAI(0) && !fromMap.sideIsAI(1));
    AdventureSession overridden;                     // the start's word beats the map's, side by side
    CHECK(!overridden.startSkirmish(path, "data", "", 7, Options{{"human"}}));
    CHECK(!overridden.sideIsAI(0) && !overridden.sideIsAI(1));

    AdventureSession wrong;
    auto err = wrong.startSkirmish(field(), "data", "", 7, Options{{"human", "robot"}});
    CHECK(err.has_value());
    CHECK(!wrong.started());

    AdventureSession loaded;                         // saved: a load does not fall back to the map's word
    CHECK(!loaded.loadState(overridden.saveState()));
    CHECK(!loaded.sideIsAI(0) && !loaded.sideIsAI(1));
    AdventureSession story;                          // a story session knows no computer side and saves no such key
    CHECK(!story.start(kFixture, "data"));
    CHECK(!story.sideIsAI(0));
    CHECK(!story.saveState().contains("played_by"));
    CHECK(!story.saveState().contains("camps_seen"));
    CHECK(SideAI::step(story).status == SideAI::Status::Over);   // and SideAI does nothing there
}

SUITE("SideAI — the build order is read from the roster's buildings: income, dwellings by tier, growth, bonuses") {
    auto s = started(field(), 7, allAI());
    for (const std::string roster : {"cruths", "symmachy"}) {
        const auto order = SideAI::buildOrder(s, roster);
        CHECK(!order.empty());
        int lastClass = 0, incomes = 0, dwellings = 0, growths = 0;
        double lastKey = -1;
        bool sorted = true, ownRoster = true;
        for (const auto& id : order) {
            const BuildingDef* b = s.resources().building(id);
            if (!b || b->faction != roster) { ownRoster = false; continue; }
            const int cls = b->income > 0 ? 0 : !b->unlocks.empty() ? 1 : b->growth > 0 ? 2 : 3;
            const double key = cls == 0 ? b->income : cls == 1 ? s.resources().unit(b->unlocks)->tier
                             : cls == 2 ? b->growth : b->cost[Resource::Gold];
            if (cls < lastClass || (cls == lastClass && key < lastKey)) sorted = false;
            if (cls == 3 && b->attackBonus <= 0 && !b->readiedShot) sorted = false;   // nothing it has no use for
            lastClass = cls;
            lastKey = key;
            incomes += cls == 0;
            dwellings += cls == 1;
            growths += cls == 2;
        }
        CHECK(ownRoster);
        CHECK(sorted);
        int wantIncome = 0, wantDwellings = 0, wantGrowth = 0;         // every such building of the data is in it
        for (const BuildingDef* b : s.resources().buildingsFor(roster)) {
            wantIncome += b->income > 0;
            wantDwellings += b->income <= 0 && !b->unlocks.empty();
            wantGrowth += b->income <= 0 && b->unlocks.empty() && b->growth > 0;
        }
        CHECK_EQ(incomes, wantIncome);
        CHECK_EQ(dwellings, wantDwellings);
        CHECK_EQ(growths, wantGrowth);
    }
    // The next building is one the town lacks, whose requirements stand, of its roster.
    const std::string next = SideAI::nextBuilding(s, kWest);
    const BuildingDef* b = s.resources().building(next);
    CHECK(b != nullptr);
    if (b) {
        CHECK_EQ(b->faction, s.townRoster(kWest));
        CHECK(!s.town(kWest)->buildings.count(next));
        for (const auto& need : b->requires) CHECK(s.town(kWest)->buildings.count(need) == 1);
    }
    CHECK(SideAI::nextBuilding(s, kEast).empty());   // not the active side's town
}

SUITE("SideAI — two weeks alone: only legal moves, it builds, recruits, takes the free mine, and grows") {
    auto s = started(walled(), 11, allAI());
    if (!s.started()) return;
    const double before[2] = {s.power(s.army(0)), s.power(s.army(1))};
    const size_t built[2] = {s.town(kWest)->buildings.size(), s.town(kEast)->buildings.size()};
    bool legal = true, ended = true;
    int steps = 0;
    while (s.day() <= 14 && steps < 4000) {
        const int side = s.activeSide(), day = s.day();
        const float moves = s.moves();
        const HexCoord from = s.heroPos();
        const auto result = SideAI::step(s);
        ++steps;
        legal &= purseSound(s);
        if (result.status == SideAI::Status::Acted) {
            legal &= s.activeSide() == side && s.day() == day;
            legal &= s.moves() >= 0 && s.moves() <= moves + 1e-3f;              // movement is only ever spent
            float cost = 0;                                                      // and the march paid for every hex
            HexCoord at = from;
            for (const auto& c : result.path) { legal &= at.distanceTo(c) == 1; cost += s.stepCost(c); at = c; }
            legal &= cost <= moves + 1e-3f && at == s.heroPos();
            legal &= s.passable(s.heroPos());
        } else {
            ended &= result.status == SideAI::Status::TurnEnded && s.activeSide() != side;
        }
        legal &= s.side(side).moves <= s.side(side).movesMax + 1e-3f;
    }
    CHECK(legal);
    CHECK(ended);
    CHECK(steps < 4000);
    CHECK_EQ(s.winner(), -1);
    const HexCoord towns[2] = {kWest, kEast}, mines[2] = {{-3, -1}, {3, 1}};
    for (int i = 0; i < 2; ++i) {
        CHECK(s.town(towns[i])->buildings.size() > built[i]);                    // it built
        CHECK(s.power(s.army(i)) > before[i]);                                   // and its recruits ride with the hero
        CHECK_EQ(s.owner(mines[i]), s.side(i).faction);                          // the free mine on its side is its own
        CHECK_EQ(s.owner(mines[1 - i]), s.side(1 - i).faction);                  // and it never crossed the wall
        CHECK(s.army(i).size() > s.startingArmy(s.side(i).roster).size()
              || s.power(s.army(i)) > before[i]);
    }
    // No free gold: what each side has is what the session's rules gave and took (income is the session's).
    CHECK(s.treasury(0)[Resource::Gold] < AdventureSession::STARTING_GOLD + 14 * s.dailyIncome(s.side(0).faction)[Resource::Gold]);
}

SUITE("SideAI — what lies beyond the fog does not move it: a hidden mine and a hidden dwelling change nothing") {
    WorldMap bare = field();
    WorldMap rich = field();
    const HexCoord hiddenMine{2, 2};                 // far from the west start: unexplored on day 1
    rich.placeObject({hiddenMine, ObjType::GoldMine, "Hidden Mine", 0, ""});
    rich.placeObject({{3, -3}, ObjType::Sawmill, "Hidden Sawmill", 3, ""});
    auto a = started(std::move(bare), 3, allAI());
    auto b = started(std::move(rich), 3, allAI());
    if (!a.started() || !b.started()) return;
    CHECK(!b.isExplored(hiddenMine));
    const auto planA = SideAI::plan(a), planB = SideAI::plan(b);
    CHECK_EQ(planA.goal, planB.goal);
    CHECK(planA.target == planB.target);
    CHECK(planB.target.has_value() && *planB.target != hiddenMine);
    CHECK(planB.target.has_value() && b.isExplored(*planB.target));   // it rides for ground it knows
    CHECK_EQ(planB.goal, std::string("explore"));
    bool same = true;                                // the same march, hex for hex, for as long as it has seen neither
    int marched = 0;
    for (int n = 0; n < 40 && !b.isExplored(hiddenMine) && !b.isExplored({3, -3}); ++n) {
        const auto stepA = SideAI::step(a), stepB = SideAI::step(b);
        same &= stepA.path == stepB.path && stepA.action == stepB.action && stepA.status == stepB.status;
        marched += static_cast<int>(stepB.path.size());
        if (stepB.status != SideAI::Status::Acted) break;
    }
    CHECK(same);
    CHECK(marched > 0);
    CHECK(b.activeSide() != 0 || a.side(0).hero.pos == b.side(0).hero.pos || b.isExplored(hiddenMine) || b.isExplored({3, -3}));
    // Once it has seen the mine, it goes for it.
    for (int n = 0; n < 8 && b.owner(hiddenMine) != b.side(0).faction; ++n) {
        asSide(b, 1, [] {});
        asSide(b, 0, [&] { SideAI::runTurn(b); });
    }
    CHECK_EQ(b.owner(hiddenMine), b.side(0).faction);
}

SUITE("SideAI — it attacks an enemy it sees and clearly beats, and rides home from one it cannot") {
    const HexCoord near0{-1, 0}, near1{2, 0};        // the heroes set out in sight of each other
    {   // weaker: attacked, fought here, nothing left pending
        auto s = started(field(near0, near1), 5, allAI());
        if (!s.started()) return;
        s.endTurn();
        const auto host = s.army(1);
        asSide(s, 1, [&] { s.setArmy({{host.front().id, 1}}); });
        asSide(s, 0, [] {});
        CHECK(s.isVisible(near1));
        CHECK_EQ(SideAI::judge(s, s.army(1)).wins, SideAI::TRIALS);
        const auto goal = SideAI::plan(s);
        CHECK_EQ(goal.goal, std::string("attack"));
        CHECK(goal.target == near1);
        const int xp = s.side(0).heroProgress.xp;
        SideAI::Result last;
        bool fought = false;
        for (int n = 0; n < 40 && !fought; ++n) {           // up to the battle: the beaten hero is back at its turn
            last = SideAI::step(s);
            fought |= last.action == "battle";
            if (last.status != SideAI::Status::Acted) break;
        }
        CHECK(fought);
        CHECK(!s.pendingEncounter());
        CHECK(s.side(1).heroBeaten);
        CHECK(s.army(1).empty());
        CHECK(!s.side(0).heroBeaten);
        CHECK(s.side(0).heroProgress.xp > xp);
        CHECK(purseSound(s));
    }
    {   // stronger: no attack; the town is a day's ride from that host, so it rides there and holds
        auto s = started(field(near0, near1), 5, allAI());
        if (!s.started()) return;
        s.endTurn();
        const auto host = times(s.army(1), 20);
        asSide(s, 1, [&] { s.setArmy(host); });
        asSide(s, 0, [] {});
        const auto mine = s.army(0);
        CHECK_EQ(SideAI::judge(s, s.army(1)).wins, 0);
        const auto goal = SideAI::plan(s);
        CHECK(goal.goal != "attack");
        CHECK_EQ(goal.goal, std::string("defend"));
        CHECK(goal.target == kWest);
        const auto turn = SideAI::runTurn(s);
        CHECK(turn.status == SideAI::Status::TurnEnded);
        CHECK(!s.pendingEncounter());
        CHECK(sameArmy(s.army(1), host));              // nobody fought
        CHECK(!s.side(0).heroBeaten);
        CHECK(s.power(s.army(0)) >= s.power(mine));
        CHECK(s.side(0).hero.pos.distanceTo(kWest) < near0.distanceTo(kWest));   // toward its town, away from the host
    }
}

SUITE("SideAI — an enemy town in sight is judged with its unhired troops: not taken by a lone rider, stormed by a host") {
    const HexCoord gate{2, 0}, faraway{-4, 6};         // the town in sight of the hero; its own hero far off in the fog
    auto s = started(field(gate, faraway), 5, allAI());
    if (!s.started()) return;
    CHECK(s.isVisible(kEast));
    CHECK(!s.isVisible(faraway));
    std::vector<Stack> offered;
    for (const auto& [id, n] : s.town(kEast)->recruitPool) if (n > 0) offered.push_back({id, n});
    CHECK(!offered.empty());
    CHECK(s.garrison(kEast) == nullptr);
    REQUIRE(s.encounterAt(kEast) != nullptr);
    std::vector<Stack> seen;                           // what the AI reads off the cell: the recruits
    for (const auto& st : Json::parse(s.encounterAt(kEast)->guardsJson)) seen.push_back({st.at("id"), st.at("count")});
    CHECK(sameArmy(seen, offered));

    const auto start = s.army();
    s.setArmy({{start.front().id, 1}});
    CHECK_EQ(SideAI::judge(s, offered).wins, 0);
    auto goal = SideAI::plan(s);
    CHECK(!(goal.target == kEast));                    // neither attacked nor "captured" by walking in
    CHECK(goal.goal != "attack");

    s.setArmy(times(start, 20));
    CHECK_EQ(SideAI::judge(s, offered).wins, SideAI::TRIALS);
    goal = SideAI::plan(s);
    CHECK_EQ(goal.goal, std::string("attack"));
    CHECK(goal.target == kEast);
    bool fought = false;
    for (int n = 0; n < 40; ++n) {
        const auto last = SideAI::step(s);
        fought |= last.action == "battle";
        if (last.status != SideAI::Status::Acted) break;
    }
    CHECK(fought);
    CHECK_EQ(s.owner(kEast), s.side(0).faction);
    for (const auto& [id, n] : s.town(kEast)->recruitPool) CHECK_EQ(n, 0);   // they died defending it
}

SUITE("SideAI — a rehearsal changes nothing: the war's dice and both armies stand") {
    auto a = started(field(), 9, allAI());
    auto b = started(field(), 9, allAI());
    if (!a.started() || !b.started()) return;
    const auto foe = a.army(1);
    const auto first = SideAI::judge(a, foe), again = SideAI::judge(a, foe);
    CHECK_EQ(first.wins, again.wins);
    CHECK(first.kept == again.kept);
    CHECK(sameArmy(a.army(0), b.army(0)));
    const auto fightA = a.autoBattle(a.army(0), foe), fightB = b.autoBattle(b.army(0), foe);
    CHECK_EQ(fightA.attackerWon, fightB.attackerWon);  // the same battle as in the session that never rehearsed
    CHECK(sameArmy(fightA.attacker, fightB.attacker));
    CHECK(sameArmy(fightA.defender, fightB.defender));
    CHECK_EQ(SideAI::judge(a, times(foe, 30)).wins, 0);
    CHECK_EQ(SideAI::judge(a, {{foe.front().id, 1}}).wins, SideAI::TRIALS);
}

SUITE("SideAI — a camp is judged by rehearsal and remembered: the weak one is cleared, the strong one left alone") {
    const std::string dir = tempDir();
    const HexCoord camp{-2, 0};
    for (const bool weak : {true, false}) {
        WorldMap map = walled();                     // the far side is out of reach: the camp is the only fight
        map.placeObject({camp, ObjType::Guard, "Road Camp", 0, ""});
        AdventureSession probe = started(field(), 1, allAI());
        const std::string unit = neutralUnit(probe);
        const std::string encounters = dir + (weak ? "/weak" : "/strong") + std::string(".encounters.json");
        std::ofstream(encounters) << Json{{"objects", {{"Road Camp", {{"guards", {{{"id", unit}, {"count", weak ? 1 : 5000}}}},
                                                                     {"reward", {{"Gold", 300}}}}}}}}.dump();
        const std::string mapPath = dir + "/camp.json";
        CHECK(!map.saveJson(mapPath));
        AdventureSession s;
        CHECK(!s.startSkirmish(mapPath, "data", encounters, 4, allAI()));
        if (!s.started()) return;
        CHECK(s.isVisible(camp));
        CHECK(s.campSeen(camp) != nullptr);                                      // seen from the gates, and remembered
        CHECK(s.viewedBy(1, [&] { return s.campSeen(camp); }) == nullptr);       // the far side has never seen it
        const auto army = s.army(0);
        for (int day = 0; day < 10 && (s.isEncounter(camp) || !weak); ++day) {   // it explores first, then clears
            asSide(s, 0, [&] { SideAI::runTurn(s); });
            asSide(s, 1, [] {});
        }
        asSide(s, 0, [] {});
        CHECK_EQ(s.isEncounter(camp), !weak);
        CHECK_EQ(s.campSeen(camp) == nullptr, weak || !s.isExplored(camp));
        if (weak) CHECK(s.side(0).heroProgress.xp > 0);                           // it fought the camp and won
        else {
            CHECK(s.power(s.army(0)) >= s.power(army));                          // it never fought the camp
            AdventureSession loaded;                                             // what it remembers survives the save
            CHECK(!loaded.loadState(s.saveState()));
            asSide(loaded, 0, [] {});
            CHECK(loaded.campSeen(camp) != nullptr);
            if (loaded.campSeen(camp) && s.campSeen(camp)) CHECK_EQ(*loaded.campSeen(camp), *s.campSeen(camp));
        }
    }
}

SUITE("SideAI — the same seed plays the same war on the fixture map; every war ends or reaches the day limit") {
    const int limit = 28;
    const std::string first = war(21, limit);
    CHECK_EQ(first, war(21, limit));
    CHECK(first != "no start");
    bool differ = false;
    for (uint32_t seed = 1; seed <= 6; ++seed) {
        const Json end = Json::parse(war(seed, limit));
        CHECK(end["winner"].get<int>() >= 0 || end["day"].get<int>() > limit);
        if (end["winner"].get<int>() >= 0) {
            const int loser = 1 - end["winner"].get<int>();
            CHECK_EQ(end["sides"][loser]["towns"].get<int>(), 0);
        }
        differ |= end.dump() != Json::parse(first).dump();
    }
    CHECK(differ);                                    // other seeds may go otherwise, and some do
}

SUITE("Versus — the computer's attack on a human waits for the defence; the turn resumes after it, and survives a save") {
    const std::string path = tempDir() + "/close.json";
    CHECK(!field({-1, 0}, {2, 0}).saveJson(path));
    AdventureSession s;
    CHECK(!s.startSkirmish(path, "data", "", 5));      // side 0 a human, side 1 the computer
    if (!s.started()) return;
    const auto host = s.army(0);
    s.setArmy({{host.front().id, 2}});                 // the human is weak, and in sight
    const auto defenders = s.army(0);
    s.endTurn();
    CHECK_EQ(s.activeSide(), 1);
    CHECK_EQ(s.viewSide(), 0);                         // the client keeps showing the human's map
    const auto attackers = s.army(1);
    auto turn = SideAI::runTurn(s);
    CHECK(turn.status == SideAI::Status::Battle);
    CHECK_EQ(turn.defender, 0);
    CHECK_EQ(turn.side, 1);
    CHECK(s.pendingEncounter().has_value());
    CHECK_EQ(s.pendingDefender(), 0);
    CHECK_EQ(s.activeSide(), 1);
    CHECK_EQ(s.viewSide(), 0);
    CHECK(!s.endTurn().error.empty());                 // the turn cannot end over the battle
    CHECK(SideAI::runTurn(s).status == SideAI::Status::Battle);   // and asking again changes nothing
    CHECK(sameArmy(s.army(0), defenders));
    CHECK(sameArmy(s.army(1), attackers));
    const auto battle = s.pendingBattle();
    REQUIRE(battle.has_value());
    CHECK_EQ(battle->attacker.side, 1);
    CHECK_EQ(battle->defender.side, 0);
    CHECK(battle->defender.hero);
    CHECK(sameArmy(battle->attacker.army, attackers));
    CHECK(sameArmy(battle->defender.army, defenders));

    const Json save = s.saveState();                   // saved in the pause
    CHECK(save.contains("pending"));
    AdventureSession loaded;
    CHECK(!loaded.loadState(save));
    CHECK(loaded.pendingEncounter() == s.pendingEncounter());
    CHECK_EQ(loaded.pendingDefender(), 0);
    CHECK_EQ(loaded.activeSide(), 1);
    CHECK_EQ(loaded.viewSide(), 0);
    CHECK(loaded.sideIsAI(1) && !loaded.sideIsAI(0));
    CHECK(SideAI::runTurn(loaded).status == SideAI::Status::Battle);

    // The human holds: the attacker is beaten, the defender's commander learns, and the computer's turn goes on to its end.
    const int xpBefore = s.side(0).heroProgress.xp;
    const int worth = std::max(40, static_cast<int>(s.power(attackers) / 3));
    s.resolveBattle({false, {}, defenders, {}, {}});
    CHECK(!s.pendingEncounter());
    CHECK(s.side(1).heroBeaten);
    CHECK(sameArmy(s.army(0), defenders));
    CHECK_EQ(s.lastSpoils().defenderXp, s.side(0).heroProgress.xp - xpBefore);
    CHECK(s.lastSpoils().defenderXp > 0);
    CHECK(s.side(0).heroProgress.xp - xpBefore <= worth);
    if (AdventureSession::xpForLevel(AdventureSession::MAX_HERO_LEVEL) >= worth)       // below the cap: the whole of it
        CHECK_EQ(s.lastSpoils().defenderXp, worth);
    CHECK_EQ(s.lastSpoils().xp, 0);                    // the beaten attacker learns nothing
    CHECK_EQ(s.activeSide(), 1);                       // still the computer's turn: it has a town left
    turn = SideAI::runTurn(s);
    CHECK(turn.status == SideAI::Status::TurnEnded);
    CHECK_EQ(s.activeSide(), 0);
    CHECK_EQ(s.day(), 2);
    CHECK(SideAI::step(s).status == SideAI::Status::Human);   // a human's turn: the computer does nothing
    CHECK_EQ(s.activeSide(), 0);

    // In the loaded game the human loses instead: the same defender XP from the save is not paid, the hero falls.
    loaded.resolveBattle({true, attackers, {}, {}, {}});
    CHECK(loaded.side(0).heroBeaten);
    CHECK_EQ(loaded.lastSpoils().defenderXp, 0);
    CHECK(loaded.lastSpoils().xp > 0);
    CHECK(loaded.side(1).hero.pos == HexCoord(-1, 0));
    const auto after = SideAI::runTurn(loaded);
    CHECK(after.status == SideAI::Status::TurnEnded || after.status == SideAI::Status::Over);
    CHECK(!loaded.pendingEncounter());
}

SUITE("Versus — the defender fights with its own bonus and companions, a garrison with its buildings only") {
    auto s = started(field({-1, 0}, {2, 0}), 5, Options{{"human", "human"}});
    if (!s.started()) return;
    std::string item, companion;
    for (const WondrousItem* w : s.resources().allItems()) {
        if (w->isKeepsake() || w->cursed) continue;
        for (const auto& e : w->passiveEffects)
            if ((e.stat == "attack" || e.stat == "defense" || e.stat == "speed") && e.amount > 0) item = w->id;
        if (!item.empty()) break;
    }
    for (const UnitType* u : s.resources().unitsByTier())
        if (u->isCompanion()) { companion = u->id; break; }
    CHECK(!item.empty());
    CHECK(!companion.empty());
    AdventureSession::ArmyBonus theirs;
    asSide(s, 1, [&] {
        s.addItem(item);
        CHECK(!s.equip(item));
        s.joinSpecial(companion);
        theirs = s.armyBonus();
        CHECK_EQ((int)s.battleCompanions().size(), 1);
    });
    CHECK(theirs.attack + theirs.defense + theirs.speed > 0);
    asSide(s, 0, [&] { s.travel({2, 0}); });
    auto battle = s.pendingBattle();
    REQUIRE(battle.has_value());
    CHECK_EQ(battle->defender.side, 1);
    CHECK(battle->defender.hero);
    CHECK_EQ(battle->defender.bonus.attack, theirs.attack);
    CHECK_EQ(battle->defender.bonus.defense, theirs.defense);
    CHECK_EQ(battle->defender.bonus.speed, theirs.speed);
    CHECK_EQ((int)battle->defender.companions.size(), 1);
    if (!battle->defender.companions.empty()) CHECK_EQ(battle->defender.companions.front().id, companion);
    CHECK(battle->attacker.companions.empty());                // the attacker's own, not the defender's
    CHECK_EQ(battle->attacker.bonus.attack, s.armyBonus().attack);

    // The companion really fights for the defender: one soldier a side, and the side with the companion never loses.
    AdventureSession::BattleSide lone, guarded;
    lone.army = {{s.army(0).front().id, 1}};
    guarded.army = lone.army;
    guarded.companions = battle->defender.companions;
    bool held = true;
    for (uint32_t trial = 0; trial < 5; ++trial) held &= !s.trialBattle(lone, guarded, trial).attackerWon;
    CHECK(held);
    // And the bonus is on the defender's stacks: with a great one, an even fight is the defender's every time.
    AdventureSession::BattleSide even, armoured;
    even.army = s.army(0);
    armoured.army = even.army;
    armoured.bonus.attack = 20;
    armoured.bonus.defense = 20;
    bool stood = true;
    for (uint32_t trial = 0; trial < 5; ++trial) stood &= !s.trialBattle(even, armoured, trial).attackerWon;
    CHECK(stood);

    // Fought here: the defender's companion is in the fight (autoResolve), and both sides' losses stand.
    const auto outcome = s.autoResolve();
    REQUIRE(outcome.has_value());
    CHECK(!s.pendingEncounter());
    CHECK(outcome->attackerWon ? s.side(1).heroBeaten : s.side(0).heroBeaten);
    CHECK(sameArmy(s.army(outcome->attackerWon ? 0 : 1), outcome->attackerWon ? outcome->attacker : outcome->defender));
    if (!outcome->attackerWon) CHECK(s.lastSpoils().defenderXp > 0);

    // A garrison alone has no commander: no companions, and of the bonus only what the side's buildings give.
    auto t = started(field({-1, 0}, {4, 0}), 5, Options{{"human", "human"}});
    if (!t.started()) return;
    asSide(t, 1, [&] {
        t.addItem(item);
        t.equip(item);
        t.joinSpecial(companion);
        t.travel(kEast);
        const auto army = t.army();
        CHECK(!t.transfer(kEast, army.front().id, army.front().count, true));
        t.travel({4, 2});                              // the hero rides off; the garrison stays
    });
    asSide(t, 0, [&] {
        t.setArmy(times(t.army(), 30));
        for (int day = 0; day < 3 && !t.pendingEncounter(); ++day) {
            t.travel(kEast);
            if (!t.pendingEncounter()) { t.endTurn(); t.endTurn(); }
        }
    });
    battle = t.pendingBattle();
    REQUIRE(battle.has_value());
    CHECK_EQ(battle->defender.side, 1);
    CHECK(!battle->defender.hero);
    CHECK(battle->defender.companions.empty());
    int fromBuildings = 0;                             // the best attack bonus among its towns' buildings (data)
    for (const auto& id : t.town(kEast)->buildings)
        if (const BuildingDef* b = t.resources().building(id)) fromBuildings = std::max(fromBuildings, b->attackBonus);
    const auto whole = t.viewedBy(1, [&] { return t.armyBonus(); });
    CHECK(whole.attack + whole.defense + whole.speed > fromBuildings);   // the commander would bring more
    CHECK_EQ(battle->defender.bonus.attack, fromBuildings);
    CHECK_EQ(battle->defender.bonus.speed, 0);
    CHECK_EQ(battle->defender.bonus.defense, 0);
    const int xp = t.side(1).heroProgress.xp;
    t.resolveBattle({false, {}, battle->defender.army, {}, {}});
    CHECK_EQ(t.side(1).heroProgress.xp, xp);           // no commander there, nobody to learn
    CHECK_EQ(t.lastSpoils().defenderXp, 0);
}

SUITE("Versus — defenders beyond the battle's room are held back: untouched if the defender wins, lost if it falls") {
    for (const bool defenderWins : {true, false}) {
        auto s = started(field({-1, 0}, kEast), 5, Options{{"human", "human"}});
        if (!s.started()) return;
        std::vector<Stack> own, foreign;               // the hero's five kinds and four more for the walls
        for (const UnitType* u : s.resources().unitsByTier()) {
            if (u->faction == "symmachy" && own.size() < 5) own.push_back({u->id, 10 + (int)own.size()});
            if (u->faction == "cruths" && foreign.size() < 4) foreign.push_back({u->id, 20 + (int)foreign.size()});
        }
        CHECK_EQ((int)own.size(), 5);
        CHECK_EQ((int)foreign.size(), 4);
        asSide(s, 1, [&] {
            auto first = foreign;
            first.push_back(own.front());              // someone must stay with the hero
            s.setArmy(first);
            for (const auto& st : foreign) CHECK(!s.transfer(kEast, st.id, st.count, true));
            s.setArmy(own);
        });
        asSide(s, 0, [&] {
            for (int day = 0; day < 3 && !s.pendingEncounter(); ++day) {
                s.travel(kEast);
                if (!s.pendingEncounter()) { s.endTurn(); s.endTurn(); }
            }
        });
        const auto battle = s.pendingBattle();
        REQUIRE(battle.has_value());
        const int room = ArmyRule::stackRoom(0);
        CHECK_EQ((int)battle->defender.army.size(), room);
        CHECK_EQ((int)battle->defender.heldBack.size(), 9 - room);
        double weakestFielded = 1e18, strongestHeld = 0;
        for (const auto& st : battle->defender.army) weakestFielded = std::min(weakestFielded, s.power({st}));
        for (const auto& st : battle->defender.heldBack) strongestHeld = std::max(strongestHeld, s.power({st}));
        CHECK(weakestFielded >= strongestHeld);        // the strongest fight
        const auto listed = Json::parse(s.encounterAt(kEast)->guardsJson);
        CHECK_EQ((int)listed.size(), room);            // the battle screen is given the same seven
        if (defenderWins) {
            std::vector<Stack> left;                   // every stack that fought comes back at half strength
            for (const auto& st : battle->defender.army) left.push_back({st.id, st.count / 2});
            s.resolveBattle({false, {}, left, {}, {}});
            std::map<std::string, int> now;
            for (const auto& st : s.army(1)) now[st.id] += st.count;
            if (const auto* held = s.garrison(kEast)) for (const auto& st : *held) now[st.id] += st.count;
            for (const auto& [id, n] : s.town(kEast)->recruitPool) now[id] += n;   // the town's unhired troops fought too
            bool untouched = true, halved = true;
            for (const auto& st : battle->defender.heldBack) untouched &= now[st.id] == st.count;
            for (const auto& st : battle->defender.army) halved &= now[st.id] == st.count / 2;
            CHECK(untouched);
            CHECK(halved);
            CHECK(!s.side(1).heroBeaten);
            CHECK_EQ(s.owner(kEast), s.side(1).faction);
        } else {
            s.resolveBattle({true, s.army(0), {}, {}, {}});
            CHECK(s.side(1).heroBeaten);
            CHECK(s.garrison(kEast) == nullptr);       // held back or not, they fell with the town
            for (const auto& [id, n] : s.town(kEast)->recruitPool) CHECK_EQ(n, 0);   // and its recruits with them
            CHECK(s.army(1).empty());
            CHECK_EQ(s.owner(kEast), s.side(0).faction);
        }
    }
}

namespace {

// A radius-20 rock: a road along r = 0 from the west hold (-18,0) to the east
// hold (18,0), cut at `cut` if given, and a side road north from (-1,0) to the
// rim at (-1,-19): a dead end, off the way between the holds.
const HexCoord kFarWest{-18, 0}, kFarEast{18, 0}, kFork{-1, 0}, kRim{-1, -19};
WorldMap roads(std::optional<HexCoord> cut = std::nullopt) {
    WorldMap map;
    map.clear(20);
    for (int q = -20; q <= 20; ++q)
        for (int r = -20; r <= 20; ++r)
            if (map.tileAt({q, r})) map.setTile({q, r}, MapTile{Terrain::Mountain, false});
    for (int q = kFarWest.q; q <= kFarEast.q; ++q)
        if (!cut || HexCoord{q, 0} != *cut) map.setTile({q, 0}, MapTile{Terrain::Grass, true});
    for (int r = -1; r >= kRim.r; --r) map.setTile({kFork.q, r}, MapTile{Terrain::Grass, true});
    map.placeObject({kFarWest, ObjType::Town, "West Hold", 1, ""});
    map.placeObject({kFarEast, ObjType::Town, "East Hold", 3, ""});
    map.setSkirmishSides({{kFarWest, "cruths"}, {kFarEast, "symmachy"}});
    return map;
}

// Side 0's hero walks to `to` by hand, a day at a time (the other side passes).
void walk(AdventureSession& s, const HexCoord& to) {
    for (int day = 0; day < 12 && s.side(0).hero.pos != to; ++day) {
        asSide(s, 0, [&] { s.travel(to); });
        if (s.side(0).hero.pos != to) { asSide(s, 0, [&] { s.endTurn(); }); asSide(s, 1, [] {}); }
    }
    asSide(s, 0, [] {});
}

std::vector<Stack> pool(const AdventureSession& s, const HexCoord& town) {
    std::vector<Stack> out;
    for (const auto& [id, n] : s.town(town)->recruitPool)
        if (n > 0 && s.canRecruitHere(town, id)) out.push_back({id, n});
    return out;
}

} // namespace

SUITE("SideAI — a weak army spends the purse in town: no building reserve; a strong one keeps it") {
    for (const bool weak : {true, false}) {
        auto s = started(field(), 7, allAI());
        if (!s.started()) return;
        CHECK(s.heroPos() == kWest);
        const auto start = s.army();
        s.setArmy(weak ? std::vector<Stack>{{start.front().id, 1}} : times(start, 40));
        const auto offered = pool(s, kWest);
        REQUIRE(!offered.empty());
        const BuildingDef* next = s.resources().building(SideAI::nextBuilding(s, kWest));
        REQUIRE(next != nullptr);
        const int reserve = (*next).cost[Resource::Gold] - s.dailyIncome()[Resource::Gold];
        CHECK(s.treasury()[Resource::Gold] <= reserve);      // the old rule kept every coin back
        CHECK_EQ(weak, s.power(offered) > s.power(s.army()));
        const double before = s.power(s.army());
        const int gold = s.treasury()[Resource::Gold];
        const auto first = SideAI::step(s);
        if (weak) {
            CHECK_EQ(first.action, std::string("recruit"));
            CHECK(s.power(s.army()) > before);
            CHECK(s.treasury()[Resource::Gold] < gold);
            CHECK(s.power(pool(s, kWest)) < s.power(offered));
        } else {
            CHECK(first.action != "recruit");                 // it keeps the reserve for the building
            CHECK(s.treasury()[Resource::Gold] >= std::min(gold, reserve));
        }
    }
}

SUITE("SideAI — with a marketplace, gold buys the wood and stone the recruits lack; a full army leaves its weakest stack") {
    auto s = started(field(), 7, allAI());
    if (!s.started()) return;
    const BuildingDef* market = nullptr;                  // the roster's marketplace, from the data
    for (const BuildingDef* b : s.resources().buildingsFor(s.townRoster(kWest)))
        if (b->market) { market = b; break; }
    REQUIRE(market != nullptr);
    s.give(market->cost);
    for (const auto& need : market->requires) if (const BuildingDef* b = s.resources().building(need)) s.give(b->cost);
    for (const auto& need : market->requires) s.build(kWest, need);
    CHECK(!s.build(kWest, market->id));
    CHECK(s.hasMarket());
    ResourcePool gold;
    gold[Resource::Gold] = 30000;
    s.give(gold);
    s.setArmy({{s.army().front().id, 1}});
    int lacking = 0;                                       // what the troops on offer need beyond the purse
    for (const auto& st : pool(s, kWest))
        for (int i = 0; i < RESOURCE_COUNT; ++i)
            if (i != static_cast<int>(Resource::Gold))
                lacking += std::max(0, s.resources().unit(st.id)->cost.amounts[i] * st.count - s.treasury().amounts[i]);
    REQUIRE(lacking > 0);
    CHECK_EQ(SideAI::step(s).action, std::string("recruit"));
    CHECK(pool(s, kWest).empty());                         // every one on offer rides: the market paid the rest
    CHECK(purseSound(s));

    // Every slot taken (seven kinds: ArmyRule, no characters riding), a stronger kind
    // on offer: the weakest stays in the garrison, the new kind rides.
    auto t = started(field(), 7, allAI());
    if (!t.started()) return;
    REQUIRE(t.stackRoom() == ArmyRule::SLOTS);
    std::vector<Stack> foreign;
    for (const UnitType* u : t.resources().unitsByTier())
        if (u->faction != t.townRoster(kWest) && !u->isCompanion() && u->weeklyGrowth > 0
            && foreign.size() < static_cast<size_t>(t.stackRoom())) foreign.push_back({u->id, 1});
    REQUIRE(static_cast<int>(foreign.size()) == t.stackRoom());
    t.setArmy(foreign);
    t.give(gold);
    Stack weakest = foreign.front();
    for (const auto& st : foreign) if (t.power({st}) < t.power({weakest})) weakest = st;
    CHECK_EQ(SideAI::step(t).action, std::string("recruit"));
    REQUIRE(t.garrison(kWest) != nullptr);
    CHECK(sameArmy(*t.garrison(kWest), {weakest}));
    bool newKind = false;
    for (const auto& st : t.army()) newKind |= t.resources().unit(st.id)->faction == t.townRoster(kWest);
    CHECK(newKind);
    CHECK_EQ(static_cast<int>(t.army().size()), t.stackRoom());
}

SUITE("SideAI — judge gives the defender its bonus and companions: a fight won against the bare stacks is declined") {
    auto s = started(field({-1, 0}, {2, 0}), 5, allAI());
    if (!s.started()) return;
    std::string item, companion;
    for (const WondrousItem* w : s.resources().allItems()) {
        if (w->isKeepsake() || w->cursed) continue;
        for (const auto& e : w->passiveEffects)
            if ((e.stat == "attack" || e.stat == "defense") && e.amount > 0) item = w->id;
        if (!item.empty()) break;
    }
    for (const UnitType* u : s.resources().unitsByTier())
        if (u->isCompanion()) { companion = u->id; break; }
    REQUIRE(!item.empty() && !companion.empty());
    asSide(s, 1, [&] { s.addItem(item); s.equip(item); s.joinSpecial(companion); });
    asSide(s, 0, [] {});
    const HexCoord at{2, 0};
    REQUIRE(s.isVisible(at));
    const auto defence = s.defenceAt(at);
    CHECK(defence.hero);
    CHECK_EQ(static_cast<int>(defence.companions.size()), 1);
    CHECK(defence.bonus.attack + defence.bonus.defense > 0);
    AdventureSession::BattleSide bare;
    bare.army = defence.army;
    // The bonus alone counts: a great one turns rehearsals the bare stacks lose.
    AdventureSession::BattleSide armoured = bare;
    armoured.bonus.attack = armoured.bonus.defense = 20;
    const auto start = s.army();
    bool split = false;
    for (int k = 1; k <= 640 && !split; ++k) {
        s.setArmy(eighths(start, k));
        split = SideAI::judge(s, bare).wins == SideAI::TRIALS && SideAI::judge(s, armoured).wins < SideAI::TRIALS;
    }
    CHECK(split);
    // The real defence (the hero's item and companion): an army that beats the bare stacks but not it holds back.
    bool declined = false;
    for (int k = 1; k <= 640 && !declined; ++k) {
        s.setArmy(eighths(start, k));
        const auto plain = SideAI::judge(s, bare), real = SideAI::judge(s, defence);
        const bool beatsBare = plain.wins == SideAI::TRIALS && plain.kept >= SideAI::SIDE_KEEP;
        const bool beatsReal = real.wins == SideAI::TRIALS && real.kept >= SideAI::SIDE_KEEP;
        if (!beatsBare || beatsReal) continue;
        declined = true;
        CHECK(SideAI::plan(s).goal != "attack");
    }
    CHECK(declined);
    s.setArmy(times(start, 200));                          // and an army that beats the real defence attacks
    CHECK_EQ(SideAI::plan(s).goal, std::string("attack"));
}

SUITE("SideAI — the finishing push: clearly stronger than the enemy as last seen, it rides for the enemy's town") {
    for (const bool strong : {true, false}) {
        auto s = started(field({2, 0}, {3, -3}), 5, allAI());
        if (!s.started()) return;
        s.travel({1, 0});                                  // a look round: the enemy hero and its town in sight
        CHECK(s.heroSeen(1) != nullptr);
        REQUIRE(s.siteSeen(kEast) != nullptr);
        CHECK_EQ(s.siteSeen(kEast)->faction, s.side(1).faction);
        CHECK(!s.siteSeen(kEast)->army.empty());           // the unhired troops stand in it
        const auto start = s.army();
        s.setArmy(strong ? times(start, 40) : std::vector<Stack>{{start.front().id, 1}});
        s.travel({-4, 0});                                 // out of sight of both
        REQUIRE(s.heroPos() == HexCoord(-4, 0));
        CHECK(!s.isVisible(kEast));
        CHECK(!s.isVisible(s.side(1).hero.pos));
        const auto goal = SideAI::plan(s);
        if (strong) {
            CHECK_EQ(goal.goal, std::string("push"));
            CHECK(goal.target == kEast);
        } else {
            CHECK(goal.goal != "push");
            CHECK(!(goal.target == kEast));                // and no "capture" of a town last seen defended
        }
    }
}

SUITE("SideAI — another side's sites as last seen survive a save; a side hears of a site it loses") {
    const std::string path = tempDir() + "/sites.json";      // a save names its map file
    CHECK(!field({2, 0}, {3, -3}).saveJson(path));
    AdventureSession s;
    CHECK(!s.startSkirmish(path, "data", "", 5, allAI()));
    if (!s.started()) return;
    s.travel({1, 0});
    const Side::SiteSighting* seen = s.siteSeen(kEast);
    REQUIRE(seen != nullptr);
    AdventureSession loaded;
    const auto err = loaded.loadState(s.saveState());
    if (err) std::cerr << "  " << *err << "\n";
    CHECK(!err);
    asSide(loaded, 0, [] {});
    const Side::SiteSighting* again = loaded.siteSeen(kEast);
    REQUIRE(again != nullptr);
    CHECK_EQ(again->day, seen->day);
    CHECK_EQ(again->faction, seen->faction);
    CHECK(again->army == seen->army);
    CHECK_EQ(again->attack, seen->attack);
    CHECK_EQ(again->defense, seen->defense);
    CHECK_EQ(again->speed, seen->speed);
    CHECK_EQ(again->readiedShot, seen->readiedShot);
    CHECK(s.siteSeen(kWest) == nullptr);                   // its own town is no other side's

    // Side 0 storms the east town: side 1 hears whose it is now.
    s.setArmy(times(s.army(), 40));
    for (int n = 0; n < 40 && s.owner(kEast) != s.side(0).faction; ++n)
        if (SideAI::step(s).status != SideAI::Status::Acted) break;
    REQUIRE(s.owner(kEast) == s.side(0).faction);
    CHECK(s.siteSeen(kEast) == nullptr);                   // its own now
    const auto* heard = s.viewedBy(1, [&] { return s.siteSeen(kEast); });
    REQUIRE(heard != nullptr);
    CHECK_EQ(heard->faction, s.side(0).faction);
}

SUITE("SideAI — it explores on the way to the enemy, not up a side road it has followed out of the way") {
    auto s = started(roads(), 3, Options{{"human", "human"}});
    if (!s.started()) return;
    walk(s, kFork);
    walk(s, {-1, -9});                                     // up the side road: it sees to (-1,-13)
    walk(s, {-1, -6});                                     // and back a little
    REQUIRE(s.heroPos() == HexCoord(-1, -6));
    const HexCoord tip{-1, -13}, ahead{3, 0};              // the two edges of the known ground
    CHECK(s.isExplored(tip) && !s.isExplored({-1, -14}));
    CHECK(s.isExplored(ahead) && !s.isExplored({4, 0}));
    CHECK(s.routeCost(s.route(tip)) < s.routeCost(s.route(ahead)));   // the side road's end is the nearer
    const auto goal = SideAI::plan(s);
    CHECK_EQ(goal.goal, std::string("explore"));
    CHECK(goal.target == ahead);
}

SUITE("SideAI — a dead end it has seen to the end is never walked again") {
    auto s = started(roads(HexCoord{4, 0}), 3, Options{{"ai", "human"}});   // the road cut: the enemy out of reach
    if (!s.started()) return;
    int visits = 0;
    bool inside = false;
    for (int day = 0; day < 30; ++day) {
        asSide(s, 0, [&] {
            for (int n = 0; n < 400; ++n) {
                const auto step = SideAI::step(s);
                for (const auto& c : step.path) {
                    const bool deep = c.q == kFork.q && c.r <= -8;   // the far half of the side road
                    if (deep && !inside) ++visits;
                    inside = deep;
                }
                if (step.status != SideAI::Status::Acted) break;
            }
        });
        asSide(s, 1, [&] { s.endTurn(); });
    }
    CHECK(s.isExplored(kRim));                             // it went to see the end once
    CHECK(visits <= 1);
}

SUITE("SideAI — a ride home to muster is reckoned with tomorrow's building paid: none begun that the building would undo") {
    // Side 0's hero under two days' ride east of its hold, the enemy's host too strong to attack.
    // The purse pays the next building tomorrow morning, and `spare` gold beyond it.
    auto ride = [](int spare, bool& musters) {
        auto s = started(roads(), 3, allAI());
        if (!s.started()) return std::vector<std::string>{};
        asSide(s, 1, [&] { s.setArmy(times(s.army(), 200)); });
        walk(s, kFork);
        asSide(s, 0, [&] { s.endTurn(); });                // a fresh day: its full ride ahead
        asSide(s, 1, [&] { s.endTurn(); });
        REQUIRE(s.heroPos() == kFork);
        REQUIRE(s.routeCost(s.route(kFarWest)) > s.movesMax());   // more than a day out
        REQUIRE(s.routeCost(s.route(kFarWest)) <= SideAI::MUSTER_DAYS * s.movesMax());
        s.setArmy({{s.army().front().id, 1}});
        REQUIRE(!pool(s, kFarWest).empty());
        const BuildingDef* next = s.resources().building(SideAI::nextBuilding(s, kFarWest));
        REQUIRE(next != nullptr);
        const int income = s.dailyIncome()[Resource::Gold];
        REQUIRE(spare < income && income < (*next).cost[Resource::Gold]);   // not paid today, paid tomorrow
        ResourcePool purse;
        purse.amounts.fill(100000);                        // every other resource to spare: gold decides
        purse[Resource::Gold] = (*next).cost[Resource::Gold] - income + spare - s.treasury()[Resource::Gold];
        s.give(purse);
        musters = SideAI::plan(s).goal == "muster";
        std::vector<std::string> goals;                    // each morning's goal, until it stands in the hold
        bool home = false;
        for (int day = 0; day < 3 && !home; ++day) {
            asSide(s, 0, [&] {
                goals.push_back(SideAI::plan(s).goal);
                for (const auto& c : SideAI::runTurn(s).path) home |= c == kFarWest;
            });
            asSide(s, 1, [&] { s.endTurn(); });
        }
        return goals;
    };
    // Gold for the building and not one recruit after it: no ride (the old rule rode, and turned back).
    int cheapest = 1 << 30;
    {
        auto s = started(roads(), 3, allAI());
        if (!s.started()) return;
        for (const auto& st : pool(s, kFarWest)) cheapest = std::min(cheapest, s.resources().unit(st.id)->cost[Resource::Gold]);
    }
    bool musters = true;
    ride(cheapest - 1, musters);
    CHECK(!musters);
    // Gold for the building and recruits after it: it rides, and every morning it still rides home.
    const auto goals = ride(cheapest * 10, musters);
    CHECK(musters);
    REQUIRE(goals.size() == 2u);
    for (const auto& g : goals) CHECK_EQ(g, std::string("muster"));
}

SUITE("SideAI — the same seed plays the same war on Wide River") {
    auto war = [](uint32_t seed) {
        AdventureSession s;
        if (s.startSkirmish("data/maps/skirmish_wide_river.json", "data", "data/maps/skirmish_wide_river.encounters.json",
                            seed, allAI())) return std::string("no start");
        while (s.winner() < 0 && s.day() <= 21) SideAI::runTurn(s);
        return summary(s);
    };
    const std::string first = war(4);
    CHECK(first != "no start");
    CHECK_EQ(first, war(4));
    CHECK(first != war(5));
}

namespace {

// Sets the active side's purse of `r` to `amount`.
void holdOnly(AdventureSession& s, Resource r, int amount) {
    ResourcePool change;
    change[r] = amount - s.treasury()[r];
    s.give(change);
}

// The roster's marketplace in the data.
const BuildingDef* marketOf(const AdventureSession& s, const std::string& roster) {
    for (const BuildingDef* b : s.resources().buildingsFor(roster))
        if (b->market) return b;
    return nullptr;
}

} // namespace

SUITE("SideAI — short of wood it earns none of, it rides for the sawmill before the nearer gold mine") {
    WorldMap map = field();
    const HexCoord goldMine{-3, 0}, sawmill{-5, 3};     // both in sight of the west hold; the gold mine the nearer
    map.placeObject({goldMine, ObjType::GoldMine, "Near Gold Mine", 0, ""});
    map.placeObject({sawmill, ObjType::Sawmill, "Near Sawmill", 0, ""});
    auto s = started(std::move(map), 7, allAI());
    if (!s.started()) return;
    REQUIRE(s.heroPos() == kWest);
    REQUIRE(s.isVisible(goldMine) && s.isVisible(sawmill));
    REQUIRE(s.routeCost(s.route(goldMine)) < s.routeCost(s.route(sawmill)));
    holdOnly(s, Resource::Gold, 100000);                // gold to spare: the gold mine is wanted for nothing
    holdOnly(s, Resource::Wood, 0);
    REQUIRE(s.dailyIncome()[Resource::Wood] == 0);
    bool woodOnOffer = false;                           // recruits on offer that cost wood
    for (const auto& st : pool(s, kWest)) woodOnOffer |= s.resources().unit(st.id)->cost[Resource::Wood] > 0;
    REQUIRE(woodOnOffer);
    CHECK(SideAI::shortfall(s)[Resource::Wood] > 0);
    CHECK_EQ(SideAI::shortfall(s)[Resource::Gold], 0);
    const auto goal = SideAI::plan(s);
    CHECK_EQ(goal.goal, std::string("supply"));
    CHECK(goal.target == sawmill);                      // the old rule took the nearest: the gold mine
    // Wood to spare for a week: nothing pulls it, and the nearer mine comes first again.
    holdOnly(s, Resource::Wood, 1000);
    CHECK_EQ(SideAI::shortfall(s)[Resource::Wood], 0);
    const auto plain = SideAI::plan(s);
    CHECK_EQ(plain.goal, std::string("capture"));
    CHECK(plain.target == goldMine);
}

SUITE("SideAI — short of a material it earns none of, with gold to spare, it builds the marketplace first") {
    auto s = started(field(), 7, allAI());
    if (!s.started()) return;
    const BuildingDef* market = marketOf(s, s.townRoster(kWest));
    REQUIRE(market != nullptr);
    REQUIRE(market->requires.empty());
    REQUIRE(!s.hasMarket());
    ResourcePool held = market->cost;                   // its materials and no more
    held[Resource::Gold] = 100000;
    for (int i = 0; i < RESOURCE_COUNT; ++i) holdOnly(s, static_cast<Resource>(i), held.amounts[i]);
    bool unearned = false;
    for (int i = 0; i < RESOURCE_COUNT; ++i)
        unearned |= i != static_cast<int>(Resource::Gold) && SideAI::shortfall(s).amounts[i] > 0 && s.dailyIncome().amounts[i] <= 0;
    REQUIRE(unearned);
    CHECK_EQ(SideAI::nextBuilding(s, kWest), market->id);   // the old order: the hall that pays gold
    // Gold for the marketplace and not for what it lacks: the build order as before.
    holdOnly(s, Resource::Gold, market->cost[Resource::Gold]);
    CHECK(SideAI::nextBuilding(s, kWest) != market->id);
}

SUITE("SideAI — no dwelling whose troops cost a material it neither earns nor can buy, unless a week of them is held") {
    auto s = started(field(), 7, allAI());
    if (!s.started()) return;
    const std::string roster = s.townRoster(kWest);
    const TownState* town = s.town(kWest);
    REQUIRE(town != nullptr);
    // The first dwelling of the build order still to build whose troops cost one material, which its chain also costs.
    const BuildingDef* dwelling = nullptr;
    const UnitType* troops = nullptr;
    Resource material = Resource::Gold;
    for (const auto& id : SideAI::buildOrder(s, roster)) {
        const BuildingDef* b = s.resources().building(id);
        const UnitType* u = b ? s.resources().unit(b->unlocks) : nullptr;
        if (!u || town->buildings.count(id)) continue;
        bool ok = true;
        for (const auto& need : b->requires) ok &= town->buildings.count(need) > 0;
        int kinds = 0;
        for (int i = 1; i < RESOURCE_COUNT; ++i)
            if (u->cost.amounts[i] > 0) { ++kinds; material = static_cast<Resource>(i); }
        if (ok && kinds == 1 && b->cost[material] > 0) { dwelling = b; troops = u; break; }
    }
    REQUIRE(dwelling != nullptr);
    REQUIRE(troops->weeklyGrowth > 0);
    // Everything ahead of it in the order stands or cannot be paid: build what pays in gold alone.
    for (const auto& id : SideAI::buildOrder(s, roster)) {
        if (id == dwelling->id) break;
        const BuildingDef* b = s.resources().building(id);
        bool goldOnly = true;
        for (int i = 1; i < RESOURCE_COUNT; ++i) goldOnly &= b->cost.amounts[i] == 0;
        if (goldOnly && !town->buildings.count(id) && s.buildBlocker(kWest, id).find("Needs") == std::string::npos) {
            s.give(b->cost);
            CHECK(!s.build(kWest, id));
            break;                                       // one a day: the hall
        }
    }
    for (int i = 1; i < RESOURCE_COUNT; ++i) holdOnly(s, static_cast<Resource>(i), 0);
    holdOnly(s, material, dwelling->cost[material]);    // the building's material, not one recruit's
    holdOnly(s, Resource::Gold, 100000);
    REQUIRE(s.dailyIncome()[material] == 0);
    REQUIRE(!s.hasMarket());
    CHECK(SideAI::nextBuilding(s, kWest) != dwelling->id);   // the old rule built it
    // A week of its troops held beyond the building: it is built.
    holdOnly(s, material, dwelling->cost[material] + troops->cost[material] * troops->weeklyGrowth);
    CHECK_EQ(SideAI::nextBuilding(s, kWest), dwelling->id);
}

SUITE("SideAI — an enemy seen days ago is reckoned grown: the push it would make on the day is not made a week on") {
    auto s = started(field({2, 0}, {3, -3}), 5, Options{{"ai", "human"}});
    if (!s.started()) return;
    s.travel({1, 0});                                      // a look round: the enemy hero and its town in sight
    REQUIRE(s.heroSeen(1) != nullptr);
    REQUIRE(s.siteSeen(kEast) != nullptr);
    s.travel({-4, 0});                                     // out of sight of both
    REQUIRE(!s.isVisible(kEast) && !s.isVisible(s.side(1).hero.pos));
    holdOnly(s, Resource::Gold, 0);                        // no recruits to ride home for
    const auto start = s.army();
    int least = 0;                                         // the least army that pushes on the day (in eighths of the start)
    for (int k = 1; k <= 960 && !least; ++k) {
        s.setArmy(eighths(start, k));
        if (SideAI::plan(s).goal == "push") least = k;
    }
    REQUIRE(least > 0);
    s.setArmy(eighths(start, least));
    const int seenOn = s.heroSeen(1)->day;
    for (int day = 0; day < 7; ++day) {                     // a week on, nothing seen since
        asSide(s, 0, [&] { s.endTurn(); });
        asSide(s, 1, [&] { s.endTurn(); });
        asSide(s, 0, [&] { holdOnly(s, Resource::Gold, 0); });
    }
    REQUIRE(s.heroSeen(1)->day == seenOn);
    REQUIRE(s.week() < SideAI::BOLD_WEEK);
    REQUIRE(sameArmy(s.army(), eighths(start, least)));
    CHECK(SideAI::plan(s).goal != "push");                 // the old rule pushed on the week-old sighting
    s.setArmy(eighths(start, least * 4));                  // an army that beats the grown enemy still pushes
    CHECK_EQ(SideAI::plan(s).goal, std::string("push"));
}

SUITE("SideAI — a mine taken back by a stronger enemy hero waiting beside it is not ridden for again") {
    WorldMap map = roads();
    const HexCoord mineCell{-6, 0};
    map.placeObject({mineCell, ObjType::GoldMine, "Road Mine", 0, ""});
    auto s = started(std::move(map), 3, Options{{"ai", "human"}});
    if (!s.started()) return;
    walk(s, {-8, 0});
    asSide(s, 1, [&] { s.setArmy(times(s.army(), 200)); });
    for (int day = 0; day < 6 && s.owner(mineCell) != s.side(1).faction; ++day) {   // the enemy marches down the road and takes it
        asSide(s, 1, [&] { s.travel(mineCell); s.endTurn(); });
        asSide(s, 0, [&] { s.endTurn(); });
    }
    REQUIRE(s.owner(mineCell) == s.side(1).faction);
    asSide(s, 1, [&] { s.travel({-4, 0}); s.endTurn(); });  // and stands beside it
    asSide(s, 0, [&] { holdOnly(s, Resource::Gold, 0); s.setArmy(times(s.army(), 5)); });
    REQUIRE(s.heroPos() == HexCoord(-8, 0));
    REQUIRE(s.isVisible(mineCell) && s.isVisible({-4, 0}));
    REQUIRE(s.side(1).hero.pos == HexCoord(-4, 0));
    REQUIRE(SideAI::judge(s, s.defenceAt({-4, 0})).wins * 2 < SideAI::TRIALS);
    const auto goal = SideAI::plan(s);
    CHECK(!(goal.target == mineCell));                     // the old rule rode for it, to lose it again
    // The enemy hero weak: the mine is worth the ride.
    asSide(s, 1, [&] { s.setArmy({{s.army().front().id, 1}}); s.endTurn(); });
    asSide(s, 0, [] {});
    const auto weak = SideAI::plan(s);
    CHECK(weak.target == mineCell || weak.target == HexCoord(-4, 0));
}

// ── Traps: states built to tempt the computer into a fight or a march a player
// would refuse. (a) and (d) it refuses by the rules it has; (b) and (c) it walks
// into ((c) only once the sighting is old) unless Rules::wary is on, which is
// off: head to head on Wide River (skirmish_sim --side0 today,+wary, 2026-11-17)
// it won no clearly larger share than the rules without it.
namespace {

// An open radius-14 field: holds at (-12,0) and (12,0); the heroes set out from `a` and `b`.
const HexCoord kOpenWest{-12, 0}, kOpenEast{12, 0};
WorldMap open(const HexCoord& a = kOpenWest, const HexCoord& b = kOpenEast) {
    WorldMap map;
    map.clear(14);
    map.placeObject({kOpenWest, ObjType::Town, "West Hold", 1, ""});
    map.placeObject({kOpenEast, ObjType::Town, "East Hold", 3, ""});
    map.setSkirmishSides({{a, "cruths"}, {b, "symmachy"}});
    return map;
}

// `side`'s hero rides to `to` by hand, a day at a time (the other side passes).
void ride(AdventureSession& s, int side, const HexCoord& to) {
    for (int day = 0; day < 12 && s.side(side).hero.pos != to; ++day) {
        asSide(s, side, [&] { s.travel(to); });
        if (s.side(side).hero.pos != to) { asSide(s, side, [&] { s.endTurn(); }); asSide(s, 1 - side, [&] { s.endTurn(); }); }
    }
}

// Side 0 plays by `rules` while this lives (SideAI::sideRules is the bench's; the game never sets it).
struct SideRules {
    explicit SideRules(const SideAI::Rules& rules) { SideAI::sideRules[0] = rules; }
    ~SideRules() { SideAI::sideRules.clear(); }
};

SideAI::Rules wary() { SideAI::Rules r; r.wary = true; return r; }

// Side 0's turns, `days` of them (side 1 passes): whether its hero ever stepped
// nearer `foe` than it stood, within a day's ride of it (THREAT_RANGE), anywhere
// but in a town of its own.
bool stepsNear(AdventureSession& s, const HexCoord& foe, int days) {
    bool near = false;
    for (int day = 0; day < days; ++day) {
        asSide(s, 0, [&] {
            for (int n = 0; n < 400; ++n) {
                int was = s.heroPos().distanceTo(foe);
                const auto step = SideAI::step(s);
                for (const auto& c : step.path) {
                    const bool shelter = c == kOpenWest;
                    near |= !shelter && c.distanceTo(foe) <= SideAI::THREAT_RANGE && c.distanceTo(foe) < was;
                    was = c.distanceTo(foe);
                }
                if (step.status != SideAI::Status::Acted) break;
            }
        });
        asSide(s, 1, [&] { s.endTurn(); });
    }
    return near;
}

} // namespace

SUITE("SideAI trap (a) — the bait: a weak hero in a strong garrisoned town is left alone; beside it, it is ridden down and the town is not stormed") {
    for (const bool inside : {true, false}) {
        auto s = started(open({8, 0}, kOpenEast), 5, allAI());
        if (!s.started()) return;
        asSide(s, 1, [&] {                                     // the host stays in the garrison; a lone rider holds the gate
            const auto host = times(s.army(), 30);
            s.setArmy(host);
            for (const auto& st : host) s.transfer(kOpenEast, st.id, st.count, true);
            s.setArmy({{host.front().id, 2}});
            if (!inside) s.travel({11, 0});
            s.endTurn();
        });
        asSide(s, 0, [] {});
        const HexCoord bait = s.side(1).hero.pos;
        REQUIRE(s.isVisible(bait) && s.isVisible(kOpenEast));
        REQUIRE(SideAI::judge(s, s.defenceAt(kOpenEast)).wins == 0);
        const auto goal = SideAI::plan(s);
        if (inside) {
            CHECK(goal.goal != "attack");
            CHECK(!(goal.target == kOpenEast));
            continue;
        }
        REQUIRE(SideAI::judge(s, s.defenceAt(bait)).wins == SideAI::TRIALS);
        CHECK_EQ(goal.goal, std::string("attack"));
        CHECK(goal.target == bait);
        bool fought = false, stormed = false;
        for (int n = 0; n < 60; ++n) {
            const auto step = SideAI::step(s);
            if (step.action == "battle") { if (fought) stormed = true; fought = true; }
            if (step.status != SideAI::Status::Acted) break;
        }
        CHECK(fought);
        CHECK(!stormed);                                       // one battle: the bait's
        CHECK_EQ(s.owner(kOpenEast), s.side(1).faction);
        CHECK(!s.side(0).heroBeaten);
    }
}

SUITE("SideAI trap (b) — the lure: an empty enemy town far off, a stronger host 12 hexes from home; wary, it does not ride past the host") {
    for (const bool careful : {false, true}) {
        WorldMap map = open();
        const HexCoord post{-2, 0}, host{0, 0};               // a mine of its own that keeps watch on the middle
        map.placeObject({post, ObjType::GoldMine, "Middle Mine", 0, ""});
        auto s = started(std::move(map), 5, Options{{"ai", "human"}});
        if (!s.started()) return;
        asSide(s, 1, [&] {                                     // the east side hires every recruit and rides off north
            ResourcePool purse;
            purse.amounts.fill(1000);
            purse[Resource::Gold] = 200000;
            s.give(purse);
            for (const auto& st : pool(s, kOpenEast)) s.recruit(kOpenEast, st.id, st.count);
            s.setArmy(times(s.army(), 10));
            s.travel({4, -8});
            s.endTurn();
        });
        ride(s, 0, {8, 0});                                    // a look at the empty east hold
        REQUIRE(s.siteSeen(kOpenEast) != nullptr && s.siteSeen(kOpenEast)->army.empty());
        ride(s, 0, post);
        ride(s, 0, kOpenWest);
        asSide(s, 0, [&] { s.endTurn(); });
        asSide(s, 1, [&] { s.travel(host); s.endTurn(); });
        asSide(s, 0, [] {});
        REQUIRE(s.owner(post) == s.side(0).faction);
        REQUIRE(s.heroSeen(1) && s.heroSeen(1)->day == s.day() && s.heroSeen(1)->pos == host);   // seen from the mine today
        REQUIRE(SideAI::judge(s, s.defenceAt(host)).wins == 0);
        REQUIRE(host.distanceTo(kOpenWest) > SideAI::THREAT_RANGE);                              // no threat to the town by the old rule
        REQUIRE(s.week() == 1);                                                                  // the east hold is still empty
        const SideRules rules(careful ? wary() : SideAI::Rules{});
        const auto goal = SideAI::plan(s);
        if (!careful) {                                        // today's default rides for the empty hold, past the host
            CHECK_EQ(goal.goal, std::string("capture"));
            CHECK(goal.target == kOpenEast);
        } else {
            CHECK(!(goal.target == kOpenEast));
        }
        CHECK_EQ(stepsNear(s, host, 1), !careful);
    }
}

SUITE("SideAI trap (c) — a stronger host seen yesterday, out of sight today: while the sighting counts, it keeps out of its reach") {
    const HexCoord host{2, 0};
    auto s = started(open(), 5, Options{{"ai", "human"}});
    if (!s.started()) return;
    asSide(s, 1, [&] { s.setArmy(times(s.army(), 30)); s.travel(host); s.endTurn(); });
    asSide(s, 0, [&] { s.travel({-2, 0}); });                 // it sees the host
    REQUIRE(s.heroSeen(1) != nullptr && s.heroSeen(1)->pos == host);
    asSide(s, 0, [&] { s.endTurn(); });
    asSide(s, 1, [&] { s.endTurn(); });
    asSide(s, 0, [&] { s.travel({-8, 0}); });                 // the next day, back out of sight
    REQUIRE(!s.isVisible(host));
    REQUIRE(s.day() - s.heroSeen(1)->day <= SideAI::THREAT_DAYS);   // seen this morning, before it turned back
    REQUIRE(SideAI::judge(s, s.defenceAt(host)).wins == 0);
    // The rest of today and tomorrow (THREAT_DAYS): the host is a threat to its
    // town, so it rides home to muster. (Once the sighting is older it is forgotten,
    // wary or not, and the hero rides back within the host's reach: not checked.)
    CHECK(!stepsNear(s, host, 2));
    CHECK(!s.side(0).heroBeaten);
}

SUITE("SideAI trap (d) — a town just too strong once its building's bonus counts is not stormed; a little more army storms it") {
    auto s = started(open({8, 0}, kOpenEast), 5, allAI());
    if (!s.started()) return;
    std::string bonus;                                         // the roster's attack-bonus building, from the data
    asSide(s, 1, [&] {
        for (const BuildingDef* b : s.resources().buildingsFor(s.townRoster(kOpenEast)))
            if (b->attackBonus > 0) { bonus = b->id; break; }
    });
    REQUIRE(!bonus.empty());
    std::vector<std::string> chain;                            // it and its requirements, requirements first
    std::function<void(const std::string&)> add = [&](const std::string& id) {
        const BuildingDef* b = s.resources().building(id);
        if (!b || s.town(kOpenEast)->buildings.count(id) || std::find(chain.begin(), chain.end(), id) != chain.end()) return;
        for (const auto& need : b->requires) add(need);
        chain.push_back(id);
    };
    add(bonus);
    for (const auto& id : chain)                               // one a day, the east side paying
        asSide(s, 1, [&] { s.give(s.resources().building(id)->cost); CHECK(!s.build(kOpenEast, id)); s.endTurn(); });
    asSide(s, 1, [&] { s.travel({12, 5}); s.endTurn(); });     // its hero away: the recruits hold the town
    asSide(s, 0, [] {});
    REQUIRE(s.isVisible(kOpenEast));
    REQUIRE(s.week() < SideAI::BOLD_WEEK);
    const auto defence = s.defenceAt(kOpenEast);
    REQUIRE(!defence.army.empty());
    REQUIRE(defence.bonus.attack > 0);
    AdventureSession::BattleSide bare;
    bare.army = defence.army;
    auto beats = [&](const AdventureSession::BattleSide& d) {
        const auto odds = SideAI::judge(s, d);
        return odds.wins == SideAI::TRIALS && odds.kept >= SideAI::SIDE_KEEP;
    };
    const auto start = s.army();
    int refused = 0, stormed = 0;                              // 32nds of the start: beats the bare stacks only; beats the town
    for (int k = 1; k <= 3840 && !(refused && stormed); ++k) {
        std::vector<Stack> army = start;
        for (auto& st : army) st.count = std::max(1, st.count * k / 32);
        s.setArmy(army);
        if (!refused && beats(bare) && !beats(defence)) {
            refused = k;
            CHECK(SideAI::plan(s).goal != "attack");
            CHECK(!(SideAI::plan(s).target == kOpenEast));
        }
        if (refused && !stormed && beats(defence)) {
            stormed = k;
            CHECK_EQ(SideAI::plan(s).goal, std::string("attack"));
            CHECK(SideAI::plan(s).target == kOpenEast);
        }
    }
    CHECK(refused > 0);
    CHECK(stormed > refused);
}
