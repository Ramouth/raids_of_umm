#include "Ability.h"
#include "CombatUnit.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <tuple>

using json = nlohmann::json;

// ── Conditions ────────────────────────────────────────────────────────────────

unsigned conditionFromName(const std::string& name) {
    if (name == "slowed")      return kSlowed;
    if (name == "immobilized") return kImmobilized;
    if (name == "dazed")       return kDazed;
    if (name == "weakened")    return kWeakened;
    if (name == "poisoned")    return kPoisoned;
    return 0;
}

const char* conditionName(unsigned condition) {
    switch (condition) {
    case kSlowed:      return "slowed";
    case kFrozen:      return "frozen";
    case kImmobilized: return "immobilized";
    case kDazed:       return "dazed";
    case kPoisoned:    return "poisoned";
    case kWeakened:    return "weakened";
    default:           return "";
    }
}

// ── StatPool ──────────────────────────────────────────────────────────────────

void StatPool::add(const StatMods& m) {
    auto take = [](int& hi, int& lo, int v) { hi = std::max(hi, v); lo = std::min(lo, v); };
    take(best.attack, worst.attack, m.attack);
    take(best.defense, worst.defense, m.defense);
    take(best.speed, worst.speed, m.speed);
    take(best.move, worst.move, m.move);
    take(best.damagePct, worst.damagePct, m.damagePct);
    best.doubleStrikePct = std::max(best.doubleStrikePct, m.doubleStrikePct);
    best.fireResist = std::max(best.fireResist, m.fireResist);
    best.iceResist = std::max(best.iceResist, m.iceResist);
    best.poisonResist = std::max(best.poisonResist, m.poisonResist);
}

StatMods StatPool::total() const {
    return {best.attack + worst.attack, best.defense + worst.defense, best.speed + worst.speed,
            best.move + worst.move, best.damagePct + worst.damagePct, best.doubleStrikePct,
            best.fireResist, best.iceResist, best.poisonResist};
}

// ── AbilityDef / AbilityBook ──────────────────────────────────────────────────

const char* AbilityDef::kindName(Kind k) {
    switch (k) {
    case Kind::Passive: return "passive";
    case Kind::Aura:    return "aura";
    default:            return "active";
    }
}

const char* AbilityDef::targetName(Target t) {
    switch (t) {
    case Target::Self:     return "self";
    case Target::Enemy:    return "enemy";
    case Target::Friend:   return "friend";
    case Target::EmptyHex: return "empty_hex";
    case Target::Obstacle: return "obstacle";
    case Target::Hex:      return "hex";
    default:               return "none";
    }
}

const AbilityDef* AbilityBook::find(const std::string& id) const {
    auto it = m_defs.find(id);
    return it != m_defs.end() ? &it->second : nullptr;
}

bool AbilityBook::add(AbilityDef def, bool replace) {
    auto it = m_defs.find(def.id);
    if (it != m_defs.end()) {
        if (!replace) return false;
        it->second = std::move(def);   // same node: pointers to it stay valid
        return true;
    }
    const std::string id = def.id;
    m_defs.emplace(id, std::move(def));
    return true;
}

namespace {
// The two abilities units.json named by tag before abilities were data. The
// numbers are the ones CombatEngine used to hard-code; data/abilities.json
// redefines either by id.
const char* kBuiltinAbilities = R"json({"abilities": [
  {"id": "binding_thread", "name": "Binding Thread",
   "description": "On a 3+ the enemy deals a quarter less damage for two turns; from level 3 it is slowed as well.",
   "kind": "active", "targeting": "enemy", "range": 4, "unengaged": true,
   "roll": {"die": 6, "success": 3},
   "effects": [{"type": "status", "rounds": 2, "damage_pct": -25},
               {"type": "status", "rounds": 2, "speed": -2, "move": -2, "min_level": 3}]},
  {"id": "opportunity_strike", "name": "Opportunity Strike",
   "description": "Once per round, strikes an enemy that steps out of reach.",
   "kind": "passive", "effects": [{"type": "opportunity_strike"}]}
]})json";
}

const AbilityBook& AbilityBook::builtin() {
    static const AbilityBook book = [] {
        AbilityBook b;
        parseAbilities(kBuiltinAbilities, "built-in abilities", nullptr, b);
        return b;
    }();
    return book;
}

const AbilityDef* AbilityBook::unitAura(int radius, int defense) {
    static std::map<std::pair<int, int>, AbilityDef> cache;
    auto it = cache.find({radius, defense});
    if (it == cache.end()) {
        AbilityDef def;
        def.id = "unit_aura";
        def.name = "Aura";
        def.description = "Friendly stacks within " + std::to_string(radius) + " gain " + std::to_string(defense) + " defence.";
        def.kind = AbilityDef::Kind::Aura;
        AbilityEffect e;
        e.type = AbilityEffect::Type::Aura;
        e.radius = radius;
        e.mods.defense = defense;
        def.effects.push_back(e);
        it = cache.emplace(std::make_pair(radius, defense), std::move(def)).first;
    }
    return &it->second;
}

// ── Parsing ───────────────────────────────────────────────────────────────────

