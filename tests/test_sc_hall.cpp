// test_sc_hall.cpp — the hall: special characters (sc_classes.json) hired in a
// skirmish for a price and a daily wage, unpaid wages (morale, then they leave),
// the fallen waiting at the hall to be revived, the seven-slot army, saves, and
// the computer hiring and paying. Uses tests/fixtures/versus_map.json (West Hold:
// cruths, East Hold: symmachy) and a copy of data/ whose halls carry
// "hiresSpecials" (and, for some suites, other hall prices and rules).
#include "test_runner.h"
#include "adventure/AdventureSession.h"
#include "adventure/SideAI.h"
#include "combat/ArmySpec.h"
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>

namespace {

namespace fs = std::filesystem;
using Json = Scenario::Json;
using Stack = AdventureSession::Stack;
using Offer = AdventureSession::HallOffer;

const char* kMap = "tests/fixtures/versus_map.json";
const HexCoord kWest{-5, 0}, kEast{5, 0};
const char* kHalls[] = {"champions_hearth", "sym_captains_hall"};

// data/ with both factions' halls marked "hiresSpecials"; `patch` may change the
// classes file further (its root, parsed).
std::string hallData(const std::string& name, const std::function<void(Json&)>& patch = nullptr) {
    const fs::path dir = fs::temp_directory_path() / ("umm_sc_hall_" + name);
    fs::create_directories(dir);
    for (const auto& entry : fs::directory_iterator("data"))
        if (entry.is_regular_file())
            fs::copy_file(entry.path(), dir / entry.path().filename(), fs::copy_options::overwrite_existing);
    Json buildings = Json::parse(std::ifstream("data/buildings.json"));
    for (auto& b : buildings["buildings"])
        for (const char* hall : kHalls) if (b.value("id", "") == hall) b["hiresSpecials"] = true;
    std::ofstream(dir / "buildings.json") << buildings.dump();
    Json classes = Json::parse(std::ifstream("data/sc_classes.json"));
    if (patch) patch(classes);
    std::ofstream(dir / "sc_classes.json") << classes.dump();
    return dir.string();
}

Json& classIn(Json& classes, const std::string& id) {
    for (auto& c : classes["classes"]) if (c.value("id", "") == id) return c;
    throw std::runtime_error("no class " + id);
}

AdventureSession skirmish(const std::string& data, std::vector<std::string> control = {"human", "human"}) {
    AdventureSession s;
    AdventureSession::SkirmishOptions options;
    options.control = std::move(control);
    auto err = s.startSkirmish(kMap, data, "", 7, options);
    if (err) std::cerr << "  " << *err << "\n";
    CHECK(!err);
    return s;
}

ResourcePool plenty() {
    ResourcePool p;
    for (auto& n : p.amounts) n = 100000;
    return p;
}

// Every side ends its turn once: the day turns, side 0 is active again.
void nextDay(AdventureSession& s) {
    const int day = s.day();
    for (int n = 0; n < s.sideCount() && s.day() == day; ++n) CHECK(s.endTurn().error.empty());
    CHECK_EQ(s.day(), day + 1);
    CHECK_EQ(s.activeSide(), 0);
}

// The active side builds the hall of `town`'s roster (and what it needs), a day at a time.
void raiseHall(AdventureSession& s, const HexCoord& town) {
    s.give(plenty());
    std::string hall;
    for (const BuildingDef* b : s.resources().buildingsFor(s.townRoster(town))) if (b->hiresSpecials) hall = b->id;
    REQUIRE(!hall.empty());
    for (int guard = 0; guard < 20 && !s.hasHall(town); ++guard) {
        std::function<bool(const std::string&)> raise = [&](const std::string& id) {
            if (s.town(town)->buildings.count(id)) return false;
            for (const auto& need : s.resources().building(id)->requires) if (raise(need)) return true;
            return !s.build(town, id);
        };
        if (!raise(hall)) {
            const int side = s.activeSide();
            for (int n = 0; n < s.sideCount(); ++n) s.endTurn();
            REQUIRE(s.activeSide() == side);
        }
    }
    REQUIRE(s.hasHall(town));
}

const Offer* offerFor(const std::vector<Offer>& offers, const std::string& id) {
    for (const auto& o : offers) if (o.id == id) return &o;
    return nullptr;
}

const Side::Special* riding(const AdventureSession& s, const std::string& id) {
    for (const auto& sc : s.specials()) if (sc.id == id) return &sc;
    return nullptr;
}

const Side::Special* backAtHall(const AdventureSession& s, const std::string& id) {
    for (const auto& sc : s.atHall()) if (sc.id == id) return &sc;
    return nullptr;
}

// `n` troop stacks of different kinds, one soldier each.
std::vector<Stack> kinds(const AdventureSession& s, int n) {
    std::vector<Stack> out;
    for (const UnitType* u : s.resources().unitsByTier())
        if (!u->isCompanion() && u->weeklyGrowth > 0 && static_cast<int>(out.size()) < n) out.push_back({u->id, 1});
    REQUIRE(static_cast<int>(out.size()) == n);
    return out;
}

void drain(AdventureSession& s, Resource r) {
    ResourcePool less;
    less[r] = -s.treasury()[r];
    s.give(less);
}

} // namespace

