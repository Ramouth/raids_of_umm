#include "ArmySpec.h"
#include "Skirmish.h"
#include "core/ResourceManager.h"
#include <algorithm>

namespace {
constexpr int kMaxStack = 10000;   // troops in one stack
}

void cutMorale(CombatUnit& u, int pct) {
    pct = std::clamp(pct, 0, 100);
    if (pct == 0 || !u.type) return;
    const int attack  = u.type->attack + u.attackBonus;
    const int defense = u.type->defense + u.defenseBonus;
    u.attackBonus  -= (attack * pct + 50) / 100;
    u.defenseBonus -= (defense * pct + 50) / 100;
}

int ArmySpec::stacks() const {
    int n = 0;
    for (const auto& p : pieces) n += p.special() ? 0 : 1;
    return n;
}

int ArmySpec::specials() const { return static_cast<int>(pieces.size()) - stacks(); }

int ArmySpec::gold(const ResourceManager& resources) const { return Skirmish::armyCost(*this, resources); }

std::optional<std::string> buildArmy(const ArmySpec& spec, const ResourceManager& resources, bool player, CombatArmy& out,
                                     std::string* detail) {
    auto fail = [&](const std::string& shown, const std::string& ids) {
        if (detail) *detail = ids;
        return shown;
    };
    if (const std::string problem = ArmyRule::problem(spec.stacks(), spec.specials()); !problem.empty()) return fail(problem, problem);
    CombatArmy army;
    army.isPlayer = player;
    for (const ArmyPiece& p : spec.pieces) {
        switch (p.kind) {
        case ArmyPiece::Kind::Stack: {
            const UnitType* type = resources.unit(p.id);
            if (!type) return fail("Unknown unit or invalid stack size: " + p.id, "Unknown unit or invalid stack size: " + p.id);
            if (p.count <= 0 || p.count > kMaxStack)
                return fail(type->name + ": a stack holds 1 to " + std::to_string(kMaxStack) + " troops, not " + std::to_string(p.count) + ".",
                            "Unknown unit or invalid stack size: " + p.id);
            army.stacks.push_back(CombatUnit::make(type, p.count, player));
            CombatUnit& u = army.stacks.back();
            u.attackBonus  = std::clamp(p.attackBonus, -20, 20);
            u.defenseBonus = std::clamp(p.defenseBonus, -20, 20);
            u.speedBonus   = std::clamp(p.speedBonus, -5, 5);
            u.readiedShot  = p.readiedShot;
            u.bitten       = p.bitten;   // rabies carried from earlier battles
            break;
        }
        case ArmyPiece::Kind::Companion: {
            const UnitType* type = resources.unit(p.id);
            if (!type || !type->isCompanion() || p.level < 1 || p.level > 30)
                return fail("Unknown companion or too many companions: " + p.id, "Unknown companion or too many companions: " + p.id);
            army.stacks.push_back(CombatUnit::companion(type, p.level, player));
            army.stacks.back().attackBonus += std::clamp(p.morale, -2, 2);
            cutMorale(army.stacks.back(), p.moraleCut);
            break;
        }
        case ArmyPiece::Kind::ClassCharacter: {
            const SCClassDef* cls = resources.scClass(p.id);
            if (!cls) return fail("Unknown special character class: " + p.id, "Unknown special character class: " + p.id);
            CombatUnit u;
            if (auto error = buildScUnit(*cls, p.level, p.branches, player, resources.abilities(), u, detail)) return error;
            u.attackBonus += std::clamp(p.morale, -2, 2);
            cutMorale(u, p.moraleCut);
            army.stacks.push_back(std::move(u));
            break;
        }
        }
    }
    out = std::move(army);
    return std::nullopt;
}
