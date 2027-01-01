#pragma once
#include "CombatArmy.h"
#include "CombatEvent.h"
#include "CombatLayout.h"
#include "CombatMap.h"
#include <algorithm>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <unordered_set>
#include <vector>

/*
 * TurnSlot — identifies which stack in which army is currently acting.
 */
struct TurnSlot {
    bool isPlayer;
    int  stackIndex;   // index into CombatArmy::stacks
};

/*
 * DamageRange — the exact damage bounds of one strike, plus its expected value.
 * Mirrors CombatEngine::calcDamage so previews never disagree with real rolls.
 */
struct DamageRange {
    int    min = 0;
    int    max = 0;
    double avg = 0.0;
};

/*
 * AttackPreview — what the active stack's attack on one enemy stack would do.
 * Used by the UI hover preview and by CombatAI's scoring.
 *
 * Kill ranges are creatures killed (min from the low roll, max from the high).
 * Retaliation is the target's counter-strike after surviving the hit; its
 * range spans "target took the high roll" .. "target took the low roll".
 */
struct AttackPreview {
    struct Secondary {
        int index;
        DamageRange damage;
        bool friendly = false;  // index into the attacker's own army
    };
    std::vector<Secondary> secondary;
    bool ancestralMark = false;
    int chargePct = 0;
    int collisionPct = 0;
    bool        valid       = false;  // target exists, alive, and legally attackable now
    int         doubleStrikePct = 0;  // follow-up chance if both stacks survive
    bool        ranged      = false;  // shot (no retaliation) vs melee strike
    int         comboPct    = 0;
    bool        pinned      = false;  // flanked: +50% damage, no retaliation
    int         rangePct    = 100;
    bool        blocked     = false;  // shot with no clear line of sight: half damage
    DamageRange damage;
    int         killsMin    = 0;
    int         killsMax    = 0;
    bool        retaliation = false;  // the target can strike back (if it survives)
    DamageRange retaliationDamage;
    int         retKillsMin = 0;
    int         retKillsMax = 0;
    // A melee blow on a companion is split with an adjacent friendly stack:
    // damage/kills above are the companion's share; the bodyguard takes guardDamage.
    bool        guarded     = false;
    DamageRange guardDamage;
    bool        retaliationGuarded = false;  // same, for the counter-strike on our companion
};

/*
 * CombatEngine — pure combat logic.
 *
 * Owns two armies and a CombatMap.  Drives turn order via an initiative
 * queue sorted by speed plus the battle initiative roll.  Places units on spawn hexes at startup.
 * Provides reachable- and attackable-hex queries for highlighting.
 *
 * Action methods are stubs for this pass; damage resolution and ability
 * tags will be added in the next iteration.
 *
 * No GL, no SDL, no render types — fully unit-testable via raids_tests.
 */
class CombatEngine {
public:
    // Production battles use a d6; zero keeps fixed initiative for simulations.
    // The layout sets the grid, the deployment zones, the terrain obstacles and
    // who acts first (default: the open field).
    // `abilities`: the book that turns unit ability tags into definitions
    // (nullptr = AbilityBook::builtin()); it must outlive the engine.
    // Paired trials may leave a slot vacant after deployment and initiative
    // rolls, before auras, the first turn and the battle record are set up.
    CombatEngine(CombatArmy player, CombatArmy enemy, int initiativeDie = 0,
                 std::optional<uint32_t> seed = std::nullopt,
                 const CombatLayout& layout = CombatLayout::field(),
                 const AbilityBook* abilities = nullptr,
                 std::optional<TurnSlot> vacant = std::nullopt);

    // Reseed damage rolls and the AI's tie-break RNG.  Same seed + same
    // commands ⇒ identical damage/AI. Pass the constructor seed to reproduce
    // initiative too (it has already rolled by the time this method is called).
    // Without a call both streams are seeded from std::random_device.
    void setSeed(uint32_t seed);

    // RNG reserved for CombatAI decisions (separate stream so AI jitter never
    // shifts damage rolls).
    std::mt19937& aiRng() { return m_aiRng; }

    // ── Layout ───────────────────────────────────────────────────────────────
    const std::string& layoutId() const { return m_layoutId; }
    const std::vector<HexCoord>& deployZone() const    { return m_playerZone; }
    const std::vector<HexCoord>& enemyZone() const     { return m_enemyZone; }
    const std::vector<HexCoord>& fieldworkZone() const { return m_fieldworkZone; }
    CombatLayout::FirstMove firstMove() const { return m_firstMove; }