SUITE("Hall — hire at the town's hall: its classes, the price, two at most, the seven slots") {
    const std::string data = hallData("hire");
    auto s = skirmish(data);
    if (!s.started()) return;
    CHECK(s.hallOffer(kWest).empty());                          // no hall yet
    CHECK(s.hireSpecial(kWest, "cruth_defender").has_value());
    raiseHall(s, kWest);
    const auto offers = s.hallOffer(kWest);
    CHECK_EQ(static_cast<int>(offers.size()), 2);                // the town's roster's four classes
    for (const auto& o : offers) CHECK_EQ(s.resources().scClass(o.id)->faction, std::string("cruths"));
    const SCClassDef* defender = s.resources().scClass("cruth_defender");
    const Offer* o = offerFor(offers, "cruth_defender");
    REQUIRE(o != nullptr);
    CHECK(o->state == Offer::State::Available);
    CHECK_EQ(o->price[Resource::Gold], defender->unit.cost[Resource::Gold]);
    CHECK_EQ(o->wage[Resource::Gold], AdventureSession::upkeepFor(1) * defender->unit.upkeep / 100);
    CHECK(o->blocker.empty());
    CHECK(s.hireSpecial(kWest, "symmachy_defender").has_value());     // not this hall's

    // Seven troop stacks fill every slot: no room for a character.
    CHECK_EQ(s.stackRoom(), ArmyRule::SLOTS);
    CHECK(s.setArmy(kinds(s, 7)).empty());
    CHECK_EQ(static_cast<int>(s.army().size()), 7);
    CHECK(s.hireSpecial(kWest, "cruth_defender").has_value());
    // Six stacks: one flexible slot is free.
    s.setArmy(kinds(s, 6));
    const int gold = s.treasury()[Resource::Gold];
    CHECK(!s.hireSpecial(kWest, "cruth_defender"));
    CHECK_EQ(s.treasury()[Resource::Gold], gold - defender->unit.cost[Resource::Gold]);
    CHECK(riding(s, "cruth_defender") != nullptr);
    CHECK_EQ(s.stackRoom(), 6);
    CHECK(offerFor(s.hallOffer(kWest), "cruth_defender")->state == Offer::State::Riding);
    CHECK(s.hireSpecial(kWest, "cruth_defender").has_value());   // one of each class
    CHECK(s.hireSpecial(kWest, "cruth_booster").has_value());    // six stacks and two characters: eight pieces
    s.setArmy(kinds(s, 5));
    CHECK(!s.hireSpecial(kWest, "cruth_booster"));
    CHECK_EQ(s.stackRoom(), 5);
    CHECK(s.hireSpecial(kWest, "cruth_changer").has_value());    // two at most
    CHECK_EQ(static_cast<int>(s.setArmy(kinds(s, 7)).size()), 2); // two kinds left out: five ride beside two characters
    CHECK_EQ(static_cast<int>(s.army().size()), 5);
    CHECK_EQ(static_cast<int>(s.battleCompanions().size()), 2);
    CHECK_EQ(s.hallLedger(0).hired, 2);

    // The other side hires its own faction's classes at its own hall, not ours.
    CHECK(s.endTurn().error.empty());
    REQUIRE(s.activeSide() == 1);
    raiseHall(s, kEast);
    for (const auto& offer : s.hallOffer(kEast)) CHECK_EQ(s.resources().scClass(offer.id)->faction, std::string("symmachy"));
    CHECK(s.hireSpecial(kEast, "cruth_defender").has_value());
    CHECK(!s.hireSpecial(kEast, "symmachy_defender"));
    // Short of the price: refused.
    for (int r = 0; r < RESOURCE_COUNT; ++r) drain(s, static_cast<Resource>(r));
    CHECK_EQ(offerFor(s.hallOffer(kEast), "symmachy_booster")->blocker, std::string("Not enough resources."));
    CHECK(s.hireSpecial(kEast, "symmachy_booster").has_value());
}

