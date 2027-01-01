#pragma once
#include "combat/CombatLayout.h"
#include "world/Resources.h"
#include "world/UnitType.h"
#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <vector>

/*
 * Abilities and special-character classes — data, not code.
 *
 * Two optional files, loaded by ResourceManager (a missing file is not an
 * error: the built-in legacy abilities below still work). Every load error
 * names the file, the entry and the field, e.g.
 *   data/abilities.json: abilities[2] 'shove': effects[0].distance: must be 1 or more
 *
 * ── data/abilities.json ─────────────────────────────────────────────────────
 * { "abilities": [ {
 *     "id": "shove",                 required, unique (an id also listed in a
 *                                    unit's units.json "abilities" gives that unit the ability)
 *     "name": "Shove",               required
 *     "description": "...",
 *     "kind": "active",              active | passive | aura
 *     "targeting": "enemy",          active only: enemy | friend | empty_hex | hex | obstacle | self | none
 *                                    (hex: any hex of the field without an obstacle, stacks or not)
 *     "range": 3,                    hexes from the caster to the target (0 = any distance)
 *     "cooldown": 2,                 own turns it sits out after a use (0 = usable every turn)
 *     "encounter": false,            true = once per battle (an encounter power); needs cooldown 0
 *     "attack": "strike",            optional, targeting enemy only: the use IS the unit's own blow
 *                                    (an at-will with riders), see "Attacks with riders" below
 *     "unengaged": false,            true = not while a living enemy stands next to the caster
 *     "ends_turn": true,             false = the unit may still act this turn (once per turn at most)
 *     "roll": {"die": 6, "success": 3},   optional: fails (turn and cooldown still spent) below `success`
 *     "slow_chance": 25,             ice_bolt, frost_sweep, ice_burst or displacement, percent before resistance
 *     "freeze_chance": 10,           ice_burst only, percentage points of slow_chance upgraded to Freeze
 *     "ice_turns": 1,                duration on success, in the victim's own turns
 *     "freeze": false,               true upgrades a successful ice roll to no movement
 *     "effects": [ ... ]             required, at least one
 * } ] }
 *
 * Attacks with riders ("attack"): the unit's own damage, the damage rules as
 * for any attack (attack against defence, flanking, lone wolf, line of sight).
 *   "strike"  a melee blow: on an enemy it can walk next to this turn (as an
 *             attack; a dazed stack only from where it stands), retaliation as
 *             normal. No "range".
 *   "shot"    a shot from where it stands at an enemy within "range" (2+),
 *             needs a terrain line, half damage through stacks, never while
 *             engaged, no retaliation. It is the ability's own missile: no
 *             ammunition needed or spent unless "shot_interval" is set. With
 *             interval N, this replaces every Nth arrow from the stack's quiver.
 *             A shot with shot_interval may use range 0 for normal weapon range.
 *   charge    strike effect: +10% per hex travelled (up to 50%). With push,
 *             a blocked push adds another 25% of base damage on impact.
 *             With full_on_pin, a pin always gives the full run-up bonus.
 *   chain     strike effect: one adjacent enemy takes a half-strength hit.
 * The effects are riders: applied after the blow (and its retaliation), in
 * order, only if the blow landed (the unit was not cut down on the way in) and
 * the roll, if any, was made; effects on the target need it alive. Always
 * ends the turn.
 *
 * Effect primitives ("type"); every effect takes "min_level" (default 1: the
 * caster's level it needs, so one ability can grow with its character):
 *   aura            kind aura. "radius" (1+), "affects": friends | foes, and any of
 *                   "attack", "defense", "speed", "damage_pct" (dealt damage, +25 = +25%).
 *                   Applies to living stacks of that side within the radius, never to
 *                   its source. Auras do not stack: per stat the strongest bonus and the
 *                   strongest penalty in range apply.
 *   status          kind active. "rounds" (1+: the target's own turns, ending after it
 *                   acts; the turn it is cast on a stack's own turn is not counted) and
 *                   any of "attack", "defense", "speed", "move", "damage_pct". Lands on
 *                   the target stack (enemy / friend / self). "radius" (default 0) also
 *                   takes every stack of the target's side within that many hexes of it;
 *                   targeting none needs "affects": friends | foes and a radius (around
 *                   the caster). The same ability cast again refreshes, never stacks;
 *                   different statuses follow the aura rule (strongest each way).
 *   place_obstacle  targeting empty_hex. "obstacle": a combat_layouts.json obstacle kind
 *                   (its hp and opacity; or give "hp" 1+ and "opaque" here), "shape":
 *                   single | line, "length" (line: that many hexes down the target's
 *                   column, the target hex first, then alternately below and above it;
 *                   hexes off the field or already held are skipped).
 *   clear_obstacle  targeting obstacle: the obstacle on the target hex is removed.
 *   push / pull     On a melee strike, a push may specify "collision_pct" (1–100).
 *                   Add this percent of base damage if the full push is blocked.
 *                   A push or pull targets an enemy or friend. "distance" (1+): the stack is moved that
 *                   many hexes along the line from the caster through it (push) or
 *                   toward the caster (pull). It stops in front of the first hex that is
 *                   off the field, an obstacle or a living stack; nothing is damaged. A
 *                   stack that could not move a single hex is not a legal target. Forced
 *                   movement draws no reaction shots and no opportunity strikes.
 *                   Also on an attack: "affects": "friends" with a "radius" lands it on
 *                   friends around the caster instead of the target; "pick": "next" only
 *                   on the one of them who acts soonest; "until": "strike" also ends it
 *                   with that stack's next strike or shot (a +2 attack on its next blow).
 *   infestation     Adjacent enemies lose one move while the Grubs remain alive.
 *   scent_of_blood  Damaging shots scent prey until the Spitter's next turn or death.
 *   predatory_rush  A melee strike spends scent for +2 reach and, against infested
 *                   prey, +20% damage. These three effects are passive.
 *   feeding_stride  Passive. Add one move to the existing Consume status.
 *   entry_strike    Free self action once per battle. For "rounds" including the
 *                   current round, strike each enemy once per round for "strike_pct"
 *                   percent of melee damage when it walks into adjacency.
 *   opportunity_strike   kind passive: once per round, strike an enemy stack that steps
 *                   out of reach (before the step, no retaliation).
 *   blood_frenzy    kind passive. After a killing melee attack, walk up to distance
 *                   to strike once at strike_pct of normal damage. With no legal
 *                   target, restore heal_pct of one creature's HP without reviving.
 *   frost_sweep     kind passive. Melee attacks and counters also hit both flanks
 *                   for half damage. Roll for ice once per surviving enemy hit.
 *   ice_burst       on a charge or an ammunition shot with shot_interval.
 *                   Half normal damage to each stack beside the
 *                   target, including friends except the attacker. Roll for ice
 *                   on each survivor, including the primary target.
 *
 * Control (D&D 4e, docs/special_characters.md). Conditions and marks land on
 * enemies only and last "rounds" of the target's own turns (default 1: until the
 * end of its next turn; one landed on its own turn is not counted). Cast again,
 * they refresh, never stack.
 *   condition       "condition": slowed | immobilized | dazed | weakened | poisoned, "rounds".
 *                   On the targeted enemy (targeting enemy, or an attack); "radius" R
 *                   also takes every enemy within R of it; targeting none: every enemy
 *                   within "radius" (1+) of the caster.
 *                     slowed       walks at most 2 hexes
 *                     immobilized  cannot walk; it may still strike and shoot
 *                     dazed        walks or strikes, not both (no walk-and-strike)
 *                     weakened     deals half damage
 *                     poisoned     takes 5 damage at each turn start for "rounds" ticks
 *                   Immobilized is the big one: only in an encounter power, on one stack
 *                   (no radius), and never twice on the same stack in a battle (one
 *                   immobilized before is not a target of an ability that immobilizes).
 *   mark            "rounds". The marked enemy has -2 attack against anyone but its
 *                   marker (the caster); when it strikes or shoots someone else, the
 *                   marker strikes it at once if it stands next to it, or shoots it if it
 *                   can shoot (ammunition, not engaged, a terrain line): once per round
 *                   per marker, no retaliation. A new mark replaces the old one. On the
 *                   target; or "around": "caster" with a "radius" (1+): every enemy within
 *                   that many hexes of the caster where it stands after the use.
 *   zone            targeting hex | empty_hex or a shot (on the aimed hex, even on a
 *                   kill), or self | none (on the caster). "zone": its kind (free text,
 *                   what Godot draws), "shape":
 *                   single | line | ring | area, "length" (line: as place_obstacle,
 *                   except a shot spreads to connected cells around cover; ring:
 *                   at most that many of the ring's hexes, default all), "radius" (ring and
 *                   area, default 1; area includes the centre), "rounds" (1+: the rest of
 *                   this round and that many more), "on_enter" / "on_start" (at least one
 *                   true), "damage" (0+ hit points from the stack per trigger), "condition"
 *                   (slowed | dazed | weakened, never immobilized), "condition_rounds"
 *                   (default 1). "poison": true adds three subsequent turn-start ticks. A zone sets off for every enemy (every stack with "affects_all": true) that
 *                   enters one of its hexes (once per walk or forced move; a stack cut
 *                   down there dies there) or starts its turn on one (fresh conditions
 *                   then hold for that turn). Zones never block sight. With "stops_walk"
 *                   a foe may walk onto a zone hex but cannot walk through it in
 *                   the same move. Forced displacement ignores this. Hexes
 *                   off the field or under an obstacle are left out. A walk the engine
 *                   routes (doMove, an attack's walk) goes round enemy zones when a route
 *                   as long as its move allows exists. A later zone effect of the same
 *                   ability with the same "zone" grows that zone instead of placing a
 *                   second ("+5 damage from level 3": {"type": "zone", "zone": "fire",
 *                   "damage": 5, "min_level": 3}): damage adds, the longest rounds,
 *                   length and radius win, a condition is added.
 *   slide           targeting enemy or friend. "distance" (1+): the user moves the stack
 *                   to any hex within that many steps over open hexes (no obstacles, no
 *                   stacks on the way or there): useAbility's `dest`. Forced movement:
 *                   no reaction shots or opportunity strikes; zones on the way set off.
 *                   A stack with nowhere to go is not a target.
 *   swap            targeting friend: the caster and the friend change places (range =
 *                   how far it leaps). Zones there set off as for forced movement.
 *   step_in         targeting enemy or friend: the caster steps into the hex its target
 *                   stood on when the use began (after a push, or of a stack the blow
 *                   destroyed), if that hex is next to it and free then.
 *   free_step       "radius" (1+), "distance" (1+): every friend within that many hexes of
 *                   the caster may walk up to "distance" hexes now, one after another
 *                   (doFreeStep, endFreeSteps), before the turn ends; no reaction shots
 *                   or opportunity strikes, zones set off.
 * Forced movement (push, pull, slide, swap, step_in) never enters an obstacle or an
 * occupied hex. Not built: zones of control ("enemies stepping next to him stop
 * there"), "cannot be moved".
 *
 * ── data/sc_classes.json ────────────────────────────────────────────────────
 * { "classes": [ {
 *     "id": "cruth_defender",        required, unique, and not a units.json id
 *     "faction": "cruths",           required
 *     "style": "defender",           defender | changer | booster | displacer: how it plays.
 *                                    A style is not a class: each faction has its own class
 *                                    (name, stats, abilities, tree) of a style, and nothing
 *                                    in the rules depends on the style
 *     "name": "Shieldbearer",        required
 *     "title": "", "description": "",
 *     "stats": {"attack", "defense", "minDamage", "maxDamage", "hitPoints", "speed",
 *               "moveRange", "shots", "attackType"},        required: hitPoints 1+
 *     "growth": {"hitPoints", "attack", "defense", "damage"},   per level above 1
 *     "cost": {"Gold": 600},         hire price (resource names as in units.json)
 *     "upkeep": 100,                 wage scale, as a unit's "upkeep": the gold wage a day is
 *                                    AdventureSession::upkeepFor(level) * upkeep / 100
 *     "wage": {"Gold": 100},         optional: the day's wage as a pool at upkeep 100 (scaled
 *                                    by upkeepFor(level) / 100 as well); replaces the gold wage
 *     "revive": {"Gold": 290},       optional: the revive fee per level as a pool; default:
 *                                    hall "revive_fee_pct" of the hire price's gold, per level
 *     "max_level": 5,                default: the highest level in the tree
 *     "tree": [                      one node per level at most
 *       {"level": 1, "abilities": ["guard_aura"], "stats": {"defense": 1}},
 *       {"level": 2, "choice": [     exactly two options
 *          {"id": "wall", "name": "...", "description": "...", "abilities": [...], "stats": {...}},
 *          {"id": "ward", ...} ]},
 *       {"level": 3, "requires": "wall", "abilities": [...]}   only with that branch chosen
 *     ]
 * } ] }
 * Optional, beside "classes", the rules of a town's hall (defaults as shown, the
 * user's of 2026-11-16; ScHallRules):
 *   "hall": {"unpaid_cut": [10, 25],  a character unpaid 1, 2, ... days in a row fights with
 *                                     attack and defence cut by that percent (the last
 *                                     percent holds for longer runs)
 *            "leave_days": 3,         unpaid this many days in a row: it leaves for its hall
 *            "revive_days": 3,        fallen: it waits this many days at its hall
 *            "revive_fee_pct": 25}    fallen: revived for this percent of its hire price's gold
 *                                     per level (unless the class gives "revive")
 * Node / option "stats": attack, defense, damage, hitPoints, speed (added to the
 * character). A character in battle = class + level + the branch chosen at every
 * choice node up to that level (buildScUnit).
 */