    // ── Obstacles ────────────────────────────────────────────────────────────
    // Terrain from the layout (trees) and fieldworks the player builds
    // (barricades, stakes). All block movement; opaque ones block shots.
    // Any stack may attack one: in melee from a hex next to it (walking there
    // first, like a strike), or with a shot it could fire at a stack there.
    // Obstacles have no defence and never strike back; at 0 hp one is gone.
    // hp 0 from the start = cannot be destroyed (a fieldwork without data).
    struct Obstacle {
        HexCoord    cell;
        std::string kind;
        bool        opaque    = true;
        int         hp        = 0;
        int         maxHp     = 0;
        bool        fieldwork = false;   // built by the player (removable while deploying)
        TurnSlot pillarOwner{false, -1};
    };
    const std::vector<Obstacle>& obstacles() const { return m_obstacles; }
    std::vector<Obstacle> fieldworks() const;
    const Obstacle* obstacleAt(HexCoord cell) const;
    // Build a fieldwork in the fieldwork zone on an empty hex, leaving every
    // open hex connected (CombatSession allows it only while deploying).
    bool placeFieldwork(HexCoord cell, const ObstacleKind& kind);
    bool placeFieldwork(HexCoord cell, bool opaque);   // no data: a barricade or stakes that cannot be destroyed
    bool removeFieldwork(HexCoord cell);
    bool clearTerrainSight(HexCoord from, HexCoord to) const;

    // Obstacles the active stack may attack this turn, and from where.
    std::vector<HexCoord> attackableObstacles() const;
    std::vector<HexCoord> obstacleAttackHexes(HexCoord cell) const;
    bool canAttackObstacle(HexCoord cell) const;
    bool canAttackObstacleFrom(HexCoord from, HexCoord cell) const;
    // Attack the obstacle on `cell`: from the nearest standing hex, from `from`,
    // or at the end of an exact route. False (no action) if not allowed.
    bool doAttackObstacle(HexCoord cell);
    bool doAttackObstacleFrom(HexCoord from, HexCoord cell);
    bool doAttackObstacleAlong(const std::vector<HexCoord>& route, HexCoord cell);
    // Damage `attacker` does to an obstacle: its own damage roll, nothing to
    // beat; halved for a shooter hand to hand.
    static int shotPercent(int distance);
    static int shotDamage(int raw, int distance, bool blocked = false);
    static DamageRange shotDamage(DamageRange raw, int distance, bool blocked = false);
    static DamageRange obstacleDamage(const CombatUnit& attacker, bool melee);

    // ── The turn just played ─────────────────────────────────────────────────
    // What the last completed turn did (CombatTipWatch reads it): serial counts
    // completed turns (0 = nobody has acted yet); moved = the stack walked during
    // its turn; broken = the obstacles its blows destroyed, as they stood.
    struct TurnRecord {
        int  serial     = 0;
        bool isPlayer   = false;
        int  stackIndex = -1;
        bool moved      = false;
        bool mad        = false;
        std::vector<Obstacle> broken;
    };
    const TurnRecord& lastTurn() const { return m_lastTurn; }

    // ── Deployment ───────────────────────────────────────────────────────────
    // Before anyone has acted, the player may move any living stack of theirs
    // to any hex of the deployment zone that is free of obstacles; a hex held
    // by another of their stacks swaps the two.
    bool canPlaceUnit(int stackIdx, HexCoord cell) const { return canPlaceUnit(true, stackIdx, cell); }
    bool placeUnit(int stackIdx, HexCoord cell) { return placeUnit(true, stackIdx, cell); }
    // The same for either side, each within its own zone (a hotseat battle:
    // the enemy side deploys too).
    bool canPlaceUnit(bool isPlayer, int stackIdx, HexCoord cell) const;
    bool placeUnit(bool isPlayer, int stackIdx, HexCoord cell);

    // ── Queries ──────────────────────────────────────────────────────────────

    CombatResult      result()      const { return m_result; }
    bool              isOver()      const { return m_result != CombatResult::Ongoing; }
    const TurnSlot&   currentTurn() const { return m_queue[m_turn]; }
    const CombatArmy& playerArmy()  const { return m_player; }
    const CombatArmy& enemyArmy()   const { return m_enemy; }
    const CombatMap&  map()         const { return m_map; }
    int               roundNumber() const { return m_round; }
    bool              stalled() const { return m_round - m_lastDamageRound >= 4; }
    const std::vector<TurnSlot>& turnOrder() const { return m_queue; }
    // Which side acts first when a stack of each has the same initiative score
    // in `round`. With an initiative die a coin (from the seed) gives round one's
    // ties to one side, and they change hands every round after: neither start
    // zone owns them. Without a die (fixed initiative: tests, rival auto-battles)
    // they are always the player side's.
    bool tiesGoToPlayer(int round) const { return !m_tieCoin || (*m_tieCoin == (round % 2 == 1)); }
    int               turnIndex() const { return m_turn; }
    // Battle record so far (see BattleStats) and each side's losses by unit id.
    const BattleStats& stats() const { return m_stats; }
    std::vector<BattleLoss> losses(bool isPlayer) const;

    // Returns the unit currently acting.
    const CombatUnit& activeUnit() const;

    // Hexes the active unit can move to this turn (within moveRange, not occupied by friendlies).
    std::vector<HexCoord> reachableTiles()  const;

    // Hexes of every enemy the active unit can attack this turn: anything a
    // shooter with ammo can see, plus (HoMM3 move-and-attack) any enemy a
    // melee stack can walk next to within its move range.
    std::vector<HexCoord> attackableTiles() const;

