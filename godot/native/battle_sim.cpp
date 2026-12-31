// battle_sim — the balance bench's command line (BattleLab): CombatAI plays
// both sides, seeded, many times.
//
//   battle_sim <data_dir> '<army>' '<guards>' [runs] [options]
//       The army on the player side against the guards. Prints the win rate,
//       average rounds, and how often a special character of the army fell.
//       --swap    play every game from both start zones as well, and print each
//                 half, the two combined, and how much the start zone is worth.
//       HOLD=1 in the environment (not with --swap): the army's special
//       characters only defend (a player who keeps them behind the line).
//
//   battle_sim <data_dir> mirror '<army>' [runs] [options]
//       The army against itself: how often the player zone's side wins, with the
//       noise to expect (two standard deviations). 50% = the start zone gives
//       nothing; a layout that is its own image (FieldSymmetry) must measure so.
//
//   battle_sim <data_dir> worth '<base army>' '<class entry>' [runs] [options]
//       What a class character is worth in gold: the extra troops G (the base
//       army's own stacks, grown in proportion) for which base + character
//       against base + G is an even fight, both sides swapped. Prints G, and
//       its spread over --repeats searches with different seeds (default 5).
//
//   battle_sim <data_dir> abilities '<army>' '<guards>' [runs] [options]
//       What the AI does with every active ability in either army: uses per
//       battle by each side, the share of battles it was used in at all, and,
//       of the carriers' turns it was not used on, why (BattleLab's AbilityUse).
//
//   battle_sim <data_dir> weights '<army>' '<guards>' [runs] [--weigh-enemy] [options]
//       One full battle and a replay without each stack on the selected side.
//       Keep the other units' deployment and initiative. See scripts/unit_weights.py.
//
//   battle_sim <data_dir> profile '<army>' '<guards>' [runs] [options]
//       Per-stack attrition, attacks and ice control in one full battle per seed.
//
//   battle_sim <data_dir> outcomes|tactics|trace '<army>' '<guards>' [runs] [options]
//       One JSON record per battle. Tactics adds paired continuations to
//       outcomes. Trace also includes each board, scored choice and event.
//       See scripts/elite_trials.py and reports/elite-trials/README.md.
//
// Armies are CombatSession's JSON: [{"id": "woad_runner", "count": 20},
//   {"id": "ushari", "level": 3, "companion": true},
//   {"class": "cruth_defender", "level": 2, "branches": ["wall"]}]   (ArmyRule: 7 slots)
// Options: --seed N (default 1)   --layout <combat_layouts.json id> (default field)
//          --abilities <file> --classes <file>   read on top of the data dir
//          --layouts <file>   layouts read instead of the data dir's (same schema)
//          --repeats N (worth, tactics, trace)
// Default runs: 200 (each way with --swap or worth).
#include "combat_session.h"
#include "combat/BattleLab.h"
#include "combat/Skirmish.h"
#include "combat/CombatAI.h"
#include "tactics_trial.h"
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <iostream>

using Json = CombatSession::Json;

namespace {

int usage() {
    std::cerr << "usage: battle_sim <data_dir> '<army>' '<guards>' [runs] [--swap] [--seed N] [--layout id]\n"
                 "                  [--abilities file] [--classes file]\n"
                 "                  [--layouts file]\n"
                 "       battle_sim <data_dir> arena [runs per side, default 20] [--seed N]\n"
                 "       battle_sim <data_dir> mirror '<army>' [runs] [...]\n"
                 "       battle_sim <data_dir> abilities '<army>' '<guards>' [runs] [...]\n"
                 "       battle_sim <data_dir> weights '<army>' '<guards>' [runs] [--weigh-enemy] [...]\n"
                 "       battle_sim <data_dir> profile|tactics|outcomes|trace '<army>' '<guards>' [runs] [--repeats N] [...]\n"
                 "       battle_sim <data_dir> worth '<base army>' '<class entry>' [runs] [--repeats N] [...]\n";
    return 2;
}

std::string percent(double rate) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(1) << rate * 100 << "%";
    return out.str();
}

