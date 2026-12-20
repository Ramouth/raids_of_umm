#pragma once
#include "combat/CombatArmy.h"
#include "world/ArmyRule.h"
#include <optional>
#include <string>
#include <vector>

class ResourceManager;

/*
 * ArmySpec — an army as it is written down, before a battle: what
 * CombatSession reads from JSON, what battle_sim and BattleLab play.
 *
 * A piece is a troop stack (unit id + count), a named companion (a
 * units.json companion + level) or a class character (an sc_classes.json
 * class + level + the branches chosen in its tree). buildArmy checks the
 * shape against ArmyRule and makes the CombatArmy; every error says what is
 * wrong with which piece.
 */
struct ArmyPiece {
    enum class Kind { Stack, Companion, ClassCharacter };
    Kind        kind = Kind::Stack;
    std::string id;                       // unit id, companion id, or class id
    int         count = 0;                // Stack
    int         level = 1;                // Companion, ClassCharacter
    std::vector<std::string> branches;    // ClassCharacter
    int  morale = 0;                      // Companion, ClassCharacter: -2..2 attack
    int  moraleCut = 0;                   // Companion, ClassCharacter: unpaid wages cut attack and defence by this percent (cutMorale)
    // Stack: the commander's items and town buildings
    int  attackBonus = 0, defenseBonus = 0, speedBonus = 0;
    bool readiedShot = false, bitten = false;

    static ArmyPiece stack(std::string unit, int n) { ArmyPiece p; p.id = std::move(unit); p.count = n; return p; }
    static ArmyPiece companion(std::string unit, int lvl) {
        ArmyPiece p; p.kind = Kind::Companion; p.id = std::move(unit); p.level = lvl; return p;
    }
    static ArmyPiece character(std::string cls, int lvl, std::vector<std::string> chosen = {}) {
        ArmyPiece p; p.kind = Kind::ClassCharacter; p.id = std::move(cls); p.level = lvl; p.branches = std::move(chosen); return p;
    }
    bool special() const { return kind != Kind::Stack; }
};

struct ArmySpec {
    std::vector<ArmyPiece> pieces;
    int stacks() const;
    int specials() const;
    // Gold to buy it, by the one price rule there is (Skirmish::armyCost).
    int gold(const ResourceManager& resources) const;
};

// An unpaid character's morale (ScHallRules::unpaidCutPct): its attack and its
// defence as built (type and bonuses) are each cut by `pct` percent, rounded to
// the nearest point. 0 changes nothing.
void cutMorale(CombatUnit& u, int pct);

// The army for a battle, pieces in order. nullopt = success. The error is a
// player's sentence, in names where the piece is known; `detail` (if given)
// receives it in ids, for logs and tests (the same text where there is no other).
std::optional<std::string> buildArmy(const ArmySpec& spec, const ResourceManager& resources, bool player, CombatArmy& out,
                                     std::string* detail = nullptr);