namespace {

// Thrown with the path of the offending field; the caller prefixes file and entry.
struct Bad { std::string what; };

int intField(const json& j, const char* key, int fallback, const std::string& at) {
    if (!j.contains(key)) return fallback;
    if (!j.at(key).is_number_integer()) throw Bad{at + key + ": must be a whole number"};
    return j.at(key).get<int>();
}

bool boolField(const json& j, const char* key, bool fallback, const std::string& at) {
    if (!j.contains(key)) return fallback;
    if (!j.at(key).is_boolean()) throw Bad{at + key + ": must be true or false"};
    return j.at(key).get<bool>();
}

std::string textField(const json& j, const char* key, const std::string& at, bool required = false) {
    if (!j.contains(key)) {
        if (required) throw Bad{at + key + ": is missing"};
        return {};
    }
    if (!j.at(key).is_string()) throw Bad{at + key + ": must be text"};
    return j.at(key).get<std::string>();
}

StatMods modsFrom(const json& j, const std::string& at, bool allowMove) {
    StatMods m;
    m.attack    = intField(j, "attack", 0, at);
    m.defense   = intField(j, "defense", 0, at);
    m.speed     = intField(j, "speed", 0, at);
    m.damagePct = intField(j, "damage_pct", 0, at);
    auto resistance = [&](const char* key) {
        int pct = intField(j, key, 0, at);
        if (pct < 0 || pct > 100 || (pct && !allowMove))
            throw Bad{at + key + ": requires a status with 0 to 100 percent resistance"};
        return pct;
    };
    m.fireResist = resistance("fire_resist");
    m.iceResist = resistance("ice_resist");
    m.poisonResist = resistance("poison_resist");
    if (allowMove) m.move = intField(j, "move", 0, at);
    else if (j.contains("move")) throw Bad{at + "move: an aura cannot change movement"};
    if (j.contains("double_strike_pct")) {
        if (allowMove) throw Bad{at + "double_strike_pct requires an aura"};
        m.doubleStrikePct = intField(j, "double_strike_pct", 0, at);
        if (m.doubleStrikePct < 0 || m.doubleStrikePct > 100)
            throw Bad{at + "double_strike_pct must be between 0 and 100"};
    }
    if (!m.any()) throw Bad{at + "needs at least one of attack, defense, speed, damage_pct" + (allowMove ? ", move" : "")};
    if (m.damagePct <= -100) throw Bad{at + "damage_pct: must be above -100"};
    return m;
}

AbilityEffect effectFrom(const json& j, const AbilityDef& def, const std::map<std::string, ObstacleKind>* kinds,
                         const std::string& at) {
    using T = AbilityDef::Target;
    if (!j.is_object()) throw Bad{at.substr(0, at.size() - 1) + ": must be an object"};
    AbilityEffect e;
    const std::string type = textField(j, "type", at, true);
    e.minLevel = intField(j, "min_level", 1, at);
    if (e.minLevel < 1) throw Bad{at + "min_level: must be 1 or more"};
    auto needKind = [&](AbilityDef::Kind k) {
        if (def.kind != k) throw Bad{at + "type: '" + type + "' needs kind " + AbilityDef::kindName(k)};
    };
    auto affects = [&](bool required) {
        const std::string who = textField(j, "affects", at, required);
        if (who.empty() || who == "friends") return false;
        if (who == "foes") return true;
        throw Bad{at + "affects: must be friends or foes"};
    };
    if (type == "aura") {
        needKind(AbilityDef::Kind::Aura);
        e.type = AbilityEffect::Type::Aura;
        e.radius = intField(j, "radius", 0, at);
        if (e.radius < 1) throw Bad{at + "radius: must be 1 or more"};
        e.foes = affects(false);
        e.mods = modsFrom(j, at, false);
    } else if (type == "status") {
        needKind(AbilityDef::Kind::Active);
        e.type = AbilityEffect::Type::Status;
        e.rounds = intField(j, "rounds", 0, at);
        if (e.rounds < 1) throw Bad{at + "rounds: must be 1 or more"};
        e.radius = intField(j, "radius", 0, at);
        if (e.radius < 0) throw Bad{at + "radius: must be 0 or more"};
        e.mods = modsFrom(j, at, true);
        if (def.target == T::None) {
            e.foes = affects(true);
            if (e.radius < 1) throw Bad{at + "radius: targeting none needs a radius of 1 or more"};
        } else if (def.target == T::EmptyHex || def.target == T::Obstacle || def.target == T::Hex)
            throw Bad{at + "type: a status needs targeting enemy, friend, self or none"};
        else if (j.contains("affects")) {
            if (def.attack == AbilityDef::Attack::None)
                throw Bad{at + "affects: only with targeting none or on an attack (the target decides the side)"};
            if (affects(true)) throw Bad{at + "affects: on an attack a status lands on the target, or on friends"};
            e.friends = true;
            if (e.radius < 1) throw Bad{at + "radius: friends around the caster need a radius of 1 or more"};
        }
        const std::string pick = textField(j, "pick", at);
        if (!pick.empty() && pick != "next") throw Bad{at + "pick: must be next"};
        e.pickNext = pick == "next";
        if (e.pickNext && !e.friends && !(def.target == T::None && !e.foes))
            throw Bad{at + "pick: only for a status on friends around the caster"};
        const std::string until = textField(j, "until", at);
        if (!until.empty() && until != "strike") throw Bad{at + "until: must be strike"};
        e.untilStrike = until == "strike";
    } else if (type == "place_obstacle") {
        needKind(AbilityDef::Kind::Active);
        if (def.target != T::EmptyHex) throw Bad{at + "type: place_obstacle needs targeting empty_hex"};
        e.type = AbilityEffect::Type::PlaceObstacle;
        e.obstacle = textField(j, "obstacle", at, true);
        e.hp = intField(j, "hp", 0, at);
        e.opaque = boolField(j, "opaque", true, at);
        if (kinds) {
            auto it = kinds->find(e.obstacle);
            if (it != kinds->end()) {
                if (e.hp <= 0) e.hp = it->second.hp;
                if (!j.contains("opaque")) e.opaque = it->second.opaque;
            } else if (e.hp <= 0) throw Bad{at + "obstacle: unknown obstacle kind '" + e.obstacle + "' (or give hp)"};
        }
        if (e.hp <= 0) throw Bad{at + "hp: must be 1 or more (an obstacle that cannot be broken could seal the field)"};
        const std::string shape = j.contains("shape") ? textField(j, "shape", at) : "single";
        if (shape == "single") e.shape = AbilityEffect::Shape::Single;
        else if (shape == "line") e.shape = AbilityEffect::Shape::Line;
        else throw Bad{at + "shape: must be single or line"};
        e.length = intField(j, "length", e.shape == AbilityEffect::Shape::Line ? 0 : 1, at);
        if (e.length < 1) throw Bad{at + "length: must be 1 or more"};
        if (e.shape == AbilityEffect::Shape::Single && e.length != 1) throw Bad{at + "length: only with shape line"};
    } else if (type == "ice_bolt") {
        needKind(AbilityDef::Kind::Active);
        e.type = AbilityEffect::Type::IceBolt;
        e.damage = intField(j, "damage", 0, at);
        if (def.target != T::Enemy || e.damage < 1 || e.damage > 10000)
            throw Bad{at + "ice_bolt needs an enemy target and 1 to 10000 damage"};
    } else if (type == "scatter") {
        needKind(AbilityDef::Kind::Active);
        if (def.target != T::Hex || def.range < 3 || !def.endsTurn || !def.encounter || def.rollDie)
            throw Bad{at + "scatter needs a turn-ending encounter power targeting hex, range >= 3, without a second roll"};
        e.type = AbilityEffect::Type::Scatter;
        e.damage = intField(j, "damage", 0, at);
        e.accuracy = intField(j, "accuracy", 50, at);
        if (e.accuracy < 1 || e.accuracy > 100)
            throw Bad{at + "scatter accuracy must be 1 to 100"};
        e.splash = intField(j, "splash", 0, at);
        if (e.damage > 10000 || e.splash < 1 || e.splash >= e.damage)
            throw Bad{at + "scatter needs 0 < splash < damage <= 10000"};
    } else if (type == "clear_obstacle") {
        needKind(AbilityDef::Kind::Active);
        if (def.target != T::Obstacle) throw Bad{at + "type: clear_obstacle needs targeting obstacle"};
        e.type = AbilityEffect::Type::ClearObstacle;
    } else if (type == "push" || type == "pull") {
        needKind(AbilityDef::Kind::Active);
        if (def.target != T::Enemy && def.target != T::Friend)
            throw Bad{at + "type: " + type + " needs targeting enemy or friend"};
        e.type = type == "push" ? AbilityEffect::Type::Push : AbilityEffect::Type::Pull;
        if (j.contains("collision_pct")) {
            if (type != "push" || def.attack != AbilityDef::Attack::Strike)
                throw Bad{at + "collision_pct needs a push on a melee strike"};
            e.collisionPct = intField(j, "collision_pct", 0, at);
            if (e.collisionPct < 1 || e.collisionPct > 100)
                throw Bad{at + "collision_pct must be 1 to 100"};
        }
        e.distance = intField(j, "distance", 0, at);
        if (e.distance < 1) throw Bad{at + "distance: must be 1 or more"};
    } else if (type == "infestation" || type == "scent_of_blood" ||
               type == "predatory_rush" || type == "feeding_stride") {
        needKind(AbilityDef::Kind::Passive);
        if (type == "infestation") {
            e.type = AbilityEffect::Type::Infestation;
            e.radius = 1;
        } else if (type == "scent_of_blood") e.type = AbilityEffect::Type::ScentOfBlood;
        else if (type == "predatory_rush") e.type = AbilityEffect::Type::PredatoryRush;
        else e.type = AbilityEffect::Type::FeedingStride;
    } else if (type == "entry_strike") {
        needKind(AbilityDef::Kind::Active);
        if (def.target != T::Self || !def.encounter || def.endsTurn)
            throw Bad{at + "entry_strike needs a free, once-per-battle self action"};
        e.type = AbilityEffect::Type::EntryStrike;
        e.radius = 1;
        e.rounds = intField(j, "rounds", 0, at);
        e.strikePct = intField(j, "strike_pct", 0, at);
        if (e.rounds < 1 || e.strikePct < 1 || e.strikePct > 100)
            throw Bad{at + "entry_strike needs positive rounds and strike_pct from 1 to 100"};
    } else if (type == "opportunity_strike") {
        needKind(AbilityDef::Kind::Passive);
        e.type = AbilityEffect::Type::OpportunityStrike;
    } else if (type == "blood_frenzy") {
        needKind(AbilityDef::Kind::Passive);
        if (e.minLevel != 1) throw Bad{at + "blood_frenzy must be available from level 1"};
        e.type = AbilityEffect::Type::BloodFrenzy;
        e.distance = intField(j, "distance", 3, at);
        e.strikePct = intField(j, "strike_pct", 75, at);
        e.healPct = intField(j, "heal_pct", 20, at);
        if (e.distance < 0) throw Bad{at + "distance must be non-negative"};
        if (e.strikePct < 1 || e.strikePct > 100) throw Bad{at + "strike_pct must be 1 to 100"};
        if (e.healPct < 0 || e.healPct > 100) throw Bad{at + "heal_pct must be 0 to 100"};
    } else if (type == "frost_sweep") {
        needKind(AbilityDef::Kind::Passive);
        if (e.minLevel != 1) throw Bad{at + "frost_sweep must be available from level 1"};
        e.type = AbilityEffect::Type::FrostSweep;
    } else if (type == "condition") {
        needKind(AbilityDef::Kind::Active);
        e.type = AbilityEffect::Type::Condition;
        e.condition = conditionFromName(textField(j, "condition", at, true));
        if (!e.condition) throw Bad{at + "condition: must be slowed, immobilized, dazed, weakened or poisoned"};
        e.rounds = intField(j, "rounds", 1, at);
        if (e.rounds < 1) throw Bad{at + "rounds: must be 1 or more"};
        e.radius = intField(j, "radius", 0, at);
        if (e.radius < 0) throw Bad{at + "radius: must be 0 or more"};
        if (def.target == T::None) {
            if (e.radius < 1) throw Bad{at + "radius: targeting none needs a radius of 1 or more"};
        } else if (def.target != T::Enemy)
            throw Bad{at + "type: a condition needs targeting enemy (or an attack) or none: it lands on enemies"};
        if (e.condition == kImmobilized) {
            if (!def.encounter) throw Bad{at + "condition: immobilized only in an encounter power (\"encounter\": true)"};
            if (e.radius != 0 || def.target != T::Enemy) throw Bad{at + "condition: immobilized holds one stack (targeting enemy, no radius)"};
        }
    } else if (type == "mark") {
        needKind(AbilityDef::Kind::Active);
        e.type = AbilityEffect::Type::Mark;
        e.rounds = intField(j, "rounds", 1, at);
        if (e.rounds < 1) throw Bad{at + "rounds: must be 1 or more"};
        const std::string around = textField(j, "around", at);
        if (!around.empty() && around != "caster") throw Bad{at + "around: must be caster"};
        e.aroundCaster = around == "caster";
        e.radius = intField(j, "radius", 0, at);
        if (e.aroundCaster && e.radius < 1) throw Bad{at + "radius: around the caster needs a radius of 1 or more"};
        if (!e.aroundCaster && (e.radius != 0 || def.target != T::Enemy))
            throw Bad{at + "type: a mark needs targeting enemy (or an attack), or \"around\": \"caster\""};
    } else if (type == "charge" || type == "chain" || type == "ride_by" || type == "double_engagement" || type == "ice_burst") {
        const bool iceShot = type == "ice_burst" && def.attack == AbilityDef::Attack::Shot;
        if ((!iceShot && def.attack != AbilityDef::Attack::Strike) || e.minLevel != 1 || def.rollDie)
            throw Bad{at + "type: " + type + " needs a level-one strike without a roll"};
        if (type == "ice_burst") e.type = AbilityEffect::Type::IceBurst;
        else if (type == "ride_by") e.type = AbilityEffect::Type::RideBy;
        else if (type == "double_engagement") e.type = AbilityEffect::Type::DoubleEngagement;
        else e.type = type == "charge" ? AbilityEffect::Type::Charge : AbilityEffect::Type::Chain;
        if (type == "charge") e.fullOnPin = boolField(j, "full_on_pin", false, at);
    } else if (type == "zone") {
        needKind(AbilityDef::Kind::Active);
        if (def.target != T::Hex && def.target != T::EmptyHex && def.target != T::Self && def.target != T::None
            && def.attack != AbilityDef::Attack::Shot)
            throw Bad{at + "type: a zone needs targeting hex, empty_hex, self, none or a shot at an enemy"};
        e.type = AbilityEffect::Type::Zone;
        e.zone = textField(j, "zone", at, true);
        if (e.zone.empty()) throw Bad{at + "zone: is empty"};
        // A later effect of the same zone grows it: everything is optional there.
        const AbilityEffect* first = nullptr;
        for (const auto& earlier : def.effects)
            if (earlier.type == AbilityEffect::Type::Zone && earlier.zone == e.zone) { first = &earlier; break; }
        e.grows = first != nullptr;
        const std::string shape = j.contains("shape") ? textField(j, "shape", at) : first ? "" : "single";
        if (shape == "single") e.shape = AbilityEffect::Shape::Single;
        else if (shape == "line") e.shape = AbilityEffect::Shape::Line;
        else if (shape == "ring") e.shape = AbilityEffect::Shape::Ring;
        else if (shape == "area") e.shape = AbilityEffect::Shape::Area;
        else if (!shape.empty()) throw Bad{at + "shape: must be single, line, ring or area"};
        if (first && j.contains("shape") && e.shape != first->shape) throw Bad{at + "shape: a zone keeps its first shape"};
        if (first) e.shape = first->shape;
        e.shotLine = def.attack == AbilityDef::Attack::Shot && e.shape == AbilityEffect::Shape::Line;
        e.length = intField(j, "length", e.shape == AbilityEffect::Shape::Line ? (first ? 0 : -1) : 0, at);
        if (e.shape == AbilityEffect::Shape::Line && !first && e.length < 1) throw Bad{at + "length: a line needs a length of 1 or more"};
        if (e.length < 0) throw Bad{at + "length: must be 0 or more"};
        if ((e.shape == AbilityEffect::Shape::Single || e.shape == AbilityEffect::Shape::Area) && j.contains("length"))
            throw Bad{at + "length: only with shape line or ring"};
        e.radius = intField(j, "radius", 0, at);
        if (e.radius < 0) throw Bad{at + "radius: must be 0 or more"};
        if ((e.shape == AbilityEffect::Shape::Single || e.shape == AbilityEffect::Shape::Line) && j.contains("radius"))
            throw Bad{at + "radius: only with shape ring or area"};
        if (!first && (e.shape == AbilityEffect::Shape::Ring || e.shape == AbilityEffect::Shape::Area) && e.radius == 0) e.radius = 1;
        e.rounds = intField(j, "rounds", 0, at);
        if (!first && e.rounds < 1) throw Bad{at + "rounds: must be 1 or more"};
        if (e.rounds < 0) throw Bad{at + "rounds: must be 0 or more"};
        e.stopsWalk = boolField(j, "stops_walk", false, at);
        if (first && e.stopsWalk) throw Bad{at + "stops_walk: set on the initial zone"};
        e.affectsAll = boolField(j, "affects_all", false, at);
        if (first && e.affectsAll) throw Bad{at + "affects_all: set on the initial zone"};
        e.onEnter = boolField(j, "on_enter", false, at);
        e.onStart = boolField(j, "on_start", false, at);
        if (!first && !e.onEnter && !e.onStart) throw Bad{at + "on_enter: a zone needs on_enter or on_start (or both)"};
        e.damage = intField(j, "damage", 0, at);
        if (e.damage < 0) throw Bad{at + "damage: must be 0 or more"};
        if (j.contains("condition")) {
            e.condition = conditionFromName(textField(j, "condition", at));
            if (e.condition == kPoisoned) throw Bad{at + "use poison: true for a poison zone"};
            if (!e.condition) throw Bad{at + "condition: must be slowed, dazed or weakened"};
            if (e.condition == kImmobilized) throw Bad{at + "condition: a zone never immobilizes (that is an encounter power's, on one stack)"};
        }
        if (boolField(j, "poison", false, at)) e.condition |= kPoisoned;
        e.conditionRounds = intField(j, "condition_rounds", 1, at);
        if (e.conditionRounds < 1) throw Bad{at + "condition_rounds: must be 1 or more"};
        if (!first && e.damage == 0 && !e.condition) throw Bad{at + "damage: a zone needs damage or a condition"};
    } else if (type == "slide") {
        needKind(AbilityDef::Kind::Active);
        if (def.target != T::Enemy && def.target != T::Friend) throw Bad{at + "type: slide needs targeting enemy or friend"};
        e.type = AbilityEffect::Type::Slide;
        e.distance = intField(j, "distance", 0, at);
        if (e.distance < 1) throw Bad{at + "distance: must be 1 or more"};
    } else if (type == "swap") {
        needKind(AbilityDef::Kind::Active);
        if (def.target != T::Friend) throw Bad{at + "type: swap needs targeting friend"};
        e.type = AbilityEffect::Type::Swap;
    } else if (type == "step_in") {
        needKind(AbilityDef::Kind::Active);
        if (def.target != T::Enemy && def.target != T::Friend) throw Bad{at + "type: step_in needs targeting enemy or friend"};
        e.type = AbilityEffect::Type::StepIn;
    } else if (type == "free_step") {
        needKind(AbilityDef::Kind::Active);
        e.type = AbilityEffect::Type::FreeStep;
        e.radius = intField(j, "radius", 0, at);
        e.distance = intField(j, "distance", 0, at);
        if (e.radius < 1) throw Bad{at + "radius: must be 1 or more"};
        if (e.distance < 1) throw Bad{at + "distance: must be 1 or more"};
    } else throw Bad{at + "type: unknown effect '" + type + "'"};
    return e;
}

AbilityDef abilityFrom(const json& j, const std::map<std::string, ObstacleKind>* kinds) {
    using T = AbilityDef::Target;
    AbilityDef def;
    def.id = textField(j, "id", "", true);
    def.name = textField(j, "name", "", true);
    def.description = textField(j, "description", "");
    const std::string kind = textField(j, "kind", "", true);
    if (kind == "active")       def.kind = AbilityDef::Kind::Active;
    else if (kind == "passive") def.kind = AbilityDef::Kind::Passive;
    else if (kind == "aura")    def.kind = AbilityDef::Kind::Aura;
    else throw Bad{"kind: must be active, passive or aura"};
    if (def.kind == AbilityDef::Kind::Active) {
        const std::string target = textField(j, "targeting", "", true);
        if (target == "enemy")          def.target = T::Enemy;
        else if (target == "friend")    def.target = T::Friend;
        else if (target == "empty_hex") def.target = T::EmptyHex;
        else if (target == "obstacle")  def.target = T::Obstacle;
        else if (target == "self")      def.target = T::Self;
        else if (target == "none")      def.target = T::None;
        else if (target == "hex")       def.target = T::Hex;
        else throw Bad{"targeting: must be enemy, friend, empty_hex, hex, obstacle, self or none"};
        def.range = intField(j, "range", 0, "");
        def.cooldown = intField(j, "cooldown", 0, "");
        if (def.range < 0) throw Bad{"range: must be 0 or more"};
        if (def.cooldown < 0) throw Bad{"cooldown: must be 0 or more"};
        def.encounter = boolField(j, "encounter", false, "");
        def.armyItem = boolField(j, "army_item", false, "");
        if (def.armyItem && !def.encounter) throw Bad{"army_item requires encounter"};
        if (def.encounter && def.cooldown > 0) throw Bad{"cooldown: an encounter power is used once per battle: no cooldown"};
        def.unengaged = boolField(j, "unengaged", false, "");
        def.endsTurn = boolField(j, "ends_turn", true, "");
        if (j.contains("attack")) {
            const std::string attack = textField(j, "attack", "");
            if (attack == "strike")    def.attack = AbilityDef::Attack::Strike;
            else if (attack == "shot") def.attack = AbilityDef::Attack::Shot;
            else throw Bad{"attack: must be strike or shot"};
            if (def.target != T::Enemy) throw Bad{"attack: an attack needs targeting enemy"};
            if (!def.endsTurn) throw Bad{"ends_turn: an attack always ends the turn"};
            if (def.attack == AbilityDef::Attack::Strike && def.range > 0)
                throw Bad{"range: a strike reaches what the unit can walk next to (no range)"};
            // A shot paid for with ordinary ammunition may use the unit's normal range.
            if (def.attack == AbilityDef::Attack::Shot && def.range < 2
                && !(def.range == 0 && j.contains("shot_interval")))
                throw Bad{"range: a shot needs a range of 2 or more, or 0 with shot_interval"};
        }
        if (j.contains("roll")) {
            if (!j.at("roll").is_object()) throw Bad{"roll: must be {die, success}"};
            def.rollDie = intField(j.at("roll"), "die", 0, "roll.");
            def.rollSuccess = intField(j.at("roll"), "success", 0, "roll.");
            if (def.rollDie < 2) throw Bad{"roll.die: must be 2 or more"};
            if (def.rollSuccess < 1 || def.rollSuccess > def.rollDie) throw Bad{"roll.success: must be between 1 and the die"};
        }
    } else {
        for (const char* key : {"targeting", "range", "cooldown", "unengaged", "ends_turn", "roll", "encounter", "attack"})
            if (j.contains(key)) throw Bad{std::string(key) + ": only an active ability has this"};
    }
    if (j.contains("shot_interval")) {
        def.shotInterval = intField(j, "shot_interval", 0, "");
        if (def.attack != AbilityDef::Attack::Shot || def.shotInterval < 1)
            throw Bad{"shot_interval: needs a shot and a positive interval"};
    }
    if (!j.contains("effects") || !j.at("effects").is_array() || j.at("effects").empty())
        throw Bad{"effects: needs at least one effect"};
    int n = 0;
    for (const auto& e : j.at("effects"))
        def.effects.push_back(effectFrom(e, def, kinds, "effects[" + std::to_string(n++) + "]."));
    if (def.has(AbilityEffect::Type::BloodFrenzy) && def.effects.size() != 1)
        throw Bad{"blood_frenzy must be the only effect"};
    if (def.doubleCharge() && (def.effects.size() != 1 || !def.endsTurn))
        throw Bad{"a two-target charge must be the only effect and end the turn"};
    if (def.has(AbilityEffect::Type::IceBurst)) {
        if (def.attack == AbilityDef::Attack::Shot) {
            if (def.effects.size() != 1 || !def.shotInterval)
                throw Bad{"ice_burst on a shot needs a shot_interval and no other effects"};
        } else if (def.effects.size() != 2 || !def.has(AbilityEffect::Type::Charge)) {
            throw Bad{"ice_burst needs a charge as its only other effect"};
        }
    }
    if (j.contains("slow_chance") || j.contains("freeze_chance") || j.contains("ice_turns") || j.contains("freeze")) {
        using E = AbilityEffect::Type;
        if (!def.has(E::FrostSweep) && !def.has(E::IceBurst) && !def.has(E::IceBolt) && !def.has(E::Push) && !def.has(E::Pull))
            throw Bad{"ice needs frost_sweep, ice_burst, ice_bolt, push or pull"};
        def.slowChance = intField(j, "slow_chance", 0, "");
        if (def.slowChance < 0 || def.slowChance > 100) throw Bad{"slow_chance must be 0 to 100"};
        def.iceTurns = intField(j, "ice_turns", 1, "");
        if (def.iceTurns < 1) throw Bad{"ice_turns must be 1 or more"};
        if (boolField(j, "freeze", false, "")) def.iceCondition = kFrozen;
        if (j.contains("freeze_chance")) {
            if (!def.has(E::IceBurst) || j.contains("freeze"))
                throw Bad{"freeze_chance needs ice_burst without the freeze flag"};
            def.freezeChance = intField(j, "freeze_chance", 0, "");
            if (def.freezeChance < 0 || def.freezeChance > def.slowChance)
                throw Bad{"freeze_chance must be between 0 and slow_chance"};
        }
    }
    if (def.has(AbilityEffect::Type::Scatter)) {
        const auto& blast = def.effects.front();
        // A zone targets the chosen hex, so only a guaranteed landing can leave one.
        const bool lingering = def.effects.size() == 2 && blast.accuracy == 100
                            && def.effects.back().type == AbilityEffect::Type::Zone;
        if (blast.type != AbilityEffect::Type::Scatter || blast.minLevel != 1 || (def.effects.size() != 1 && !lingering))
            throw Bad{"scatter must be first and available from level 1. Only a precise blast may add a zone"};
    }
    return def;
}

// "file: list[i] 'id': " — the entry an error belongs to.
std::string entryName(const std::string& file, const char* list, int index, const json& j) {
    std::string out = file + ": " + list + "[" + std::to_string(index) + "]";
    if (j.is_object() && j.contains("id") && j.at("id").is_string()) out += " '" + j.at("id").get<std::string>() + "'";
    return out + ": ";
}

// Training resolves once while assembling a character. The engine, previews and
// AI then consume ordinary AbilityDefs with no class-specific level checks.
void train(AbilityDef& def, const SCClassDef::Training& edit, const std::string& at) {
    if (edit.effect < 0 || edit.effect >= static_cast<int>(def.effects.size()))
        throw Bad{at + "effect index outside skill"};
    auto& e = def.effects[edit.effect];
    const bool flow = edit.values.count("cooldown") && edit.values.at("cooldown") == 0;
    const bool duration = e.type == AbilityEffect::Type::Condition && e.condition == kSlowed && edit.values.count("rounds");
    const bool convertDuration = duration && ((flow && e.rounds > 1) || (!flow && def.cooldown == 0));
    for (const auto& [key, value] : edit.values) {
        if (key == "range") def.range = value;
        else if (key == "range_bonus") def.range += value;
        else if (key == "spread") def.spreadChance = value;
        else if (key == "ice") def.slowChance = value;
        else if (key == "ice_turns") def.iceTurns = value;
        else if (key == "freeze") def.iceCondition = kFrozen;
        else if (key == "rescue") def.rescueDistance = value;
        else if (key == "rescue_guard") def.rescueGuard = value;
        else if (key == "free") def.endsTurn = false;
        else if (key == "basic") def.basicCast = true;
        else if (key == "cooldown") def.cooldown = value;
        else if (key == "distance") e.distance = value;
        else if (key == "radius") e.radius = value;
        else if (key == "damage") e.damage = value;
        else if (key == "splash") e.splash = value;
        else if (key == "accuracy") e.accuracy = value;
        else if (key == "rounds") e.rounds = value;
        else if (key == "length") e.length = value;
        else if (key == "hp") e.hp = value;
        else if (key == "move") e.mods.move = value;
        else if (key == "speed") e.mods.speed = value;
        else if (key == "defense") e.mods.defense = value;
        else if (key == "attack") e.mods.attack = value;
        else if (key == "damage_pct") e.mods.damagePct = value;
        else if (key == "double_strike_pct") e.mods.doubleStrikePct = value;
        else throw Bad{at + "unknown training field " + key};
    }
    if (edit.extra) def.effects.push_back(*edit.extra);
    if (flow) def.description = "Shoot while unengaged every turn. Cap movement at 2 for one turn.";
    else if (!convertDuration) def.description += " " + edit.description;
    if (convertDuration) {
        def.effects[edit.effect].rounds = 1;
        AbilityEffect penalty;
        penalty.type = AbilityEffect::Type::Status;
        penalty.rounds = 1;
        penalty.mods.speed = -1;
        def.effects.push_back(penalty);
        def.description += " Duration training now grants −1 initiative for one turn.";
    }
}

void keepBaseEffects(AbilityDef& def) {
    auto& effects = def.effects;
    effects.erase(std::remove_if(effects.begin(), effects.end(),
                                 [](const AbilityEffect& e) { return e.minLevel > 1; }), effects.end());
}

SCClassDef::Grant grantFrom(const json& j, const AbilityBook& book, const std::string& at) {
    SCClassDef::Grant g;
    if (j.contains("abilities")) {
        if (!j.at("abilities").is_array()) throw Bad{at + "abilities: must be a list of ability ids"};
        int n = 0;
        for (const auto& a : j.at("abilities")) {
            const std::string where = at + "abilities[" + std::to_string(n++) + "]";
            if (!a.is_string()) throw Bad{where + ": must be an ability id"};
            if (!book.find(a.get<std::string>())) throw Bad{where + ": unknown ability '" + a.get<std::string>() + "'"};
            g.abilities.push_back(a.get<std::string>());
        }
    }
    if (j.contains("stats")) {
        const json& s = j.at("stats");
        if (!s.is_object()) throw Bad{at + "stats: must be an object"};
        for (const auto& [key, value] : s.items())
            if (key != "attack" && key != "defense" && key != "damage" && key != "hitPoints" && key != "speed")
                throw Bad{at + "stats." + key + ": unknown stat (attack, defense, damage, hitPoints, speed)"};
        g.attack    = intField(s, "attack", 0, at + "stats.");
        g.defense   = intField(s, "defense", 0, at + "stats.");
        g.damage    = intField(s, "damage", 0, at + "stats.");
        g.hitPoints = intField(s, "hitPoints", 0, at + "stats.");
        g.speed     = intField(s, "speed", 0, at + "stats.");
    }
    if (j.contains("improve")) {
        SCClassDef::Training t;
        t.skill = textField(j, "improve", at, true);
        const auto* skill = book.find(t.skill);
        if (!skill) throw Bad{at + "unknown training skill " + t.skill};
        t.effect = intField(j, "effect", 0, at);
        t.description = textField(j, "description", at, true);
        if (j.contains("set")) {
            if (!j["set"].is_object()) throw Bad{at + "set must be an object"};
            for (const auto& [key, value] : j["set"].items()) {
                int n = intField(j["set"], key.c_str(), 0, at);
                if (n < ((key == "speed" || key == "move") ? -5 : key == "cooldown" ? 0 : 1) || n > 100)
                    throw Bad{at + "training value out of bounds"};
                t.values[key] = n;
            }
        }
        if (j.contains("extra")) t.extra = effectFrom(j["extra"], *skill, nullptr, at + "extra.");
        if (!t.extra && t.values.empty()) throw Bad{at + "empty improvement"};
        AbilityDef probe = *skill;
        keepBaseEffects(probe);
        train(probe, t, at);
        g.training = std::move(t);
    }
    return g;
}

// A resource pool field ({"Gold": 600, "Crystal": 1}), every amount 0 or more.
ResourcePool poolField(const json& j, const char* key, const std::string& at) {
    static const char* kResourceKeys[] = {"Gold", "Wood", "Stone", "Obsidian", "Crystal"};
    ResourcePool out;
    const json& pool = j.at(key);
    if (!pool.is_object()) throw Bad{at + key + ": must be an object of resource amounts"};
    for (const auto& [name, value] : pool.items()) {
        int slot = -1;
        for (int i = 0; i < RESOURCE_COUNT; ++i) if (name == kResourceKeys[i]) slot = i;
        if (slot < 0) throw Bad{at + key + "." + name + ": unknown resource"};
        if (!value.is_number_integer() || value.get<int>() < 0) throw Bad{at + key + "." + name + ": must be 0 or more"};
        out[static_cast<Resource>(slot)] = value.get<int>();
    }
    return out;
}

SCClassDef classFrom(const json& j, const AbilityBook& book, const json& training) {
    SCClassDef c;
    c.id = textField(j, "id", "", true);
    c.faction = textField(j, "faction", "", true);
    c.retired = boolField(j, "retired", false, "");
    c.style = textField(j, "style", "", true);
    if (!SCClassDef::knownStyle(c.style)) throw Bad{"style: must be defender, changer, booster or displacer"};
    c.name = textField(j, "name", "", true);
    c.description = textField(j, "description", "");
    if (c.faction.empty()) throw Bad{"faction: is empty"};

    UnitType& u = c.unit;
    u.id = c.id;
    u.name = c.name;
    u.description = c.description;
    u.title = textField(j, "title", "");
    u.faction = "companion";                 // fights as a companion: one figure, shielded, hunted
    u.abilities = {"companion"};
    if (!j.contains("stats") || !j.at("stats").is_object()) throw Bad{"stats: is missing"};
    const json& s = j.at("stats");
    for (const auto& [key, value] : s.items())
        if (key != "attack" && key != "defense" && key != "minDamage" && key != "maxDamage" && key != "hitPoints"
            && key != "speed" && key != "moveRange" && key != "shots" && key != "attackType")
            throw Bad{"stats." + key + ": unknown stat"};
    u.resistance = intField(j, "resistance", 0, "");
    if (u.resistance < 0 || u.resistance > 50) throw Bad{"resistance: expected 0 to 50"};
    u.attack    = intField(s, "attack", 1, "stats.");
    u.defense   = intField(s, "defense", 1, "stats.");
    u.minDamage = intField(s, "minDamage", 1, "stats.");
    u.maxDamage = intField(s, "maxDamage", u.minDamage, "stats.");
    u.hitPoints = intField(s, "hitPoints", 0, "stats.");
    u.speed     = intField(s, "speed", 4, "stats.");
    u.moveRange = intField(s, "moveRange", 3, "stats.");
    u.shots     = intField(s, "shots", 0, "stats.");
    if (u.hitPoints < 1) throw Bad{"stats.hitPoints: must be 1 or more"};
    if (u.minDamage < 0 || u.maxDamage < u.minDamage) throw Bad{"stats.maxDamage: must not be below minDamage"};
    if (u.moveRange < 0 || u.shots < 0) throw Bad{"stats.moveRange: moveRange and shots must be 0 or more"};
    const std::string attackType = s.contains("attackType") ? textField(s, "attackType", "stats.") : "physical";
    if (attackType == "physical")      { u.attackType = AttackType::Physical; u.defBypassRatio = 0.0f; }
    else if (attackType == "piercing") { u.attackType = AttackType::Piercing; u.defBypassRatio = 0.5f; }
    else if (attackType == "magical")  { u.attackType = AttackType::Magical;  u.defBypassRatio = 1.0f; }
    else throw Bad{"stats.attackType: must be physical, piercing or magical"};
    if (j.contains("growth")) {
        const json& g = j.at("growth");
        if (!g.is_object()) throw Bad{"growth: must be an object"};
        u.levelGrowth = {intField(g, "hitPoints", 0, "growth."), intField(g, "attack", 0, "growth."),
                         intField(g, "defense", 0, "growth."), intField(g, "damage", 0, "growth.")};
    }
    if (j.contains("cost")) u.cost = poolField(j, "cost", "");
    u.skirmishGold = intField(j, "skirmishGold", 0, "");
    if (u.skirmishGold < 0) throw Bad{"skirmishGold: must be non-negative"};
    u.upkeep = intField(j, "upkeep", 100, "");
    if (u.upkeep < 0) throw Bad{"upkeep: must be 0 or more"};
    if (j.contains("wage"))   c.wage = poolField(j, "wage", "");
    if (j.contains("revive")) c.revivePerLevel = poolField(j, "revive", "");

    int highest = 1;
    if (j.contains("tree")) {
        if (!j.at("tree").is_array()) throw Bad{"tree: must be a list of level nodes"};
        int n = 0;
        for (auto nj : j.at("tree")) {
            const std::string at = "tree[" + std::to_string(n++) + "].";
            if (!nj.is_object()) throw Bad{at.substr(0, at.size() - 1) + ": must be an object"};
            SCClassDef::Node node;
            node.level = intField(nj, "level", 0, at);
            if (node.level < 1) throw Bad{at + "level: must be 1 or more"};
            node.needsBranch = textField(nj, "requires", at);
            node.grant = grantFrom(nj, book, at);
            if (nj.contains("train")) {
                const auto skill = textField(nj, "train", at, true);
                if (!training.contains(skill) || !training[skill].contains("options") || !training[skill]["options"].is_array()) throw Bad{at + "missing training for " + skill};
                nj["choice"] = training[skill]["options"];
                int optionIndex = 0;
                for (auto& o : nj["choice"]) {
                    o["id"] = "train_" + skill + "_" + std::to_string(++optionIndex);
                    o["improve"] = skill;
                }
            }
            if (nj.contains("choice")) {
                const json& options = nj.at("choice");
                if (!options.is_array() || options.size() != 2) throw Bad{at + "choice: needs exactly two options"};
                int k = 0;
                for (const auto& oj : options) {
                    const std::string oat = at + "choice[" + std::to_string(k++) + "].";
                    if (!oj.is_object()) throw Bad{oat.substr(0, oat.size() - 1) + ": must be an object"};
                    SCClassDef::Option option;
                    option.id = textField(oj, "id", oat, true);
                    option.name = textField(oj, "name", oat, true);
                    option.description = textField(oj, "description", oat);
                    option.grant = grantFrom(oj, book, oat);
                    node.choice.push_back(std::move(option));
                }
                if (node.choice[0].id == node.choice[1].id) throw Bad{at + "choice[1].id: both options have the same id"};
            }
            highest = std::max(highest, node.level);
            c.tree.push_back(std::move(node));
        }
    }
    // After every skill has had a fork, revisit the unchosen upgrade
    // versus training a stat. Only the matching earlier path opens each pair.
    if (j.contains("revisit")) {
        const auto& levels = j["revisit"];
        if (!levels.is_array()) throw Bad{"revisit must list training levels"};
        const size_t count = c.tree.size();
        for (const auto& earlier : levels) {
            if (!earlier.is_number_integer()) throw Bad{"revisit needs a level"};
            const int next = ++highest;
            bool found = false;
            for (size_t i = 0; i < count; ++i) {
                if (c.tree[i].level != earlier || c.tree[i].choice.empty()) continue;
                const auto options = c.tree[i].choice;
                for (int k = 0; k < 2; ++k) {
                    auto upgrade = options[1-k];
                    if (!upgrade.grant.training) throw Bad{"revisit needs a training choice"};
                    SCClassDef::Node n;
                    n.level = next;
                    n.needsBranch = options[k].id;
                    upgrade.id = "finish_" + upgrade.id;
                    SCClassDef::Option stat;
                    stat.id = "stat_" + n.needsBranch;
                    const bool strength = next % 2 == 0;
                    stat.name = strength ? "Attack" : "Defence";
                    stat.description = strength ? "Gain 1 attack." : "Gain 1 defence.";
                    if (strength) stat.grant.attack = 1;
                    else stat.grant.defense = 1;
                    n.choice = {upgrade, stat};
                    c.tree.push_back(n);
                    found = true;
                }
            }
            if (!found) throw Bad{"revisit names a missing training level"};
        }
    }
    // Branch ids are unique in a class; a level has one choice at most on any path;
    // "requires" names a branch of an earlier level.
    std::map<std::string, int> branchLevel;
    for (size_t i = 0; i < c.tree.size(); ++i)
        for (const auto& option : c.tree[i].choice)
            if (!branchLevel.emplace(option.id, c.tree[i].level).second)
                throw Bad{"tree[" + std::to_string(i) + "].choice: branch id '" + option.id + "' is used twice"};
    for (size_t i = 0; i < c.tree.size(); ++i) {
        const auto& node = c.tree[i];
        const std::string at = "tree[" + std::to_string(i) + "].";
        if (!node.needsBranch.empty()) {
            auto it = branchLevel.find(node.needsBranch);
            if (it == branchLevel.end()) throw Bad{at + "requires: unknown branch '" + node.needsBranch + "'"};
            if (it->second >= node.level) throw Bad{at + "requires: branch '" + node.needsBranch + "' is not chosen before this level"};
        }
        for (size_t k = 0; k < i; ++k)
            if (c.tree[k].level == node.level && c.tree[k].needsBranch == node.needsBranch)
                throw Bad{at + "level: level " + std::to_string(node.level) + " already has a node"
                          + (node.needsBranch.empty() ? "" : " for branch '" + node.needsBranch + "'")};
    }
    if (boolField(j, "manual_training", false, "")) {
        auto registerSkills = [&](const SCClassDef::Grant& g) {
            for (const auto& id : g.abilities) {
                if (!training.contains(id)) throw Bad{"missing training for " + id};
                c.baseDescriptions[id] = textField(training[id], "base", id + ".", true);
            }
        };
        for (const auto& node : c.tree) {
            registerSkills(node.grant);
            for (const auto& option : node.choice) registerSkills(option.grant);
        }
    }
    c.maxLevel = intField(j, "max_level", highest, "");
    if (c.maxLevel < highest) throw Bad{"max_level: is below the tree's highest level"};
    if (c.maxLevel > 30) throw Bad{"max_level: must be 30 or less"};
    return c;
}

} // namespace