void line(const char* label, const MatchTally& t) {
    std::cout << label << "win " << t.wins << "/" << t.runs << " (" << percent(t.winRate()) << ")";
    if (t.unfinished) std::cout << "  unfinished " << t.unfinished;
    std::cout << "  avg rounds " << std::fixed << std::setprecision(1) << t.avgRounds();
    if (t.specialFell) std::cout << "  a special character fell " << t.specialFell << "/" << t.runs;
    std::cout << "\n";
}

// The old plain run, with HOLD: companions of the army only defend.
int holdRun(const ResourceManager& resources, const ArmySpec& a, const ArmySpec& b, const CombatLayout& layout,
            int runs, uint32_t seed) {
    CombatArmy player, enemy;
    if (auto e = buildArmy(a, resources, true, player)) { std::cerr << *e << "\n"; return 1; }
    if (auto e = buildArmy(b, resources, false, enemy)) { std::cerr << *e << "\n"; return 1; }
    int wins = 0, fell = 0;
    long rounds = 0;
    std::cout.setstate(std::ios::failbit);
    for (int i = 0; i < runs; ++i) {
        CombatEngine engine(player, enemy, 6, seed + static_cast<uint32_t>(i), layout, &resources.abilities());
        for (int n = 0; n < 4000 && !engine.isOver(); ++n) {
            if (engine.currentTurn().isPlayer && engine.activeUnit().isSpecialCharacter && !engine.activeUnit().mad)
                engine.doDefend();
            else CombatAI::takeTurn(engine);
        }
        wins += engine.result() == CombatResult::PlayerWon;
        rounds += engine.roundNumber();
        for (const auto& u : engine.playerArmy().stacks)
            if (u.isSpecialCharacter && u.isDead()) { ++fell; break; }
    }
    std::cout.clear();
    std::cout << "win " << wins << "/" << runs << " (" << percent(double(wins) / runs) << ")  avg rounds "
              << std::fixed << std::setprecision(1) << double(rounds) / runs << "  (special characters held back)";
    if (fell) std::cout << "  a special character fell " << fell << "/" << runs;
    std::cout << "\n";
    return 0;
}

// Read exactly the same presets as the playable arena. Fail before measuring
// if a price change or a moved unit has made a preset unfair.
int arena(const ResourceManager& resources, const std::string& dir, int runs, std::optional<uint32_t> seed) {
    const auto data = Json::parse(std::ifstream(dir + "/arena.json"));
    const int budget = data.at("budget");
    const uint32_t first = seed.value_or(data.at("seed").get<uint32_t>());
    if (runs <= 0 || budget <= 0) throw std::runtime_error("Arena needs a positive budget and run count");
    std::map<std::pair<std::string, std::string>, ArmySpec> teams;
    const auto& factions = resources.battleFactions();
    for (const auto& f : factions) {
        for (const auto& [shape, entries] : data.at("armies").at(f.id).items()) {
            auto army = CombatSession::army_spec(entries);
            const auto check = Skirmish::check(army, resources, budget);
            if (!check.ok || check.left != 0)
                throw std::runtime_error(f.id + " " + shape + " costs " + std::to_string(check.cost) + ". " + check.detail);
            for (const auto& p : army.pieces) {
                const auto& owner = p.special() ? resources.scClass(p.id)->faction : resources.unit(p.id)->faction;
                if (!f.includes(owner)) throw std::runtime_error(p.id + " does not belong to " + f.id);
            }
            teams[{f.id, shape}] = std::move(army);
        }
    }
    std::cout << "layout,shape,army_a,army_b,seed,budget,side_a,runs,wins,losses,unfinished,rounds_total\n";
    for (const std::string id : data.at("layouts")) {
        const auto* layout = resources.combatLayouts().find(id);
        if (!layout || symmetryProblem(*layout)) throw std::runtime_error("Missing or uneven arena field " + id);
        for (const auto& shape : {"balanced", "focused", "combo"}) {
            for (size_t i = 0; i < factions.size(); ++i) for (size_t j = i + 1; j < factions.size(); ++j) {
                const auto& a = factions[i].id;
                const auto& b = factions[j].id;
                std::string error;
                const auto match = BattleLab::playBothSides(resources, teams.at({a, shape}), teams.at({b, shape}),
                                                            *layout, runs, first, &error);
                if (!error.empty()) throw std::runtime_error(error);
                auto row = [&](const char* side, const MatchTally& t) {
                    std::cout << id << ',' << shape << ',' << a << ',' << b << ',' << first << ',' << budget << ','
                              << side << ',' << t.runs << ',' << t.wins << ',' << t.losses << ',' << t.unfinished
                              << ',' << t.rounds << '\n';
                };
                row("player", match.asPlayer);
                row("enemy", match.asEnemy);
                std::cout.flush();
            }
        }
    }
    return 0;
}

