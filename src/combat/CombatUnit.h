#pragma once
#include "combat/Ability.h"
#include "world/UnitType.h"
#include "world/SCDef.h"
#include "hex/HexCoord.h"
#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

/*
 * CombatUnit — one creature stack taking part in a battle.
 *
 * 'type' is stored by value here as a temporary measure until
 * ResourceManager exists.  Once it does, this becomes const UnitType*
 * pointing into the registry (no copy, no ownership).
 *
 * hpLeft tracks the HP of the leading creature only.
 * When hpLeft reaches 0, count decrements and hpLeft resets to type.hitPoints.
 * That logic lives in CombatEngine — this struct is pure data.
 */
struct CombatUnit {
    const UnitType* type  = nullptr; // points into ResourceManager registry — never owned
    int      count        = 0;   // creatures remaining in stack
    int      hpLeft       = 0;   // HP of the leading creature (1..type->hitPoints)
    bool     isPlayer     = false;
    bool     isDefending  = false;
    HexCoord pos;            // position on the combat grid (CombatMap coordinate space)
    int      shotsLeft    = 0;   // remaining ammo; 0 means melee-only
    bool     hasRetaliated = false; // true once this stack retaliates this round
    bool     hasReacted    = false; // true once this shooter has fired a reaction shot this round
    bool     readiedShot   = false; // may fire at stacks moving closer (also: ability "readied_shot")

    // SC progression — zero/nullptr for ordinary stacks.
    // Set by buildPlayerArmy() when the stack represents a SpecialCharacter.
    // CombatEngine updates scLevel/scXp/scUnlocked as XP is earned.
    // CombatState::onExit() reads these back into CombatOutcome::scUpdates.
    bool                     isSpecialCharacter = false;
    std::string              scId;             // matches SpecialCharacter::id
    const SCDef*             scDef    = nullptr;
    int                      scLevel  = 1;
    int                      scXp     = 0;
    int                      killXp   = 0;    // from scDef->killBonusXp
    int                      perTurnXp= 0;    // from scDef->perTurnXp
    std::vector<std::string> scUnlocked;       // actions unlocked so far

    // Branch choices made during this combat (level → chosen branch id).
    // Mirrors SpecialCharacter::chosenBranches; written back via SCProgressUpdate.
    std::map<int, std::string> scChosenBranches;

    // Flexible per-SC stat overrides (aoe_radius, push_range, etc.).
    // Engine reads these for mechanic-specific logic; unknown keys are ignored.
    std::unordered_map<std::string, int> scExtraStats;

    // Passive item bonuses — zero for ordinary stacks.
    // Populated at army-build time from SpecialCharacter::equipped[].
    int attackBonus  = 0;
    int defenseBonus = 0;
    int damageBonus  = 0;  // flat bonus added per-creature before the atk/def multiplier
    int speedBonus   = 0;  // added to type->speed for initiative order
    int hpBonus      = 0;  // added to type->hitPoints (companion level growth)

    // What auras give the stack where it stands right now (auraBonus = defence).
    // Recomputed by CombatEngine::refreshAuras() whenever anyone moves or dies.
    int auraBonus     = 0;
    int auraAttack    = 0;
    int auraSpeed     = 0;
    bool infested = false;  // adjacent to at least one enemy Grub
    int auraDamagePct = 0;
    int auraDoubleStrikePct = 0;

    // Abilities (data: see Ability.h), from the unit's tags and aura
    // (bindAbilities) or from its class tree (buildScUnit). cooldowns runs parallel:
    // own turns left before an active ability may be used again.
    std::string                    scClass;      // SCClassDef id ("" = not a class character)
    // A built army is copied for previews and simulation. Keep its resolved
    // class skills alive independently of both the source unit and the book.
    std::shared_ptr<const std::map<std::string, AbilityDef>> learned;
    std::vector<const AbilityDef*> abilities;
    std::vector<int>               cooldowns;
    std::vector<char>              spent;        // parallel too: an encounter power used this battle
    // Add an ability (one of the same id is replaced: the later book wins).
    void grant(const AbilityDef* def) {
        for (auto& a : abilities) if (a->id == def->id) { a = def; return; }
        abilities.push_back(def);
        cooldowns.push_back(0);
        spent.push_back(0);
    }
    // The definitions of the unit's ability tags in `book`, and its units.json
    // "aura": {radius, defense} as the aura ability it is.
    void bindAbilities(const AbilityBook& book) {
        for (const auto& tag : type->abilities)
            if (const AbilityDef* def = book.find(tag)) grant(def);
        if (type->auraRadius > 0 && type->auraDefense > 0)
            grant(AbilityBook::unitAura(type->auraRadius, type->auraDefense));
    }
    int abilityIndex(const std::string& id) const {
        for (int i = 0; i < static_cast<int>(abilities.size()); ++i) if (abilities[i]->id == id) return i;
        return -1;
    }
    const AbilityDef* abilityWithEffect(AbilityEffect::Type t) const {
        for (const auto* a : abilities) if (a->has(t)) return a;
        return nullptr;
    }
    bool hasEffect(AbilityEffect::Type t) const { return abilityWithEffect(t) != nullptr; }