std::optional<std::string> parseAbilities(const std::string& text, const std::string& file,
                                          const std::map<std::string, ObstacleKind>* kinds, AbilityBook& book) {
    json root;
    try { root = json::parse(text); }
    catch (const json::exception& e) { return file + ": not valid JSON: " + e.what(); }
    if (!root.is_object() || !root.contains("abilities") || !root.at("abilities").is_array())
        return file + ": abilities: must be a list";
    std::vector<std::string> seen;
    int index = 0;
    for (const auto& j : root.at("abilities")) {
        const std::string entry = entryName(file, "abilities", index++, j);
        if (!j.is_object()) return entry + "must be an object";
        try {
            AbilityDef def = abilityFrom(j, kinds);
            if (def.id.empty()) return entry + "id: is empty";
            if (std::find(seen.begin(), seen.end(), def.id) != seen.end()) return entry + "id: is defined twice";
            seen.push_back(def.id);
            book.add(std::move(def), true);
        } catch (const Bad& bad) { return entry + bad.what; }
    }
    return std::nullopt;
}

std::optional<std::string> parseScClasses(const std::string& text, const std::string& file,
                                          const AbilityBook& book, std::map<std::string, SCClassDef>& out) {
    json root;
    try { root = json::parse(text); }
    catch (const json::exception& e) { return file + ": not valid JSON: " + e.what(); }
    if (!root.is_object() || !root.contains("classes") || !root.at("classes").is_array())
        return file + ": classes: must be a list";
    const json emptyTraining = json::object();
    const auto& training = root.contains("training") ? root.at("training") : emptyTraining;
    int index = 0;
    for (const auto& j : root.at("classes")) {
        const std::string entry = entryName(file, "classes", index++, j);
        if (!j.is_object()) return entry + "must be an object";
        try {
            SCClassDef c = classFrom(j, book, training);
            if (c.id.empty()) return entry + "id: is empty";
            if (out.count(c.id)) return entry + "id: is defined twice";
            const std::string id = c.id;
            out.emplace(id, std::move(c));
        } catch (const Bad& bad) { return entry + bad.what; }
    }
    return std::nullopt;
}