// All outcomes here are from the selected army's perspective. The opening
// scores and damage record belong to the full battle only.
Json weights(const ResourceManager& resources, const CombatArmy& a, const CombatArmy& b,
             const CombatLayout& layout, uint32_t seed, bool side) {
    auto play = [side](CombatEngine& e) {
        e.drainEvents();
        for (int turn = 0; !e.isOver() && turn < 4000; ++turn) {
            CombatAI::takeTurn(e);
            e.drainEvents();
        }
        if (!e.isOver()) throw std::runtime_error("Unfinished unit weight trial");
        return (e.result() == CombatResult::PlayerWon) == side;
    };
    CombatEngine full(a, b, 6, seed, layout, &resources.abilities());
    const auto& units = TacticsTrial::army(full, side);
    Json rows = Json::array();
    for (const auto& unit : units) {
        rows.push_back({{"id", unit.type->id}, {"count", unit.count},
                        {"threat", CombatAI::threatOf(unit, TacticsTrial::army(full, !side))}});
    }
    const bool won = play(full);
    const auto& stats = side ? full.stats().player : full.stats().enemy;
    for (int i = 0; i < int(rows.size()); ++i) {
        CombatEngine fewer(a, b, 6, seed, layout, &resources.abilities(), TurnSlot{side, i});
        rows[i]["without"] = play(fewer);
        rows[i]["damage"] = stats.at(i).damage;
        rows[i]["taken"] = stats.at(i).damageTaken;
    }
    return {{"seed", seed}, {"won", won}, {"stacks", std::move(rows)}};
}

} // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args;
    std::string layoutId = "field", abilitiesFile, classesFile, layoutsFile;
    uint32_t seed = 1;
    int repeats = 5;
    bool swap = false, explicitSeed = false, weighEnemy = false;
    try {
        for (int i = 1; i < argc; ++i) {
            const std::string a = argv[i];
            auto value = [&] { if (i + 1 >= argc) throw std::runtime_error(a + " needs a value"); return std::string(argv[++i]); };
            if (a == "--swap") swap = true;
            else if (a == "--weigh-enemy") weighEnemy = true;
            else if (a == "--seed") { seed = static_cast<uint32_t>(std::stoul(value())); explicitSeed = true; }
            else if (a == "--layout") layoutId = value();
            else if (a == "--abilities") abilitiesFile = value();
            else if (a == "--classes") classesFile = value();
            else if (a == "--layouts") layoutsFile = value();
            else if (a == "--repeats") repeats = std::max(1, std::stoi(value()));
            else args.push_back(a);
        }
        if (args.size() >= 2 && args[1] == "arena") {
            ResourceManager resources;
            if (auto e = resources.load(args[0])) throw std::runtime_error(*e);
            return arena(resources, args[0], args.size() > 2 ? std::stoi(args[2]) : 20,
                         explicitSeed ? std::optional<uint32_t>(seed) : std::nullopt);
        }
        if (args.size() < 3) return usage();
        const bool worthMode = args[1] == "worth";
        const bool mirrorMode = args[1] == "mirror";
        const bool abilityMode = args[1] == "abilities";
        if (abilityMode && args.size() < 4) return usage();
        if (worthMode && args.size() < 4) return usage();

        ResourceManager resources;
        if (auto e = resources.load(args[0])) { std::cerr << *e << "\n"; return 1; }
        if (!abilitiesFile.empty()) if (auto e = resources.loadAbilitiesFile(abilitiesFile)) { std::cerr << *e << "\n"; return 1; }
        if (!classesFile.empty())   if (auto e = resources.loadScClassesFile(classesFile))   { std::cerr << *e << "\n"; return 1; }
        CombatLayouts own;
        if (!layoutsFile.empty()) {
            std::ifstream file(layoutsFile);
            std::stringstream text;
            text << file.rdbuf();
            if (!file.is_open()) { std::cerr << "Cannot read " << layoutsFile << "\n"; return 1; }
            if (auto e = parseCombatLayouts(text.str(), own)) { std::cerr << layoutsFile << ": " << *e << "\n"; return 1; }
        }
        const CombatLayout* shape = (layoutsFile.empty() ? resources.combatLayouts() : own).find(layoutId);
        if (!shape && layoutId != "field") { std::cerr << "Unknown combat layout: " << layoutId << "\n"; return 1; }
        const CombatLayout layout = shape ? *shape : CombatLayout::field();
        std::string error;

        if (args[1] == "tactics" || args[1] == "outcomes" || args[1] == "trace" || args[1] == "weights" || args[1] == "profile") {
            if (args.size() < 4) return usage();
            CombatArmy a, b;
            if (auto err = buildArmy(CombatSession::army_spec(Json::parse(args[2])), resources, true, a)) throw std::runtime_error(*err);
            if (auto err = buildArmy(CombatSession::army_spec(Json::parse(args[3])), resources, false, b)) throw std::runtime_error(*err);
            const int runs = args.size() > 4 ? std::stoi(args[4]) : 1;
            for (int i = 0; i < runs; ++i) {
                std::cout.setstate(std::ios::failbit);
                const auto row = args[1] == "weights"
                    ? weights(resources, a, b, layout, seed + i, !weighEnemy)
                    : args[1] == "profile" ? TacticsTrial::profile(resources, a, b, layout, seed + i)
                    : TacticsTrial::play(resources, a, b, layout, seed + i, args[1] == "outcomes" ? 0 : repeats, args[1] == "trace");
                std::cout.clear();
                std::cout << row.dump() << '\n';
            }
            return 0;
        }

        if (worthMode) {
            const ArmySpec base = CombatSession::army_spec(Json::parse(args[2]));
            const ArmySpec one = CombatSession::army_spec(Json::array({Json::parse(args[3])}));
            const int runs = args.size() > 4 ? std::stoi(args[4]) : 200;
            if (one.pieces[0].kind != ArmyPiece::Kind::ClassCharacter) { std::cerr << "worth prices a class entry: {\"class\", \"level\", \"branches\"}\n"; return 1; }
            const SCClassDef* cls = resources.scClass(one.pieces[0].id);
            if (!cls) { std::cerr << "Unknown special character class: " << one.pieces[0].id << "\n"; return 1; }
            std::cout << "worth of " << cls->id << " (" << cls->faction << " " << cls->style << ", level " << one.pieces[0].level
                      << ") beside a base army of " << base.gold(resources) << " gold, layout " << layout.id << " "
                      << layout.width << "x" << layout.height << ", " << runs << " battles each way per step\n";
            std::vector<double> found;
            for (int k = 0; k < repeats; ++k) {
                const WorthResult w = BattleLab::worth(resources, base, one.pieces[0], layout, runs, seed + 100003u * k, &error);
                if (!error.empty()) { std::cerr << error << "\n"; return 1; }
                std::cout << "  seed " << seed + 100003u * k << ": " << (w.bounded ? "" : "more than ") << w.gold << " gold  (win rate there "
                          << percent(w.winRate) << ", " << w.battles << " battles)\n";
                found.push_back(w.gold);
            }
            double mean = 0, lo = found[0], hi = found[0], var = 0;
            for (double g : found) { mean += g; lo = std::min(lo, g); hi = std::max(hi, g); }
            mean /= found.size();
            for (double g : found) var += (g - mean) * (g - mean);
            const double sd = found.size() > 1 ? std::sqrt(var / (found.size() - 1)) : 0;
            std::cout << "worth " << std::lround(mean) << " gold  (spread over " << found.size() << " searches: " << std::lround(lo)
                      << ".." << std::lround(hi) << ", sd " << std::lround(sd) << ");  hire price in data: "
                      << Skirmish::characterCost(*cls, 1) << " gold\n";
            return 0;
        }

        if (abilityMode) {
            const ArmySpec army = CombatSession::army_spec(Json::parse(args[2]));
            const ArmySpec guards = CombatSession::army_spec(Json::parse(args[3]));
            const int runs = args.size() > 4 ? std::stoi(args[4]) : 200;
            const AbilityTally t = BattleLab::abilityUse(resources, army, guards, layout, runs, seed, &error);
            if (!error.empty()) { std::cerr << error << "\n"; return 1; }
            std::cout << "ability use, layout " << layout.id << " " << layout.width << "x" << layout.height << ", " << t.battles
                      << " battles (uses per battle; share of battles with a use; of the carriers' turns without one, why)\n";
            for (const auto& [id, u] : t.byId) {
                const double n = std::max(1, t.battles), idle = std::max(1, u.turns - u.total());
                std::cout << "  " << std::left << std::setw(20) << id << std::right << std::fixed << std::setprecision(2)
                          << " army " << u.uses[0] / n << " (" << percent(u.battles[0] / n) << ")"
                          << "  guards " << u.uses[1] / n << " (" << percent(u.battles[1] / n) << ")"
                          << "  | cooldown " << percent(u.onCooldown / idle) << " engaged " << percent(u.engaged / idle)
                          << " no target " << percent(u.noTarget / idle) << " worthless " << percent(u.worthless / idle)
                          << " outscored " << percent(u.outscored / idle) << "\n";
            }
            return 0;
        }

        if (mirrorMode) {
            const ArmySpec army = CombatSession::army_spec(Json::parse(args[2]));
            const int runs = args.size() > 3 ? std::stoi(args[3]) : 1000;
            const MatchTally t = BattleLab::playMatch(resources, army, army, layout, runs, seed, &error);
            if (!error.empty()) { std::cerr << error << "\n"; return 1; }
            const auto wrong = symmetryProblem(layout);
            const double noise = 2 * std::sqrt(0.25 / std::max(1, t.runs));
            std::cout << "mirror match, layout " << layout.id << " " << layout.width << "x" << layout.height
                      << (wrong ? " (NOT its own image: " + *wrong + ")" : " (its own image)") << ", " << t.runs
                      << " battles: the player zone's side wins " << percent(t.winRate()) << " (+-" << percent(noise)
                      << " is noise";
            if (t.unfinished) std::cout << "; " << t.unfinished << " unfinished";
            std::cout << "), avg rounds " << std::fixed << std::setprecision(1) << t.avgRounds() << "\n";
            return 0;
        }

        const ArmySpec army = CombatSession::army_spec(Json::parse(args[1]));
        const ArmySpec guards = CombatSession::army_spec(Json::parse(args[2]));
        const int runs = args.size() > 3 ? std::stoi(args[3]) : 200;
        if (std::getenv("HOLD") && !swap) return holdRun(resources, army, guards, layout, runs, seed);
        if (!swap) {
            const MatchTally t = BattleLab::playMatch(resources, army, guards, layout, runs, seed, &error);
            if (!error.empty()) { std::cerr << error << "\n"; return 1; }
            line("", t);
            return 0;
        }
        const SideSwap s = BattleLab::playBothSides(resources, army, guards, layout, runs, seed, &error);
        if (!error.empty()) { std::cerr << error << "\n"; return 1; }
        line("army in the player zone: ", s.asPlayer);
        line("army in the enemy zone:  ", s.asEnemy);
        std::cout << "combined: army wins " << percent(s.combined()) << " over " << 2 * runs << " battles;  the player zone's side wins "
                  << percent(s.playerSideRate()) << " (50% = the start zone gives nothing)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "battle_sim: " << e.what() << "\n";
        return 1;
    }
}