// Control conditions (bit flags: a stack may carry several). Each is
// a status that lasts until the end of the target's next turn unless data says
// otherwise (see "condition" above). Marked is not a flag: it names its marker.
enum ControlCondition : unsigned {
    kSlowed      = 1u,   // walks at most kSlowedMove hexes
    kImmobilized = 2u,   // cannot walk (it may still strike and shoot)
    kDazed       = 4u,   // walks or strikes, not both
    kPoisoned    = 16u,  // zone venom ticks on the next three turn starts
    kWeakened    = 8u,   // deals half damage
    kFrozen      = 32u,  // ice prevents movement without spending the once-per-battle root
};
constexpr unsigned kControlConditions[] = {kSlowed, kImmobilized, kDazed, kWeakened, kPoisoned, kFrozen};
constexpr int kPoisonDamage = 5;
constexpr int kPoisonTurns = 3;
constexpr int kSlowedMove  = 2;
constexpr int kMarkPenalty = 2;   // attack lost against anyone but the marker
// "slowed" -> kSlowed (0 = not a condition's name); and back.
unsigned conditionFromName(const std::string& name);
const char* conditionName(unsigned condition);

// Stat changes an aura or a status gives. damagePct is on damage dealt.
struct StatMods {
    int attack = 0, defense = 0, speed = 0, move = 0, damagePct = 0, doubleStrikePct = 0;
    int fireResist = 0, iceResist = 0, poisonResist = 0;
    bool any() const { return attack || defense || speed || move || damagePct || doubleStrikePct || fireResist || iceResist || poisonResist; }
    bool harms() const { return attack < 0 || defense < 0 || speed < 0 || move < 0 || damagePct < 0; }
    bool helps() const { return attack > 0 || defense > 0 || speed > 0 || move > 0 || damagePct > 0 || doubleStrikePct > 0 || fireResist || iceResist || poisonResist; }
};

