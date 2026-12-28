#pragma once
#include "tactics_log.h"
#include "core/ResourceManager.h"
#include <algorithm>
#include <iostream>
#include <map>
#include <set>

// Instrument the real AI. Only the alternative turn uses a different policy.
namespace TacticsTrial {
inline const auto& army(const CombatEngine& e, bool side) {
    return (side ? e.playerArmy() : e.enemyArmy()).stacks;
}

inline int armyHp(const CombatEngine& e, bool side) {
    int total = 0;
    for (const auto& u : army(e, side)) total += u.totalHp();
    return total;
}

// Hit the nearest legal enemy from the nearest legal hex. Otherwise close
// the distance. No spending powers, planning pins, or optional retreat.
inline void simpleTurn(CombatEngine& e) {
    const auto& actor = e.activeUnit();
    const auto& foes = army(e, !actor.isPlayer);
    int nearest = 10000, target = -1;
    HexCoord from = actor.pos;
    for (int i = 0; i < int(foes.size()); ++i) {
        const int distance = actor.pos.distanceTo(foes[i].pos);
        if (distance >= nearest || !e.canAttack(i)) continue;
        nearest = distance;
        target = i;
        from = actor.pos;
        if (e.canAttackFrom(from, i)) continue;
        const auto spots = e.attackHexesFor(i);
        from = *std::min_element(spots.begin(), spots.end(), [&](HexCoord a, HexCoord b) {
            return actor.pos.distanceTo(a) < actor.pos.distanceTo(b);
        });
    }
    if (target >= 0) {
        if (!e.doAttackFrom(from, target)) throw std::runtime_error("Illegal comparison attack");
        if (e.hasPendingSteps()) e.endFreeSteps();
        return;
    }
    for (const auto& foe : foes) if (!foe.isDead()) nearest = std::min(nearest, actor.pos.distanceTo(foe.pos));
    for (auto h : e.reachableTiles())
        for (const auto& foe : foes)
            if (!foe.isDead() && h.distanceTo(foe.pos) < nearest) {
                nearest = h.distanceTo(foe.pos);
                from = h;
            }
    if (from != actor.pos) e.doMove(from);
    else e.doDefend();
}

inline int finish(CombatEngine e, bool side, uint32_t seed) {
    e.setSeed(seed);
    for (int i = 0; !e.isOver() && i < 4000; ++i) {
        CombatAI::takeTurn(e);
        e.drainEvents();
    }
    if (!e.isOver()) return 0;
    return (e.result() == CombatResult::PlayerWon) == side ? 1 : -1;
}

struct Action {
    int target = -1;
    HexCoord end;
    std::string power;
    bool defended = false;
    bool operator==(const Action& other) const {
        return target == other.target && end == other.end && power == other.power && defended == other.defended;
    }
    Json describe() const {
        return {{"target", target}, {"q", end.q}, {"r", end.r}, {"power", power}, {"defend", defended}};
    }
};

inline Action action(const CombatEngine& e, const TurnSlot& slot, const std::vector<CombatEvent>& events) {
    Action a;
    a.end = army(e, slot.isPlayer)[slot.stackIndex].pos;
    for (const auto& ev : events) {
        if (ev.isPlayer != slot.isPlayer || ev.stackIndex != slot.stackIndex) continue;
        if (ev.type == Event::AbilityUsed) a.power = ev.abilityId;
        if (ev.type == Event::UnitAttacked && a.target < 0) a.target = ev.targetIndex;
        if (ev.type == Event::UnitDefended) a.defended = true;
    }
    return a;
}

// Count observed effects separately from candidate decisions. A burn tick on
// the next stack's turn belongs to the archer, never to the victim's choice.
inline std::string observe(const CombatEngine& before, const std::vector<CombatEvent>& events,
                           std::map<std::string, int> (&counts)[2]) {
    const auto& actor = before.activeUnit();
    const bool side = actor.isPlayer;
    auto& own = counts[side];
    std::string tactic;
    for (const auto& ev : events) {
        const auto& id = ev.abilityId;
        if (ev.type == Event::UnitShoved && id == "rhino_charge") ++own["rhino_pushes"];
        if (ev.type == Event::ZoneTriggered && id == "fire_arrows") ++counts[!ev.isPlayer]["burns"];
        if (ev.type == Event::StatusApplied && id == "frost_sweep") ++counts[!ev.isPlayer]["slows"];
        if (ev.type == Event::StatusApplied && id == "venom_strike") ++counts[!ev.isPlayer]["poisons"];
        if (ev.type == Event::StatusApplied && id == "ancestral_mark") {
            ++own["marks"];
            tactic = "mark_setup";
        }
        if (ev.isPlayer != side || ev.stackIndex != actor.battleIndex || ev.isRetaliation) continue;
        if (ev.type == Event::AbilityUsed) ++own[id];
        if (ev.type == Event::UnitMoved && actor.flies()) {
            ++own["flights"];
            if (!before.hasLineOfSight(ev.from, ev.to)) {
                ++own["over_blocker"];
                tactic = "flight";
            }
        }
        if (ev.type == Event::ObstaclePlaced && id == "stonewall") {
            ++own["pillars"];
            tactic = "stonewall";
        }
        if (ev.type == Event::UnitMoved && ev.freeStep && actor.type->hasAbility("parting_shot")) {
            ++own["parting_steps"];
            tactic = "parting_shot";
        }
        if (ev.type == Event::ZonePlaced && id == "fire_arrows") {
            tactic = "fire_arrows";
            int occupied = 0;
            for (const auto& foe : army(before, !side))
                if (!foe.isDead() && std::find(ev.path.begin(), ev.path.end(), foe.pos) != ev.path.end()) ++occupied;
            if (occupied >= 2) { ++own["fire_cluster"]; tactic = "fire_cluster"; }
        }
        if (ev.type != Event::UnitAttacked) continue;
        if (ev.wasFlanked) { ++own["pins"]; tactic = "pin"; }
        if (ev.chargePct) {
            tactic = id;
            if (ev.collision) ++own["collisions"];
        }
        if (ev.ancestralMark) {
            ++own["mark_hits"];
            tactic = ev.wasFlanked ? "mark_pin" : "mark_hit";
            if (ev.wasFlanked) ++own["mark_pins"];
        }
        if (id == "lightning_jump" || id == "frost_sweep") { ++own[id]; tactic = id; }
        if (id == "storm_bolt") {
            ++own[id];
            const auto target = army(before, !side)[ev.targetIndex].pos;
            if (!before.hasLineOfSight(actor.pos, target)) { ++own["over_screen"]; tactic = "over_screen"; }
        }
        if (ev.ranged && actor.type->hasAbility("fire_arrows")) ++own["arrows"];
    }
    return tactic;
}

inline Json play(const ResourceManager& resources, const CombatArmy& a, const CombatArmy& b,
                 const CombatLayout& layout, uint32_t seed, int repeats, bool trace = false) {
    CombatEngine e(a, b, 6, seed, layout, &resources.abilities());
    e.drainEvents();
    std::map<std::string, int> counts[2];
    std::set<std::pair<bool, std::string>> tested;
    Json forks = Json::array(), log = Json::array(), links = Json::array();
    std::map<std::string, std::map<std::string, int>> opportunities[2];
    Trace history;
    for (int turn = 0; !e.isOver() && turn < 4000; ++turn) {
        const auto slot = e.currentTurn();
        const bool side = slot.isPlayer;
        auto other = e;
        CombatAI::takeTurn(e);
        const auto events = e.drainEvents();
        const auto tactic = observe(other, events, counts);
        const auto chosen = action(e, slot, events);
        const auto& unit = other.activeUnit();
        Json reasons = Json::object();
        for (size_t i = 0; i < unit.abilities.size(); ++i) {
            const auto* def = unit.abilities[i];
            if (def->kind != AbilityDef::Kind::Active) continue;
            const auto& id = def->id;
            const auto blocked = other.abilityBlocked(id);
            const bool available = blocked.empty() && !other.abilityTargets(id).empty();
            if (chosen.power == id && !available) throw std::runtime_error("AI used unavailable " + id);
            const char* reason = chosen.power == id ? "used" : available ? "passed" :
                unit.spent[i] ? "spent" : unit.cooldowns[i] ? "cooldown" :
                other.isEngaged(unit) && !blocked.empty() ? "engaged" :
                def->shotInterval && !blocked.empty() ? "quiver" : "no_target";
            ++opportunities[side][id][reason];
            if (trace) reasons[id] = {{"result", reason}, {"blocked", blocked}, {"targets", cells(other.abilityTargets(id))}};
        }
        Trace alternate;
        if (trace) alternate = history;
        auto recorded = history.events(events, turn + 1, trace, &links);
        if (trace) {
            log.push_back({{"turn", turn + 1}, {"round", other.roundNumber()}, {"actor", key(side, slot.stackIndex)},
                           {"before", board(other)}, {"candidates", scores(other)}, {"powers", reasons},
                           {"chosen", chosen.describe()}, {"tactic", tactic},
                           {"events", std::move(recorded)}, {"after", board(e)}});
        }
        if (repeats && !tactic.empty() && !tested.count({side, tactic})) {
            const auto actor = other.activeUnit().type->id;
            const int round = other.roundNumber();
            const int allies = armyHp(other, side), foes = armyHp(other, !side);
            simpleTurn(other);
            const auto simpleEvents = other.drainEvents();
            const auto simple = action(other, slot, simpleEvents);
            if (!(chosen == simple)) {
                tested.emplace(side, tactic);
                int gains = 0, losses = 0, unfinished = 0;
                Json outcomes = Json::array();
                for (int n = 0; n < repeats; ++n) {
                    // Re-align both random streams after the decision. An extra
                    // hit or slow roll must not shift all subsequent rolls.
                    const uint32_t continuation = seed ^ (0x9e3779b9u * (turn + 1)) ^ (0x85ebca6bu * (n + 1));
                    const int x = finish(e, side, continuation), y = finish(other, side, continuation);
                    outcomes.push_back({{"seed", continuation}, {"chosen", x}, {"simple", y}});
                    if (!x || !y) ++unfinished;
                    else if (x > y) ++gains;
                    else if (x < y) ++losses;
                }
                auto result = [&](const Action& a, const CombatEngine& state) {
                    Json row = a.describe();
                    row["allied_hp_lost"] = allies - armyHp(state, side);
                    row["enemy_hp_lost"] = foes - armyHp(state, !side);
                    return row;
                };
                forks.push_back({{"turn", turn + 1}, {"player", side}, {"round", round}, {"actor", actor}, {"tactic", tactic},
                                 {"chosen", result(chosen, e)}, {"simple", result(simple, other)},
                                 {"outcomes", outcomes},
                                 {"gains", gains}, {"losses", losses}, {"unfinished", unfinished}});
                if (trace) {
                    log.back()["alternative_events"] = alternate.events(simpleEvents, turn + 1);
                    log.back()["alternative_after"] = board(other);
                }
            }
        }
    }
    Json result = {{"seed", seed}, {"rounds", e.roundNumber()}, {"winner", !e.isOver() ? 0 : e.result() == CombatResult::PlayerWon ? 1 : -1},
                   {"player", counts[1]}, {"enemy", counts[0]}, {"forks", std::move(forks)}, {"links", std::move(links)},
                   {"opportunities", {{"player", opportunities[1]}, {"enemy", opportunities[0]}}}};
    if (trace) result["turns"] = std::move(log);
    return result;
}
} // namespace TacticsTrial
