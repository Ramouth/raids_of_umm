#pragma once
#include "hex/HexCoord.h"
#include "world/UnitType.h"
#include "world/SpecialCharacter.h"
#include <map>
#include <string>
#include <vector>
#include <memory>
#include <optional>

/*
 * SCProgressUpdate — SC state snapshot written into CombatOutcome and
 * DungeonOutcome so callers can sync the hero's SpecialCharacter after combat.
 *
 * level/xp/unlockedActions reflect the SC's state at end-of-battle.
 * Callers compute the level delta and apply stat growth to combatStats
 * using the SCDef growth tables.
 */
struct SCProgressUpdate {
    std::string                scId;
    int                        level = 1;
    int                        xp    = 0;
    std::vector<std::string>   unlockedActions;
    std::map<int, std::string> chosenBranches;  // level → branch id
};

/*
 * CombatResult — outcome of a finished battle.
 * Defined here (rather than CombatEngine.h) so CombatEvent can reference it
 * without a circular include.
 */
enum class CombatResult { Ongoing, PlayerWon, EnemyWon, Retreated };

/*
 * CombatOutcome — written by CombatState::onExit(), read by the caller via
 * a shared_ptr passed into CombatState at construction.
 *
 * survivors: one entry per living player stack (type pointer + count remaining).
 * The caller uses this to sync the hero's army after battle.
 */
struct SurvivorStack {
    const UnitType* type  = nullptr;
    int             count = 0;
};

/*
 * BattleStats — what each stack did in one battle, for the result screen.
 *
 * Damage is hit points actually taken (overkill on the last creature does not
 * count). Terrain damage and friendly fire add to damageTaken without
 * crediting an opposing stack. Every
 * blow counts: strikes, shots, retaliation, reaction fire and opportunity
 * strikes. A hit is one blow, bodyguard share included. A mad stack's blows on
 * its own side are not counted. The per-stack vectors run parallel to each
 * army's stacks; startCount is the stack's size when the battle began.
 */
struct StackStats {
    int startCount = 0;
    int damage     = 0;
    int kills      = 0;   // creatures it slew
    int biggestHit = 0;
    int damageTaken = 0;  // Actual HP lost, including bodyguard shares, hazards and friendly fire.
};

struct BattleHit {
    int  amount     = 0;
    bool isPlayer   = false;   // side of the stack that dealt it
    int  stackIndex = -1;      // -1 = nobody has landed a blow
};

struct BattleStats {
    std::vector<StackStats> player, enemy;
    int       playerDamage = 0;   // dealt by the player's side
    int       enemyDamage  = 0;
    BattleHit maxHit;             // the biggest single hit (first one on a tie)
};

// Creatures one side lost, per unit id (a companion who fell counts as one).
struct BattleLoss {
    std::string unitId;
    int         count     = 0;
    bool        companion = false;
};

struct CombatOutcome {
    CombatResult               result    = CombatResult::Ongoing;
    BattleStats                stats;                  // damage, kills, the biggest hit
    std::vector<BattleLoss>    playerLosses, enemyLosses;
    std::vector<SurvivorStack> survivors;          // living player stacks after battle
    std::vector<std::string>   itemsFound;         // item IDs awarded on PlayerWon
    std::vector<SpecialCharacter> scFound;         // SCs who join hero on PlayerWon
    std::vector<SCProgressUpdate> scUpdates;       // SC progression earned this battle
};

/*
 * CombatEvent — a single observable state change produced by CombatEngine.
 *
 * CombatEngine appends events to an internal queue during every action.
 * CombatState drains the queue each update() and plays one animation per
 * event before advancing to the next.  This decouples game-logic timing
 * from render timing and makes every new action type animatable for free.
 *
 * Field usage by Type:
 *   UnitMoved    — isPlayer, stackIndex, from, to
 *   UnitAttacked — isPlayer, stackIndex, targetIsPlayer, targetIndex,
 *                  isRetaliation, wasFlanked
 *   UnitDamaged  — isPlayer, stackIndex, damage, kills, remaining
 *   UnitDied     — isPlayer, stackIndex
 *   UnitDefended — isPlayer, stackIndex
 *   BattleEnded  — result
 */