// "Strongest applies": per stat, the best bonus plus the worst penalty seen.
struct StatPool {
    StatMods best, worst;
    void add(const StatMods& m);
    StatMods total() const;
};

struct AbilityEffect {
    enum class Type { Aura, Status, PlaceObstacle, ClearObstacle, Push, Pull, OpportunityStrike, Charge, Chain,
                      Condition, Mark, Zone, Slide, Swap, StepIn, FreeStep, Scatter, IceBolt, FrostSweep,
                      RideBy, DoubleEngagement, IceBurst, BloodFrenzy, EntryStrike,
                      Infestation, ScentOfBlood, PredatoryRush, FeedingStride };
    enum class Shape { Single, Line, Ring, Area };
    Type     type = Type::Status;
    int      minLevel = 1;
    StatMods mods;                 // aura, status
    int      radius = 0;           // aura; status / condition / mark (area); zone ring / area; free_step
    bool     foes = false;         // aura: affects foes; status with targeting none: lands on foes
    bool     friends = false;      // status on an attack: lands on friends around the caster
    int      rounds = 0;           // status, condition, mark, zone
    std::string obstacle;          // place_obstacle: kind id
    int      hp = 0;
    bool     opaque = true;
    Shape    shape = Shape::Single;
    bool     shotLine = false;    // keep the shot's fire connected to the impact
    bool     fullOnPin = false;   // charge: +50% on a pin, alongside the normal +50% pin bonus
    int      length = 1;
    int      distance = 0;         // push, pull, slide, free_step, blood_frenzy
    int      collisionPct = 0;     // push on a melee strike, when stopped short
    int      strikePct = 100, healPct = 0; // blood_frenzy, entry_strike
    unsigned condition = 0;        // condition; zone (what a trigger gives)
    int      conditionRounds = 1;  // zone: how long a trigger's condition lasts
    std::string zone;              // zone: its kind (what Godot draws); one use's zones of a kind merge
    bool     grows = false;        // zone: adds to the use's earlier zone of the same kind
    int      damage = 0;           // zone damage per trigger, or scatter impact damage per thrower
    int      accuracy = 50;        // scatter centre probability in percent, remainder split six ways
    int      splash = 0;           // scatter damage per thrower to each adjacent stack
    bool stopsWalk = false;  // A walk may end here but cannot continue through.
    bool affectsAll = false;       // zone also triggers for its own side
    bool onEnter = false, onStart = false;   // zone triggers
    bool     aroundCaster = false; // mark: the area is around the caster (where it stands after the use)
    bool     pickNext = false;     // status: only the friend in the area who acts soonest
    bool     untilStrike = false;  // status: also ends with the stack's next strike or shot
};