    // Legal standing hexes for the active unit to strike enemy `targetIndex`
    // from: its current hex if already adjacent, plus every reachable empty
    // hex adjacent to the target. Mounted Archery also offers legal firing
    // positions within its shared move-and-shoot budget.
    std::vector<HexCoord> attackHexesFor(int targetIndex) const;

    // True if the active unit may attack enemy `targetIndex` standing on `from`
    // (a shooter with ammo may also shoot from its current hex at any range).
    bool canAttackFrom(HexCoord from, int targetIndex) const;

    // The standing hex doAttack() would pick: current hex if adjacent (or a
    // shooter with ammo), otherwise a pinning hex if any, then the shortest walk.
    // Returns the current hex when the target cannot be reached.
    HexCoord bestAttackHex(int targetIndex) const;

    // True if the active unit could attack the enemy stack at targetIndex this
    // turn (shot with ammo, adjacent strike, or walk-then-strike).
    bool canAttack(int targetIndex) const;
    // Binding Thread by its old names: the active stack's "binding_thread"
    // ability on enemy `targetIndex` (see useAbility). The numbers are the
    // built-in definition's (AbilityBook::builtin); data may redefine them.
    bool canCurse(int targetIndex) const;
    bool doCurse(int targetIndex);
    static constexpr int CURSE_RANGE = 4;
    static constexpr int CURSE_SLOW_LEVEL = 3;

    // ── Abilities (data: Ability.h) ──────────────────────────────────────────
    // Every stack carries its abilities (CombatUnit::abilities): from its unit's
    // tags and aura, or from its class tree. Auras and passives are always in
    // effect; an active ability is used on the stack's own turn, on a target hex.
    //
    // Why the active stack may not use ability `id` right now ("" = it may):
    // not its ability, not an active one, on cooldown, or engaged.
    std::string abilityBlocked(const std::string& id) const;
    // Hexes ability `id` of the active stack may be used on now (a stack's hex
    // for enemy / friend, the caster's own hex for self / none). Empty while
    // abilityBlocked().
    std::vector<HexCoord> abilityTargets(const std::string& id) const;
    // One die for the entire blast. A blocked or off-board landing keeps its
    // probability and hits nothing. Preview and AI never consume random draws.
    struct Scatter {
        struct Landing {
            HexCoord centre;
            int weight;
            std::vector<HexCoord> cells;
        };
        std::vector<Landing> landings;
        int direct, splash, faces;
        int damageAt(const Landing& landing, HexCoord cell) const {
            if (std::find(landing.cells.begin(), landing.cells.end(), cell) == landing.cells.end()) return 0;
            return cell == landing.centre ? direct : splash;
        }
    };
    Scatter scatter(const AbilityEffect& effect, HexCoord aim) const;
    bool canUseAbility(const std::string& id, HexCoord target) const;
    // Use it: the roll (if it has one), the effects in order, the cooldown (or,
    // an encounter power, spent for the battle), and the end of the turn unless
    // the ability says otherwise (or free steps wait: see pendingSteps). False =
    // nothing happened. Events: AbilityUsed, then what each effect did.
    // `dest`: where a slide puts its stack (one of abilityDestinations; an
    // ability that slides needs it). An attack ability strikes from the standing
    // hex bestAttackHex would pick among abilityStrikeHexes.
    bool useAbility(const std::string& id, HexCoord target, std::optional<HexCoord> dest = std::nullopt);
    // The same, an attack ability struck from `from` (one of abilityStrikeHexes;
    // for any other ability `from` must be where the caster stands).
    // On a two-target charge, dest and secondTarget select the second strike.
    bool useAbilityFrom(const std::string& id, HexCoord from, HexCoord target,
                        std::optional<HexCoord> dest = std::nullopt, int secondTarget = -1);
    struct DoubleCharge {
        int first, second;
        HexCoord from, finish;
        std::vector<HexCoord> continuation;  // empty for two strikes from the same hex
    };
    std::vector<DoubleCharge> doubleCharges(const std::string& id) const;
    // Where an attack ability on `target` may be struck from (a shot: the
    // caster's hex). Empty for other abilities or an illegal target.
    std::vector<HexCoord> abilityStrikeHexes(const std::string& id, HexCoord target) const;
    // Where a slide of ability `id` may put the stack on `target` (empty: it has no slide).
    std::vector<HexCoord> abilityDestinations(const std::string& id, HexCoord target) const;
    // Hexes `stack` could be slid to over open hexes within `distance` steps, and the way there.
    std::vector<HexCoord> slideDestinations(const CombatUnit& stack, int distance) const;
    std::vector<HexCoord> slidePath(const CombatUnit& stack, HexCoord dest, int distance) const;

