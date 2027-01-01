#pragma once
#include "hex/HexCoord.h"
#include <optional>
#include <string>
#include <vector>

class CombatEngine;
struct CombatUnit;

/*
 * CombatAI — scored-heuristic driver for any combat stack.
 *
 * Works for enemy turns, friendly auto-battle (TAB / Godot "Auto-battle") and
 * headless auto-resolve (AdventureSession::autoBattle, battle_sim, demo_bot).
 * Depends only on CombatEngine's public interface — no SDL, no GL.
 *
 * Rules (HoMM3): a melee stack may walk and strike in one turn; shooters with
 * ammo shoot or move.  Every candidate ends the turn:
 *
 *   Attack  — one candidate per (standing hex, target): shoot from here,
 *             strike from here, or walk to any legal hex next to the target
 *             and strike.  value = threat removed from the target (its
 *             damage-per-turn × fraction of its HP destroyed, expected value
 *             of the real damage formula, exact pinning for that hex) + bonus
 *             for wiping the stack − threat lost to retaliation, plus the
 *             prospects of the hex we end on minus our exposure there.
 *   Move    — walk without striking: best (discounted) attack set up for next
 *             turn — flanking hexes score higher, targets already claimed by
 *             allies are devalued (spreading), crowded hexes cost a little —
 *             minus exposure.
 *   Defend  — hold position. When a strike is possible, holding takes a
 *             small penalty and gets no credit for the defence bonus.
 *
 * Exposure = expected strikes from melee foes that act before our next turn
 * and can reach the hex through the current board. Multiple threats increase
 * risk. An attacker that can pin us gets the damage bonus and denies a reply.
 * Credit at most one retaliation per round. Exposure fades out by round 4
 * and is off when only the other side has shooters, to keep combat moving.
 *
 * A guaranteed wipe gets extra credit for allies next to the target. For
 * nonlethal shots the AI favours a clear line between similar options.
 * An ancestral mark is valued using the first eligible ally in the remaining
 * turn queue that could hit the target. Its value falls if the target acts
 * before that ally.
 *
 * Companions (single figures with an aura) are valued kCompanionValue× their
 * damage: the AI hunts the other side's and shields its own.  Shots are
 * valued through line of sight (a blocked shot does half damage).  Every walk
 * is charged for the reaction shots it would draw (CombatEngine::reactionsTo).
 *
 * Breaking through: a stack that cannot reach any enemy at all, because
 * obstacles wall it in (or wall the enemy in), attacks the first obstacle on
 * the cheapest way to the nearest enemy (each obstacle costs the turns needed
 * to break it), walking up to it first, instead of idling (breachTarget).
 *
 * Reckless (a unit with the "reckless" ability, UnitType::isReckless): no
 * scoring. It strikes the nearest enemy it can reach this turn; otherwise it
 * follows the cheapest way to the nearest enemy (the same costs as breaking
 * through), hacking at the first obstacle on it when that is the cheaper way,
 * else walking as far along it as it can. CombatSession plays such a stack's
 * turns itself even in the player's army: the player cannot hold it back.
 *
 * Abilities (data: Ability.h) are scored by what their effects do, never by
 * which ability or class they belong to, in the same currency as attacks
 * (threat = damage per turn):
 *   status          threat changed over its turns (a point of attack ~5% damage,
 *                   of defence ~3%), times the chance of the roll; not on a stack
 *                   that already carries it. Weaken the strongest threat in
 *                   range, bless the most dangerous friend.
 *   push / pull     on an enemy: frees one of our shooters or characters from an
 *                   enemy next to it, drags an enemy shooter into our reach, or
 *                   carries a melee stack out of reach of everything it could
 *                   strike; the reverse counts against. On a friend: takes a
 *                   shooter or character away from the enemy next to it, or
 *                   brings a melee stack within a walk of an enemy; the reverse
 *                   counts against. Dragging a shooter into reach earns less
 *                   if a friend could already engage it before it fires.
 *   place_obstacle  worth it where it shuts an enemy melee stack out of reaching
 *                   our shooters and characters this turn (only for the side that
 *                   shoots more: a wall buys time), and where an opaque one leaves
 *                   an enemy shooter nobody to shoot at; less what it costs: our
 *                   own melee shut out, our shooters' lines blocked. Redirecting
 *                   a melee attack is worth less than preventing one.
 *   clear_obstacle  the same the other way round: our melee let through, our
 *                   shooters' lines opened, less what it opens for the enemy. A
 *                   stack walled off from every enemy removes the obstacle in
 *                   its way instead of hacking at it.
 *   aura            no action: every hex the carrier may end on is worth what
 *                   the aura would give the friends (or cost the foes) around it.
 *
 * Combos: one stack sets up, the others follow. Still one turn ahead, but each
 * setup counts what the friends who act next can make of it (kFollowUp,
 * kReachDenied, kFollowUpTurns):
 *   standing in auras  every hex any stack may end on is also worth the defence
 *                   and speed the auras there give it while it stands there:
 *                   its friends' (radius 1 pulls it into the line beside the
 *                   carrier) less the enemy's, in the same currency as the
 *                   carrier's own aura scoring. Attack and damage auras count
 *                   through the strikes made from inside them: the attack
 *                   preview, and the next turn's attack a move sets up. A
 *                   friend pushed or pulled into (or out of) an aura counts it
 *                   too.
 *   landing         a push or pull of an enemy is also worth the strikes our
 *                   stacks that act before it newly make on it where it lands
 *                   (less those it is carried away from), kFollowUp each. A
 *                   character that fights hand to hand loses nothing to a foe
 *                   pulled next to it that could have walked there anyway.
 *   defence lost    a status that lowers a foe's defence is worth the extra
 *                   damage every friend that can reach it deals it before the
 *                   status runs out (where a pull of the same use lands it),
 *                   later turns discounted like plans. Targets already carrying
 *                   one score higher through the damage formula itself.
 *   walking lost    a status that shortens a foe's walk is worth the strike on
 *                   our stacks (shooters and characters weigh most) it can no
 *                   longer walk to, kReachDenied, over the status's turns.
 *   walking gained  a status that lengthens the walk of a friend still to act
 *                   this round is worth the strikes it newly makes this turn
 *                   (a free one, used first, enables a charge), kFollowUp.
 *
 * Control (docs/special_characters.md, Ability.h), the same currency:
 *   conditions      weakened is half the foe's threat over its turns; slowed,
 *                   dazed and immobilized are the strikes on our stacks it can no
 *                   longer walk to (walking lost, kReachDenied). Nothing for one it
 *                   already carries, or a second immobilize.
 *   mark            the -2 attack on everyone but the marker (its threat × 2 attack
 *                   points), plus the marker's answer (kFollowUp × its strike from
 *                   next to the foe, or its shot) when it strikes someone else. A
 *                   marked actor's attack on another counts the answer it draws.
 *   zones           ours: every foe standing in one with on_start takes it; a foe
 *                   whose way to our nearest stack crosses one it could walk onto
 *                   may walk in (kZoneInWay: walks route round zones). The enemy's:
 *                   standValue charges what the walk there sets off (the route the
 *                   engine takes, round them if it can) and what the hex sets off at
 *                   the next turn; their conditions cost a share of our threat.
 *   forced movement a push, pull or slide of a foe through our zones adds what they
 *                   set off on it (the 4e combo); of a friend through theirs, the loss.
 *                   A slide is scored for every destination.
 *   attack + riders the blow scores as the attack candidate it is (same standing
 *                   hex), plus its riders; riders on a target the blow likely
 *                   destroys count nothing.
 *   free steps      each friend in reach: kFollowUp × the best a step does for it by
 *                   the Move rule. stepFriends plays them the same way.
 *   swap, step_in   the caster's own move: the Move value of where it lands.
 *   troop traits    ride_down, charge: through the attack preview (the damage
 *                   formula); ride_down also makes a condition or mark worth the
 *                   +25% our riders that act before the foe gain on it (kFollowUp).
 *                   shield_wall: its +2 defence is in aurasAt, so standValue draws it
 *                   into the line. parting_shot: a shot is worth the best step of
 *                   two hexes after it, and stepFriends takes that step.
 *   encounter       once per battle, so a use must beat a reserve: kEncounterHold ×
 *                   a typical enemy stack's threat in round one, fading to nothing by
 *                   round kHoldRounds. Danger to the caster reduces this reserve.
 *                   A payoff twice the reserve is compared at full value.
 *   lingering zones forced movement gains or loses the next start trigger.
 *                   Immobilizing an enemy can also deny escape before a second.
 *
 * An ability is a candidate only when its value is above zero, so having one
 * is never worse than not having it. One that does not end the turn is used
 * first (once), then the turn is chosen as usual.
 *
 * Randomness: the best action is picked by a softmax over candidates within a
 * few percent of the top score, using engine.aiRng() — deterministic for a
 * given CombatEngine::setSeed(), different between battles otherwise.
 */
