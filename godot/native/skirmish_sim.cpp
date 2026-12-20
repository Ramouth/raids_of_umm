// skirmish_sim — the map skirmish's balance bench: SideAI plays every side of a
// skirmish map, seeded, many times, with no window and no human.
//
//   skirmish_sim <data_dir> <map.json> [games] [options]
//       Plays `games` wars (default 20) on the map, game g with seed --seed + g.
//       Prints one line per game (winner, days, and each side's towns, mines and
//       army power at the end: hero and garrisons, AdventureSession::power()),
//       then a summary: wins by side index (the start position) and by roster,
//       draws (no winner when the day limit came) and the mean length.
//
// Options: --seed N          first seed (default 1)
//          --days N          day limit (default 84: twelve weeks)
//          --encounters F    the map's guards and pickups (default: <map>.encounters.json if it exists)
//          --swap            play every seed a second time with the rosters swapped
//                            round the start positions (side i plays side i+1's
//                            roster), and print each half and both together. A
//                            side index that wins either way has the better
//                            start; a roster that wins either way is the stronger
//                            faction. A town the map gives a roster ("kind") is
//                            swapped the same way, so each start keeps a home
//                            town of the roster that starts there.
//          --mirror R        every side plays roster R (and every town the map gives a
//                            side's roster is R's): the start position alone is measured
//          --pool-cap C      how much of a town's unhired recruits defend it
//                            (AdventureSession::SkirmishOptions::poolCap): none (the
//                            game's rule, the default), week, week_t3 or off
//          --without RULE    play without one of SideAI's rules (SideAI::Rules), to
//                            measure what it is worth: needs, market, dwellings,
//                            stale or retake; --with build_trade turns the
//                            market's purchases for buildings on. Repeatable.
//          --side<N> P       side N (a start position) plays by policy P (SideAI::policyNamed:
//                            today, noneeds, base, with ",-rule"/",+rule" toggles); every
//                            other side by the global rules. Each game line then names
//                            each side's policy, and the summary counts wins by policy.
//          --alternate       play every game (and its --swap twin) a second time with the
//                            policies moved one side on (side i plays side i-1's): with
//                            --swap, each policy plays each start with each roster
//          --tail            the long tail: after a side's first entry into the enemy half,
//                            its turns by the goal of its first march (none: "stay"), its
//                            battles by the goal that led to them, and how often a mine,
//                            dwelling or town changed hands (and how often back to the
//                            side that held it before), with the days from the first
//                            entry (either side's) to the end
//          --trace           every step of every side, to stderr (with the army's power after
//                            a battle, and at a turn's end the purse, the army's power and
//                            the recruits on offer at the side's sites)
//
// Also printed: how often a side ends its turn with recruits left unbought in a
// town of its own (they defend it: AdventureSession "Versus"), and their mean
// power() then, and the day a side's hero first stood in the enemy half (a hex
// nearer another side's start than its own; mean over the sides that ever did),
// the mean gold a side holds as its turn ends, and the mean army power (hero and
// garrisons) of the sides still standing at the end of their turns on days 14, 21 and 28,
// and how often a side ends its turn holding none of a material (wood, stone,
// obsidian, crystal) that a recruit on offer at a site of its own costs, and
// the hall (AdventureSession "The hall"), per side-game: special characters
// hired, revived, fallen and gone for want of pay, days a character went unpaid,
// and the gold spent on hire prices, wages and revive fees (Side::HallLedger).
//
// The same arguments always print the same lines.
#include "adventure/SideAI.h"
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <algorithm>
#include <cctype>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

int usage() {
    std::cerr << "usage: skirmish_sim <data_dir> <map.json> [games] [--seed N] [--days N] [--encounters F] [--swap] [--mirror R] [--pool-cap none|week|week_t3|off] [--without RULE] [--with build_trade] [--side<N> POLICY] [--alternate] [--tail] [--trace]\n";
    return 2;
}