SUITE("Hall — wages after the day's income; unpaid 1 day -10%, 2 days -25%, 3 days it leaves; a paid day resets") {
    // Tarian's wage asks a crystal a day beside his gold, so it can go unpaid.
    const std::string data = hallData("wages", [](Json& c) { classIn(c, "cruth_defender")["wage"] = {{"Gold", 50}, {"Crystal", 1}}; });
    auto s = skirmish(data);
    if (!s.started()) return;
    raiseHall(s, kWest);
    s.setArmy(kinds(s, 3));
    REQUIRE(!s.hireSpecial(kWest, "cruth_defender"));
    CHECK_EQ(s.wagesPerDay()[Resource::Crystal], 1);
    CHECK_EQ(s.wagesPerDay()[Resource::Gold], 50);
    // Paid out of the day's income: no gold at the turn's end, paid all the same.
    drain(s, Resource::Gold);
    drain(s, Resource::Crystal);
    ResourcePool crystal;
    crystal[Resource::Crystal] = 1;
    s.give(crystal);
    nextDay(s);
    CHECK_EQ(riding(s, "cruth_defender")->unpaidDays, 0);
    CHECK_EQ(s.treasury()[Resource::Crystal], 0);
    CHECK_EQ(s.hallLedger(0).wageCost[Resource::Gold], 50);
    CHECK_EQ(s.hallLedger(0).wageCost[Resource::Crystal], 1);

    nextDay(s);                                                  // no crystal: unpaid
    CHECK_EQ(riding(s, "cruth_defender")->unpaidDays, 1);
    CHECK_EQ(s.moraleCut(*riding(s, "cruth_defender")), 10);
    REQUIRE(!s.battleCompanions().empty());
    CHECK_EQ(s.battleCompanions().front().moraleCut, 10);        // it still fights, cut
    CHECK_EQ(s.hallLedger(0).wageCost[Resource::Gold], 50);      // nothing paid: in full or not at all
    s.give(crystal);
    nextDay(s);                                                  // paid: the count clears
    CHECK_EQ(riding(s, "cruth_defender")->unpaidDays, 0);
    CHECK_EQ(s.moraleCut(*riding(s, "cruth_defender")), 0);

    s.grantXp(AdventureSession::xpForLevel(3));                  // level 3, its level-2 path chosen: kept when it leaves
    REQUIRE(riding(s, "cruth_defender")->level == 3);
    const auto open = s.openChoice(*riding(s, "cruth_defender"));
    REQUIRE(open.size() == 2);
    CHECK_EQ(s.fieldLevel(*riding(s, "cruth_defender")), 1);     // the path not chosen: it fights below it
    CHECK(!s.chooseBranch("cruth_defender", open[1]));
    CHECK_EQ(s.fieldLevel(*riding(s, "cruth_defender")), 2);
    const auto training = s.openChoice(*riding(s, "cruth_defender"));
    REQUIRE(training.size() == 2);
    CHECK(!s.chooseBranch("cruth_defender", training.front()));
    CHECK_EQ(s.fieldLevel(*riding(s, "cruth_defender")), 3);

    nextDay(s);
    CHECK_EQ(s.moraleCut(*riding(s, "cruth_defender")), 10);
    nextDay(s);
    CHECK_EQ(riding(s, "cruth_defender")->unpaidDays, 2);
    CHECK_EQ(s.moraleCut(*riding(s, "cruth_defender")), 25);
    nextDay(s);                                                  // the third day: gone to the hall
    CHECK(riding(s, "cruth_defender") == nullptr);
    REQUIRE(backAtHall(s, "cruth_defender") != nullptr);
    CHECK(!backAtHall(s, "cruth_defender")->fell);
    CHECK_EQ(s.hallLedger(0).left, 1);
    CHECK_EQ(s.hallLedger(0).unpaidDays, 4);
    CHECK_EQ(s.stackRoom(), ArmyRule::SLOTS);
    const Offer* again = offerFor(s.hallOffer(kWest), "cruth_defender");
    REQUIRE(again != nullptr);
    CHECK(again->state == Offer::State::Available);              // hired again at the full price, at its level
    CHECK_EQ(again->level, 3);
    CHECK_EQ(again->price[Resource::Gold], s.resources().scClass("cruth_defender")->unit.cost[Resource::Gold]);
    s.give(plenty());
    const int gold = s.treasury()[Resource::Gold];
    CHECK(!s.hireSpecial(kWest, "cruth_defender"));
    CHECK_EQ(s.treasury()[Resource::Gold], gold - again->price[Resource::Gold]);
    REQUIRE(riding(s, "cruth_defender") != nullptr);
    CHECK_EQ(riding(s, "cruth_defender")->level, 3);
    CHECK((riding(s, "cruth_defender")->branches == std::vector<std::string>{open[1], training.front()}));
    CHECK_EQ(riding(s, "cruth_defender")->unpaidDays, 0);
    CHECK(backAtHall(s, "cruth_defender") == nullptr);
}