struct CombatEvent {
    enum class Type {
        UnitMoved,
        UnitAttacked,
        UnitDamaged,
        UnitDied,
        UnitDefended,
        BattleEnded,
        ScXpGained,      // isPlayer, stackIndex, xpAmount
        ScLevelUp,       // isPlayer, stackIndex, newLevel
        AbilityUsed,     // isPlayer, stackIndex use abilityId on `to` (target*: the stack there, or -1);
                         // curseRoll (0 = no roll needed), success, curseSlows (it slowed someone)
        CurseCast = AbilityUsed,   // the old name, from when Binding Thread was the only one
        ScChoicePending, // isPlayer, stackIndex, choiceLevel, branchOptions
        Bitten,          // isPlayer, stackIndex (the bitten stack); targetIsPlayer, targetIndex (the biter)
        Madness,         // isPlayer, stackIndex: this stack is mad for its turn
        ObstacleAttacked, // isPlayer, stackIndex strike or shoot (ranged) the obstacle on `to`
        ObstacleDamaged,  // the obstacle on `to` took `damage`; `remaining` hp (0 = destroyed, removed)
        StatusApplied,    // isPlayer, stackIndex (the stack it lands on) is under abilityId for `turns` of its turns
        ObstaclePlaced,   // abilityId raised an obstacle of obstacleKind on `to` with `remaining` hp
        ObstacleCleared,  // abilityId removed the obstacle on `to`
        UnitShoved,       // isPlayer, stackIndex was pushed (or pulled: `pull`) from..to along path by abilityId;
                          // stoppedShort = something was in the way before the full distance;
                          // `how`: push | pull | slide | swap | step_in
        ZonePlaced,       // abilityId laid zone `zoneId` of obstacleKind (its kind) on `path` (cells) for `turns`
                          // more rounds; isPlayer, stackIndex: the owner
        ZoneTriggered,    // zone `zoneId` (abilityId, obstacleKind) set off on isPlayer, stackIndex at `to`:
                          // `damage` (the UnitDamaged follows), `condition` ("" = none)
        ZoneExpired,      // zone `zoneId` is gone
        PoisonTick,       // damage to the acting stack before zones, followed by UnitDamaged
        BloodFrenzy,      // how = pursue or feed, healed = actual HP restored
    };

    Type         type           = Type::BattleEnded;

    // Subject (the unit performing the action)
    bool         isPlayer       = false;
    int          stackIndex     = -1;

    // Target (UnitAttacked only)
    bool         targetIsPlayer  = false;
    int          targetIndex     = -1;
    bool         isDoubleStrike  = false;
    bool         ancestralMark   = false;  // this blow consumed the shaman's mark
    int          chargePct       = 0;
    bool         collision       = false;
    int          collisionPct    = 0;
    bool         isRetaliation   = false;  // true when this attack is a counter-attack
    bool         wasFlanked      = false;  // true when target was pinned (flanking bonus applied)
    int          comboPct = 0;            // bonus on a direct attack against a controlled target
    bool         blockedShot     = false;  // a shot through another stack (half damage)
    bool         isReaction      = false;  // a shooter firing at a stack that moved closer
    bool         isOpportunity   = false;  // a guardian striking a stack that stepped out of its reach
    bool         isPunish        = false;  // a marker striking (or shooting) its marked stack that struck someone else
    bool         freeStep        = false;  // UnitMoved: a free step another's ability gave (no reactions)
    std::string  condition;                // StatusApplied: slowed | immobilized | dazed | weakened | marked ("" = stat changes)
    std::string  how;                      // UnitShoved or BloodFrenzy
    int          healed         = 0;
    int          zoneId         = -1;      // Zone*
    bool         ranged          = false;  // UnitAttacked or ObstacleAttacked: shot

    // Damage amount (UnitDamaged only)
    int          curseRoll      = 0;
    bool         curseSlows     = false;
    std::string  abilityId;                // AbilityUsed and what it caused
    bool         success        = true;    // AbilityUsed: the roll (if any) was made
    int          turns          = 0;       // StatusApplied
    bool         pull           = false;   // UnitShoved
    bool         stoppedShort   = false;   // UnitShoved
    std::string  obstacleKind;             // ObstaclePlaced
    int          damage         = 0;
    int          kills          = 0;   // creatures that died from this damage (UnitDamaged)
    int          remaining      = 0;   // creatures left in the stack afterwards (UnitDamaged)
    bool         bodyguard      = false; // UnitDamaged: this stack took the blow meant for a companion

    // A scattered AbilityUsed keeps the aimed hex in to and the affected cells in path.
    std::optional<HexCoord> impact;

    // Movement endpoints (UnitMoved only)
    HexCoord     from;
    HexCoord     to;
    std::vector<HexCoord> path;   // UnitMoved: the exact route (after `from`), when one was chosen

    // Battle outcome (BattleEnded only)
    CombatResult result         = CombatResult::Ongoing;

    // SC progression (ScXpGained / ScLevelUp only)
    int          xpAmount       = 0;   // XP awarded this event
    int          newLevel       = 0;   // level reached (ScLevelUp)

    // Branch choice (ScChoicePending only)
    int                      choiceLevel  = 0;  // level at which the choice occurs
    std::vector<BranchOption> branchOptions;    // options for the player to choose from
};