struct SideEnd { std::string roster; int towns = 0, mines = 0; double power = 0; std::string policy; };
constexpr int CHECK_DAYS[] = {14, 21, 28};    // the days the armies are weighed
constexpr int CHECKS = 3;

struct Game { int winner = -1; int days = 0; std::vector<SideEnd> sides; int turns = 0, poolTurns = 0; double poolPower = 0;
              std::vector<int> crossed;      // per side: the day it first entered the enemy half (0 = never)
              double idleGold = 0;           // gold held at the turns' ends, summed over the side-turns
              int shortTurns = 0; int shortOf[RESOURCE_COUNT] = {};   // side-turns ended with none of a material recruits on offer need
              double checkPower[CHECKS] = {}; int checked[CHECKS] = {};    // army power at the end of a side's turn on CHECK_DAYS
              Side::HallLedger hall;                                     // every side's together
              // --tail: after each side's own first entry into the enemy half
              std::map<std::string, int> tailTurns, tailBattles;         // side-turns by first march's goal; battles by goal
              int siteFlips = 0, siteFlipsBack = 0, townFlips = 0;       // after the first entry by either side
              int tailDays = 0; };                                       // days from the first entry (either side's) to the end

struct Tally {
    int games = 0, draws = 0;
    long days = 0;
    long turns = 0, poolTurns = 0;
    double poolPower = 0;
    long crossedDays = 0, crossings = 0, sideGames = 0;
    double idleGold = 0;
    long shortTurns = 0, shortOf[RESOURCE_COUNT] = {};
    double checkPower[CHECKS] = {}; long checked[CHECKS] = {};
    std::map<int, int> bySide;
    std::map<std::string, int> byRoster, byPolicy;
    Side::HallLedger hall;
    std::map<std::string, long> tailTurns, tailBattles;
    long siteFlips = 0, siteFlipsBack = 0, townFlips = 0, tailDays = 0, tailGames = 0;
    void add(const Game& g) {
        ++games;
        for (const auto& [k, n] : g.tailTurns) tailTurns[k] += n;
        for (const auto& [k, n] : g.tailBattles) tailBattles[k] += n;
        siteFlips += g.siteFlips; siteFlipsBack += g.siteFlipsBack; townFlips += g.townFlips;
        if (g.tailDays > 0) { tailDays += g.tailDays; ++tailGames; }
        hall.hired += g.hall.hired; hall.revived += g.hall.revived; hall.fell += g.hall.fell;
        hall.left += g.hall.left; hall.unpaidDays += g.hall.unpaidDays;
        hall.hireCost += g.hall.hireCost; hall.wageCost += g.hall.wageCost; hall.reviveCost += g.hall.reviveCost;
        days += g.days;
        turns += g.turns;
        poolTurns += g.poolTurns;
        poolPower += g.poolPower;
        for (const int day : g.crossed) { ++sideGames; if (day > 0) { ++crossings; crossedDays += day; } }
        idleGold += g.idleGold;
        shortTurns += g.shortTurns;
        for (int r = 0; r < RESOURCE_COUNT; ++r) shortOf[r] += g.shortOf[r];
        for (int k = 0; k < CHECKS; ++k) { checkPower[k] += g.checkPower[k]; checked[k] += g.checked[k]; }
        if (g.winner < 0) { ++draws; return; }
        ++bySide[g.winner];
        ++byRoster[g.sides[g.winner].roster];
        ++byPolicy[g.sides[g.winner].policy];
    }
    void print(const std::string& title, const std::vector<std::string>& rosters, int sideCount,
               const std::vector<std::string>& policies, bool tail) const {
        auto share = [&](int n) {
            std::ostringstream out;
            out << n << "/" << games << " (" << std::fixed << std::setprecision(0) << (games ? 100.0 * n / games : 0.0) << "%)";
            return out.str();
        };
        std::cout << title << ": " << games << " games, mean length " << std::fixed << std::setprecision(1)
                  << (games ? static_cast<double>(days) / games : 0.0) << " days, draws " << share(draws) << "\n";
        std::cout << "  by side: ";
        for (int i = 0; i < sideCount; ++i) {
            auto it = bySide.find(i);
            std::cout << (i ? ", " : "") << "side " << i << " " << share(it == bySide.end() ? 0 : it->second);
        }
        std::cout << "\n  by roster: ";
        bool first = true;
        for (const auto& roster : rosters) {
            auto it = byRoster.find(roster);
            std::cout << (first ? "" : ", ") << roster << " " << share(it == byRoster.end() ? 0 : it->second);
            first = false;
        }
        if (!policies.empty()) {
            std::cout << "\n  by policy: ";
            first = true;
            for (const auto& policy : policies) {
                auto it = byPolicy.find(policy);
                std::cout << (first ? "" : ", ") << policy << " " << share(it == byPolicy.end() ? 0 : it->second);
                first = false;
            }
        }
        std::cout << "\n  recruits left unbought at a turn's end: " << poolTurns << "/" << turns << " side-turns ("
                  << std::fixed << std::setprecision(0) << (turns ? 100.0 * poolTurns / turns : 0.0) << "%), mean power then "
                  << (poolTurns ? poolPower / poolTurns : 0.0) << "\n";
        std::cout << "  first entry into the enemy half: " << crossings << "/" << sideGames << " side-games, mean day "
                  << std::setprecision(1) << (crossings ? static_cast<double>(crossedDays) / crossings : 0.0) << "\n";
        std::cout << "  mean gold held at a turn's end: " << std::setprecision(0) << (turns ? idleGold / turns : 0.0) << "\n";
        std::cout << "  out of a material recruits on offer need at a turn's end: " << shortTurns << "/" << turns << " side-turns ("
                  << (turns ? 100.0 * shortTurns / turns : 0.0) << "%):";
        for (int r = 1; r < RESOURCE_COUNT; ++r) std::cout << " " << resourceName(static_cast<Resource>(r)) << " " << shortOf[r];
        std::cout << "\n";
        std::cout << "  mean army power (hero and garrisons) at the end of its turn on day";
        for (int k = 0; k < CHECKS; ++k)
            std::cout << (k ? ", " : " ") << CHECK_DAYS[k] << " " << (checked[k] ? checkPower[k] / checked[k] : 0.0) << " (" << checked[k] << " sides)";
        std::cout << "\n";
        const double per = sideGames ? 1.0 / sideGames : 0.0;
        std::cout << std::setprecision(2) << "  hall, per side-game: hired " << hall.hired * per << ", revived " << hall.revived * per
                  << ", fell " << hall.fell * per << ", left unpaid " << hall.left * per << ", unpaid days " << hall.unpaidDays * per
                  << std::setprecision(0) << "; gold on hire " << hall.hireCost[Resource::Gold] * per
                  << ", wages " << hall.wageCost[Resource::Gold] * per << ", revive " << hall.reviveCost[Resource::Gold] * per << "\n";
        if (!tail) return;
        long turnsAfter = 0, battlesAfter = 0;
        for (const auto& [k, n] : tailTurns) turnsAfter += n;
        for (const auto& [k, n] : tailBattles) battlesAfter += n;
        std::cout << std::setprecision(1) << "  tail: " << (tailGames ? static_cast<double>(tailDays) / tailGames : 0.0)
                  << " days from the first entry into the enemy half to the end (" << tailGames << " games); after a side's own entry, "
                  << turnsAfter << " side-turns by the first march's goal:";
        for (const auto& [k, n] : tailTurns)
            std::cout << " " << k << " " << n << " (" << std::setprecision(0) << (turnsAfter ? 100.0 * n / turnsAfter : 0.0) << "%)";
        std::cout << "\n  tail: " << battlesAfter << " battles by the goal that led to them:";
        for (const auto& [k, n] : tailBattles) std::cout << " " << k << " " << n;
        std::cout << "; sites changed hands: mines and dwellings " << siteFlips << " (back to the side that held them before "
                  << siteFlipsBack << "), towns " << townFlips << "\n";
    }
};