SUITE("Hall — a morale cut takes its percent off a character's attack and defence in battle") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    auto built = [&](int cut) {
        ArmySpec spec;
        spec.pieces = {ArmyPiece::stack("levy_spearman", 10), ArmyPiece::character("cruth_defender", 1)};
        spec.pieces.back().moraleCut = cut;
        CombatArmy army;
        CHECK(!buildArmy(spec, rm, true, army));
        return army.stacks.back();
    };
    const CombatUnit paid = built(0), cut10 = built(10), cut25 = built(25);
    const int attack = paid.type->attack + paid.attackBonus, defense = paid.type->defense + paid.defenseBonus;
    CHECK_EQ(cut10.type->attack + cut10.attackBonus, attack - (attack * 10 + 50) / 100);
    CHECK_EQ(cut25.type->defense + cut25.defenseBonus, defense - (defense * 25 + 50) / 100);
    CHECK(cut25.type->attack + cut25.attackBonus < attack);
    CHECK_EQ(cut25.maxHp(), paid.maxHp());                       // only attack and defence
}

SUITE("Hall — the fallen go back to the hall, wait three days, and are revived for a fee by level") {
    const std::string data = hallData("fallen");
    auto s = skirmish(data);
    if (!s.started()) return;
    raiseHall(s, kWest);
    s.setArmy(kinds(s, 3));
    REQUIRE(!s.hireSpecial(kWest, "cruth_defender"));
    s.grantXp(AdventureSession::xpForLevel(3));
    const auto open = s.openChoice(*riding(s, "cruth_defender"));
    REQUIRE(!open.empty());
    REQUIRE(!s.chooseBranch("cruth_defender", open[0]));
    const int fellOn = s.day();
    s.companionsFell({"cruth_defender"}, false);                // fell, though the battle was won
    CHECK(riding(s, "cruth_defender") == nullptr);
    REQUIRE(backAtHall(s, "cruth_defender") != nullptr);
    CHECK(backAtHall(s, "cruth_defender")->fell);
    CHECK_EQ(backAtHall(s, "cruth_defender")->readyOn, fellOn + 3);
    const SCClassDef* cls = s.resources().scClass("cruth_defender");
    const int fee = cls->unit.cost[Resource::Gold] * 25 / 100 * 3;
    CHECK_EQ(s.reviveFee("cruth_defender", 3)[Resource::Gold], fee);
    CHECK_EQ(s.reviveFee("cruth_defender", 1)[Resource::Gold], cls->unit.cost[Resource::Gold] * 25 / 100);
    const Offer* o = offerFor(s.hallOffer(kWest), "cruth_defender");
    REQUIRE(o != nullptr);
    CHECK(o->state == Offer::State::Waiting);
    CHECK_EQ(o->daysLeft, 3);
    CHECK_EQ(o->price[Resource::Gold], fee);
    CHECK(s.reviveSpecial(kWest, "cruth_defender").has_value());   // still healing
    CHECK(s.hireSpecial(kWest, "cruth_defender").has_value());     // fallen: revive, not hire
    nextDay(s);
    nextDay(s);
    CHECK_EQ(offerFor(s.hallOffer(kWest), "cruth_defender")->daysLeft, 1);
    CHECK(s.reviveSpecial(kWest, "cruth_defender").has_value());
    nextDay(s);
    CHECK(offerFor(s.hallOffer(kWest), "cruth_defender")->state == Offer::State::Ready);
    const int gold = s.treasury()[Resource::Gold];
    CHECK(!s.reviveSpecial(kWest, "cruth_defender"));
    CHECK_EQ(s.treasury()[Resource::Gold], gold - fee);
    REQUIRE(riding(s, "cruth_defender") != nullptr);
    CHECK_EQ(riding(s, "cruth_defender")->level, 3);
    CHECK(riding(s, "cruth_defender")->branches == std::vector<std::string>{open[0]});
    CHECK_EQ(s.hallLedger(0).fell, 1);
    CHECK_EQ(s.hallLedger(0).revived, 1);
    CHECK_EQ(s.hallLedger(0).reviveCost[Resource::Gold], fee);
}