    // ── Zones (Ability.h "zone") ─────────────────────────────────────────────
    // Hexes that set off for the enemies of their owner's side; they never
    // block. roundsLeft: further rounds after this one (0 = gone when it ends).
    struct Zone {
        int         id = 0;
        std::string ability, kind;
        bool        ownerIsPlayer = false;
        int         ownerIndex = -1;
        std::vector<HexCoord> cells;
        int         roundsLeft = 0;
        int         spreadChance = 0;
        bool        extended = false;
        bool stopsWalk = false;  // A walk may end here but cannot continue through.
        bool affectsAll = false;
        bool affects(bool side) const { return affectsAll || ownerIsPlayer != side; }
        bool onEnter = false, onStart = false;
        int         damage = 0;
        unsigned    condition = 0;
        int         conditionRounds = 1;
        bool has(HexCoord h) const { return std::find(cells.begin(), cells.end(), h) != cells.end(); }
    };
    const std::vector<Zone>& zones() const { return m_zones; }
    // The hexes a zone effect aimed at `centre` would cover.
    std::vector<HexCoord> zoneCells(const AbilityEffect& effect, HexCoord centre) const;
    // What zones would do to a stack of side `isPlayer`: entering along `path`
    // from `from` (each zone once), or starting its turn on `at`.
    struct Hazard { int damage = 0; unsigned conditions = 0; int triggers = 0; };
    Hazard hazardAlong(bool isPlayer, HexCoord from, const std::vector<HexCoord>& path) const;
    Hazard hazardAt(bool isPlayer, HexCoord at) const;
    // Any zone that sets off for side `isPlayer` (on entering: `entering`; else on either trigger).
    bool zonesAgainst(bool isPlayer, bool entering = false) const;
    // The way the active stack would walk to `to` when the engine routes it
    // (round enemy zones if it can), and what that walk would set off.
    std::vector<HexCoord> routeTo(HexCoord to, int distance = -1) const;
    Hazard walkHazard(HexCoord to) const;

    // ── Free steps (Ability.h "free_step") ───────────────────────────────────
    // After an ability with free_step, the friends it names may each walk up
    // to `distance` hexes, in any order, before the turn goes on; meanwhile no
    // other order is taken. endFreeSteps gives the rest up.
    struct FreeStep { int stackIndex = -1; int distance = 0; };
    const std::vector<FreeStep>& pendingSteps() const { return m_freeSteps; }
    bool hasPendingSteps() const { return !m_freeSteps.empty(); }
    // Blood Frenzy keeps the current turn open for one melee attack or a pass.
    bool hasPendingFrenzy() const { return m_frenzy != nullptr; }
    void endFrenzy();
    bool freeStepSide() const { return m_freeStepSide; }
    std::vector<HexCoord> freeStepTargets(int stackIndex) const;
    bool doFreeStep(int stackIndex, HexCoord to);
    void endFreeSteps();
    // Where a push (or pull) of `distance` by a caster on `caster` would carry
    // `stack`: the hexes it passes, ending where it stops (empty = it cannot move).
    std::vector<HexCoord> shovePath(HexCoord caster, const CombatUnit& stack, int distance, bool pull) const;
    // The hexes a place_obstacle effect aimed at `target` would fill.
    std::vector<HexCoord> obstacleCells(const AbilityEffect& effect, HexCoord target) const;

    // Preview of the active unit attacking enemy stack targetIndex from
    // bestAttackHex() (see AttackPreview).
    AttackPreview previewAttack(int targetIndex) const;
    // Same, standing on `from` (pinning depends on where the attacker stands).
    AttackPreview previewAttack(int targetIndex, HexCoord from) const;
    // previewAttack(target, from) without the legality check (no path search):
    // only for hexes already taken from attackHexesFor()/the current hex.
    // `mode`: Normal = a shot if it can shoot from there, Melee = a strike,
    // Shot = an ability shot (uses ammunition when shotInterval is set).
    enum class StrikeMode { Normal, Melee, Shot };
    AttackPreview previewAttackUnchecked(int targetIndex, HexCoord from, StrikeMode mode = StrikeMode::Normal,
                                         const AbilityDef* skill = nullptr) const;
    std::vector<HexCoord> stonewallCells() const;
    bool stormReach(HexCoord from, HexCoord to) const;
    // Ignore the unit's own starting position when planning from a future hex.
    std::vector<HexCoord> reachableFor(const CombatUnit& unit, int distance = -1,
                                       std::optional<HexCoord> origin = std::nullopt) const;

    // Damage bounds for `attacker` striking `defender` with the current stats
    // (defending bonus, item bonuses, bypass).  `pinned` applies the ×1.5.
    static DamageRange damageRange(const CombatUnit& attacker, const CombatUnit& defender,
                                   bool pinned = false, bool melee = false);

    // HoMM3: shooters deal half damage hand to hand (their strikes and their
    // retaliation), unless their type has "no_melee_penalty".
    static bool meleePenalty(const CombatUnit& u) {
        return u.type->isRanged() && !u.type->hasAbility("no_melee_penalty") && !u.type->hasAbility("witch_knife");
    }
    // damageRange() for a melee blow: halved for a shooter.
    static DamageRange meleeRange(const CombatUnit& attacker, const CombatUnit& defender, bool pinned = false);

    // Creatures that `damage` would kill in `target` (cascading through the stack).
    static int killsFor(const CombatUnit& target, int damage);