class CombatAI {
public:
    // Compute and execute the best single action for the current actor.
    // Caller is responsible for ensuring it is not the human player's turn
    // (or that auto-battle mode is active). A mad stack (rabies) is always
    // played here, whichever side it is on: CombatEngine::doMadTurn.
    static void takeTurn(CombatEngine& engine);

    // The base threat used for target scoring, before situational bonuses.
    static double threatOf(const CombatUnit& unit, const std::vector<CombatUnit>& victims);

    // One scored option, exposed for tests and debugging.
    struct Candidate {
        enum class Kind { Attack, Move, Defend, Ability };
        Kind     kind   = Kind::Defend;
        int      target = -1;   // enemy stack index (Attack)
        HexCoord hex;           // destination (Move), standing hex (Attack), target hex (Ability)
        double   score  = 0.0;
        std::string ability;    // ability id (Ability)
        bool     free   = false; // Ability that does not end the turn: its score is its own worth only
        HexCoord from;          // Ability: where the caster stands to use it (an attack ability's standing hex)
        HexCoord dest;          // Ability: slide destination or second strike's standing hex (hasDest)
        bool     hasDest = false;
        int      secondTarget = -1;  // second enemy of a two-target charge
    };

    // All candidates for the current actor with their scores (unsorted).
    static std::vector<Candidate> scoreActions(const CombatEngine& engine);

    // The candidate takeTurn() would choose (uses and advances engine.aiRng()).
    static Candidate chooseAction(CombatEngine& engine);

    // The obstacle the active stack should break, or nullopt while some enemy
    // can be attacked or walked to around the obstacles (stacks are ignored:
    // they move). See "Breaking through" above.
    static std::optional<HexCoord> breachTarget(const CombatEngine& engine);

    // An ability's free steps (CombatEngine::pendingSteps): each friend takes its
    // best step by the Move rule, or none; then the rest are given up.
    static void stepFriends(CombatEngine& engine);
    // Use an Ability candidate (from its standing hex, with its slide's
    // destination), then any free steps it offers. False = refused.
    static bool useCandidate(CombatEngine& engine, const Candidate& c);

private:
    static void playTurn(CombatEngine& engine);
};
