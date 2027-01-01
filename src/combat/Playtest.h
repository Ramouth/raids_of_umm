#pragma once
#include "combat/ArmySpec.h"
#include <algorithm>
#include <array>
#include <map>
#include <random>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

// The human series uses catalogue prices and troops only. Its private RNG
// never consumes initiative or damage rolls. Changing the schedule or draft
// algorithm requires a new series id so old reviews stay distinguishable.
namespace Playtest {
using Json = nlohmann::json;

struct Pool {
    struct Unit { std::string id; int cost; };
    std::vector<Unit> units;
    std::vector<bool> reachable;

    // Limit the draft to a random subset that fits even if all types are drawn.
    Pool(const Json& faction, int cap, std::mt19937& rng) : reachable(cap + 1, false) {
        for (const auto& u : faction.at("units")) {
            int cost = u.at("cost_gold");
            if (cost > 0 && cost <= cap) units.push_back({u.at("id"), cost});
        }
        for (size_t n = units.size(); n > 1; --n) std::swap(units[n - 1], units[rng() % n]);
        if (units.size() > ArmyRule::SLOTS) units.resize(ArmyRule::SLOTS);
        reachable[0] = true;
        for (const auto& u : units)
            for (int g = u.cost; g <= cap; ++g)
                if (reachable[g - u.cost]) reachable[g] = true;
    }

    Json buy(int gold, bool batches, std::mt19937& rng) const {
        std::vector<int> counts(units.size());
        while (gold > 0) {
            std::vector<size_t> legal;
            for (size_t i = 0; i < units.size(); ++i)
                if (units[i].cost <= gold && reachable[gold - units[i].cost]) legal.push_back(i);
            const size_t i = legal[rng() % legal.size()];
            const int cost = units[i].cost;
            int amount = 1;
            if (batches) {
                amount += rng() % std::max(1, gold / cost / 2);
                while (!reachable[gold - amount * cost]) --amount;
            }
            counts[i] += amount;
            gold -= amount * cost;
        }
        Json army = Json::array();
        for (size_t i = 0; i < units.size(); ++i)
            if (counts[i]) army.push_back({{"id", units[i].id}, {"count", counts[i]}});
        return army;
    }
};

inline Json series(const Json& catalog) {
    const std::array<std::string, 5> ids{"giantkin", "below", "reedfolk", "cruths", "symmachy"};
    const std::array<std::string, 4> maps{"broken_ground", "field", "narrow_ford", "open_flanks"};
    const int tier[] = {1000, 5000, 10000, 20000};
    const int low[] = {1000, 4000, 8500, 17000}, high[] = {1500, 6000, 11500, 20000};
    std::map<std::string, const Json*> factions;
    for (const auto& f : catalog.at("factions")) factions[f.at("id")] = &f;
    for (const auto& id : ids) if (!factions.count(id)) return Json::array();
    for (const auto& id : maps) {
        const auto& layouts = catalog.at("layouts");
        if (std::none_of(layouts.begin(), layouts.end(), [&](const Json& l) {
            return l.at("id") == id && l.at("symmetric") == true;
        })) return Json::array();
    }
    Json games = Json::array();
    // Two directed five-cycles cover the ten unordered pairs. Stagger
    // budgets and boards so even the first ten games cover every pairing.
    for (int pass = 0; pass < 4; ++pass) {
        for (int pair = 0; pair < 10; ++pair) {
            const auto& a = ids[pair % 5];
            const auto& b = ids[(pair + 1 + pair / 5) % 5];
            const int band = (pair + pass + 1) % 4;
            const int seed = 75001 + pass * 10 + pair;
            std::mt19937 rng(seed);
            const bool batches = (pair + pass / 2) % 2;
            // Keep one exact reference per band. Both armies must spend
            // exactly the same sum, even for the expensive Giantkin.
            const int cap = pair == 2 ? tier[band] : low[band] + int(rng() % (high[band] - low[band] + 1));
            const Pool first(*factions.at(a), high[band], rng), second(*factions.at(b), high[band], rng);
            int gold = cap;
            while (gold >= low[band] && !(first.reachable[gold] && second.reachable[gold])) --gold;
            if (gold < low[band]) {
                gold = cap + 1;
                while (gold <= high[band] && !(first.reachable[gold] && second.reachable[gold])) ++gold;
                if (gold > high[band]) return Json::array();
            }
            games.push_back({{"seed", seed}, {"budget", gold}, {"tier", tier[band]},
                {"layout", maps[(pair * 2 + pair / 5 + pass) % 4]}, {"draft", batches ? "batch" : "single"},
                {"factions", {a,b}}, {"armies", {first.buy(gold, batches, rng), second.buy(gold, batches, rng)}}});
        }
    }
    const size_t half = games.size();
    for (size_t i = 0; i < half; ++i) {
        Json mirror = games[i];
        std::swap(mirror["factions"][0], mirror["factions"][1]);
        std::swap(mirror["armies"][0], mirror["armies"][1]);
        games.push_back(std::move(mirror));
    }
    return games;
}
} // namespace Playtest