std::optional<std::string> parseScHallRules(const std::string& text, const std::string& file, ScHallRules& out) {
    json root;
    try { root = json::parse(text); }
    catch (const json::exception& e) { return file + ": not valid JSON: " + e.what(); }
    if (!root.is_object() || !root.contains("hall")) return std::nullopt;   // the defaults
    const json& j = root.at("hall");
    if (!j.is_object()) return file + ": hall: must be an object";
    try {
        ScHallRules rules;
        if (j.contains("unpaid_cut")) {
            const json& cuts = j.at("unpaid_cut");
            if (!cuts.is_array()) throw Bad{"unpaid_cut: must be a list of percents"};
            rules.unpaidCutPct.clear();
            for (const auto& pct : cuts) {
                if (!pct.is_number_integer() || pct.get<int>() < 0 || pct.get<int>() > 100)
                    throw Bad{"unpaid_cut: every percent must be 0 to 100"};
                rules.unpaidCutPct.push_back(pct.get<int>());
            }
        }
        rules.leaveDays    = intField(j, "leave_days", rules.leaveDays, "");
        rules.reviveDays   = intField(j, "revive_days", rules.reviveDays, "");
        rules.reviveFeePct = intField(j, "revive_fee_pct", rules.reviveFeePct, "");
        if (rules.leaveDays < 1)    throw Bad{"leave_days: must be 1 or more"};
        if (rules.reviveDays < 0)   throw Bad{"revive_days: must be 0 or more"};
        if (rules.reviveFeePct < 0) throw Bad{"revive_fee_pct: must be 0 or more"};
        out = rules;
    } catch (const Bad& bad) { return file + ": hall." + bad.what; }
    return std::nullopt;
}