    // ── Readied shot (reaction fire) ─────────────────────────────────────────
    // An advanced ability, not every archer's: a shooter with readiedShot (or
    // the "readied_shot" ability) fires once per round at an enemy stack that
    // ends a move closer to it — before a walk-and-strike lands.  It must have
    // ammo and not already be engaged by someone else; line of sight applies.
    static constexpr double kReactionFactor = 1.0;
    struct ReactionPreview { int shooter = -1; DamageRange damage; bool blocked = false; bool opportunity = false; };
    // Reactions the active stack would draw by walking from its hex to `to`.
    std::vector<ReactionPreview> reactionsTo(HexCoord to) const;
    static bool hasReadiedShot(const CombatUnit& u) { return u.readiedShot || u.type->hasAbility("readied_shot"); }

    // ── Opportunity strike ───────────────────────────────────────────────────
    // A guardian ("opportunity_strike" ability) strikes, once per round, an
    // enemy stack that steps out of its reach: starts a step next to it and
    // ends that step not next to it. The blow lands before the step (a stack
    // it kills never gets away) and draws no retaliation.
    static bool hasOpportunityStrike(const CombatUnit& u) { return u.hasEffect(AbilityEffect::Type::OpportunityStrike); }
    // Guardians the active stack would provoke by walking `route` (hexes after
    // its own, ending on the destination; empty = straight to `to`).
    std::vector<int> opportunityStrikers(HexCoord to, const std::vector<HexCoord>& route = {}) const;

    // ── The Cruths: glory fought alone ───────────────────────────────────────
    // lone_wolf: +25% damage when no living friendly stack stands next to the
    //   attacker's hex (they fight as individuals, not as a line).
    // renown / great_renown: destroying an enemy stack paints a new stripe,
    //   +2 / +4 attack for the rest of the battle.
    // strike_and_return: a stack that walked in to strike goes back to where
    //   it started, if that hex is still free (hit and run).
    static constexpr int kRenownGain = 2;
    static bool fightsAlone(const std::vector<CombatUnit>& friends, int self, HexCoord at);
    static int  loneWolfDamage(int damage) { return damage + damage / 4; }

    // ── Troop traits (units.json "abilities", one simple trait a troop) ───────
    // ride_down:    +25% damage (its strikes and shots) on a stack that carries a
    //               condition or a mark.
    // shield_wall:  +2 defence while a friendly stack stands next to it (counted
    //               with its auras: CombatUnit::auraBonus, aurasAt).
    // parting_shot: after a shot it may step up to kPartingStep hexes, as a free
    //               step (pendingSteps; no reactions; zones set off), then the turn ends.
    // charge:       +kChargePerHex% damage per hex walked before a melee strike that
    //               turn (its walk-and-strike), at most +kChargeMax%.
    static constexpr int kShieldWall = 2, kPartingStep = 2, kChargePerHex = 5, kChargeMax = 25;
    // Mounted Archery replaces Parting Shot. One allowance covers both legs.
    static int mountedShotMove(const CombatUnit& u) { return std::min(3, u.strikeMove()); }
    static bool carriesControl(const CombatUnit& u) { return !u.statuses.empty() && (u.conditions() || u.mark()); }
    static int specialistPct(const CombatUnit& u);
    static int comboPct(const CombatUnit& u, bool ranged, unsigned conditions, bool marked);
    static int comboDamage(int damage, int pct) { return damage + damage * pct / 100; }
    static int  chargePct(int walked) { return std::min(kChargeMax, kChargePerHex * std::max(0, walked)); }

    // ── Rabies ───────────────────────────────────────────────────────────────
    // A "rabid" stack that lands damage (strike, retaliation, opportunity blow
    // or shot) on a player troop stack bites it kBiteChance% of the time;
    // companions and the enemy side are never bitten. A bitten stack goes mad
    // kMadnessChance% of its turns: the turn is not the player's (CombatAI
    // plays it through doMadTurn) and it attacks the nearest living stack,
    // friend or foe. Both rolls use the damage RNG.
    static constexpr int kBiteChance    = 10;   // percent per landed hit
    static constexpr int kMadnessChance = 15;   // percent per own turn
    static bool isRabid(const CombatUnit& u) { return u.type->hasAbility("rabid"); }
    // The mad active stack's whole turn: shoot or strike the nearest living
    // stack of either side (ties: player army first, lower index), walking
    // next to it first if needed, or as close as it can get. False (nothing
    // happens) if the active stack is not mad.
    bool doMadTurn();

    // ── Engaged shooters (HoMM3) ─────────────────────────────────────────────
    // A shooter with a living enemy next to it cannot shoot: it must deal
    // with that enemy in melee first (and fires no reaction shots).
    bool isEngaged(const CombatUnit& u) const;
    // Has ammo and is not engaged.
    bool canShoot(const CombatUnit& u) const;

    // ── Line of sight ────────────────────────────────────────────────────────
    // A shot needs a clear line: any living stack (friend or foe) on a hex
    // between shooter and target blocks it, and a blocked shot does half damage.
    // The line is clear if either side-nudged line is (edge-grazing is fair).
    // `mover` (if given) is treated as standing on `from` instead of its own
    // hex — for judging a shot from a hex the unit has not walked to yet.
    bool hasLineOfSight(HexCoord from, HexCoord to, const CombatUnit* mover = nullptr) const;

