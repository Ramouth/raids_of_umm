#pragma once
#include "combat/ArmySpec.h"
#include <nlohmann/json.hpp>
#include <cstdint>
#include <string>
#include <vector>

class ResourceManager;
struct SCClassDef;
struct UnitType;

/*
 * Skirmish — one even battle bought with gold: each side gets the same
 * budget, fills up to ArmyRule::SLOTS slots (at most ArmyRule::MAX_SPECIALS
 * class characters) and fights once, against the AI or hotseat.
 *
 * The price rule lives here and nowhere else (ArmySpec::gold reads it too):
 *   a troop stack        count x skirmishGold (defaults to recruitment gold). Other resources a
 *                        unit costs on the adventure map (wood, stone, ...) are
 *                        ignored: a skirmish has only gold.
 *   a class character    its base skirmish price x (1 + kLevelPremium x (level - 1)):
 *                        every level above the first adds 10% of the hire price.
 *   a named companion    not for sale (campaign characters): check() refuses it.
 *
 * catalog() is everything a setup screen shows, check() everything it may
 * ask about an army, suggest() the army the computer brings: the screen
 * computes no rule itself.
 */
namespace Skirmish {

// Each level above the first costs this share of the class's hire price.
constexpr double kLevelPremium = 0.10;
// Budgets the setup screen offers (gold per side).
constexpr int kBudgets[] = {2000, 3500, 5000, 8000, 20000};
int stackCost(const UnitType& unit, int count);
int characterCost(const SCClassDef& cls, int level);
// One piece's price (0 for a piece that has none: an unknown id, a named companion).
int pieceCost(const ArmyPiece& piece, const ResourceManager& resources);
int armyCost(const ArmySpec& army, const ResourceManager& resources);

// ok: the army may be fielded for `budget` (a legal shape by ArmyRule, every
// piece known, buildable and for sale, and cost <= budget). cost is what could
// be priced even when not ok; left = budget - cost (negative = over budget).
struct Check {
    bool        ok = false;
    int         cost = 0;
    int         left = 0;
    std::string error;    // for the player: names, not ids ("Tarian at level 2 needs a path: ...")
    std::string detail;   // the same in ids, for logs and tests ("class 'cruth_defender': level 2 needs a branch: ...")
};
Check check(const ArmySpec& army, const ResourceManager& resources, int budget);

// A ready-made army of `faction` for `budget`: what the computer fields, and a
// start for a player who does not want to build one. The whole rule:
//   1. Vary the character budget from zero to kSuggestCharacterShare.
//      Hire the highest affordable level and choose a path through the tree.
//   2. Usually start with a front line and a shooter, then fill up to four
//      troop types. Give specialists a little more of the remaining budget.
//   3. Spend change dearest first. Large stacks can split into free slots.
// Stacks come first (by tier, then name), then the characters. The same call
// gives the same army; another seed, another one. check.ok is false (the error
// says why) when the faction has no troops or the budget buys none of them.
constexpr double kSuggestCharacterShare = 0.4;
struct Suggestion {
    ArmySpec army;
    Check    check;   // of `army` against the budget
};
Suggestion suggest(const ResourceManager& resources, const std::string& faction, int budget, uint32_t seed);

// What an aura ability gives a carrier of `level`, as the catalogue and the
// battle snapshot show it: {attack, defense, speed, damage_pct, radius,
// affects: "friends" | "foes" | "both"} (AuraSummary).
nlohmann::json auraJson(const AbilityDef& def, int level);

// {rule: {slots, max_specials, min_stacks, level_premium},
//  factions: [{id, name, land, job, counter, units: [{id, name, tier, cost_gold, hitPoints, attack, defense, minDamage,
//                                 maxDamage, speed, moveRange, shots, abilities: [tag], description}],
//              classes: [{id, name, title, style, description, max_level, cost_gold_by_level: [level 1, 2, ...],
//                         stats: {hitPoints, attack, defense, minDamage, maxDamage, speed, moveRange, shots},
//                         growth: {hitPoints, attack, defense, damage}   (per level above 1),
//                         tree: [{level, requires ("" = always),
//                                 abilities: [{id, name, description, kind, aura (kind aura only: auraJson at the node's level)}],
//                                 stats: {attack, defense, damage, hitPoints, speed},
//                                 choice: [] or two of {id, name, description, abilities, stats}}]}]}],
//  layouts: [{id, name, width, height, symmetric}],
//  budgets: [gold, ...]}
// Battle factions follow units.json declaration order, including allied rosters.
// Troops by tier, then name, classes by id. Layout symmetry is measured.
nlohmann::json catalog(const ResourceManager& resources);

}