struct AbilityDef {
    enum class Kind { Active, Passive, Aura };
    enum class Target { None, Self, Enemy, Friend, EmptyHex, Obstacle, Hex };
    // An attack ability is the unit's own blow with riders: a strike (walking up
    // first, like an attack) or a shot (from where it stands, within range).
    enum class Attack { None, Strike, Shot };
    std::string id, name, description;
    Kind   kind = Kind::Active;
    Target target = Target::None;
    Attack attack = Attack::None;
    int    range = 0;
    int    shotInterval = 0;
    int    cooldown = 0;
    int    spreadChance = 0, slowChance = 0, freezeChance = 0, iceTurns = 1;
    ControlCondition iceCondition = kSlowed;
    int    rescueDistance = 0, rescueGuard = 0;
    bool   basicCast = false;
    std::string sharedUse;  // alternate target mode of the same action
    bool   armyItem = false;      // all equipped powers draw from one use per side
    bool   encounter = false;      // once per battle
    bool   unengaged = false;
    bool   endsTurn = true;
    int    rollDie = 0, rollSuccess = 0;
    std::vector<AbilityEffect> effects;

    bool has(AbilityEffect::Type t) const {
        for (const auto& e : effects) if (e.type == t) return true;
        return false;
    }
    bool doubleCharge() const {
        return has(AbilityEffect::Type::RideBy) || has(AbilityEffect::Type::DoubleEngagement);
    }
    static const char* kindName(Kind k);
    static const char* targetName(Target t);
};