    // ── Companions ───────────────────────────────────────────────────────────

    // What auras give stack `self` of that side standing on pos: friendly auras
    // (never its own) and the other side's hostile ones. Auras do not stack:
    // per stat the strongest bonus and the strongest penalty in range apply.
    StatMods aurasAt(bool isPlayer, int self, HexCoord pos) const;

    // The stack that shields companion `self` from a melee blow: the adjacent
    // living non-companion friend with the most HP, or -1.
    static int bodyguardFor(const std::vector<CombatUnit>& friends, int self);

    // Enemy stacks that could attack stack `index` of the given side on their
    // next turn: shooters with ammo and a clear line of sight, and melee stacks
    // that can walk next to it.
    std::vector<int> threatsTo(bool isPlayer, int index) const;

    // ── Movement ─────────────────────────────────────────────────────────────

    // True if dest is within the active unit's moveRange, in bounds, and not
    // blocked by a friendly stack.
    bool canMoveTo(HexCoord dest) const;

    // Move the active unit to dest and advance the turn.
    // Only call after canMoveTo returns true.
    void doMove(HexCoord dest);

    // ── Actions (stubs — damage resolution added in next pass) ───────────────

    // Attack target stack in the opposing army by index.  A melee stack that
    // is not adjacent first walks to bestAttackHex() (one move + one strike,
    // then the turn ends).  An unreachable target is struck from where the
    // unit stands (legacy/test behaviour — UI callers validate with canAttack).
    void doAttack(int targetIndex);

    // Walk to `from` (if different from the current hex), then attack.
    // Emits UnitMoved before the attack events so animations play in order.
    // Returns false (no action) unless canAttackFrom(from, targetIndex).
    bool doAttackFrom(HexCoord from, int targetIndex);

    // Find the enemy stack standing on targetHex and attack it.
    // Returns true if an enemy was found and attacked.
    bool doAttackAt(HexCoord targetHex);

    // Walk an exact route (hexes after the current one, ending on the
    // destination): each step adjacent to the last, in bounds, free of living
    // stacks, no repeats, at most moveRange steps.  Returns false (no action)
    // if the route is illegal.  doAttackAlong then strikes enemy targetIndex
    // from the route's end (or from where it stands if the route is empty).
    bool isLegalRoute(const std::vector<HexCoord>& route) const;
    bool doMoveAlong(const std::vector<HexCoord>& route);
    bool doAttackAlong(const std::vector<HexCoord>& route, int targetIndex);

    // Take a defensive stance: +25% defence until this stack's next turn
    // (it carries into the next round), then the turn passes.
    void doDefend();

    // Immediately end combat with the player retreating.
    void doRetreat();
    // The enemy side gives the battle up (a hotseat battle): the player side
    // has won, and enemyConceded() says how.
    void doEnemyConcede();
    bool enemyConceded() const { return m_enemyConceded; }

    // Advance to the next actor; rebuilds the queue when a round ends.
    void advance();

    // ── Tactics: opening orders ──────────────────────────────────────────────
    // Before anyone has acted in round 1, the player may name up to `limit`
    // of their stacks (player army indices, in order) to act first, ahead of
    // every enemy. Returns false (nothing changes) once the battle is under
    // way, or for a bad list (unknown/dead/duplicate index, too many).
    bool setOpeningOrder(const std::vector<int>& playerStacks, int limit);
    bool battleStarted() const { return m_round > 1 || m_turn > 0; }

    // True if target has friendly attackers on two opposite hex sides.
    // Pinned units take 150% damage and cannot retaliate.
    static bool isFlanked(const CombatUnit& target,
                          const std::vector<CombatUnit>& attackers);

    // ── Event queue ──────────────────────────────────────────────────────────
    // Returns all events produced since the last drain, then clears the queue.
    // Call once per update() tick; consume each event to drive animations.
    std::vector<CombatEvent> drainEvents();
    const std::vector<CombatEvent>& pendingEvents() const { return m_events; }

    // ── Setup helpers (tests / scenario editor) ───────────────────────────────

    // Forcibly place a stack at a position after construction.
    // Useful in tests where placeArmies() needs to be overridden.
    void teleportUnit(bool isPlayer, int stackIdx, HexCoord pos);

    // ── SC branch choice ──────────────────────────────────────────────────────

    // True while waiting for the player to resolve a level-up branch choice.
    // Combat can finish, but XP awards and AI turns are paused until resolved.
    bool hasPendingChoice() const { return m_pendingChoice; }