Game play(const WorldMap& map, const std::string& data, const std::string& encounters, uint32_t seed, int dayLimit, bool trace,
          AdventureSession::PoolCap poolCap, const std::map<int, std::pair<std::string, SideAI::Rules>>& policies) {
    struct Quiet {                   // the combat engine narrates every blow on std::cout
        std::ios::iostate was = std::cout.rdstate();
        Quiet()  { std::cout.setstate(std::ios::failbit); }
        ~Quiet() { std::cout.clear(was); }
    } quiet;
    AdventureSession s;
    AdventureSession::SkirmishOptions everyone;
    everyone.control.assign(map.skirmishSides().size(), "ai");
    everyone.poolCap = poolCap;
    if (auto err = s.startSkirmish(map.clone(), data, encounters, seed, everyone)) {
        std::cerr << "skirmish_sim: " << *err << "\n";
        std::exit(1);
    }
    SideAI::sideRules.clear();
    for (const auto& [side, policy] : policies) SideAI::sideRules[side] = policy.second;
    Game out;
    out.crossed.assign(s.sideCount(), 0);
    // --tail: each side-turn after the side's own first entry, by the goal of its
    // first march; battles by the goal of the march before them; and the sites
    // that changed hands after anyone's first entry (and back to a former holder).
    std::unordered_map<HexCoord, int> heldBy, heldBefore;
    for (const auto& [cell, ctrl] : s.control()) heldBy[cell] = ctrl.ownerFaction;
    int firstEntry = 0;
    auto tallyTail = [&](int side, int day, const std::vector<SideAI::Result>& steps) {
        for (const auto& [cell, ctrl] : s.control()) {
            const int was = heldBy.count(cell) ? heldBy[cell] : 0;
            if (ctrl.ownerFaction == was) continue;
            if (firstEntry > 0) {
                if (ctrl.objType == ObjType::Town) ++out.townFlips;
                else { ++out.siteFlips; out.siteFlipsBack += heldBefore.count(cell) && heldBefore[cell] == ctrl.ownerFaction; }
            }
            heldBefore[cell] = was;
            heldBy[cell] = ctrl.ownerFaction;
        }
        if (side < 0 || side >= s.sideCount() || out.crossed[side] <= 0 || day <= out.crossed[side]) return;
        std::string first, goal = "none";
        for (const auto& st : steps) {
            if (st.action.rfind("move ", 0) == 0) { goal = st.action.substr(5); if (first.empty()) first = goal; }
            if (st.action == "battle") ++out.tailBattles[goal];
        }
        ++out.tailTurns[first.empty() ? "stay" : first];
    };
    // A side's hero in the enemy half: nearer another side's start than its own.
    auto watchCrossing = [&](int side, int day, const std::vector<HexCoord>& cells) {
        if (side < 0 || side >= s.sideCount() || out.crossed[side] > 0) return;
        const auto& starts = map.skirmishSides();
        for (const auto& c : cells)
            for (size_t j = 0; j < starts.size(); ++j)
                if (static_cast<int>(j) != side && c.distanceTo(starts[j].start) < c.distanceTo(starts[side].start)) {
                    out.crossed[side] = day;
                    return;
                }
    };
    // A side's army: its hero's and its garrisons'.
    auto armyPower = [&](int side) {
        double power = s.power(s.army(side));
        for (const auto& [cell, ctrl] : s.control())
            if (ctrl.ownerFaction == s.side(side).faction)
                if (const auto* held = s.garrison(cell)) power += s.power(*held);
        return power;
    };
    // After a side's turn on `day`: the recruits it left on offer in the towns it
    // holds, the gold it kept, and on CHECK_DAYS its army.
    auto tallyPools = [&](int side, int day) {
        if (side < 0 || side >= s.sideCount() || s.sideDefeated(side)) return;
        out.idleGold += s.treasury(side)[Resource::Gold];
        for (int k = 0; k < CHECKS; ++k)
            if (day == CHECK_DAYS[k]) { out.checkPower[k] += armyPower(side); ++out.checked[k]; }
        bool lacking[RESOURCE_COUNT] = {};
        for (const auto& [cell, ctrl] : s.control())
            if (ctrl.ownerFaction == s.side(side).faction)
                if (const TownState* t = s.town(cell))
                    for (const auto& [id, n] : t->recruitPool)
                        if (const UnitType* u = s.resources().unit(id); u && n > 0)
                            for (int r = 1; r < RESOURCE_COUNT; ++r)
                                lacking[r] |= u->cost.amounts[r] > 0 && s.treasury(side).amounts[r] <= 0;
        bool any = false;
        for (int r = 1; r < RESOURCE_COUNT; ++r) if (lacking[r]) { any = true; ++out.shortOf[r]; }
        out.shortTurns += any;
        double left = 0;
        for (const auto& obj : s.map().objects())
            if (obj.type == ObjType::Town && s.owner(obj.pos) == s.side(side).faction)
                if (const TownState* t = s.town(obj.pos))
                    for (const auto& [id, n] : t->recruitPool)
                        if (n > 0) left += s.power({{id, n}});
        ++out.turns;
        if (left > 0) { ++out.poolTurns; out.poolPower += left; }
    };
    for (int turns = 0; s.winner() < 0 && s.day() <= dayLimit && turns < dayLimit * s.sideCount() + 8; ++turns) {
        const int acting = s.activeSide();
        const int today = s.day();
        std::vector<SideAI::Result> steps;
        if (!trace) {
            watchCrossing(acting, today, SideAI::runTurn(s, &steps).path);
            if (firstEntry == 0) for (const int day : out.crossed) if (day > 0) firstEntry = day;
            tallyPools(acting, today);
            tallyTail(acting, today, steps);
            continue;
        }
        for (int n = 0; n < 400; ++n) {
            const int day = s.day();
            const auto step = SideAI::step(s);
            std::cerr << "seed " << seed << " day " << day << " side " << step.side << ": " << step.action;
            if (!step.path.empty()) std::cerr << " -> " << step.path.back().q << "," << step.path.back().r;
            if (step.action == "battle") std::cerr << " (army power then " << std::fixed << std::setprecision(0) << s.power(s.army(acting)) << ")";
            if (step.status != SideAI::Status::Acted)   // the side's purse and army as its turn ends
            {
                const ResourcePool& purse = s.treasury(acting);
                std::cerr << " (purse";
                for (int r = 0; r < RESOURCE_COUNT; ++r) std::cerr << " " << purse.amounts[r];
                std::cerr << ", army power " << std::fixed << std::setprecision(0) << s.power(s.army(acting)) << ", on offer";
                for (const auto& obj : s.map().objects())
                    if (s.owner(obj.pos) == s.side(acting).faction)
                        if (const TownState* t = s.town(obj.pos))
                            for (const auto& [id, n] : t->recruitPool)
                                if (n > 0) std::cerr << " " << id << "*" << n << "@" << obj.pos.q << "," << obj.pos.r;
                std::cerr << ")";
            }
            std::cerr << "\n";
            watchCrossing(acting, day, step.path);
            steps.push_back(step);
            if (step.status != SideAI::Status::Acted) break;
        }
        if (firstEntry == 0) for (const int day : out.crossed) if (day > 0) firstEntry = day;
        tallyPools(acting, today);
        tallyTail(acting, today, steps);
    }
    out.winner = s.winner();
    out.days = s.day();
    if (firstEntry > 0) out.tailDays = out.days - firstEntry;
    for (int i = 0; i < s.sideCount(); ++i) {
        const Side& side = s.side(i);
        const auto policy = policies.find(i);
        out.sides.push_back({side.roster, s.townsHeld(side.faction), s.minesHeld(side.faction), armyPower(i),
                             policy == policies.end() ? "" : policy->second.first});
        const Side::HallLedger& h = s.hallLedger(i);
        out.hall.hired += h.hired; out.hall.revived += h.revived; out.hall.fell += h.fell;
        out.hall.left += h.left; out.hall.unpaidDays += h.unpaidDays;
        out.hall.hireCost += h.hireCost; out.hall.wageCost += h.wageCost; out.hall.reviveCost += h.reviveCost;
    }
    return out;
}