// What an aura ability gives a carrier of `level`: per stat the strongest bonus
// plus the strongest penalty of its aura effects open at that level (the rule
// auras follow in battle), its widest radius, and whom it reaches.
struct AuraSummary {
    StatMods mods;
    int  radius = 0;
    bool friends = false, foes = false;
    const char* affects() const { return friends && foes ? "both" : foes ? "foes" : "friends"; }
};
AuraSummary auraSummary(const AbilityDef& def, int level);

// Every ability by id. Pointers into a book stay valid while the book lives
// (CombatUnit::abilities points here: the book must outlive the battle).
class AbilityBook {
public:
    const AbilityDef* find(const std::string& id) const;
    // False (nothing changes) if the id is already taken, unless `replace`.
    bool add(AbilityDef def, bool replace = false);
    const std::map<std::string, AbilityDef>& all() const { return m_defs; }

    // The abilities units.json has always named by tag (binding_thread,
    // opportunity_strike), as definitions: what a battle uses when there is no
    // abilities file, and what an abilities file may redefine by id.
    static const AbilityBook& builtin();
    // A unit's units.json "aura": {radius, defense} as an aura ability.
    static const AbilityDef* unitAura(int radius, int defense);

private:
    std::map<std::string, AbilityDef> m_defs;
};