SUITE("Hall — a beaten hero's characters fall with it and wait at the hall") {
    const std::string data = hallData("beaten");
    auto s = skirmish(data);
    if (!s.started()) return;
    raiseHall(s, kWest);
    s.setArmy({{s.startingArmy("cruths").front().id, 1}});      // one soldier and a character against a defended town
    REQUIRE(!s.hireSpecial(kWest, "cruth_booster"));
    for (int day = 0; day < 6 && !s.pendingEncounter(); ++day) {
        s.travel(kEast);
        if (!s.pendingEncounter()) nextDay(s);
    }
    REQUIRE(s.pendingEncounter().has_value());
    const auto fight = s.autoResolve();
    REQUIRE(fight.has_value());
    CHECK(!fight->attackerWon);
    CHECK(s.side(0).heroBeaten);
    CHECK(riding(s, "cruth_booster") == nullptr);
    REQUIRE(backAtHall(s, "cruth_booster") != nullptr);
    CHECK(backAtHall(s, "cruth_booster")->fell);
    CHECK_EQ(s.hallLedger(0).fell, 1);
}

SUITE("Hall — the hall's rules and prices come from sc_classes.json, any resource") {
    const std::string data = hallData("rules", [](Json& c) {
        c["hall"] = {{"unpaid_cut", {20, 50}}, {"leave_days", 2}, {"revive_days", 1}, {"revive_fee_pct", 10}};
        classIn(c, "cruth_booster")["revive"] = {{"Gold", 100}, {"Crystal", 2}};
    });
    ResourceManager rm;
    REQUIRE(!rm.load(data));
    const ScHallRules& rules = rm.scHallRules();
    CHECK_EQ(rules.cutFor(0), 0);
    CHECK_EQ(rules.cutFor(1), 20);
    CHECK_EQ(rules.cutFor(2), 50);
    CHECK_EQ(rules.cutFor(5), 50);
    CHECK_EQ(rules.leaveDays, 2);
    CHECK_EQ(rules.reviveDays, 1);
    CHECK_EQ(rules.reviveFeePct, 10);
    ScHallRules defaults;                                        // the user's (2026-11-16) when the file says nothing
    CHECK(!parseScHallRules(R"({"classes": []})", "x", defaults));
    CHECK_EQ(defaults.cutFor(1), 10);
    CHECK_EQ(defaults.cutFor(2), 25);
    CHECK_EQ(defaults.leaveDays, 3);
    CHECK_EQ(defaults.reviveDays, 3);
    CHECK_EQ(defaults.reviveFeePct, 25);
    ScHallRules bad;
    CHECK(parseScHallRules(R"({"hall": {"unpaid_cut": [10, 120]}})", "x", bad).has_value());
    CHECK(parseScHallRules(R"({"hall": {"leave_days": 0}})", "x", bad).has_value());

    auto s = skirmish(data);
    if (!s.started()) return;
    CHECK_EQ(s.reviveFee("cruth_booster", 2)[Resource::Gold], 200);
    CHECK_EQ(s.reviveFee("cruth_booster", 2)[Resource::Crystal], 4);
    CHECK_EQ(s.reviveFee("cruth_defender", 2)[Resource::Gold],
             s.resources().scClass("cruth_defender")->unit.cost[Resource::Gold] * 10 / 100 * 2);
    raiseHall(s, kWest);
    s.setArmy(kinds(s, 3));
    REQUIRE(!s.hireSpecial(kWest, "cruth_booster"));
    s.companionsFell({"cruth_booster"}, true);
    nextDay(s);                                                  // one day's wait
    drain(s, Resource::Crystal);
    CHECK(s.reviveSpecial(kWest, "cruth_booster").has_value());  // the fee asks for crystal
    ResourcePool crystal;
    crystal[Resource::Crystal] = 2;
    s.give(crystal);
    CHECK(!s.reviveSpecial(kWest, "cruth_booster"));
    CHECK_EQ(s.treasury()[Resource::Crystal], 0);
}