    // Resolve the pending branch choice for the given SC stack.
    // Applies the chosen BranchOption's effects, records the choice on the unit,
    // then resumes any remaining level-up processing.
    // No-op if no choice is pending or the indices don't match.
    void resolveScChoice(bool isPlayer, int stackIdx, const std::string& branchId);

private:
    std::vector<Obstacle> m_obstacles;
    TurnRecord            m_lastTurn;
    TurnRecord            m_thisTurn;   // filled while the active stack acts; becomes m_lastTurn in advance()
    std::string           m_layoutId;
    std::vector<HexCoord> m_playerZone, m_enemyZone, m_fieldworkZone;
    CombatLayout::FirstMove m_firstMove = CombatLayout::FirstMove::Normal;
    // Hexes no stack may enter: obstacles and living stacks (but `except`).
    std::unordered_set<HexCoord> blockedHexes(const CombatUnit* except = nullptr) const;
    // Resolve the active stack's blow on the obstacle at `cell`, then advance.
    void resolveObstacleAttack(HexCoord cell);
    // Award XP to a SC stack; handles level-up logic and emits ScXpGained /
    // ScLevelUp events.  No-ops if the unit has no SC def or amount <= 0.
    void awardScXp(CombatUnit& unit, const TurnSlot& slot, int amount);

    // Process any pending level-ups for `unit`, driving the skill tree.
    // Emits ScLevelUp for each level gained; emits ScChoicePending and pauses
    // if a choice node is reached.
    void processLevelUps(CombatUnit& unit, const TurnSlot& slot);

    // Apply a list of NodeEffects directly to a CombatUnit.
    // stat_mod → bonus fields / scExtraStats;  unlock → scUnlocked;
    // unknown types → logged and skipped (open extension point).
    void applyNodeEffects(CombatUnit& unit, const std::vector<NodeEffect>& effects);

    // Returns true if `node` passes its requiresBranch gate for `unit`.
    bool nodePassesBranchGate(const SCLevelNode& node, const CombatUnit& unit) const;

    // Assign each stack its start hex in its side's zone (see CombatLayout).
    void placeArmies();

    // Build m_queue sorted by initiative score; ties between the sides: tiesGoToPlayer.
    void buildQueue();

    // Check if either side is fully dead and update m_result accordingly.
    void checkWinCondition();

    // Resolve the active unit's attack (and retaliation) from where it stands,
    // then advance the turn.
    void resolveAttack(int targetIndex);
    // Same, on a stack of either army (a mad stack may strike its own side:
    // no pinning, no renown, no kill XP for that).
    void resolveAttackOn(bool targetIsPlayer, int targetIndex);
    // The blow itself: the attack, a marker's punishment, the retaliation. False
    // = not a living target (nothing happened). Does not advance.
    bool strikeOnce(bool targetIsPlayer, int targetIndex, StrikeMode mode, bool followUp = false, const AbilityDef* skill = nullptr);
    bool beginFrenzy();
    int frenzyMove() const;
    int frenzyDamage(int damage) const;
    int chargeBonus(const AbilityDef* skill, int walked, bool pinned) const;
    int collisionBonus(const AbilityDef* skill, HexCoord from, const CombatUnit& target) const;
    std::vector<AttackPreview::Secondary> secondaryHits(const CombatUnit& attacker, int primary, const AbilityDef& skill) const;
    void resolveSweep(const CombatUnit& attacker, int primary, const AbilityDef& skill, bool retaliation);
    void rollIce(bool side, int index, const AbilityDef& skill, std::vector<const CombatUnit*>& cleared);
    void expirePillars();
    void clearScentFrom(bool player, int source);
    bool routeFits(const std::vector<HexCoord>& route, int distance) const;
    // Hit and run (strike_and_return) after a walk-and-strike; forgets the origin.
    void strikeReturn();
    // A marked attacker that struck someone else: its marker strikes it (see "mark").
    void punishMark(const TurnSlot& slot, bool targetIsPlayer, int targetIndex);
    // The walk and blow of an attack ability on foe `subject` from `from`; false = cut down on the way.
    bool abilityStrike(const AbilityDef& def, HexCoord from, int subject);
    // An ability's effects, in order (after the blow, for an attack ability).
    void applyEffects(const AbilityDef& def, const TurnSlot& slot, bool subjectSide, int subject,
                      HexCoord target, HexCoord subjectStart, std::optional<HexCoord> dest, size_t usedAt);
    // A condition / a mark on a stack (cast again, it refreshes). `fresh`: counts
    // from its next turn (default: when it lands on the active stack).
    void landCondition(bool side, int index, const std::string& id, unsigned condition, int rounds,
                       std::vector<const CombatUnit*>& cleared, std::optional<bool> fresh = std::nullopt);
    void landMark(bool side, int index, const AbilityDef& def, bool markerSide, int markerIndex, int rounds,
                  std::vector<const CombatUnit*>& cleared);
    // Stack (side, index) moved by force from `from` along `path` (already
    // standing on its end): the zones it entered set off. False = it died there.
    bool forcedThroughZones(bool side, int index, HexCoord from, const std::vector<HexCoord>& path);
    struct EntryStrike { int step, guard; size_t status; };
    // First step into each active guard's reach. Used for previews and real walks.
    std::vector<EntryStrike> entryStrikes(HexCoord to, const std::vector<HexCoord>& path) const;
    bool resolveEntryStrike(const EntryStrike& strike);
    // Walk stack (side, index) along `path` (ending on `to`): UnitMoved events,
    // cut at every zone or guard that triggers. False = it died on the way.
    bool walkThroughZones(bool side, int index, HexCoord from, const std::vector<HexCoord>& path, bool freeStep,
                          const std::vector<EntryStrike>& strikes = {});
    // A zone sets off on a stack. False = it died.
    bool triggerZone(const Zone& zone, bool side, int index, HexCoord at, bool startOfTurn);
    // Start of a stack's turn on zones of the other side. False = it died.
    bool startTurnHazards(const TurnSlot& slot);
    // The zones that set off along a walk (each once), in order: (step, zone index).
    std::vector<std::pair<int, int>> zoneEntries(bool side, HexCoord from, const std::vector<HexCoord>& path) const;
    // routeTo for any stack: fewest zone entries, then fewest steps, within its move.
    std::vector<HexCoord> routeFor(const CombatUnit& unit, HexCoord to, int distance = -1) const;
    // Where the active stack may stand to strike enemy i (walk-and-strike), shooters too.
    std::vector<HexCoord> strikeHexesFor(int targetIndex) const;
    // bestAttackHex's choice among standing hexes: here if it may, a pinning
    // hex, then the shortest walk.
    HexCoord chooseStrikeHex(const std::vector<HexCoord>& hexes, int targetIndex) const;
    // A new round: zones age, the spent ones go.
    void ageZones();
    // Free steps done: the turn goes on, or ends.
    void finishFreeSteps();