struct SCClassDef {
    // Character-only edits to a learned skill. Effect fields address a single
    // component of the recipe.
    struct Training {
        std::string skill, description;
        int effect = 0;
        std::map<std::string, int> values;
        std::optional<AbilityEffect> extra;
    };
    struct Grant {
        std::vector<std::string> abilities;
        std::optional<Training> training;
        int attack = 0, defense = 0, damage = 0, hitPoints = 0, speed = 0;
    };
    struct Option { std::string id, name, description; Grant grant; };
    struct Node {
        int level = 1;
        std::string needsBranch;        // "requires": the branch id this node needs ("" = always)
        Grant grant;
        std::vector<Option> choice;     // empty, or exactly two
    };
    std::string id, faction, style, name, description;
    bool retired = false;  // still resolves characters saved under this ID
    UnitType unit;                      // base stats, growth, cost and upkeep as a companion unit
    std::optional<ResourcePool> wage;            // "wage": the day's wage at upkeep 100 (else gold by "upkeep")
    std::optional<ResourcePool> revivePerLevel;  // "revive": the fee per level (else ScHallRules::reviveFeePct)
    int maxLevel = 1;
    std::vector<Node> tree;
    std::map<std::string, std::string> baseDescriptions;

    static bool knownStyle(const std::string& t) {
        return t == "defender" || t == "changer" || t == "booster" || t == "displacer";
    }
};

// How a town's hall keeps its characters (sc_classes.json "hall", see above).
struct ScHallRules {
    std::vector<int> unpaidCutPct = {10, 25};   // by days unpaid in a row (1, 2, ...)
    int leaveDays    = 3;
    int reviveDays   = 3;
    int reviveFeePct = 25;
    // The cut for that many days unpaid in a row (0 = paid).
    int cutFor(int unpaidDays) const {
        if (unpaidDays <= 0 || unpaidCutPct.empty()) return 0;
        return unpaidCutPct[std::min<size_t>(unpaidDays, unpaidCutPct.size()) - 1];
    }
};

// Parse an abilities file into `book` (ids already there are redefined).
// `kinds`: obstacle kinds for place_obstacle (nullptr = effects must give hp).
// `file` is the name errors carry. nullopt = success.
std::optional<std::string> parseAbilities(const std::string& text, const std::string& file,
                                          const std::map<std::string, ObstacleKind>* kinds, AbilityBook& book);

// Parse a classes file; every ability a tree names must be in `book`.
std::optional<std::string> parseScClasses(const std::string& text, const std::string& file,
                                          const AbilityBook& book, std::map<std::string, SCClassDef>& out);

// The "hall" of a classes file into `out` (left as it is when the file has none).
std::optional<std::string> parseScHallRules(const std::string& text, const std::string& file, ScHallRules& out);

struct CombatUnit;
// The character as it stands in battle: level growth, the tree's grants up to
// `level`, the options in `branches` (ids). An error names what is wrong: a level
// out of range, a choice left open, an unknown or unreachable branch. It is
// written for a player, in names ("Tarian at level 2 needs a path: Far Shield or
// Baleful Paint."); `detail` (if given) receives the same in ids, for logs and
// tests ("class 'cruth_defender': level 2 needs a branch: far_shield or baleful").
std::optional<std::string> buildScUnit(const SCClassDef& cls, int level, const std::vector<std::string>& branches,
                                       bool player, const AbilityBook& book, CombatUnit& out, std::string* detail = nullptr);