SUITE("Hall — a save keeps the riding characters, their pay, choices, the hall and its ledger") {
    const std::string data = hallData("save", [](Json& c) { classIn(c, "cruth_defender")["wage"] = {{"Gold", 50}, {"Crystal", 1}}; });
    auto s = skirmish(data);
    if (!s.started()) return;
    raiseHall(s, kWest);
    s.setArmy(kinds(s, 5));
    REQUIRE(!s.hireSpecial(kWest, "cruth_defender"));
    REQUIRE(!s.hireSpecial(kWest, "cruth_booster"));
    s.grantXp(AdventureSession::xpForLevel(2));
    const auto open = s.openChoice(*riding(s, "cruth_booster"));
    REQUIRE(!open.empty());
    REQUIRE(!s.chooseBranch("cruth_booster", open[1]));
    drain(s, Resource::Crystal);
    nextDay(s);                                                  // the defender unpaid one day
    REQUIRE(riding(s, "cruth_defender")->unpaidDays == 1);
    s.companionsFell({"cruth_booster"}, false);                  // the booster waits at the hall
    s.setArmy(kinds(s, 6));
    REQUIRE(s.stackRoom() == 6);

    const Json saved = s.saveState();
    AdventureSession t;
    const auto err = t.loadState(saved);
    if (err) std::cerr << "  " << *err << "\n";
    REQUIRE(!err);
    REQUIRE(riding(t, "cruth_defender") != nullptr);
    CHECK_EQ(riding(t, "cruth_defender")->unpaidDays, 1);
    CHECK_EQ(t.moraleCut(*riding(t, "cruth_defender")), 10);
    CHECK_EQ(riding(t, "cruth_defender")->level, riding(s, "cruth_defender")->level);
    REQUIRE(backAtHall(t, "cruth_booster") != nullptr);
    CHECK(backAtHall(t, "cruth_booster")->fell);
    CHECK_EQ(backAtHall(t, "cruth_booster")->readyOn, backAtHall(s, "cruth_booster")->readyOn);
    CHECK_EQ(backAtHall(t, "cruth_booster")->level, 2);
    CHECK(backAtHall(t, "cruth_booster")->branches == std::vector<std::string>{open[1]});
    CHECK_EQ(t.stackRoom(), 6);
    CHECK_EQ(static_cast<int>(t.army().size()), 6);
    CHECK_EQ(t.hallLedger(0).hired, 2);
    CHECK_EQ(t.hallLedger(0).fell, 1);
    CHECK_EQ(t.hallLedger(0).unpaidDays, 1);
    CHECK_EQ(t.hallLedger(0).hireCost[Resource::Gold], s.hallLedger(0).hireCost[Resource::Gold]);
    CHECK_EQ(t.hallLedger(0).wageCost[Resource::Gold], s.hallLedger(0).wageCost[Resource::Gold]);
}

