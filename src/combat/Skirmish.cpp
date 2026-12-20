#include "Skirmish.h"
#include "core/ResourceManager.h"
#include <algorithm>
#include <cmath>
#include <random>

int Skirmish::stackCost(const UnitType& unit, int count) {
    return (unit.skirmishGold > 0 ? unit.skirmishGold : unit.cost[Resource::Gold]) * std::max(0, count);
}

int Skirmish::characterCost(const SCClassDef& cls, int level) {
    return static_cast<int>(std::lround(stackCost(cls.unit, 1) * (1.0 + kLevelPremium * (std::max(1, level) - 1))));
}

int Skirmish::pieceCost(const ArmyPiece& piece, const ResourceManager& resources) {
    switch (piece.kind) {
    case ArmyPiece::Kind::Stack:
        if (const UnitType* unit = resources.unit(piece.id)) return stackCost(*unit, piece.count);
        return 0;
    case ArmyPiece::Kind::ClassCharacter:
        if (const SCClassDef* cls = resources.scClass(piece.id)) return characterCost(*cls, piece.level);
        return 0;
    case ArmyPiece::Kind::Companion: return 0;
    }
    return 0;
}

int Skirmish::armyCost(const ArmySpec& army, const ResourceManager& resources) {
    int total = 0;
    for (const auto& piece : army.pieces) total += pieceCost(piece, resources);
    return total;
}

Skirmish::Check Skirmish::check(const ArmySpec& army, const ResourceManager& resources, int budget) {
    Check out;
    out.cost = armyCost(army, resources);
    out.left = budget - out.cost;
    for (const auto& piece : army.pieces)
        if (piece.kind == ArmyPiece::Kind::Companion) {
            const UnitType* unit = resources.unit(piece.id);
            out.error = (unit ? unit->name : piece.id) + " is not for hire in a skirmish.";
            out.detail = "companion '" + piece.id + "' is not for hire in a skirmish";
            return out;
        }
    CombatArmy built;
    if (auto error = buildArmy(army, resources, true, built, &out.detail)) { out.error = *error; return out; }
    if (out.cost > budget) {
        out.error = "The army costs " + std::to_string(out.cost) + " gold: " + std::to_string(out.cost - budget)
                    + " more than the " + std::to_string(budget) + " there is.";
        out.detail = out.error;
        return out;
    }
    out.ok = true;
    return out;
}