    // Timed statuses (weaken, slow, a blessing...), one per ability that cast it.
    // turns: own turns left, counted down after this stack acts; fresh = cast
    // during this stack's own turn, which is not counted. A status carries stat
    // changes, or the control conditions it gives (Condition flags), or a mark
    // (markerIndex >= 0: the stack of side markerIsPlayer that marked it); an
    // ability's stat change, each of its conditions and its mark are separate
    // entries. untilStrike: it also ends with this stack's next strike or shot.
    struct Status {
        std::string id; StatMods mods; int turns = 0; bool fresh = false;
        unsigned conditions = 0;
        bool markerIsPlayer = false; int markerIndex = -1;
        bool untilStrike = false;
        // An entry guard lasts through round boundaries, independently of retaliation.
        int entryStrikePct = 0;
        std::vector<int> struckThisRound = {};  // opposing stack indices
        int scentSource = -1; // opposing Spitter, expires on its clock, separate from a defender mark
    };
    std::vector<Status> statuses;
    bool scented() const {
        return std::any_of(statuses.begin(), statuses.end(), [](const Status& s) { return s.scentSource >= 0; });
    }
    // The Shariw trial can reserve the next marked hit for a Rhino Rider.
    // Its normal strike still qualifies while Heavy Charge is on cooldown.
    static bool isAncestralMark(const std::string& id) {
        return id == "ancestral_mark" || id == "rhino_mark";
    }
    const char* markOnShot() const {
        if (type->hasAbility("ancestral_mark")) return "ancestral_mark";
        if (type->hasAbility("rhino_mark")) return "rhino_mark";
        return nullptr;
    }
    bool canClaimMark(const std::string& id) const {
        return id == "ancestral_mark" || (id == "rhino_mark" && abilityIndex("rhino_charge") >= 0);
    }
    bool ancestralMark(const CombatUnit* striker = nullptr) const {
        for (const auto& s : statuses)
            if (striker ? striker->canClaimMark(s.id) : isAncestralMark(s.id)) return true;
        return false;
    }
    bool flies() const { return type->hasAbility("flight"); }
    StatMods statusMods() const {
        if (statuses.empty()) return {};
        StatPool pool;
        for (const auto& s : statuses) pool.add(s.mods);
        return pool.total();
    }
    bool hasCondition(unsigned c) const {
        for (const auto& s : statuses) if (s.conditions & c) return true;
        return false;
    }
    unsigned conditions() const {
        unsigned out = 0;
        for (const auto& s : statuses) out |= s.conditions;
        return out;
    }
    const Status* mark() const {
        for (const auto& s : statuses) if (s.markerIndex >= 0) return &s;
        return nullptr;
    }
    // Attack lost striking `defender`: marked by someone else (kMarkPenalty).
    int markPenaltyAgainst(const CombatUnit& defender) const {
        const Status* m = statuses.empty() ? nullptr : mark();
        if (!m) return 0;
        return defender.isPlayer == m->markerIsPlayer && defender.battleIndex == m->markerIndex ? 0 : kMarkPenalty;
    }
    // Its index in its army (set by CombatEngine; marks name their marker by it).
    int  battleIndex      = -1;
    bool immobilizedOnce  = false;   // immobilized once this battle: never again
    bool hasPunished      = false;   // a marker's free strike, once per round
    bool hasStatus(const std::string& id) const {
        for (const auto& s : statuses) if (s.id == id) return true;
        return false;
    }
    // Turns left of dealing less damage / of being slowed (0 = neither).
    int curseTurns() const {
        int n = 0;
        for (const auto& s : statuses) if (s.mods.damagePct < 0) n = std::max(n, s.turns);
        return n;
    }
    int slowedTurns() const {
        int n = 0;
        for (const auto& s : statuses) if (s.mods.speed < 0 || s.mods.move < 0) n = std::max(n, s.turns);
        return n;
    }
    bool curseSlows() const { return slowedTurns() > 0; }
    // Damage dealt, as a factor: statuses and auras ("damage_pct"); weakened halves it.
    double damageFactor() const {
        const double f = std::max(0.1, 1.0 + (statusMods().damagePct + auraDamagePct) / 100.0);
        return !statuses.empty() && hasCondition(kWeakened) ? f * 0.5 : f;
    }