SUITE("Hall — the computer hires the class with the most strength per gold, and keeps it paid") {
    const std::string data = hallData("ai");
    auto s = skirmish(data, {"ai", "human"});
    if (!s.started()) return;
    raiseHall(s, kWest);
    s.setArmy({{s.startingArmy("cruths").front().id, 500}});    // strong: it may hire
    // What it should pick: specialPower per gold of the price and a week's wage.
    std::string best;
    double bestScore = 0;
    for (const auto& o : s.hallOffer(kWest)) {
        const double score = s.specialPower(o.id, 1) / (o.price[Resource::Gold] + 7 * o.wage[Resource::Gold]);
        if (best.empty() || score > bestScore) { best = o.id; bestScore = score; }
    }
    SideAI::Result step;
    for (int n = 0; n < 40; ++n) {
        step = SideAI::step(s);
        if (step.action.rfind("hire ", 0) == 0 || step.status != SideAI::Status::Acted) break;
    }
    CHECK_EQ(step.action, "hire " + best);
    CHECK(riding(s, best) != nullptr);

    // A whole war on Wide River: both computers build halls, hire, and never leave a wage unpaid.
    AdventureSession w;
    AdventureSession::SkirmishOptions both;
    both.control = {"ai", "ai"};
    REQUIRE(!w.startSkirmish("data/maps/skirmish_wide_river.json", data, "data/maps/skirmish_wide_river.encounters.json", 1, both));
    {
        struct Quiet { std::ios::iostate was = std::cout.rdstate(); Quiet() { std::cout.setstate(std::ios::failbit); } ~Quiet() { std::cout.clear(was); } } quiet;
        for (int turns = 0; w.winner() < 0 && w.day() <= 56 && turns < 200; ++turns) SideAI::runTurn(w);
    }
    int hired = 0, unpaid = 0, wages = 0;
    for (int i = 0; i < w.sideCount(); ++i) {
        hired += w.hallLedger(i).hired + w.hallLedger(i).revived;
        unpaid += w.hallLedger(i).unpaidDays;
        wages += w.hallLedger(i).wageCost[Resource::Gold];
        for (int r = 0; r < RESOURCE_COUNT; ++r) CHECK(w.treasury(i).amounts[r] >= 0);
    }
    std::cout << "  (Wide River seed 1 to day " << w.day() << ": " << hired << " hired or revived, " << wages << " gold in wages)\n";
    CHECK(hired >= 1);
    CHECK(wages > 0);
    CHECK_EQ(unpaid, 0);
}