    // A rabid striker's bite on the stack it just hurt (see kBiteChance).
    void maybeBite(const CombatUnit* striker, bool targetIsPlayer, int targetIndex);
    // Start of a stack's turn: a bitten stack rolls for madness.
    void rollMadness(const TurnSlot& slot);

    // ATK/DEF multiplier shared by calcDamage and damageRange.
    static double damageMultiplier(const CombatUnit& attacker, const CombatUnit& defender, bool melee = false);

    // HoMM3-style damage roll: sum rand(min,max) over each creature in attacker.
    static int calcDamage(const CombatUnit& attacker, const CombatUnit& defender,
                          std::mt19937& rng, bool melee = false);

    // Cascade damage through the stack, decrementing count as creatures die.
    static void applyDamage(CombatUnit& target, int damage);

    // Deal `damage` to a stack (splitting a melee blow on a companion with its
    // bodyguard) and emit the Damaged/Died events.  Returns true if it died.
    // `striker` (if given) may bite every stack it hurt (rabies).
    bool hitStack(bool targetIsPlayer, int targetIndex, int damage, bool melee,
                  const CombatUnit* striker = nullptr);

    // Credit `striker` (if it is a stack on the other side) with one blow.
    // Membership is tested by address equality, never by pointer subtraction.
    void recordHit(const CombatUnit* striker, bool targetIsPlayer, int hpLost, int kills);

    // A stack that destroyed an enemy stack gains its renown (if it has any).
    void gainRenown(CombatUnit& victor);

    // Move the active stack (event + position + auras), then let enemy
    // shooters react.  Returns false if the stack died on the way in.
    bool arrive(HexCoord to, const std::vector<HexCoord>& path);

    // Recompute what auras give every stack from current positions.
    void refreshAuras();

    // Give every stack the definitions of its unit's ability tags and aura.
    void bindAbilities(const AbilityBook& book);
    // Put (or refresh) the status of `def`'s effect on a stack.
    void landStatus(bool targetIsPlayer, int index, const AbilityDef& def, const AbilityEffect& effect,
                    std::vector<const CombatUnit*>& cleared);

    // Shortest walk for `unit` to `to` around every living stack as they stand
    // now (hexes after its own, ending on `to`; empty if there is none).
    std::vector<HexCoord> walkTo(const CombatUnit& unit, HexCoord to) const;

    bool stopsWalk(const CombatUnit& unit, HexCoord at) const;


    CombatArmy            m_player;
    CombatArmy            m_enemy;
    CombatMap             m_map;
    std::vector<TurnSlot> m_queue;
    int                   m_turn  = 0;
    int                   m_round = 1;
    int                   m_lastDamageRound = 1;
    CombatResult          m_result = CombatResult::Ongoing;
    bool                  m_enemyConceded = false;
    std::optional<HexCoord> m_strikeOrigin;   // where a walk-and-strike began (strike_and_return)
    std::optional<bool>   m_tieCoin;          // see tiesGoToPlayer (nullopt = no initiative die)
    std::mt19937          m_rng;
    std::mt19937          m_aiRng;

    std::vector<CombatEvent> m_events;   // output queue; drained by CombatState
    BattleStats              m_stats;

    int                   m_walked = 0;   // hexes the active stack walked this turn (charge)
    const AbilityDef*     m_frenzy = nullptr;  // bound passive for the follow-up only
    std::vector<Zone>     m_zones;
    int                   m_nextZone = 1;
    std::vector<FreeStep> m_freeSteps;
    bool                  m_freeStepSide = true;
    bool                  m_freeStepsEndTurn = true;

    // Pending branch choice state.
    bool m_pendingChoice         = false;
    bool m_pendingChoiceIsPlayer = false;
    int  m_pendingChoiceStackIdx = -1;
};