void report(int number, uint32_t seed, bool swapped, bool alternated, const Game& g) {
    std::cout << "game " << number << " seed " << seed << (swapped ? " swapped" : "") << (alternated ? " alternated" : "") << ": ";
    if (g.winner < 0) std::cout << "draw";
    else std::cout << "winner side " << g.winner << " (" << g.sides[g.winner].roster
                   << (g.sides[g.winner].policy.empty() ? "" : ", " + g.sides[g.winner].policy) << ")";
    std::cout << ", day " << g.days;
    for (size_t i = 0; i < g.sides.size(); ++i)
        std::cout << " | side " << i << " " << g.sides[i].roster << (g.sides[i].policy.empty() ? "" : " " + g.sides[i].policy) << ": towns " << g.sides[i].towns << " mines " << g.sides[i].mines
                  << " power " << std::fixed << std::setprecision(0) << g.sides[i].power;
    std::cout << "\n";
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) return usage();
    const std::string data = argv[1], mapPath = argv[2];
    int games = 20, dayLimit = 84;
    uint32_t firstSeed = 1;
    bool swap = false, trace = false, alternate = false, tail = false;
    std::map<int, std::pair<std::string, SideAI::Rules>> policies;   // --side<N>
    std::string encounters, mirror, poolCapName = "none";
    bool namedEncounters = false;
    std::string rulesNamed;
    for (int i = 3; i < argc; ++i) {
        const std::string arg = argv[i];
        auto value = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (arg == "--seed") firstSeed = static_cast<uint32_t>(std::strtoul(value().c_str(), nullptr, 10));
        else if (arg == "--days") dayLimit = std::atoi(value().c_str());
        else if (arg == "--encounters") { encounters = value(); namedEncounters = true; }
        else if (arg == "--swap") swap = true;
        else if (arg == "--mirror") { mirror = value(); if (mirror.empty()) return usage(); }
        else if (arg == "--pool-cap") poolCapName = value();
        else if (arg == "--trace") trace = true;
        else if (arg == "--alternate") alternate = true;
        else if (arg == "--tail") tail = true;
        else if (arg.rfind("--side", 0) == 0 && arg.size() > 6 && std::isdigit(static_cast<unsigned char>(arg[6]))) {
            const std::string name = value();
            const auto rules = SideAI::policyNamed(name);
            if (!rules) return usage();
            policies[std::atoi(arg.c_str() + 6)] = {name, *rules};
        }
        else if (arg == "--without" || arg == "--with") {
            const std::string rule = value();
            const bool on = arg == "--with";
            if (rule == "needs") SideAI::rules.needs = on;
            else if (rule == "market") SideAI::rules.market = on;
            else if (rule == "build_trade") SideAI::rules.buildTrade = on;
            else if (rule == "dwellings") SideAI::rules.dwellings = on;
            else if (rule == "stale") SideAI::rules.stale = on;
            else if (rule == "retake") SideAI::rules.retake = on;
            else if (rule == "wary") SideAI::rules.wary = on;
            else return usage();
            rulesNamed += " " + arg.substr(2) + " " + rule;
        }
        else if (!arg.empty() && arg[0] != '-') games = std::atoi(arg.c_str());
        else return usage();
    }
    if (games <= 0 || dayLimit <= 0) return usage();
    const auto poolCap = AdventureSession::poolCapNamed(poolCapName);
    if (!poolCap) return usage();
    if (!namedEncounters) {
        std::string guess = mapPath;
        if (const auto dot = guess.rfind(".json"); dot != std::string::npos) guess.replace(dot, 5, ".encounters.json");
        if (guess != mapPath && std::filesystem::exists(guess)) encounters = guess;
    }
    WorldMap map;
    if (auto err = map.loadJson(mapPath)) { std::cerr << "skirmish_sim: " << *err << "\n"; return 1; }
    if (map.skirmishSides().size() < 2) { std::cerr << "skirmish_sim: the map names no skirmish sides\n"; return 1; }
    if (!mirror.empty()) {           // one roster for every side, and for every town the map gives a side's roster
        auto sides = map.skirmishSides();
        WorldMap mirrored = map.clone();
        for (auto& side : sides) side.roster = mirror;
        mirrored.setSkirmishSides(sides);
        const auto objects = mirrored.objects();
        for (MapObjectDef obj : objects) {
            if (obj.type == ObjType::Town)
                for (const auto& side : map.skirmishSides())
                    if (obj.kind == side.roster) { obj.kind = mirror; break; }
            mirrored.placeObject(obj);
        }
        map = std::move(mirrored);
    }
    WorldMap swapped = map.clone();
    {
        auto sides = map.skirmishSides();
        for (size_t i = 0; i < sides.size(); ++i) sides[i].roster = map.skirmishSides()[(i + 1) % sides.size()].roster;
        swapped.setSkirmishSides(sides);
        // A town the map gives a roster changes hands with it: every "kind" that is a
        // side's roster becomes the roster now starting there (placed again in order).
        const auto objects = swapped.objects();
        for (MapObjectDef obj : objects) {
            if (obj.type == ObjType::Town)
                for (size_t i = 0; i < sides.size(); ++i)
                    if (obj.kind == map.skirmishSides()[i].roster) { obj.kind = sides[i].roster; break; }
            swapped.placeObject(obj);
        }
    }
    std::vector<std::string> rosters;
    for (const auto& side : map.skirmishSides())
        if (std::find(rosters.begin(), rosters.end(), side.roster) == rosters.end()) rosters.push_back(side.roster);
    const int sideCount = static_cast<int>(map.skirmishSides().size());
    // Every side a policy once any is named (the others: the global rules, "today"
    // unless --without/--with changed them); --alternate moves them one side on.
    std::vector<std::string> policyNames;
    if (!policies.empty())
        for (int i = 0; i < sideCount; ++i) {
            if (!policies.count(i)) policies[i] = {rulesNamed.empty() ? "today" : "global", SideAI::rules};
            if (std::find(policyNames.begin(), policyNames.end(), policies[i].first) == policyNames.end()) policyNames.push_back(policies[i].first);
        }
    std::map<int, std::pair<std::string, SideAI::Rules>> moved;
    for (const auto& [side, policy] : policies) moved[(side + 1) % sideCount] = policy;

    std::cout << "skirmish_sim: " << map.name() << ", " << games << " games" << (swap ? " each way" : "") << ", seeds from "
              << firstSeed << ", day limit " << dayLimit << (mirror.empty() ? "" : ", mirror " + mirror)
              << (*poolCap == AdventureSession::PoolCap::None ? "" : ", pool cap " + poolCapName) << rulesNamed << (encounters.empty() ? "" : ", encounters " + encounters);
    for (const auto& [side, policy] : policies) std::cout << ", side " << side << " " << policy.first;
    std::cout << (alternate ? ", alternated" : "") << "\n";
    Tally asMade, asSwapped, both;
    for (int g = 0; g < games; ++g) {
        const uint32_t seed = firstSeed + static_cast<uint32_t>(g);
        for (const bool alt : {false, true}) {
            if (alt && !alternate) break;
            const auto& rules = alt ? moved : policies;
            const Game game = play(map, data, encounters, seed, dayLimit, trace, *poolCap, rules);
            report(g + 1, seed, false, alt, game);
            asMade.add(game);
            both.add(game);
            if (!swap) continue;
            const Game other = play(swapped, data, encounters, seed, dayLimit, trace, *poolCap, rules);
            report(g + 1, seed, true, alt, other);
            asSwapped.add(other);
            both.add(other);
        }
    }
    asMade.print(swap ? "as the map names the rosters" : "summary", rosters, sideCount, policyNames, tail);
    if (swap) {
        asSwapped.print("rosters swapped", rosters, sideCount, policyNames, tail);
        both.print("both together", rosters, sideCount, policyNames, tail);
    }
    return 0;
}