Skirmish::Suggestion Skirmish::suggest(const ResourceManager& resources, const std::string& faction, int budget, uint32_t seed) {
    Suggestion out;
    std::mt19937 rng(seed);
    auto below = [&](int n) { return static_cast<int>(rng() % static_cast<uint32_t>(std::max(1, n))); };
    auto shuffle = [&](auto& list) {   // by hand: std::shuffle differs between standard libraries
        for (int i = static_cast<int>(list.size()) - 1; i > 0; --i) std::swap(list[i], list[below(i + 1)]);
    };
    auto fail = [&](const std::string& why) {
        out.army = {};
        out.check = {};
        out.check.left = budget;
        out.check.error = out.check.detail = why;
        return out;
    };
    std::vector<const UnitType*> troops;   // by tier, then name
    const auto& factions = resources.battleFactions();
    auto roster = std::find_if(factions.begin(), factions.end(), [&](const BattleFaction& f) { return f.id == faction; });
    if (roster == factions.end()) return fail("Unknown battle faction '" + faction + "'.");
    for (const UnitType* unit : resources.unitsByTier())
        if (roster->includes(unit->faction) && stackCost(*unit, 1) > 0) troops.push_back(unit);
    if (troops.empty()) return fail("There are no troops to hire for '" + roster->name + "'.");

    // 1. Characters.
    std::vector<const SCClassDef*> classes;
    for (const auto& [id, cls] : resources.scClasses())
        if (!cls.retired && roster->includes(cls.faction)) classes.push_back(&cls);
    shuffle(classes);
    std::vector<ArmyPiece> characters;
    // A character is optional. Vary the gold reserved for troops so that
    // crossing a hire threshold doesn't replace a whole stack in every army.
    constexpr int minHirePct = 15;
    constexpr int maxHirePct = static_cast<int>(kSuggestCharacterShare * 100);
    const int hirePercent = below(3) == 0 ? 0 : minHirePct + below(maxHirePct - minHirePct + 1);
    const int hireLimit = static_cast<int>(static_cast<long long>(budget) * hirePercent / 100);
    int left = budget;
    for (const SCClassDef* cls : classes) {
        if (static_cast<int>(characters.size()) >= ArmyRule::MAX_SPECIALS) break;
        const int available = hireLimit - (budget - left);
        if (characterCost(*cls, 1) > available) continue;
        int level = 1;
        while (level < cls->maxLevel && characterCost(*cls, level + 1) <= available) ++level;
        // Choose a legal path in level order, including dependent branches.
        std::vector<std::string> branches;
        for (int n = 1; n <= level; ++n) {
            for (const auto& node : cls->tree) {
                if (node.level != n || node.choice.empty()) continue;
                if (!node.needsBranch.empty() &&
                    std::find(branches.begin(), branches.end(), node.needsBranch) == branches.end()) continue;
                branches.push_back(node.choice[below(static_cast<int>(node.choice.size()))].id);
            }
        }
        characters.push_back(ArmyPiece::character(cls->id, level, branches));
        left -= characterCost(*cls, level);
    }

    // 2. Troops: which kinds, one of each, then the gold by weight.
    std::vector<const UnitType*> kinds = troops;
    shuffle(kinds);
    const int room = ArmyRule::stackRoom(static_cast<int>(characters.size()));
    const int most = std::min({room, 4, static_cast<int>(kinds.size())});
    const int minimum = std::min(most, 2);
    const int wanted = minimum + below(most - minimum + 1);
    auto price = [](const UnitType* unit) { return stackCost(*unit, 1); };
    // Most armies start with a screen and a shooter. Keep a share of
    // unrestricted drafts for heavy melee formations and unusual rosters.
    if (below(5) != 0 && wanted >= 2) {
        auto front = std::min_element(kinds.begin(), kinds.end(), [&](const auto* a, const auto* b) {
            if (a->isRanged() != b->isRanged()) return !a->isRanged();
            return price(a) < price(b);
        });
        std::iter_swap(kinds.begin(), front);
        auto shot = std::find_if(kinds.begin() + 1, kinds.end(), [&](const auto* u) {
            return u->isRanged() && price(u) <= left - price(kinds.front());
        });
        if (shot != kinds.end()) std::iter_swap(kinds.begin() + 1, shot);
    }
    // Keep the first affordable kinds in shuffled order. Always dropping the
    // dearest would exclude elite units from most small-budget armies.
    int reserved = 0, taken = 0;
    for (const auto* unit : kinds) {
        if (price(unit) > left - reserved) continue;
        kinds[taken++] = unit;
        reserved += price(unit);
        if (taken == wanted) break;
    }
    kinds.resize(taken);
    if (kinds.empty()) {
        // Not even one troop beside the characters: without them, then.
        if (!characters.empty()) {
            for (const UnitType* unit : troops)
                if (price(unit) <= budget) { kinds.push_back(unit); reserved = price(unit); break; }
            characters.clear();
            left = budget;
        }
        if (kinds.empty()) return fail(std::to_string(budget) + " gold buys no troops of '" + roster->name + "'.");
    }
    std::sort(kinds.begin(), kinds.end(), [&](const UnitType* a, const UnitType* b) {
        return std::find(troops.begin(), troops.end(), a) < std::find(troops.begin(), troops.end(), b);
    });
    std::vector<int> counts(kinds.size(), 1), weights(kinds.size());
    left -= reserved;
    int weightSum = 0;
    for (size_t i = 0; i < kinds.size(); ++i) {
        weights[i] = 1 + below(3) + (kinds[i]->tier >= 3 ? 1 : 0);
        weightSum += weights[i];
    }
    const int pool = left;
    for (size_t i = 0; i < kinds.size(); ++i) {
        const int more = static_cast<int>(static_cast<long long>(pool) * weights[i] / weightSum / price(kinds[i]));
        counts[i] += more;
        left -= more * price(kinds[i]);
    }
    // 3. Change, dearest first.
    std::vector<size_t> dearest(kinds.size());
    for (size_t i = 0; i < dearest.size(); ++i) dearest[i] = i;
    std::stable_sort(dearest.begin(), dearest.end(), [&](size_t a, size_t b) { return price(kinds[a]) > price(kinds[b]); });
    for (size_t i : dearest) {
        const int more = left / price(kinds[i]);
        counts[i] += more;
        left -= more * price(kinds[i]);
    }
    int spare = room - static_cast<int>(kinds.size());
    for (size_t i = 0; i < kinds.size(); ++i) {
        if (spare > 0 && counts[i] >= 4 && below(2)) {
            out.army.pieces.push_back(ArmyPiece::stack(kinds[i]->id, counts[i] / 2));
            counts[i] -= counts[i] / 2;
            --spare;
        }
        out.army.pieces.push_back(ArmyPiece::stack(kinds[i]->id, counts[i]));
    }
    for (auto& piece : characters) out.army.pieces.push_back(std::move(piece));
    out.check = check(out.army, resources, budget);
    return out;
}

nlohmann::json Skirmish::auraJson(const AbilityDef& def, int level) {
    const AuraSummary aura = auraSummary(def, level);
    nlohmann::json result = {{"attack", aura.mods.attack}, {"defense", aura.mods.defense}, {"speed", aura.mods.speed},
            {"damage_pct", aura.mods.damagePct}, {"radius", aura.radius}, {"affects", aura.affects()}};
    if (aura.mods.doubleStrikePct) result["double_strike_pct"] = aura.mods.doubleStrikePct;
    return result;
}

