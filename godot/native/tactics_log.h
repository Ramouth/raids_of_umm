#pragma once
#include "combat/CombatAI.h"
#include "combat/CombatEngine.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <map>
#include <string>

namespace TacticsTrial {
using Json = nlohmann::json;
using Event = CombatEvent::Type;

inline Json hex(HexCoord h) { return Json::array({h.q, h.r}); }
inline Json cells(const std::vector<HexCoord>& path) {
    Json list = Json::array();
    for (auto h : path) list.push_back(hex(h));
    return list;
}
inline std::string key(bool side, int index) { return (side ? "P" : "E") + std::to_string(index); }

// Keep state and decision data off the normal AI path. Scoring here is
// read-only, before the AI makes its randomized choice among near-ties.
inline Json board(const CombatEngine& e) {
    Json stacks = Json::object(), zones = Json::array(), walls = Json::array();
    for (const auto* army : {&e.playerArmy(), &e.enemyArmy()}) {
        for (const auto& u : army->stacks) {
            Json row = {{"unit", u.type->id}, {"hex", hex(u.pos)}, {"count", u.count}, {"hp", u.totalHp()},
                        {"ammo", u.shotsLeft}, {"defending", u.isDefending}, {"retaliated", u.hasRetaliated}};
            for (const auto& s : u.statuses) row["statuses"][s.id] = s.turns;
            for (size_t i = 0; i < u.abilities.size(); ++i)
                if (u.abilities[i]->kind == AbilityDef::Kind::Active)
                    row["cooldowns"][u.abilities[i]->id] = u.spent[i] ? -1 : u.cooldowns[i];
            stacks[key(u.isPlayer, u.battleIndex)] = std::move(row);
        }
    }
    for (const auto& z : e.zones())
        zones.push_back({{"id", z.id}, {"ability", z.ability}, {"cells", cells(z.cells)},
                         {"owner", key(z.ownerIsPlayer, z.ownerIndex)}, {"rounds_left", z.roundsLeft}});
    for (const auto& o : e.obstacles())
        walls.push_back({{"hex", hex(o.cell)}, {"kind", o.kind}, {"hp", o.hp}});
    return {{"stacks", stacks}, {"zones", zones}, {"obstacles", walls}};
}

inline Json scores(const CombatEngine& e) {
    using Kind = CombatAI::Candidate::Kind;
    auto choices = CombatAI::scoreActions(e);
    std::stable_sort(choices.begin(), choices.end(), [](const auto& l, const auto& r) { return l.score > r.score; });
    Json list = Json::array();
    for (const auto& c : choices) {
        Json row = {{"score", c.score}, {"hex", hex(c.hex)}};
        switch (c.kind) {
        case Kind::Move: row["action"] = "move"; break;
        case Kind::Defend: row["action"] = "defend"; break;
        case Kind::Attack: row["action"] = "attack"; break;
        case Kind::Ability:
            row["action"] = c.ability;
            row["from"] = hex(c.from);
            if (c.hasDest) row["destination"] = hex(c.dest);
            break;
        }
        if (c.target >= 0) row["target"] = key(!e.activeUnit().isPlayer, c.target);
        if (c.secondTarget >= 0) row["second_target"] = key(!e.activeUnit().isPlayer, c.secondTarget);
        list.push_back(std::move(row));
    }
    return list;
}

// Link delayed damage to the exact setup turn. A zone is identified by its
// battle-local ID, a single-use mark by the victim, even after displacement.
struct Trace {
    std::map<int, int> zones;
    std::map<std::string, int> marks, poisons, scents;
    Json events(const std::vector<CombatEvent>& actions, int turn, bool full = true, Json* links = nullptr) {
        Json list = Json::array();
        for (const auto& ev : actions) {
            // Batch runs keep the same setup-to-payoff links as full replays,
            // without serializing every move and ordinary hit.
            if (!full && !ev.ancestralMark && ev.abilityId != "predatory_rush" && ev.type != Event::StatusApplied &&
                ev.type != Event::ZonePlaced && ev.type != Event::ZoneTriggered && ev.type != Event::PoisonTick)
                continue;
            Json row = Json::object();
            const auto unit = key(ev.isPlayer, ev.stackIndex);
            const auto target = key(ev.targetIsPlayer, ev.targetIndex);
            if (ev.stackIndex >= 0) row["unit"] = unit;
            if (ev.targetIndex >= 0) row["target"] = target;
            if (!ev.abilityId.empty()) row["ability"] = ev.abilityId;
            if (!ev.path.empty()) row["path"] = cells(ev.path);
            if (!ev.condition.empty()) row["condition"] = ev.condition;
            if (ev.zoneId >= 0) row["zone"] = ev.zoneId;
            if (ev.turns) row["turns"] = ev.turns;
            if (ev.damage) row["damage"] = ev.damage;
            switch (ev.type) {
            case Event::UnitAttacked:
                row["type"] = "attack";
                row["ranged"] = ev.ranged;
                row["retaliation"] = ev.isRetaliation;
                row["pin"] = ev.wasFlanked;
                row["charge_pct"] = ev.abilityId == "crushing_blow" ? 0 : ev.chargePct;
                if (ev.collisionPct) row["collision_pct"] = ev.collisionPct;
                row["collision"] = ev.collision;
                row["combo_pct"] = ev.comboPct;
                if (ev.abilityId == "predatory_rush" && scents.count(target)) {
                    row["setup_turn"] = scents.at(target);
                    scents.erase(target);
                }
                if (ev.ancestralMark) {
                    row["mark_turn"] = marks.at(target);
                    marks.erase(target);
                }
                break;
            case Event::BloodFrenzy:
                row["type"] = "blood_frenzy";
                row["how"] = ev.how;
                row["healed"] = ev.healed;
                break;
            case Event::UnitDamaged:
                row["type"] = "damage";
                row["kills"] = ev.kills;
                row["survivors"] = ev.remaining;
                break;
            case Event::StatusApplied:
                row["type"] = "status";
                if (ev.abilityId == "scent_of_blood") scents[unit] = turn;
                if (CombatUnit::isAncestralMark(ev.abilityId)) marks[unit] = turn;
                if (ev.abilityId == "venom_strike" || ev.condition == "poisoned") poisons[unit] = turn;
                break;
            case Event::PoisonTick:
                row["type"] = "poison";
                if (poisons.count(unit)) row["setup_turn"] = poisons.at(unit);
                break;
            case Event::ZonePlaced:
                row["type"] = "zone_placed";
                zones[ev.zoneId] = turn;
                break;
            case Event::ZoneTriggered:
                row["type"] = "zone_triggered";
                row["hex"] = hex(ev.to);
                row["setup_turn"] = zones.at(ev.zoneId);
                break;
            case Event::ZoneExpired: row["type"] = "zone_expired"; break;
            case Event::UnitShoved:
            case Event::UnitMoved:
                row["type"] = ev.type == Event::UnitMoved ? "move" : "displacement";
                row["from"] = hex(ev.from);
                row["to"] = hex(ev.to);
                if (ev.freeStep) row["free_step"] = true;
                if (ev.stoppedShort) row["stopped_short"] = true;
                break;
            case Event::UnitDefended: row["type"] = "defend"; break;
            case Event::UnitDied: row["type"] = "death"; break;
            case Event::BattleEnded: row["type"] = "end"; break;
            case Event::AbilityUsed:
                row["type"] = "power";
                row["aim"] = hex(ev.to);
                if (ev.impact) row["impact"] = hex(*ev.impact);
                break;
            case Event::ObstaclePlaced: row["type"] = "place"; row["hex"] = hex(ev.to); break;
            case Event::ObstacleCleared: row["type"] = "clear"; row["hex"] = hex(ev.to); break;
            case Event::ObstacleAttacked: row["type"] = "attack_obstacle"; row["hex"] = hex(ev.to); break;
            case Event::ObstacleDamaged: row["type"] = "damage_obstacle"; row["hex"] = hex(ev.to); break;
            default: row["type"] = "other"; break;
            }
            if (links && (row.contains("setup_turn") || row.contains("mark_turn") || ev.type == Event::ZonePlaced)) {
                Json link = row;
                link["turn"] = turn;
                links->push_back(std::move(link));
            }
            if (full) list.push_back(std::move(row));
        }
        return list;
    }
};
} // namespace TacticsTrial