// ── A class character in battle ───────────────────────────────────────────────

AuraSummary auraSummary(const AbilityDef& def, int level) {
    AuraSummary out;
    StatPool pool;
    for (const AbilityEffect& e : def.effects) {
        if (e.type != AbilityEffect::Type::Aura || level < e.minLevel) continue;
        pool.add(e.mods);
        out.radius = std::max(out.radius, e.radius);
        (e.foes ? out.foes : out.friends) = true;
    }
    out.mods = pool.total();
    return out;
}

std::optional<std::string> buildScUnit(const SCClassDef& cls, int level, const std::vector<std::string>& branches,
                                       bool player, const AbilityBook& book, CombatUnit& out, std::string* detail) {
    const std::string who = "class '" + cls.id + "': ";
    const std::string name = cls.name.empty() ? cls.id : cls.name;
    // The player's sentence, and the same in ids.
    auto problem = [&](const std::string& shown, const std::string& ids) {
        if (detail) *detail = who + ids;
        return shown;
    };
    auto optionName = [](const SCClassDef::Option& o) { return o.name.empty() ? o.id : o.name; };
    if (level < 1 || level > cls.maxLevel)
        return problem(name + " has levels 1 to " + std::to_string(cls.maxLevel) + ", not " + std::to_string(level) + ".",
                       "level must be between 1 and " + std::to_string(cls.maxLevel));
    CombatUnit u = CombatUnit::companion(&cls.unit, level, player);
    u.scClass = cls.id;
    std::vector<std::string> used;
    auto chosen = [&](const std::string& id) { return std::find(branches.begin(), branches.end(), id) != branches.end(); };
    auto learned = std::make_shared<std::map<std::string, AbilityDef>>();
    auto apply = [&](const SCClassDef::Grant& g) -> std::optional<std::string> {
        u.attackBonus  += g.attack;
        u.defenseBonus += g.defense;
        u.damageBonus  += g.damage;
        u.hpBonus      += g.hitPoints;
        u.speedBonus   += g.speed;
        for (const auto& id : g.abilities) {
            const AbilityDef* def = book.find(id);
            if (!def) return problem(who + "unknown ability '" + id + "'", "unknown ability '" + id + "'");
            if (auto base = cls.baseDescriptions.find(id); base != cls.baseDescriptions.end()) {
                auto& local = learned->emplace(id, *def).first->second;
                keepBaseEffects(local);
                local.description = base->second;
                def = &local;
            }
            u.grant(def);
        }
        if (g.training) {
            auto it = learned->find(g.training->skill);
            if (it == learned->end()) return problem("Learn the skill before improving it.", "missing " + g.training->skill);
            train(it->second, *g.training, who);
        }
        return std::nullopt;
    };
    // Levels in order, so a node's "requires" sees the choices made below it.
    std::vector<const SCClassDef::Node*> nodes;
    for (const auto& node : cls.tree) if (node.level <= level) nodes.push_back(&node);
    std::stable_sort(nodes.begin(), nodes.end(), [](const auto* a, const auto* b) { return a->level < b->level; });
    for (const auto* node : nodes) {
        if (!node->needsBranch.empty() && std::find(used.begin(), used.end(), node->needsBranch) == used.end()) continue;
        if (auto e = apply(node->grant)) return e;
        if (node->choice.empty()) continue;
        const bool first = chosen(node->choice[0].id), second = chosen(node->choice[1].id);
        if (first == second)
            return problem(name + " at level " + std::to_string(node->level) + (first ? " takes one path, not both: " : " needs a path: ")
                               + optionName(node->choice[0]) + " or " + optionName(node->choice[1]) + ".",
                           "level " + std::to_string(node->level) + (first ? " takes one branch, not both: " : " needs a branch: ")
                               + node->choice[0].id + " or " + node->choice[1].id);
        const auto& option = node->choice[first ? 0 : 1];
        used.push_back(option.id);
        u.scChosenBranches[node->level] = option.id;
        if (auto e = apply(option.grant)) return e;
    }
    for (const auto& id : branches)
        if (std::find(used.begin(), used.end(), id) == used.end()) {
            std::string path = "'" + id + "'";   // its name, if the class has such a path at all
            for (const auto& node : cls.tree)
                for (const auto& option : node.choice) if (option.id == id) path = optionName(option);
            return problem(name + " at level " + std::to_string(level) + " cannot take the path " + path + ".",
                           "branch '" + id + "' is not open at level " + std::to_string(level));
        }
    // Build alternate actions only after all choices have been resolved. They
    // reuse ordinary targeting, collision, hazard and AI movement evaluation.
    auto mode = [&](AbilityDef def) {
        auto [it, added] = learned->emplace(def.id, def);
        if (added) u.grant(&it->second);
    };
    const auto granted = u.abilities;
    for (const auto* ability : granted) {
        if (!learned->count(ability->id)) continue;
        using E = AbilityEffect::Type;
        const auto& skill = *ability;
        if (skill.has(E::Pull)) {
            AbilityDef ally = skill;
            ally.id += "_ally";
            ally.name += " · Rescue";
            ally.sharedUse = skill.id;
            ally.target = AbilityDef::Target::Friend;
            ally.unengaged = !skill.rescueDistance && (skill.unengaged || skill.attack == AbilityDef::Attack::Shot);
            ally.attack = AbilityDef::Attack::None;
            ally.effects.clear();
            for (const auto& effect : skill.effects)
                if (effect.type == E::Pull) ally.effects.push_back(effect);
            if (skill.rescueDistance) ally.effects.front().distance = skill.rescueDistance;
            ally.description = "Pull a friend up to " + std::to_string(ally.effects.front().distance)
                + " hexes toward you without a hit or daze. Shares use with " + skill.name + ".";
            if (skill.rescueGuard) {
                AbilityEffect guard;
                guard.type = E::Status;
                guard.mods.defense = skill.rescueGuard;
                guard.rounds = 1;
                ally.effects.push_back(guard);
                ally.description += " Grants +2 defence for one turn.";
            }
            mode(std::move(ally));
        }
        if (!skill.basicCast) continue;
        AbilityDef basic = skill;
        basic.id += "_basic";
        basic.name += " · Focus";
        basic.encounter = false;
        basic.endsTurn = true;
        basic.spreadChance = 0;
        basic.effects.resize(1);
        auto& e = basic.effects.front();
        if (e.type == E::Slide) {
            e.distance = 1;
            basic.description = "Slide one stack by one hex. Uses your action.";
        } else if (e.type == E::Scatter) {
            e.accuracy = 100;
            e.splash = 0;
            basic.description = "Aimed stone at range 3–6. Deals 7 damage with no splash.";
        } else if (e.type == E::Zone) {
            e.shape = AbilityEffect::Shape::Single;
            e.length = 1;
            e.rounds = 0;
            e.damage = 10;
            basic.description = "Light one hex until round end. Enemies take 10 on entry or turn start.";
        }
        mode(std::move(basic));
    }
    if (!learned->empty()) u.learned = learned;
    u.hpLeft = u.maxHp();
    out = std::move(u);
    return std::nullopt;
}