nlohmann::json Skirmish::catalog(const ResourceManager& resources) {
    using Json = nlohmann::json;
    auto abilities = [&](const SCClassDef& cls, const std::vector<std::string>& ids, int level) {
        Json out = Json::array();
        for (const auto& id : ids) {
            const AbilityDef* def = resources.abilities().find(id);
            out.push_back({{"id", id}, {"name", def ? def->name : id}, {"description", def ? def->description : std::string{}},
                           {"kind", def ? AbilityDef::kindName(def->kind) : ""}});
            if (auto base = cls.baseDescriptions.find(id); base != cls.baseDescriptions.end()) {
                out.back()["description"] = base->second;
                level = 1;
            }
            if (def && def->kind == AbilityDef::Kind::Aura) out.back()["aura"] = auraJson(*def, level);
        }
        return out;
    };
    auto grant = [&](const SCClassDef& cls, const SCClassDef::Grant& g, int level) {
        return std::pair<Json, Json>{abilities(cls, g.abilities, level),
                                     Json{{"attack", g.attack}, {"defense", g.defense}, {"damage", g.damage},
                                          {"hitPoints", g.hitPoints}, {"speed", g.speed}}};
    };
    Json out = {{"rule", {{"slots", ArmyRule::SLOTS}, {"max_specials", ArmyRule::MAX_SPECIALS},
                          {"min_stacks", ArmyRule::MIN_STACKS}, {"level_premium", kLevelPremium}}},
                {"factions", Json::array()}, {"layouts", Json::array()}, {"budgets", Json::array()}};
    for (const auto& roster : resources.battleFactions()) {
        Json faction = {{"id", roster.id}, {"name", roster.name}, {"land", roster.land},
                        {"job", roster.job}, {"counter", roster.counter}, {"units", Json::array()}, {"classes", Json::array()}};
        for (const UnitType* unit : resources.unitsByTier()) {
            if (!roster.includes(unit->faction) || stackCost(*unit, 1) <= 0) continue;
            faction["units"].push_back({{"id", unit->id}, {"name", unit->name}, {"tier", unit->tier},
                {"cost_gold", stackCost(*unit, 1)}, {"hitPoints", unit->hitPoints}, {"attack", unit->attack},
                {"defense", unit->defense}, {"minDamage", unit->minDamage}, {"maxDamage", unit->maxDamage},
                {"speed", unit->speed}, {"moveRange", unit->moveRange}, {"shots", unit->shots},
                {"abilities", unit->abilities}, {"description", unit->description}});
        }
        for (const auto& [id, cls] : resources.scClasses()) {
            if (cls.retired || !roster.includes(cls.faction)) continue;
            Json costs = Json::array();
            for (int level = 1; level <= cls.maxLevel; ++level) costs.push_back(characterCost(cls, level));
            Json tree = Json::array();
            for (const auto& node : cls.tree) {
                auto [given, stats] = grant(cls, node.grant, node.level);
                Json choice = Json::array();
                for (const auto& option : node.choice) {
                    auto [optionGiven, optionStats] = grant(cls, option.grant, node.level);
                    choice.push_back({{"id", option.id}, {"name", option.name}, {"description", option.description},
                                      {"abilities", optionGiven}, {"stats", optionStats}});
                }
                tree.push_back({{"level", node.level}, {"requires", node.needsBranch}, {"abilities", given}, {"stats", stats},
                                {"choice", choice}, {"mastery", node.grant.training ? node.grant.training->description : ""}});
            }
            const UnitType& u = cls.unit;
            faction["classes"].push_back({{"id", cls.id}, {"name", cls.name}, {"title", u.title}, {"style", cls.style},
                {"description", cls.description}, {"max_level", cls.maxLevel}, {"cost_gold_by_level", costs},
                {"stats", {{"hitPoints", u.hitPoints}, {"attack", u.attack}, {"defense", u.defense}, {"minDamage", u.minDamage},
                           {"maxDamage", u.maxDamage}, {"speed", u.speed}, {"moveRange", u.moveRange}, {"shots", u.shots}}},
                {"growth", {{"hitPoints", u.levelGrowth.hitPoints}, {"attack", u.levelGrowth.attack},
                            {"defense", u.levelGrowth.defense}, {"damage", u.levelGrowth.damage}}},
                {"tree", tree}});
        }
        out["factions"].push_back(std::move(faction));
    }
    auto layout = [&](const CombatLayout& l) {
        out["layouts"].push_back({{"id", l.id}, {"name", l.name.empty() ? l.id : l.name}, {"width", l.width},
                                  {"height", l.height}, {"symmetric", !symmetryProblem(l)}});   // what it is, not what it claims
    };
    bool hasField = false;
    for (const auto& l : resources.combatLayouts().layouts) { layout(l); hasField = hasField || l.id == "field"; }
    if (!hasField) layout(CombatLayout::field());   // the built-in open field, when the data does not define it
    for (int gold : kBudgets) out["budgets"].push_back(gold);
    return out;
}