    // Renown (the Cruths' paint): attack earned this battle by destroying enemy stacks.
    int renown       = 0;

    // Rabies: a troop stack bitten by a "rabid" stack stays bitten after the battle
    // (the hero's army carries the mark) until it is tended in an own town.
    // A bitten stack may go mad at the start of its turn: for that turn CombatAI
    // plays it against the nearest stack of either side (CombatEngine::doMadTurn).
    bool bitten      = false;
    bool mad         = false;

    // Rolled once at battle start; speed + d6 determines the normal turn order.
    int initiativeRoll = 0;
    int initiativeScore() const { return effectiveSpeed() + initiativeRoll; }

    // Effective stats (base + item bonuses) — convenience used by CombatEngine.
    int effectiveAttack()  const { return type->attack  + attackBonus + renown + auraAttack + statusMods().attack; }
    int resisted(int amount, int protection = 0) const {
        // A ward reduces what gets past natural resistance. Round only once.
        return static_cast<int>((1LL * amount * (100 - type->resistance) * (100 - protection) + 5000) / 10000);
    }
    int afterIceResistance(int amount) const { return resisted(amount, statusMods().iceResist); }
    // One roll per surviving stack. Freeze replaces Slow on the low rolls.
    struct IceChances { int slow, freeze; };
    IceChances iceChances(const AbilityDef& skill) const {
        const int affected = afterIceResistance(skill.slowChance);
        const int frozen = skill.iceCondition == kFrozen ? affected :
            (skill.freezeChance ? afterIceResistance(skill.freezeChance) : 0);
        return {affected - frozen, frozen};
    }
    int effectiveDefense() const { return std::max(0, type->defense + defenseBonus + auraBonus + statusMods().defense); }
    int maxHp()            const { return type->hitPoints + hpBonus; }
    int effectiveSpeed()   const { return type->speed   + speedBonus + auraSpeed + statusMods().speed; }

    // A slowed stack still crawls: movement never drops below 1 (the slowed
    // condition: kSlowedMove at most); an immobilized one does not walk at all.
    int movementWithBonus(int bonus) const {
        int m = type->moveRange > 0 ? std::max(1, type->moveRange + statusMods().move + bonus - int(infested)) : type->moveRange;
        if (statuses.empty()) return m;
        if (hasCondition(kImmobilized | kFrozen)) return 0;
        if (hasCondition(kSlowed)) m = std::min(m, kSlowedMove);
        return m;
    }
    int effectiveMove() const { return movementWithBonus(0); }
    // How far it may walk before a strike this turn (dazed: walks or strikes, not both).
    int strikeMove() const { return !statuses.empty() && hasCondition(kDazed) ? 0 : effectiveMove(); }

    int rushMove() const {
        return hasCondition(kDazed) ? 0 : movementWithBonus(2);
    }
    bool canRush(const CombatUnit& prey) const {
        return hasEffect(AbilityEffect::Type::PredatoryRush) && prey.scented();
    }
    int strikeMoveAgainst(const CombatUnit& prey) const {
        return canRush(prey) ? rushMove() : strikeMove();
    }
    static constexpr int kHuntBonus = 20;

    bool isDead()  const { return count <= 0; }

    // Total HP across the entire stack
    int totalHp() const {
        if (count <= 0) return 0;
        return (count - 1) * maxHp() + hpLeft;
    }

    // Factory: fill hpLeft to full.  pos defaults to origin — CombatEngine
    // overwrites this in placeArmies() before any game logic runs.
    // Caller must ensure *t outlives this CombatUnit (ResourceManager guarantees this).
    static CombatUnit make(const UnitType* t, int stackCount, bool player,
                           HexCoord startPos = { 0, 0 }) {
        CombatUnit u;
        u.type          = t;
        u.count         = stackCount;
        u.hpLeft        = t->hitPoints;
        u.isPlayer      = player;
        u.isDefending   = false;
        u.pos           = startPos;
        u.shotsLeft     = t->shots;
        u.hasRetaliated = false;
        u.bindAbilities(AbilityBook::builtin());   // CombatEngine binds again from the battle's own book
        return u;
    }

    // A companion fights as one figure: level growth goes into the bonuses.
    static CombatUnit companion(const UnitType* t, int level, bool player) {
        CombatUnit u = make(t, 1, player);
        const int n = level > 1 ? level - 1 : 0;
        u.hpBonus      = t->levelGrowth.hitPoints * n;
        u.attackBonus  = t->levelGrowth.attack * n;
        u.defenseBonus = t->levelGrowth.defense * n;
        u.damageBonus  = t->levelGrowth.damage * n;
        u.hpLeft       = u.maxHp();
        u.isSpecialCharacter = true;
        u.scId         = t->id;
        u.scLevel      = level;
        return u;
    }
};
