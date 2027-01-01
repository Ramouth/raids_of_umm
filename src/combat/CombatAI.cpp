#include "CombatAI.h"
#include "CombatEngine.h"
#include "CombatUnit.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <queue>
#include <unordered_map>
#include <unordered_set>

// ── Tuning ────────────────────────────────────────────────────────────────────
namespace {
constexpr double kWipeBonus        = 0.35;  // × target threat, for destroying a stack outright
constexpr double kProtectAlly      = 0.15;  // clear an adjacent threat to an ally
constexpr double kBlockedDiscount  = 0.15;  // prefer a clear shot between otherwise similar targets
constexpr double kFocusRisk        = 1.50;  // several attackers can focus on the same stack
constexpr double kShooterThreat    = 1.25;  // shooters are worth more: they hit anything, anywhere
constexpr double kNextTurn         = 0.90;  // value of an attack one turn from now
constexpr double kPerExtraTurn     = 0.75;  // further decay per extra turn of walking
constexpr double kSecondTarget     = 0.25;  // hexes threatening two stacks are better
constexpr double kClaimPenalty     = 0.35;  // per ally already heading for the same target
constexpr double kSlingerCover     = 0.10;  // × own threat, per hex inside five of a Stone Slinger
constexpr double kCrowdPenalty     = 0.03;  // × own threat, per ally next to the destination
constexpr double kApproach         = 0.01;  // × own threat, per hex from the nearest enemy
constexpr double kDangerWeight     = 0.40;  // exposure to strikes, fades out by round 4
constexpr double kDefendShield     = 0.10;  // defending takes roughly 10% less damage
constexpr double kPoolFraction     = 0.08;  // candidates within 8% of the best are eligible
constexpr double kTemperature      = 0.025; // softmax temperature (fraction of score scale)
constexpr double kVolleyTieBreak   = 0.2;   // × threat lost to an avoidable volley: prefer, never refuse
constexpr double kLethalVolley     = 0.5;   // a volley leaving less than this much of the stack is avoided
constexpr double kCompanionValue   = 1.25;  // companions: their aura and their loss count beyond their damage
// Abilities, in threat (damage per turn) like everything else.
constexpr double kAttackPoint      = 0.05;  // a point of attack: +5% damage (the damage formula)
constexpr double kDefensePoint     = 0.03;  // a point of defence: about 3% of the stack kept alive
constexpr double kSpeedPoint       = 0.02;  // acting sooner / walking further: a small edge
constexpr double kStatusDecay      = 0.8;   // each further turn of a status counts a little less
constexpr double kFreed            = 0.5;   // × its threat: a shooter or character no longer engaged
constexpr double kFreedPartly      = 0.15;  // …while another enemy still stands next to it
constexpr double kOutOfReach       = 0.3;   // × its threat: a melee stack that can strike nothing this turn
constexpr double kRedirectedAttack = 0.25;  // share of lane denial when another target remains
constexpr double kLaneShut         = 0.4;   // × its threat: a melee stack walled off from our shooters and characters
// Combos: what friends make of a setup.
constexpr double kFollowUp         = 0.5;   // × a friend's strike a setup newly enables (it had other targets anyway)
constexpr double kReachDenied      = 0.5;   // × the strike a slowed enemy can no longer walk to (it finds another use)
constexpr int    kFollowUpTurns    = 2;     // a debuff counts the strikes of at most this many friend turns
// Control (conditions, marks, zones), in the same currency.
constexpr double kWeakenedShare    = 0.5;   // weakened: half its damage
constexpr double kZoneInWay        = 0.35;  // chance an enemy walks into a zone that lies on its way (it routes round if it can)
constexpr double kSelfSlowed       = 0.15;  // × own threat: the actor slowed / dazed by a zone it walks into
constexpr double kSelfDazed        = 0.25;
// Encounter powers: once per battle, so a use must beat a reserve: this share of a
// typical enemy stack's threat in round one, fading to nothing by round kHoldRounds.
constexpr double kEncounterHold    = 0.6;
constexpr int    kHoldRounds       = 4;

constexpr int kFar   = INT_MAX / 4;

// Everything the scorer needs about the current actor, computed once per turn.
struct Ctx {
    const CombatEngine& eng;
    const CombatUnit&   actor;
    bool                side;          // actor.isPlayer
    const std::vector<CombatUnit>& own;
    const std::vector<CombatUnit>& foes;
    int                 actorIdx;
    std::vector<double> foeThreat;     // damage/turn each foe deals to our side
    std::vector<double> allyThreat;    // damage/turn each of our stacks deals to theirs
    double              ownThreat = 0; // damage/turn the actor deals to the foes
    std::vector<bool>   foeActed;      // foe already acted this round
    std::vector<int>    claims;        // allies heading for each foe
    std::vector<std::vector<int>> reach;  // per foe, per hex (CombatMap::index): walking distance to an attack hex
    std::vector<bool>   blocked;           // obstacles and living stacks except the actor
    // Possible striking hexes for each melee reply before our next activation.
    std::vector<std::vector<bool>> replies;
    double              dangerWeight = 0;
    double              volleyFloor = 0;             // cheapest volley (threat lost) of any hex that closes in
    double              volleyFloorDamage = 0;       // …and its damage
    double              patience = 1;            // weight of plans vs acting now
    bool                coverSlinger = false;
    bool                shooter = false;         // actor can shoot this turn

    bool                active = true;           // the actor is the active stack (not a friend weighing a free step)
    bool                zonesHurt = false;       // some enemy zone sets off for our side

    explicit Ctx(const CombatEngine& e)
        : eng(e), actor(e.activeUnit()), side(actor.isPlayer),
          own(side ? e.playerArmy().stacks : e.enemyArmy().stacks),
          foes(side ? e.enemyArmy().stacks : e.playerArmy().stacks),
          actorIdx(e.currentTurn().stackIndex) {}
    // A friend of the active stack, as if it were acting (a free step).
    Ctx(const CombatEngine& e, bool s, int index)
        : eng(e), actor((s ? e.playerArmy() : e.enemyArmy()).stacks[index]), side(s),
          own(s ? e.playerArmy().stacks : e.enemyArmy().stacks),
          foes(s ? e.enemyArmy().stacks : e.playerArmy().stacks),
          actorIdx(index), active(false) {}
    int cellIndex(HexCoord h) const { return eng.map().index(h); }
};

} // namespace

double CombatAI::threatOf(const CombatUnit& u, const std::vector<CombatUnit>& victims) {
    double sum = 0; int n = 0;
    for (const auto& v : victims) {
        if (v.isDead()) continue;
        sum += CombatEngine::damageRange(u, v).avg;
        ++n;
    }
    double t = n ? sum / n : 0.0;
    if (u.type->isRanged() && u.shotsLeft > 0) t *= kShooterThreat;
    return t;
}

namespace {
// Value of casualties, including the chance of wiping a stack. Use the
// same weights on both sides when a blast can also hit our own army.
double casualtyValue(const CombatUnit& unit, double threat, const DamageRange& dmg) {
    const double hp = std::max(1, unit.totalHp());
    double v = threat * std::min(dmg.avg, hp) / hp;
    double wipe = 0;
    if (dmg.min >= hp)      wipe = 1;
    else if (dmg.max >= hp) wipe = double(dmg.max - hp) / std::max(1, dmg.max - dmg.min);
    return v + kWipeBonus * threat * wipe;
}

double killValue(const Ctx& c, int i, const DamageRange& dmg) {
    return casualtyValue(c.foes[i], c.foeThreat[i], dmg);
}

// Threat the actor loses by taking `dmg`.
double lossValue(const Ctx& c, double dmg) {
    const double hp = std::max(1, c.actor.totalHp());
    return c.ownThreat * std::min(dmg, hp) / hp;
}

// `stack` after losing `dmg` HP (approximate: whole creatures only).
CombatUnit afterDamage(const CombatUnit& stack, double dmg) {
    CombatUnit copy = stack;
    copy.count -= CombatEngine::killsFor(stack, static_cast<int>(dmg));
    return copy;
}

bool allyAt(const Ctx& c, HexCoord h) {
    for (int i = 0; i < (int)c.own.size(); ++i)
        if (i != c.actorIdx && !c.own[i].isDead() && c.own[i].pos == h) return true;
    return false;
}

// Would foe i be pinned if the actor struck it from `from`?
bool pinnedFrom(const Ctx& c, int i, HexCoord from) {
    const HexCoord p = c.foes[i].pos;
    for (int dir = 0; dir < 3; ++dir) {
        HexCoord a = p.neighbor(dir), b = p.neighbor(dir + 3);
        bool hasA = a == from || allyAt(c, a);
        bool hasB = b == from || allyAt(c, b);
        if (hasA && hasB) return true;
    }
    return false;
}

// Does foe i strike before the actor's next turn?
bool strikesFirst(const Ctx& c, int i) {
    if (!c.foeActed[i]) return true;
    // Next round's order, as the engine will build it (CombatEngine::buildQueue).
    const int fs = c.foes[i].initiativeScore(), as = c.actor.initiativeScore();
    return fs > as || (fs == as && c.eng.tiesGoToPlayer(c.eng.roundNumber() + 1) == c.foes[i].isPlayer);
}

// Can foe e strike a stack standing on h before that stack acts again?
// Move-and-attack: any melee foe within its move range + 1 (ignoring blockers).
bool canReach(const CombatUnit& e, HexCoord h) {
    if (e.type->hasAbility("storm_bolt")) return e.pos.distanceTo(h) <= 2;
    return e.pos.distanceTo(h) - 1 <= e.strikeMove();   // dazed / immobilized: only from where it stands
}

// A second stack can use an adjacent enemy as the far end of a pin.
// The landing map is a snapshot: stacks that move later can open other paths.
bool canPin(const Ctx& c, int attacker, HexCoord h, int ignore) {
    for (int j = 0; j < int(c.foes.size()); ++j) {
        const auto& anchor = c.foes[j];
        if (j == attacker || j == ignore || anchor.isDead() || anchor.pos.distanceTo(h) != 1) continue;
        const int opposite = c.cellIndex(h + (h - anchor.pos));
        if (opposite >= 0 && c.replies[attacker][opposite]) return true;
    }
    return false;
}

// Estimate attacks before the actor can move again. A pin costs the reply
// as well as extra HP. Each round can yield at most one retaliation.
double exposureAt(const Ctx& c, HexCoord h, bool defending, int ignore = -1) {
    if (c.dangerWeight == 0) return 0;
    CombatUnit me = c.actor;
    me.pos = h;
    me.isDefending = defending;
    double incoming = 0;
    double reply[2] = {};
    int attackers = 0;
    for (int i = 0; i < int(c.foes.size()); ++i) {
        const auto& e = c.foes[i];
        if (i == ignore || c.replies[i].empty()) continue;
        bool reaches = false;
        for (int d = 0; d < 6 && !reaches; ++d) {
            const int k = c.cellIndex(h.neighbor(d));
            reaches = k >= 0 && c.replies[i][k];
        }
        if (!reaches) continue;
        ++attackers;
        const bool pin = canPin(c, i, h, ignore);
        int targets = 1;
        for (int j = 0; j < int(c.own.size()); ++j)
            if (j != c.actorIdx && !c.own[j].isDead() && canReach(e, c.own[j].pos)) ++targets;
        const double share = pin ? 1.0 : 1.0 / targets;
        const double hit = CombatEngine::meleeRange(e, me, pin).avg;
        incoming += share * hit;
        const int round = c.foeActed[i] ? 1 : 0;
        if (pin || (!round && me.hasRetaliated) || e.type->hasAbility("no_retaliation")) continue;
        CombatUnit hurt = afterDamage(me, hit);
        if (!hurt.isDead())
            reply[round] = std::max(reply[round], share * killValue(c, i, CombatEngine::meleeRange(hurt, e)));
    }
    // Multiple attackers can concentrate on an isolated high-value stack.
    const double focus = attackers > 1 ? kFocusRisk : 1.0;
    return focus * lossValue(c, incoming) - 0.8 * (reply[0] + reply[1]);
}

// Threat lost to enemy shooters firing as we walk to h (reaction fire).
double reactionLoss(const Ctx& c, HexCoord h) {
    if (h == c.actor.pos) return 0;
    double loss = 0;
    for (const auto& r : c.eng.reactionsTo(h)) loss += lossValue(c, r.damage.avg);
    // Avoiding a volley only postpones it (the next approach draws it too), so
    // it is a tie-breaker between otherwise equal moves, not a reason to wait.
    return kVolleyTieBreak * std::max(0.0, loss - c.volleyFloor);
}

// Fraction of the actor left standing after the volley a walk to h draws,
// beyond the cheapest way of closing in (that much is lost to the archers
// whatever we do — waiting or sidestepping only lets them shoot on their turn).
double survivesVolley(const Ctx& c, HexCoord h) {
    if (h == c.actor.pos) return 1;
    double dmg = 0;
    for (const auto& r : c.eng.reactionsTo(h)) dmg += r.damage.avg;
    dmg = std::max(0.0, dmg - c.volleyFloorDamage);
    const double left = std::clamp(1.0 - dmg / std::max(1, c.actor.totalHp()), 0.0, 1.0);
    return left < kLethalVolley ? left : 1.0;   // only a crippling volley changes the plan
}

// The actor standing on h, with the auras it would stand in there.
CombatUnit actorAt(const Ctx& c, HexCoord h) {
    CombatUnit me = c.actor;
    me.pos = h;
    const StatMods aura = c.eng.aurasAt(c.side, c.actorIdx, h);
    me.auraBonus = aura.defense; me.auraAttack = aura.attack;
    me.auraSpeed = aura.speed;   me.auraDamagePct = aura.damagePct;
    return me;
}

// Value of attacking foe i next turn from where `me` stands (melee), or of shooting it.
double futureAttackValue(const Ctx& c, int i, const CombatUnit& me, bool shot) {
    const CombatUnit& e = c.foes[i];
    const HexCoord h = me.pos;
    const bool pinned = !shot && pinnedFrom(c, i, h);
    DamageRange dmg = shot ? CombatEngine::damageRange(me, e, pinned) : CombatEngine::meleeRange(me, e, pinned);
    if (shot) dmg = CombatEngine::shotDamage(dmg, h.distanceTo(e.pos), !c.eng.hasLineOfSight(h, e.pos, &c.actor));
    double v = killValue(c, i, dmg);
    if (!shot && !pinned && !me.type->hasAbility("no_retaliation")) {
        CombatUnit hurt = afterDamage(e, dmg.avg);
        if (!hurt.isDead()) v -= lossValue(c, CombatEngine::meleeRange(hurt, me).avg);
    }
    // Moving toward something is never worthless, even into a bad trade.
    return std::max(v, 0.15 * killValue(c, i, dmg));
}

// Best discounted attack the actor sets up by ending its turn on h (struck
// with the auras it stands in there).
double positionValue(const Ctx& c, HexCoord h) {
    const CombatUnit me = actorAt(c, h);
    const int idx = c.cellIndex(h);
    const int range = std::max(1, c.actor.effectiveMove());
    double best = 0, second = 0;
    for (int i = 0; i < (int)c.foes.size(); ++i) {
        const CombatUnit& e = c.foes[i];
        if (e.isDead()) continue;
        double v;
        if (me.type->hasAbility("storm_bolt")) {
            // End behind a screen at range two when possible. Closing to
            // contact forfeits both the screen and immunity to retaliation.
            const int d = h.distanceTo(e.pos);
            if (c.eng.stormReach(h, e.pos)) {
                v = kNextTurn * killValue(c, i, CombatEngine::damageRange(me, e));
                if (!c.eng.hasLineOfSight(h, e.pos, &c.actor)) v *= 1.15;
            } else {
                const int delay = d <= 1 ? 0 : (d - 2 + range - 1) / range;
                v = futureAttackValue(c, i, me, false) * kNextTurn * std::pow(kPerExtraTurn, delay);
            }
        } else if (c.shooter) {
            // A melee foe that can close in before our next turn turns the shot
            // into a melee strike — so stepping away from it (kiting) gains
            // nothing, and the scorer never plays keep-away.
            const bool chaser = !(e.type->isRanged() && e.shotsLeft > 0) && strikesFirst(c, i)
                                && e.pos.distanceTo(h) - 1 <= e.effectiveMove();
            const bool shot = e.pos.distanceTo(h) > 1 && !chaser;
            v = futureAttackValue(c, i, me, shot) * kNextTurn;
        } else {
            const int d = me.flies() ? h.distanceTo(e.pos) - 1 : idx >= 0 ? c.reach[i][idx] : kFar;
            if (d >= kFar) continue;
            // Move-and-attack: anything within one move is struck next turn.
            const int turns = d <= range ? 0 : (d - range + range - 1) / range;
            v = futureAttackValue(c, i, me, false) * kNextTurn * std::pow(kPerExtraTurn, turns);
            v /= 1.0 + kClaimPenalty * c.claims[i];
        }
        if (v > best) { second = best; best = v; }
        else if (v > second) second = v;
    }
    double value = best + kSecondTarget * second;

    int nearest = kFar, crowd = 0;
    for (const auto& e : c.foes)
        if (!e.isDead()) nearest = std::min(nearest, e.pos.distanceTo(h));
    for (int j = 0; j < (int)c.own.size(); ++j)
        if (j != c.actorIdx && !c.own[j].isDead() && c.own[j].pos.distanceTo(h) == 1) ++crowd;
    if (me.type->hasAbility("storm_bolt") && nearest == 1) value -= .3 * c.ownThreat;
    if (!c.shooter && nearest < kFar) value -= kApproach * c.ownThreat * nearest;
    value -= kCrowdPenalty * c.ownThreat * crowd;
    // Let the slow Giantkin front assemble around an armed Slinger before
    // committing. Reward the nearest anchor only, even with split stacks.
    if (c.coverSlinger) {
        int distance = 5;
        for (const auto& ally : c.own) {
            if (&ally == &c.actor || ally.isDead() || ally.shotsLeft <= 0 ||
                ally.type->id != "giant_slinger") continue;
            distance = std::min(distance, ally.pos.distanceTo(h));
        }
        value += kSlingerCover * c.ownThreat * (5 - distance);
    }
    return value;
}

// Multi-source BFS from the free hexes around foe i.
void buildReach(Ctx& c, int i) {
    auto& dist = c.reach[i];
    dist.assign(c.eng.map().cellCount(), kFar);
    std::queue<HexCoord> frontier;
    const HexCoord p = c.foes[i].pos;
    for (int dir = 0; dir < 6; ++dir) {
        HexCoord n = p.neighbor(dir);
        int k = c.cellIndex(n);
        if (k < 0 || c.blocked[k] || dist[k] == 0) continue;
        dist[k] = 0;
        frontier.push(n);
    }
    while (!frontier.empty()) {
        HexCoord h = frontier.front(); frontier.pop();
        const int d = dist[c.cellIndex(h)];
        for (int dir = 0; dir < 6; ++dir) {
            HexCoord n = h.neighbor(dir);
            int k = c.cellIndex(n);
            if (k < 0 || c.blocked[k] || dist[k] <= d + 1) continue;
            dist[k] = d + 1;
            frontier.push(n);
        }
    }
}

void prepare(Ctx& c) {
    const auto& order = c.eng.turnOrder();
    c.foeActed.assign(c.foes.size(), false);
    for (int k = 0; k < c.eng.turnIndex() && k < (int)order.size(); ++k)
        if (order[k].isPlayer != c.side) c.foeActed[order[k].stackIndex] = true;

    c.foeThreat.resize(c.foes.size());
    for (int i = 0; i < (int)c.foes.size(); ++i)
        c.foeThreat[i] = c.foes[i].isDead() ? 0 : CombatAI::threatOf(c.foes[i], c.own);
    c.ownThreat = CombatAI::threatOf(c.actor, c.foes);
    c.allyThreat.resize(c.own.size());
    for (int j = 0; j < (int)c.own.size(); ++j)
        c.allyThreat[j] = c.own[j].isDead() ? 0 : CombatAI::threatOf(c.own[j], c.foes) * (c.own[j].isSpecialCharacter ? kCompanionValue : 1.0);
    // Hunt the other side's companions; keep our own out of harm's way.
    for (int i = 0; i < (int)c.foes.size(); ++i)
        if (c.foes[i].isSpecialCharacter) c.foeThreat[i] *= kCompanionValue;
    if (c.actor.isSpecialCharacter) c.ownThreat *= kCompanionValue;
    c.shooter = c.eng.canShoot(c.actor);   // an engaged shooter fights like melee

    // A slow screen helps while the Slingers can trade shots. Do not
    // hold the line under overwhelming enemy fire.
    if (!c.shooter && c.actor.type->faction == "giantkin" && c.eng.roundNumber() <= 3) {
        double support = 0, incoming = 0;
        for (int j = 0; j < (int)c.own.size(); ++j)
            if (j != c.actorIdx && !c.own[j].isDead() && c.own[j].shotsLeft > 0 &&
                c.own[j].type->id == "giant_slinger")
                support += c.allyThreat[j];
        for (int i = 0; i < (int)c.foes.size(); ++i)
            if (!c.foes[i].isDead() && c.foes[i].type->isRanged() && c.foes[i].shotsLeft > 0)
                incoming += c.foeThreat[i];
        c.coverSlinger = support > 0 && incoming <= 2 * support;
    }

    // Claims: which foe is each ally (melee) currently going for?
    c.claims.assign(c.foes.size(), 0);
    for (int j = 0; j < (int)c.own.size(); ++j) {
        const CombatUnit& a = c.own[j];
        if (j == c.actorIdx || a.isDead() || (a.type->isRanged() && a.shotsLeft > 0)) continue;
        int best = -1, bestDist = kFar;
        for (int i = 0; i < (int)c.foes.size(); ++i) {
            if (c.foes[i].isDead()) continue;
            int d = a.pos.distanceTo(c.foes[i].pos);
            if (d < bestDist) { bestDist = d; best = i; }
        }
        if (best >= 0) ++c.claims[best];
    }

    c.blocked.assign(c.eng.map().cellCount(), false);
    for (const auto& o : c.eng.obstacles()) {
        const int k = c.cellIndex(o.cell);
        if (k >= 0) c.blocked[k] = true;
    }
    auto mark = [&](const std::vector<CombatUnit>& stacks, bool isOwn) {
        for (int j = 0; j < (int)stacks.size(); ++j) {
            if (stacks[j].isDead() || (isOwn && j == c.actorIdx)) continue;
            int k = c.cellIndex(stacks[j].pos);
            if (k >= 0) c.blocked[k] = true;
        }
    };
    mark(c.own, true);
    mark(c.foes, false);
    c.reach.resize(c.foes.size());
    for (int i = 0; i < (int)c.foes.size(); ++i)
        if (!c.foes[i].isDead()) buildReach(c, i);

    // Plans lose value as the battle drags on: late rounds favour striking now.
    c.patience = std::max(0.4, 1.0 - 0.05 * (c.eng.roundNumber() - 1));

    // Caution fades each round so cautious AIs cannot stall a battle forever.
    c.dangerWeight = kDangerWeight * std::max(0.0, 1.0 - 0.34 * (c.eng.roundNumber() - 1));
    bool foeShoots = false, weShoot = false;
    for (const auto& e : c.foes) foeShoots |= !e.isDead() && e.type->isRanged() && e.shotsLeft > 0;
    for (const auto& a : c.own)  weShoot   |= !a.isDead() && a.type->isRanged() && a.shotsLeft > 0;
    if (foeShoots && !weShoot) c.dangerWeight = 0;   // waiting only feeds their archers
    c.replies.resize(c.foes.size());
    if (c.dangerWeight > 0) {
        for (int i = 0; i < int(c.foes.size()); ++i) {
            const auto& e = c.foes[i];
            if (e.isDead() || !strikesFirst(c, i) || (e.type->isRanged() && e.shotsLeft > 0)) continue;
            auto& cells = c.replies[i];
            cells.assign(c.eng.map().cellCount(), false);
            const int here = c.cellIndex(e.pos);
            if (here >= 0) cells[here] = true;
            if (!e.type->hasAbility("storm_bolt"))
                for (auto h : c.eng.reachableFor(e, e.strikeMoveAgainst(c.actor))) cells[c.cellIndex(h)] = true;
        }
    }
    // Reaction fire: holding back does not escape the enemy's archers (they
    // shoot on their own turn anyway), so a walk is charged only for the volley
    // it draws beyond the cheapest way of closing in — the AI picks *how* to
    // approach, never *whether* to.
    c.zonesHurt = c.eng.zonesAgainst(c.side);
    double floor = -1;
    for (const HexCoord& h : c.active ? c.eng.reachableTiles() : std::vector<HexCoord>{}) {
        bool closes = false;   // closer to at least one living foe
        for (const auto& e : c.foes)
            closes |= !e.isDead() && e.pos.distanceTo(h) < e.pos.distanceTo(c.actor.pos);
        if (!closes) continue;
        double loss = 0, dmg = 0;
        for (const auto& r : c.eng.reactionsTo(h)) { loss += lossValue(c, r.damage.avg); dmg += r.damage.avg; }
        if (floor < 0 || loss < floor) { floor = loss; c.volleyFloorDamage = dmg; }
    }
    c.volleyFloor = std::max(0.0, floor);
}

// ── Abilities: what an effect is worth ────────────────────────────────────────

// What `mods` add to (or take from) a stack dealing `threat` per turn, per turn.
double modsValue(const StatMods& m, double threat) {
    return threat * (m.damagePct / 100.0 + kAttackPoint * m.attack + kDefensePoint * m.defense
                     + kSpeedPoint * (m.speed + m.move));
}

// A status of `rounds` turns: each further turn counts a little less.
double overTurns(int rounds) {
    double sum = 0, weight = 1;
    for (int k = 0; k < rounds && k < 6; ++k) { sum += weight; weight *= kStatusDecay; }
    return sum;
}

// Our stacks an enemy next to them hurts most: shooters with ammo and characters.
bool worthShielding(const CombatUnit& u) {
    return !u.isDead() && (u.isSpecialCharacter || (u.type->isRanged() && u.shotsLeft > 0));
}

bool shootsNow(const CombatUnit& u) { return !u.isDead() && u.type->isRanged() && u.shotsLeft > 0; }

// What the actor's auras are worth with it standing on h.
double auraValueAt(const Ctx& c, HexCoord h) {
    double v = 0;
    // Keep prey next to the brood, especially when a Hunter can follow up.
    if (c.actor.hasEffect(AbilityEffect::Type::Infestation)) {
        for (const auto& foe : c.foes) {
            if (foe.isDead() || foe.pos.distanceTo(h) != 1) continue;
            v += 0.05 * c.ownThreat;
            if (!foe.scented()) continue;
            for (const auto& ally : c.own) {
                if (ally.isDead() || !ally.canRush(foe) || ally.pos.distanceTo(foe.pos) > ally.rushMove() + 1) continue;
                v += kFollowUp * std::min(c.ownThreat, CombatEngine::meleeRange(ally, foe).avg)
                     * CombatUnit::kHuntBonus / 100.;
                break;
            }
        }
    }
    for (const AbilityDef* a : c.actor.abilities) {
        if (a->kind != AbilityDef::Kind::Aura) continue;
        const AuraSummary summary = auraSummary(*a, c.actor.scLevel);
        if (summary.mods.doubleStrikePct > 0) {
            for (size_t j = 0; j < c.own.size(); ++j)
                if (int(j) != c.actorIdx && !c.own[j].isDead() && c.own[j].pos.distanceTo(h) <= summary.radius)
                    v += summary.mods.doubleStrikePct / 100.0 * c.allyThreat[j];
        }
        for (const AbilityEffect& e : a->effects) {
            if (e.type != AbilityEffect::Type::Aura || c.actor.scLevel < e.minLevel) continue;
            if (e.foes) {
                for (int i = 0; i < (int)c.foes.size(); ++i)
                    if (!c.foes[i].isDead() && c.foes[i].pos.distanceTo(h) <= e.radius) v -= modsValue(e.mods, c.foeThreat[i]);
            } else {
                for (int j = 0; j < (int)c.own.size(); ++j)
                    if (j != c.actorIdx && !c.own[j].isDead() && c.own[j].pos.distanceTo(h) <= e.radius)
                        v += modsValue(e.mods, c.allyThreat[j]);
            }
        }
    }
    return v;
}

// What the auras around h keep giving the actor while it stands there: its
// friends' (never its own) and the enemy's defence and speed, per turn, in its
// own threat (the currency of auraValueAt, seen from the friend's side).
// Attack and damage count only through the strikes made from there: the
// attack preview and positionValue.
double zoneCost(const Ctx& c, HexCoord h);

double standValue(const Ctx& c, HexCoord h) {
    StatMods held = c.eng.aurasAt(c.side, c.actorIdx, h);
    held.attack = 0;
    held.damagePct = 0;
    double v = modsValue(held, c.ownThreat);
    if (c.zonesHurt) v -= zoneCost(c, h);   // enemy zones on the way there, and under it at its next turn
    return v;
}

// What zones would take from the actor: their damage, and what their conditions cost it.
double hazardLoss(const Ctx& c, const CombatEngine::Hazard& z) {
    if (!z.triggers) return 0;
    double v = lossValue(c, z.damage);
    if ((z.conditions & kPoisoned) && !c.actor.hasCondition(kPoisoned))
        v += c.ownThreat * std::min(1.0, double(kPoisonDamage * kPoisonTurns) / c.actor.totalHp());
    if (z.conditions & kWeakened) v += kWeakenedShare * c.ownThreat;
    if (z.conditions & kSlowed)   v += kSelfSlowed * c.ownThreat;
    if (z.conditions & kDazed)    v += kSelfDazed * c.ownThreat;
    return v;
}

// Enemy zones the actor would set off walking to h (the way the engine routes it,
// round them where it can) and starting its next turn there.
double zoneCost(const Ctx& c, HexCoord h) {
    double v = 0;
    if (h != c.actor.pos)
        v += hazardLoss(c, c.active ? c.eng.walkHazard(h) : c.eng.hazardAlong(c.side, c.actor.pos, {h}));
    v += kNextTurn * hazardLoss(c, c.eng.hazardAt(c.side, h));
    return v;
}

// ── Combos: what friends make of a setup ──────────────────────────────────────

// Does our stack j act before foe i's next turn? (The actor's next turn is next round.)
bool actsBefore(const Ctx& c, int j, int i) {
    const auto& order = c.eng.turnOrder();
    int sj = -1, si = -1;
    for (int k = c.eng.turnIndex() + 1; k < (int)order.size(); ++k) {
        if (order[k].isPlayer == c.side && order[k].stackIndex == j) sj = k;
        if (order[k].isPlayer != c.side && order[k].stackIndex == i) si = k;
    }
    if (sj >= 0) return si < 0 || sj < si;
    if (si >= 0) return false;
    // Both next round, in the order the engine will build (CombatEngine::buildQueue).
    const int js = c.own[j].initiativeScore(), is = c.foes[i].initiativeScore();
    return js > is || (js == is && c.eng.tiesGoToPlayer(c.eng.roundNumber() + 1) == c.side);
}

// Has our stack j still a turn this round?
bool actsThisRound(const Ctx& c, int j) {
    if (j == c.actorIdx) return true;
    const auto& order = c.eng.turnOrder();
    for (int k = c.eng.turnIndex() + 1; k < (int)order.size(); ++k)
        if (order[k].isPlayer == c.side && order[k].stackIndex == j) return true;
    return false;
}

// Can a stack on `from`, walking at most `move` hexes, stand next to `to`?
// Hexes held now block (and the actor's, unless `from` is it); `freed` counts
// as open, `taken` as held.
bool reachesNextTo(const Ctx& c, HexCoord from, int move, HexCoord to,
                   const HexCoord* freed = nullptr, const HexCoord* taken = nullptr) {
    if (from.distanceTo(to) == 1) return true;
    if (from.distanceTo(to) - 1 > move) return false;
    std::vector<int> steps(c.eng.map().cellCount(), -1);
    std::queue<HexCoord> frontier;
    const int start = c.cellIndex(from);
    if (start < 0) return false;
    steps[start] = 0;
    frontier.push(from);
    while (!frontier.empty()) {
        const HexCoord h = frontier.front(); frontier.pop();
        const int d = steps[c.cellIndex(h)];
        if (d >= move) continue;
        for (int dir = 0; dir < 6; ++dir) {
            const HexCoord n = h.neighbor(dir);
            const int k = c.cellIndex(n);
            if (k < 0 || steps[k] >= 0 || n == to) continue;
            const bool held = (c.blocked[k] && !(freed && n == *freed)) || (taken && n == *taken)
                              || (n == c.actor.pos && from != c.actor.pos);
            if (held) continue;
            if (n.distanceTo(to) == 1) return true;
            steps[k] = d + 1;
            frontier.push(n);
        }
    }
    return false;
}

// Can a friend reach melee range in one activation? The engine
// accounts for flight and occupied landing cells as well as walking paths.
bool canEngage(const Ctx& c, const CombatUnit& ally, HexCoord target) {
    if (ally.pos.distanceTo(target) == 1) return true;
    if (ally.type->hasAbility("storm_bolt") || ally.pos.distanceTo(target) > ally.strikeMove() + 1) return false;
    for (auto h : c.eng.reachableFor(ally, ally.strikeMove()))
        if (h.distanceTo(target) == 1) return true;
    return false;
}

// Is a stack on `at` held between two of ours on opposite sides (pinned: ×1.5)?
bool flankedAt(const Ctx& c, HexCoord at) {
    auto ours = [&](HexCoord h) {
        for (const auto& a : c.own) if (!a.isDead() && a.pos == h) return true;
        return false;
    };
    for (int dir = 0; dir < 3; ++dir)
        if (ours(at.neighbor(dir)) && ours(at.neighbor(dir + 3))) return true;
    return false;
}

// What our stack u deals foe i standing as `e` (its position and statuses as
// they would be) with a shot or a strike, if it can reach it now (`now`: walking
// over the field as it is; otherwise any foe within a move counts, as the
// field will have changed by then). Zero when it cannot.
DamageRange strikeOn(const Ctx& c, const CombatUnit& u, int i, const CombatUnit& e, bool now,
                     const HexCoord* freed = nullptr, const HexCoord* taken = nullptr) {
    bool engaged = e.pos.distanceTo(u.pos) == 1;
    for (int k = 0; k < (int)c.foes.size(); ++k)
        engaged |= k != i && !c.foes[k].isDead() && c.foes[k].pos.distanceTo(u.pos) == 1;
    if (shootsNow(u) && !engaged) return CombatEngine::damageRange(u, e);
    const bool reaches = now ? reachesNextTo(c, u.pos, u.effectiveMove(), e.pos, freed, taken) : canReach(u, e.pos);
    if (!reaches) return {};
    return CombatEngine::meleeRange(u, e, flankedAt(c, e.pos));
}

// The extra our stacks deal foe i, standing on `at`, while it carries `mods`
// for `rounds` of its own turns: every friend that can reach it, for its turns
// before the status runs out (at most kFollowUpTurns), each later one
// discounted like a plan (kNextTurn). `actorNow`: the setup leaves the actor's
// turn open, so it strikes too.
double followUpValue(const Ctx& c, int i, HexCoord at, const StatMods& mods, int rounds, bool actorNow) {
    CombatUnit plain = c.foes[i];
    plain.pos = at;
    CombatUnit marked = plain;
    marked.statuses.push_back({"ai_probe", mods, rounds, false});
    const bool carried = at != c.foes[i].pos;
    const HexCoord* freed = carried ? &c.foes[i].pos : nullptr;
    const HexCoord* taken = carried ? &at : nullptr;
    double v = 0;
    for (int j = 0; j < (int)c.own.size(); ++j) {
        const CombatUnit& u = c.own[j];
        if (u.isDead()) continue;
        const bool first = (j == c.actorIdx && actorNow) || (j != c.actorIdx && actsBefore(c, j, i));
        for (int k = 0; k < std::min(rounds, kFollowUpTurns); ++k) {
            const bool now = first && k == 0;
            const DamageRange base = strikeOn(c, u, i, plain, now, freed, taken);
            if (base.avg <= 0) continue;
            const double weight = std::pow(kNextTurn, k + (first ? 0 : 1));
            v += weight * (killValue(c, i, strikeOn(c, u, i, marked, now, freed, taken)) - killValue(c, i, base));
        }
    }
    return v;
}

// The most foe e can take from us with one strike, walking `move` hexes: the
// best of our stacks it can walk next to this turn (shooters shoot anyway: 0).
// `freed`: the hex it stood on before a pull or push.
double foeBestStrike(const Ctx& c, const CombatUnit& e, int move, const HexCoord* freed) {
    if (shootsNow(e)) return 0;
    double best = 0;
    for (int j = 0; j < (int)c.own.size(); ++j) {
        const CombatUnit& a = c.own[j];
        if (a.isDead() || !reachesNextTo(c, e.pos, move, a.pos, freed)) continue;
        const double hp = std::max(1, a.totalHp());
        best = std::max(best, c.allyThreat[j] * std::min(CombatEngine::meleeRange(e, a).avg, hp) / hp);
    }
    return best;
}

// Our stack j's best strike this turn walking `move` hexes (0 if none).
double bestStrikeWith(const Ctx& c, int j, int move) {
    const CombatUnit& u = c.own[j];
    double best = 0;
    for (int i = 0; i < (int)c.foes.size(); ++i) {
        const CombatUnit& e = c.foes[i];
        if (e.isDead() || !reachesNextTo(c, u.pos, move, e.pos)) continue;
        best = std::max(best, killValue(c, i, CombatEngine::meleeRange(u, e, flankedAt(c, e.pos))));
    }
    return best;
}

// The status `e` of `def` aimed at `target` (the engine's rule for who it lands
// on); the stack the ability is aimed at (`subject`, -1 if none) stands on
// `landed` once any push or pull of the same use is done.
//  - On a foe, defence lost is worth the extra damage friends deal it before
//    the status runs out (followUpValue), and walking lost the strikes on our
//    stacks it can no longer walk to (kReachDenied, over the status's turns).
//  - On a friend still to act this round, walking further is worth the strikes
//    it newly makes this turn (kFollowUp).
// Everything else: threat changed over its turns (modsValue).
// The friend of ours among `hits` who acts soonest (the engine's "pick": "next").
int soonestFriend(const Ctx& c, const std::vector<int>& hits) {
    const auto& order = c.eng.turnOrder();
    for (int k = c.eng.turnIndex() + 1; k < (int)order.size(); ++k)
        if (order[k].isPlayer == c.side && std::find(hits.begin(), hits.end(), order[k].stackIndex) != hits.end())
            return order[k].stackIndex;
    int best = hits.front();
    for (int j : hits) if (c.own[j].initiativeScore() > c.own[best].initiativeScore()) best = j;
    return best;
}

double statusValue(const Ctx& c, const AbilityDef& def, const AbilityEffect& e, HexCoord target, int subject, HexCoord landed,
                   HexCoord casterAt) {
    using T = AbilityDef::Target;
    const bool onFoes = !e.friends && (def.target == T::Enemy || (def.target == T::None && e.foes));
    const auto& stacks = onFoes ? c.foes : c.own;
    std::vector<int> hits;
    for (int i = 0; i < (int)stacks.size(); ++i) {
        const CombatUnit& u = stacks[i];
        if (u.isDead()) continue;
        const bool hit = e.friends ? i != c.actorIdx && u.pos.distanceTo(casterAt) <= e.radius
                                   : (def.target != T::None && u.pos == target) || (e.radius > 0 && u.pos.distanceTo(target) <= e.radius);
        if (hit) hits.push_back(i);
    }
    if (e.pickNext && hits.size() > 1) hits = {soonestFriend(c, hits)};
    double v = 0;
    for (int i : hits) {
        const CombatUnit& u = stacks[i];
        if (u.hasStatus(def.id)) continue;   // already under it: nothing gained
        StatMods generic = e.mods;
        double combo = 0;
        if (onFoes) {
            const HexCoord at = i == subject ? landed : u.pos;
            if (e.mods.defense < 0) {
                StatMods weaker;
                weaker.defense = e.mods.defense;
                combo += followUpValue(c, i, at, weaker, e.rounds, !def.endsTurn);
                generic.defense = 0;
            }
            if (e.mods.move < 0 && !shootsNow(u)) {
                CombatUnit moved = u;
                moved.pos = at;
                const int move = u.effectiveMove();
                const HexCoord* freed = at != u.pos ? &u.pos : nullptr;
                const double denied = foeBestStrike(c, moved, move, freed) - foeBestStrike(c, moved, std::max(1, move + e.mods.move), freed);
                combo += kReachDenied * std::max(0.0, denied) * overTurns(e.rounds);
                generic.move = 0;
            }
        } else if (e.mods.move > 0 && actsThisRound(c, i) && !shootsNow(u)) {
            const int move = u.effectiveMove();
            combo += kFollowUp * std::max(0.0, bestStrikeWith(c, i, move + e.mods.move) - bestStrikeWith(c, i, move));
            generic.move = 0;
        }
        const double perTurn = modsValue(generic, onFoes ? c.foeThreat[i] : c.allyThreat[i]);
        v += (onFoes ? -perTurn : perTurn) * overTurns(e.untilStrike ? 1 : e.rounds) + combo;
    }
    return v;
}

// Credit only the extra damage allies can gain before the target acts.
double comboValue(const Ctx& c, int i, HexCoord at, unsigned added, bool mark) {
    CombatUnit moved = c.foes[i];
    moved.pos = at;
    const bool carried = at != c.foes[i].pos;
    double v = 0;
    for (int j = 0; j < (int)c.own.size(); ++j) {
        const CombatUnit& u = c.own[j];
        if (j == c.actorIdx || u.isDead() || !actsBefore(c, j, i)) continue;
        const bool ranged = c.eng.canShoot(u) && u.pos.distanceTo(at) > 1;
        const int before = CombatEngine::comboPct(u, ranged, moved.conditions(), moved.mark());
        const int after = CombatEngine::comboPct(u, ranged, moved.conditions() | added, mark || moved.mark());
        if (after <= before) continue;
        const DamageRange d = strikeOn(c, u, i, moved, true, carried ? &c.foes[i].pos : nullptr, carried ? &at : nullptr);
        if (d.avg <= 0) continue;
        auto payoff = [&](int pct) {
            return killValue(c, i, {CombatEngine::comboDamage(d.min, pct), CombatEngine::comboDamage(d.max, pct),
                                    d.avg * (100 + pct) / 100.0});
        };
        v += kFollowUp * (payoff(after) - payoff(before));
    }
    return v;
}

// Starts remaining before a zone expires. A displacement changes the next
// trigger. Rooting can only buy the *following* one, after a missed escape.
double startHazard(const Ctx& c, bool ally, int index, HexCoord at, int skip = 0) {
    const auto& u = (ally ? c.own : c.foes)[index];
    const bool later = ally ? (index != c.actorIdx && actsThisRound(c, index)) : !c.foeActed[index];
    int damage = 0;
    unsigned conditions = 0;
    for (const auto& z : c.eng.zones()) {
        if (!z.onStart || !z.affects(u.isPlayer) || !z.has(at) || z.roundsLeft + int(later) <= skip) continue;
        damage += z.damage;
        conditions |= z.condition;
    }
    if (!damage && !conditions) return 0;
    const auto hp = std::max(1, u.totalHp());
    const double threat = ally ? c.allyThreat[index] : c.foeThreat[index];
    if ((conditions & kPoisoned) && !skip && !u.hasCondition(kPoisoned))
        damage += int(kNextTurn * kPoisonDamage * kPoisonTurns);
    if (damage >= hp) return threat * (1 + kWipeBonus);
    double loss = double(damage) / hp;
    if (conditions & kWeakened) loss += (1 - loss) * kWeakenedShare;
    if (conditions & kSlowed) loss += kSelfSlowed;
    if (conditions & kDazed) loss += kSelfDazed;
    return threat * std::min(1.0, loss);
}

// Foe i, standing on `at`, under `conditions` for `rounds` of its turns:
// weakened is half its threat; slowed, dazed and immobilized are the strikes on
// our stacks it can no longer walk to (kReachDenied, the rule of walking lost).
double conditionValue(const Ctx& c, int i, unsigned conditions, int rounds, HexCoord at,
                      int poisonTicks = kPoisonTurns) {
    const CombatUnit& u = c.foes[i];
    if (u.isDead()) return 0;
    unsigned fresh = conditions & ~u.conditions();   // one it already carries gains nothing
    if (u.immobilizedOnce) fresh &= ~kImmobilized;   // never twice
    if (!fresh) return 0;
    double v = comboValue(c, i, at, fresh, false);
    if (fresh & kPoisoned) {
        const int poison = u.resisted(kPoisonDamage, u.statusMods().poisonResist) * poisonTicks;
        v += kNextTurn * killValue(c, i, {poison, poison, double(poison)});
    }
    if (fresh & kWeakened) v += kWeakenedShare * c.foeThreat[i] * overTurns(rounds);
    const int move = u.strikeMove();
    int left = move;
    if ((fresh & (kImmobilized | kFrozen)) && u.effectiveMove() > 0)
        v += kNextTurn * startHazard(c, false, i, at, 1);
    if (fresh & (kImmobilized | kFrozen | kDazed)) left = 0;
    else if (fresh & kSlowed) left = std::min(move, kSlowedMove);
    if (left < move && !shootsNow(u)) {
        CombatUnit moved = u;
        moved.pos = at;
        const HexCoord* freed = at != u.pos ? &u.pos : nullptr;
        const double denied = foeBestStrike(c, moved, move, freed) - foeBestStrike(c, moved, left, freed);
        v += kReachDenied * std::max(0.0, denied) * overTurns(rounds);
    }
    return v;
}

double iceValue(const Ctx& c, int i, const AbilityDef& skill, HexCoord at) {
    const auto chance = c.foes[i].iceChances(skill);
    double value = 0;
    if (chance.slow) value += chance.slow / 100.0 * conditionValue(c, i, kSlowed, skill.iceTurns, at);
    if (chance.freeze) value += chance.freeze / 100.0 * conditionValue(c, i, kFrozen, skill.iceTurns, at);
    return value;
}

// Foe i, standing on `at`, marked by the actor standing on `casterAt`: the
// attack it loses on everyone else, and the actor's answer (a strike from next
// to it, or a shot) when it strikes someone else.
double markValue(const Ctx& c, int i, HexCoord at, HexCoord casterAt, int rounds) {
    const CombatUnit& e = c.foes[i];
    if (e.isDead()) return 0;
    if (const auto* m = e.mark(); m && m->markerIsPlayer == c.side && m->markerIndex == c.actorIdx) return 0;   // ours already
    double v = c.foeThreat[i] * kAttackPoint * kMarkPenalty * overTurns(rounds) + comboValue(c, i, at, 0, true);
    CombatUnit me = c.actor, them = e;
    me.pos = casterAt;
    them.pos = at;
    const bool next = casterAt.distanceTo(at) == 1;
    if (next || shootsNow(c.actor))
        v += kFollowUp * killValue(c, i, next ? CombatEngine::meleeRange(me, them) : CombatEngine::damageRange(me, them));
    return v;
}

// A zone of ours: what it sets off on the enemy. Every enemy standing in it now
// starts a turn there; one that must cross it to reach our stacks may walk in
// (kZoneInWay: walks route round zones where they can).
double zoneValue(const Ctx& c, const AbilityEffect& z, const std::vector<HexCoord>& cells) {
    auto in = [&](HexCoord h) { return std::find(cells.begin(), cells.end(), h) != cells.end(); };
    double v = 0;
    for (int i = 0; i < (int)c.foes.size(); ++i) {
        const CombatUnit& e = c.foes[i];
        if (e.isDead()) continue;
        const DamageRange hurt{z.damage, z.damage, double(z.damage)};
        const double trigger = (z.damage > 0 ? killValue(c, i, hurt) : 0) + conditionValue(c, i, z.condition, z.conditionRounds, e.pos);
        if (in(e.pos)) {
            if (z.onStart) v += trigger;
            continue;
        }
        if (!z.onEnter || shootsNow(e)) continue;
        int target = -1;
        for (int j = 0; j < (int)c.own.size(); ++j)
            if (!c.own[j].isDead() && (target < 0 || c.own[j].pos.distanceTo(e.pos) < c.own[target].pos.distanceTo(e.pos))) target = j;
        if (target < 0) continue;
        const HexCoord t = c.own[target].pos;
        bool inWay = false;
        for (const HexCoord& h : cells)
            inWay |= e.pos.distanceTo(h) <= e.effectiveMove() && e.pos.distanceTo(h) + h.distanceTo(t) <= e.pos.distanceTo(t) + 1;
        if (inWay) v += kZoneInWay * trigger;
    }
    if (z.affectsAll && z.onStart) {
        for (size_t j = 0; j < c.own.size(); ++j) {
            if (c.own[j].isDead() || !in(c.own[j].pos)) continue;
            const int hp = c.own[j].totalHp();
            if ((z.condition & kPoisoned) && !c.own[j].hasCondition(kPoisoned))
                v -= kNextTurn * c.allyThreat[j] * std::min(1.0, double(kPoisonDamage * kPoisonTurns) / hp);
            if ((z.condition & kWeakened) && !c.own[j].hasCondition(kWeakened))
                v -= kWeakenedShare * c.allyThreat[j] * overTurns(z.conditionRounds);
            v -= c.allyThreat[j] * (double(std::min(z.damage, hp)) / hp + (z.damage >= hp ? kWipeBonus : 0));
        }
    }
    return v;
}

// A marked actor striking foe i from `from`: the blow its marker answers with.
double punishLoss(const Ctx& c, int i, HexCoord from) {
    const auto* m = c.actor.statuses.empty() ? nullptr : c.actor.mark();
    if (!m || m->markerIsPlayer == c.side) return 0;
    if (m->markerIndex == i || m->markerIndex >= (int)c.foes.size()) return 0;
    const CombatUnit& marker = c.foes[m->markerIndex];
    if (marker.isDead() || marker.hasPunished) return 0;
    CombatUnit me = c.actor;
    me.pos = from;
    if (marker.pos.distanceTo(from) == 1) return lossValue(c, CombatEngine::meleeRange(marker, me).avg);
    if (shootsNow(marker)) return lossValue(c, CombatEngine::damageRange(marker, me).avg);
    return 0;
}

// The opportunity cost of an encounter power: what a later, better use is
// likely worth (a share of a typical enemy stack's threat), fading by round.
double encounterReserve(const Ctx& c) {
    double sum = 0;
    int n = 0;
    for (int i = 0; i < (int)c.foes.size(); ++i)
        if (!c.foes[i].isDead()) { sum += c.foeThreat[i]; ++n; }
    const double fade = std::max(0.0, 1.0 - double(c.eng.roundNumber() - 1) / kHoldRounds);
    if (!n || !fade) return 0;
    // A power saved on a dying stack is lost. Count credible incoming hits
    // before its next action, sharing each attacker across its legal victims.
    double incoming = c.actor.hasCondition(kPoisoned) ? kPoisonDamage : 0;
    for (int i = 0; i < (int)c.foes.size(); ++i) {
        const auto& foe = c.foes[i];
        if (foe.isDead() || !strikesFirst(c, i)) continue;
        const bool ranged = c.eng.canShoot(foe);
        auto threatens = [&](HexCoord pos) {
            return ranged || reachesNextTo(c, foe.pos, foe.effectiveMove(), pos);
        };
        if (!threatens(c.actor.pos)) continue;
        int targets = 0;
        for (const auto& ally : c.own)
            targets += !ally.isDead() && threatens(ally.pos);
        const auto hit = ranged ? CombatEngine::damageRange(foe, c.actor) : CombatEngine::meleeRange(foe, c.actor);
        incoming += hit.avg / std::max(1, targets);
    }
    const double survival = std::max(0.0, 1.0 - incoming / std::max(1, c.actor.totalHp()));
    return kEncounterHold * sum / n * fade * survival;
}

// Our stack j carried from where it stands to `to`: a shooter or character
// taken out of an enemy's reach (or put into it), a melee stack brought within
// a walk of an enemy (or taken out of the fight).
double friendShoveValue(const Ctx& c, int j, HexCoord to) {
    const CombatUnit& a = c.own[j];
    const HexCoord from = a.pos;
    auto engaged = [&](HexCoord at) {
        for (const auto& e : c.foes) if (!e.isDead() && e.pos.distanceTo(at) == 1) return true;
        return false;
    };
    double v = 0;
    const bool was = engaged(from), now = engaged(to);
    if (worthShielding(a)) {
        if (was && !now) v += kFreed * c.allyThreat[j];
        if (!was && now) v -= kFreed * c.allyThreat[j];
    }
    if (!(a.type->isRanged() && a.shotsLeft > 0)) {
        CombatUnit moved = a;
        moved.pos = to;
        int before = 0, after = 0;
        for (const auto& e : c.foes) {
            if (e.isDead()) continue;
            before += canReach(a, e.pos);
            after  += canReach(moved, e.pos);
        }
        if (before == 0 && after > 0) v += kOutOfReach * c.allyThreat[j];
        if (before > 0 && after == 0) v -= kOutOfReach * c.allyThreat[j];
    }
    // Into the auras of our characters (or out of them).
    v += modsValue(c.eng.aurasAt(c.side, j, to), c.allyThreat[j]) - modsValue(c.eng.aurasAt(c.side, j, from), c.allyThreat[j]);
    return v;
}

// Foe i carried from where it stands to `to`. Besides what shoveValue counts:
// the strikes our stacks that act before it can now make on it where it lands
// (and the ones it is carried away from), kFollowUp each.
double landingValue(const Ctx& c, int i, HexCoord to) {
    const HexCoord from = c.foes[i].pos;
    CombatUnit moved = c.foes[i];
    moved.pos = to;
    double v = 0;
    for (int j = 0; j < (int)c.own.size(); ++j) {
        const CombatUnit& u = c.own[j];
        if (j == c.actorIdx || u.isDead() || !actsBefore(c, j, i)) continue;
        const DamageRange before = strikeOn(c, u, i, c.foes[i], true);
        const DamageRange after = strikeOn(c, u, i, moved, true, &from, &to);
        if (after.avg > 0 && before.avg <= 0) v += kFollowUp * killValue(c, i, after);
        if (before.avg > 0 && after.avg <= 0) v -= kFollowUp * killValue(c, i, before);
    }
    return v;
}

// Foe i carried from where it stands to `to`.
double shoveValue(const Ctx& c, int i, HexCoord to) {
    const CombatUnit& e = c.foes[i];
    const HexCoord from = e.pos;
    double v = 0;
    for (int j = 0; j < (int)c.own.size(); ++j) {
        if (!worthShielding(c.own[j])) continue;
        const bool was = c.own[j].pos.distanceTo(from) == 1, now = c.own[j].pos.distanceTo(to) == 1;
        if (was && !now) {
            bool held = false;   // by another enemy
            for (int k = 0; k < (int)c.foes.size(); ++k)
                held |= k != i && !c.foes[k].isDead() && c.foes[k].pos.distanceTo(c.own[j].pos) == 1;
            v += (held ? kFreedPartly : kFreed) * c.allyThreat[j];
        } else if (!was && now && (shootsNow(c.own[j]) || !canReach(e, c.own[j].pos))) {
            // A character that fights hand to hand loses nothing to a foe that would have walked up anyway.
            v -= kFreed * c.allyThreat[j];
        }
    }
    auto engaged = [&](HexCoord at) {
        for (const auto& a : c.own) if (!a.isDead() && a.pos.distanceTo(at) == 1) return true;
        return false;
    };
    if (e.type->isRanged() && e.shotsLeft > 0) {
        // A shooter in our reach cannot shoot; one shoved clear can again.
        const bool was = engaged(from), now = engaged(to);
        if (!was && now) {
            // Moving a shooter into contact buys less when a friend could
            // already engage it before its shot.
            bool canClose = false;
            for (int j = 0; j < int(c.own.size()); ++j) {
                const auto& a = c.own[j];
                if (j == c.actorIdx || a.isDead() || shootsNow(a) || !actsBefore(c, j, i)) continue;
                if (canEngage(c, a, from)) { canClose = true; break; }
            }
            v += (canClose ? kFreedPartly : kFreed) * c.foeThreat[i];
        }
        if (was && !now) v -= kFreed * c.foeThreat[i];
    } else {
        CombatUnit moved = e;
        moved.pos = to;
        int before = 0, after = 0;
        for (const auto& a : c.own) {
            if (a.isDead()) continue;
            before += canReach(e, a.pos);
            after  += canReach(moved, a.pos);
        }
        if (before > 0 && after == 0) v += kOutOfReach * c.foeThreat[i];
        if (before == 0 && after > 0) v -= kOutOfReach * c.foeThreat[i];
    }
    return v;
}

// Can `u` walk, this turn, next to a living stack of `targets` that `wanted`
// accepts, with `walls` in the way too? (Standing next to one already counts.)
// `open` (if given): an obstacle's hex counted as cleared.
template <typename Wanted>
bool walksNextTo(const Ctx& c, const CombatUnit& u, const std::vector<CombatUnit>& targets, Wanted wanted,
                 const std::vector<HexCoord>& walls, const HexCoord* open = nullptr) {
    auto next = [&](HexCoord h) {
        for (const auto& t : targets) if (!t.isDead() && wanted(t) && t.pos.distanceTo(h) == 1) return true;
        return false;
    };
    if (next(u.pos)) return true;
    if (u.flies()) {
        for (auto h : c.eng.reachableFor(u))
            if (std::find(walls.begin(), walls.end(), h) == walls.end() && next(h)) return true;
        return false;
    }
    std::vector<int> steps(c.eng.map().cellCount(), -1);
    std::queue<HexCoord> frontier;
    steps[c.cellIndex(u.pos)] = 0;
    frontier.push(u.pos);
    while (!frontier.empty()) {
        const HexCoord h = frontier.front(); frontier.pop();
        const int d = steps[c.cellIndex(h)];
        if (d >= u.effectiveMove()) continue;
        for (int dir = 0; dir < 6; ++dir) {
            const HexCoord n = h.neighbor(dir);
            const int k = c.cellIndex(n);
            if (k < 0 || steps[k] >= 0 || (c.blocked[k] && !(open && n == *open)) || n == c.actor.pos
                || std::find(walls.begin(), walls.end(), n) != walls.end()) continue;
            if (next(n)) return true;
            steps[k] = d + 1;
            frontier.push(n);
        }
    }
    return false;
}

// Would obstacles on `cells` stand in a line of sight that is clear now?
bool cutsSight(HexCoord from, HexCoord to, const std::vector<HexCoord>& cells) {
    for (int nudge : {1, -1}) {
        const auto line = from.lineTo(to, nudge);
        bool clear = true;
        for (size_t i = 1; i + 1 < line.size() && clear; ++i)
            clear = std::find(cells.begin(), cells.end(), line[i]) == cells.end();
        if (clear) return false;
    }
    return true;
}

// Would a line of sight that an opaque obstacle on `cell` blocks now be clear without it?
bool opensSight(const Ctx& c, HexCoord from, HexCoord to, HexCoord cell) {
    if (c.eng.clearTerrainSight(from, to)) return false;
    for (int nudge : {1, -1}) {
        const auto line = from.lineTo(to, nudge);
        bool clear = true;
        for (size_t i = 1; i + 1 < line.size() && clear; ++i) {
            const auto* o = c.eng.obstacleAt(line[i]);
            clear = !(o && o->opaque) || line[i] == cell;
        }
        if (clear) return true;
    }
    return false;
}

// Obstacles on `cells`. Two things make them worth building:
//  - the enemy melee stacks they shut out of reaching our shooters and characters
//    this turn. A wall buys time, and time is worth having only to the side that
//    shoots more: to the other this part is worth nothing;
//  - (opaque ones) an enemy shooter left with nobody to shoot at: it sees none
//    of our stacks past the obstacle.
// Less what they cost us: our own melee shut out of every enemy, and (opaque
// ones) the shots they take from our shooters.
double wallValue(const Ctx& c, const AbilityEffect& effect, const std::vector<HexCoord>& cells) {
    double ours = 0, theirs = 0;
    for (int j = 0; j < (int)c.own.size(); ++j) if (shootsNow(c.own[j])) ours += c.allyThreat[j];
    for (int i = 0; i < (int)c.foes.size(); ++i) if (shootsNow(c.foes[i])) theirs += c.foeThreat[i];
    auto any = [](const CombatUnit&) { return true; };
    // The share of the living `targets` that `shooter` sees now and `cells` would hide.
    auto hidden = [&](const CombatUnit& shooter, const std::vector<CombatUnit>& targets) {
        int seen = 0, lost = 0;
        for (const auto& t : targets) {
            if (t.isDead() || !c.eng.clearTerrainSight(shooter.pos, t.pos)) continue;
            ++seen;
            lost += cutsSight(shooter.pos, t.pos, cells);
        }
        return seen > 0 ? double(lost) / seen : 0.0;
    };
    double v = 0;
    for (int i = 0; i < (int)c.foes.size(); ++i) {
        const CombatUnit& e = c.foes[i];
        if (e.isDead()) continue;
        if (shootsNow(e)) {
            // A shooter that still sees someone simply shoots that one instead.
            if (effect.opaque && c.eng.canShoot(e) && hidden(e, c.own) >= 1.0) v += kFreed * c.foeThreat[i];
        } else if (ours > theirs && walksNextTo(c, e, c.own, worthShielding, {})
                   && !walksNextTo(c, e, c.own, worthShielding, cells)) {
            // A wall that just redirects the blow to a frontliner buys
            // less time than one denying the entire attack.
            const double denied = walksNextTo(c, e, c.own, any, cells) ? kRedirectedAttack : 1.0;
            v += denied * kLaneShut * c.foeThreat[i];
        }
    }
    if (v <= 0 && !c.actor.type->hasAbility("stonewall")) return 0;
    for (int j = 0; j < (int)c.own.size(); ++j) {
        const CombatUnit& a = c.own[j];
        if (a.isDead() || j == c.actorIdx) continue;
        if (shootsNow(a)) {
            if (effect.opaque) v -= kFreed * c.allyThreat[j] * hidden(a, c.foes);
        } else if (walksNextTo(c, a, c.foes, any, {}) && !walksNextTo(c, a, c.foes, any, cells))
            v -= kLaneShut * c.allyThreat[j];
    }
    return v;
}

// The obstacle on `cell` removed: wallValue the other way round. Worth our melee
// it lets through to an enemy this turn and the shots it gives back to our
// shooters; less the enemy melee it lets through to our shooters and
// characters, and the shots it gives back to theirs. A wall buys time: the side
// that shoots more leaves it standing.
double clearValue(const Ctx& c, HexCoord cell) {
    const auto* obstacle = c.eng.obstacleAt(cell);
    if (!obstacle) return 0;
    double ours = 0, theirs = 0;
    for (int j = 0; j < (int)c.own.size(); ++j) if (shootsNow(c.own[j])) ours += c.allyThreat[j];
    for (int i = 0; i < (int)c.foes.size(); ++i) if (shootsNow(c.foes[i])) theirs += c.foeThreat[i];
    if (ours > theirs) return 0;
    auto any = [](const CombatUnit&) { return true; };
    auto shown = [&](const CombatUnit& shooter, const std::vector<CombatUnit>& targets) {
        int alive = 0, gained = 0;
        for (const auto& t : targets) {
            if (t.isDead()) continue;
            ++alive;
            gained += opensSight(c, shooter.pos, t.pos, cell);
        }
        return alive > 0 ? double(gained) / alive : 0.0;
    };
    double v = 0;
    for (int j = 0; j < (int)c.own.size(); ++j) {
        const CombatUnit& a = c.own[j];
        if (a.isDead()) continue;
        if (shootsNow(a)) {
            if (obstacle->opaque) v += kFreed * c.allyThreat[j] * shown(a, c.foes);
        } else if (!walksNextTo(c, a, c.foes, any, {}) && walksNextTo(c, a, c.foes, any, {}, &cell))
            v += kLaneShut * c.allyThreat[j];
    }
    if (v <= 0) return 0;
    for (int i = 0; i < (int)c.foes.size(); ++i) {
        const CombatUnit& e = c.foes[i];
        if (e.isDead()) continue;
        if (shootsNow(e)) {
            if (obstacle->opaque) v -= kFreed * c.foeThreat[i] * shown(e, c.own);
        } else if (!walksNextTo(c, e, c.own, worthShielding, {}) && walksNextTo(c, e, c.own, worthShielding, {}, &cell))
            v -= kLaneShut * c.foeThreat[i];
    }
    return v;
}

// A Spitter enables a longer approach or a stronger hit beside Grubs.
// Faster Hunters can act early next round before the scent expires.
double scentFollowUp(const Ctx& c, int i, double hpLeft) {
    const auto& prey = c.foes[i];
    if (hpLeft <= 0 || prey.scented()) return 0;
    double best = 0;
    for (int j = 0; j < int(c.own.size()); ++j) {
        const auto& hunter = c.own[j];
        if (hunter.isDead() || !hunter.hasEffect(AbilityEffect::Type::PredatoryRush)) continue;
        if (!actsThisRound(c, j) && (hunter.initiativeScore() < c.actor.initiativeScore() ||
            (hunter.initiativeScore() == c.actor.initiativeScore() && j > c.actorIdx))) continue;
        if (!reachesNextTo(c, hunter.pos, hunter.rushMove(), prey.pos)) continue;
        const double hit = CombatEngine::meleeRange(hunter, prey).avg;
        const double ordinary = canEngage(c, hunter, prey.pos) ? hit : 0.;
        const double rush = hit * (prey.infested ? 1 + CombatUnit::kHuntBonus / 100. : 1.);
        const double extra = std::min(hpLeft, rush) - std::min(hpLeft, ordinary);
        const double weight = actsBefore(c, j, i) ? kFollowUp : kFollowUp * 0.5;
        best = std::max(best, weight * c.foeThreat[i] * extra / prey.totalHp());
    }
    return best;
}

// One hit consumes the mark. Use the first eligible ally in the remaining
// queue and discount the setup if the target acts before that ally.
double markFollowUp(const Ctx& c, int i, const char* tag, double hpLeft) {
    const auto& target = c.foes[i];
    const auto& order = c.eng.turnOrder();
    double weight = 1.0;
    for (int k = c.eng.turnIndex() + 1; k < int(order.size()); ++k) {
        const auto& slot = order[k];
        if (slot.isPlayer != c.side) {
            if (slot.stackIndex == i) weight = kFollowUp;
            continue;
        }
        const auto& ally = c.own[slot.stackIndex];
        if (ally.isDead() || !ally.canClaimMark(tag)) continue;
        double hit = 0;
        if (c.eng.canShoot(ally)) {
            if (!c.eng.clearTerrainSight(ally.pos, target.pos)) continue;
            const bool blocked = !c.eng.hasLineOfSight(ally.pos, target.pos);
            hit = CombatEngine::shotDamage(CombatEngine::damageRange(ally, target),
                                           ally.pos.distanceTo(target.pos), blocked).avg;
        } else if (canEngage(c, ally, target.pos)) {
            hit = CombatEngine::meleeRange(ally, target).avg;
        } else continue;
        const double extra = std::clamp(hpLeft - hit, 0., hit * 0.5);
        return weight * kFollowUp * c.foeThreat[i] * extra / target.totalHp();
    }
    return 0;
}

// The actor's turn ending on `h` after a strike on foe i (preview p): the threat
// removed, less the retaliation and the marker's answer, plus the prospects
// of the hex less our exposure there (see the class comment).
double attackScore(const Ctx& c, int i, HexCoord from, const AttackPreview& p, const AbilityDef* skill = nullptr) {
    const double gain = killValue(c, i, p.damage);
    double v = gain, friendlyLoss = 0;
    const auto* ice = skill && skill->has(AbilityEffect::Type::IceBurst)
        ? skill : (p.ranged ? nullptr : c.actor.abilityWithEffect(AbilityEffect::Type::FrostSweep));
    if (ice && p.killsMin < c.foes[i].count)
        v += iceValue(c, i, *ice, c.foes[i].pos);
    for (const auto& hit : p.secondary) {
        const int j = hit.index;
        if (hit.friendly) {
            const auto& ally = c.own[j];
            friendlyLoss += casualtyValue(ally, c.allyThreat[j], hit.damage);
            if (ice && hit.damage.min < ally.totalHp()) {
                const auto chance = ally.iceChances(*ice);
                const int move = ally.strikeMove();
                const int impaired = (move > kSlowedMove ? chance.slow : 0) + (move > 0 ? chance.freeze : 0);
                friendlyLoss += c.allyThreat[j] * kSelfSlowed * overTurns(ice->iceTurns) * impaired / 100.;
            }
        } else {
            v += killValue(c, j, hit.damage);
            if (ice && hit.damage.min < c.foes[j].totalHp()) v += iceValue(c, j, *ice, c.foes[j].pos);
        }
    }
    if (p.killsMin < c.foes[i].count) {
        const auto& foe = c.foes[i];
        if (p.ranged && c.actor.hasEffect(AbilityEffect::Type::ScentOfBlood))
            v += scentFollowUp(c, i, foe.totalHp() - p.damage.avg);
        if (const auto* tag = p.ranged ? c.actor.markOnShot() : nullptr) {
            v += markFollowUp(c, i, tag, foe.totalHp() - p.damage.avg);
        }
        if (!p.ranged && c.actor.type->hasAbility("venom_strike") && !foe.hasCondition(kPoisoned))
            v += conditionValue(c, i, kPoisoned, kPoisonTurns, foe.pos);
    }
    if (p.doubleStrikePct > 0) {
        const double hpLeft = std::max(0.0, c.foes[i].totalHp() - p.damage.avg);
        v += p.doubleStrikePct / 100.0 * c.foeThreat[i] * std::min(hpLeft, p.damage.avg) / c.foes[i].totalHp();
    }
    if (p.retaliation) v -= lossValue(c, p.retaliationDamage.avg);
    // Like HoMM3 creatures, never refuse a fight outright: an engaged
    // stack that only defends deadlocks against another that does too.
    v = std::max(v, 0.15 * gain) - friendlyLoss;
    const bool wipes = p.killsMin >= c.foes[i].count;
    // A weak survivor can still pin an ally or keep a shooter engaged.
    if (wipes) {
        for (int j = 0; j < int(c.own.size()); ++j) {
            if (j == c.actorIdx || c.own[j].isDead() || c.own[j].pos.distanceTo(c.foes[i].pos) != 1) continue;
            v += kProtectAlly * c.allyThreat[j];
        }
    } else if (p.ranged && p.blocked) {
        // Prefer a clear shot between similar targets. Keep decisive shots.
        v -= kBlockedDiscount * gain;
    }
    // A volley on the way in weakens (or stops) the strike and what follows.
    const double alive = survivesVolley(c, from);
    v = v * alive + c.patience * alive * positionValue(c, from) - c.dangerWeight * exposureAt(c, from, false, wipes ? i : -1);
    v -= reactionLoss(c, from);
    v += auraValueAt(c, from) + standValue(c, from);
    if (!c.actor.statuses.empty()) v -= punishLoss(c, i, from);
    return v;
}

// What a stack's turn ending on h is worth to it (a Move candidate's terms).
double holdValue(const Ctx& c, HexCoord h) {
    return c.patience * positionValue(c, h) - c.dangerWeight * exposureAt(c, h, false) + auraValueAt(c, h) + standValue(c, h);
}

// The best free step of our stack j (up to `distance` hexes) over standing still,
// and where (its own hex if none is better).
std::pair<double, HexCoord> bestFreeStep(const CombatEngine& eng, bool side, int j, int distance) {
    Ctx f(eng, side, j);
    prepare(f);
    const double stay = holdValue(f, f.actor.pos);
    double best = 0;
    HexCoord where = f.actor.pos;
    for (const HexCoord& h : eng.slideDestinations(f.actor, distance)) {
        const double gain = holdValue(f, h) - stay;
        if (gain > best + 1e-9) { best = gain; where = h; }
    }
    return {best, where};
}

// Score the shot from its firing hex and the remaining repositioning just
// once. Reconsider the actual free step after damage has resolved.
void scoreMountedShots(const Ctx& c, std::vector<CombatAI::Candidate>& out) {
    const int budget = CombatEngine::mountedShotMove(c.actor);
    std::unordered_map<HexCoord, double> positions, gains;
    auto hold = [&](HexCoord h) {
        auto [it, fresh] = positions.emplace(h, 0.);
        if (fresh) it->second = holdValue(c, h);
        return it->second;
    };
    for (int i = 0; i < int(c.foes.size()); ++i) {
        // Keep one candidate per target, as for a stationary shooter. On
        // ties prefer staying put or the shortest approach (BFS order).
        std::optional<CombatAI::Candidate> best;
        for (auto from : c.eng.attackHexesFor(i)) {
            auto [it, fresh] = gains.emplace(from, 0.);
            if (fresh) {
                const int left = budget - int(c.eng.routeTo(from, budget).size());
                if (left > 0) {
                    const double stay = hold(from);
                    for (auto h : c.eng.reachableFor(c.actor, left, from))
                        it->second = std::max(it->second, hold(h) - stay);
                }
            }
            const auto shot = c.eng.previewAttackUnchecked(i, from);
            const double score = attackScore(c, i, from, shot) + it->second;
            if (!best || score > best->score + 1e-9)
                best = CombatAI::Candidate{CombatAI::Candidate::Kind::Attack, i, from, score};
        }
        if (best) out.push_back(*best);
    }
}

// One way to use an ability: on whom, from where, to where.
struct Use {
    int      foe = -1, friendIdx = -1;   // the stack it is aimed at
    HexCoord target;                     // the hex it is aimed at
    HexCoord casterAt;                   // where the caster stands when the effects land
    std::optional<HexCoord> dest;        // a slide's
    bool     targetFalls = false;        // an attack that likely destroys its target
};

// What the effects of `def` are worth in that use (before the roll's chance).
double effectsValue(const Ctx& c, const AbilityDef& def, const Use& use, std::vector<std::pair<int, double>>* stepGains) {
    using E = AbilityEffect::Type;
    const int level = c.actor.scLevel;
    // The engine makes one status of all the status effects of a cast: so does the scorer.
    AbilityEffect status;
    bool hasStatus = false;
    bool hasConditions = false;
    for (const AbilityEffect& e : def.effects) {
        if (level < e.minLevel) continue;
        if (e.type == E::Condition) hasConditions = true;
        if (e.type != E::Status) continue;
        if (!hasStatus) { status = e; hasStatus = true; continue; }
        status.mods.attack += e.mods.attack;  status.mods.defense   += e.mods.defense;
        status.mods.speed  += e.mods.speed;   status.mods.move      += e.mods.move;
        status.mods.damagePct += e.mods.damagePct;
        status.rounds = std::max(status.rounds, e.rounds);
        status.radius = std::max(status.radius, e.radius);
    }
    // Where the stack it is aimed at ends up, and the way it is carried: its
    // pushes, pulls and slide, one after another; a swap trades it with the caster.
    const bool aimed = (use.foe >= 0 || use.friendIdx >= 0) && !use.targetFalls;
    HexCoord landed = use.target, casterAt = use.casterAt;
    std::vector<HexCoord> way;
    for (const AbilityEffect& e : def.effects) {
        if (level < e.minLevel || !aimed) continue;
        CombatUnit carried = use.foe >= 0 ? c.foes[use.foe] : c.own[use.friendIdx];
        carried.pos = landed;
        if (e.type == E::Push || e.type == E::Pull) {
            const auto path = c.eng.shovePath(casterAt, carried, e.distance, e.type == E::Pull);
            if (!path.empty()) { landed = path.back(); way.insert(way.end(), path.begin(), path.end()); }
        } else if (e.type == E::Slide && use.dest) {
            const auto path = c.eng.slidePath(carried, *use.dest, e.distance);
            if (!path.empty()) { landed = *use.dest; way.insert(way.end(), path.begin(), path.end()); }
        } else if (e.type == E::Swap) {
            std::swap(landed, casterAt);
            way = {landed};
        }
    }
    double v = 0;
    if (landed != use.target) {
        if (!c.eng.zones().empty()) {
            const bool ally = use.friendIdx >= 0;
            const int index = ally ? use.friendIdx : use.foe;
            const double change = startHazard(c, ally, index, landed) - startHazard(c, ally, index, use.target);
            v += (ally ? -1 : 1) * change;
        }
        if (use.foe >= 0) {
            v += shoveValue(c, use.foe, landed) + landingValue(c, use.foe, landed);
            if (def.slowChance && (def.has(E::Push) || def.has(E::Pull)))
                v += iceValue(c, use.foe, def, landed);
            // Carried through our zones: they set off on it (the 4e combo).
            const auto hz = c.eng.hazardAlong(!c.side, use.target, way);
            if (hz.triggers) {
                const DamageRange hurt{hz.damage, hz.damage, double(hz.damage)};
                v += (hz.damage > 0 ? killValue(c, use.foe, hurt) : 0) + conditionValue(c, use.foe, hz.conditions, 1, landed);
            }
        } else {
            v += friendShoveValue(c, use.friendIdx, landed);
            const auto hz = c.eng.hazardAlong(c.side, use.target, way);
            if (hz.triggers) {
                const CombatUnit& a = c.own[use.friendIdx];
                v -= c.allyThreat[use.friendIdx] * std::min<double>(hz.damage, a.totalHp()) / std::max(1, a.totalHp());
            }
        }
    }
    if (casterAt != use.casterAt)   // the caster moved too (a swap)
        v += holdValue(c, casterAt) - holdValue(c, use.casterAt);
    if (hasStatus && !(use.targetFalls && !status.friends && def.target != AbilityDef::Target::None))
        v += statusValue(c, def, status, use.target, use.foe, landed, casterAt);
    if (hasConditions) {
        // The target, and every foe within the radius of it (or of the caster, aimed at no one).
        const HexCoord centre = def.target == AbilityDef::Target::None ? casterAt : landed;
        for (int i = 0; i < (int)c.foes.size(); ++i) {
            if (c.foes[i].isDead()) continue;
            const bool isTarget = i == use.foe && def.target != AbilityDef::Target::None;
            if (isTarget && use.targetFalls) continue;
            const HexCoord at = i == use.foe ? landed : c.foes[i].pos;
            // A single-target root can share a spell with an area slow.
            unsigned conditions = 0;
            int conditionRounds = 0, poisonTicks = 0;
            for (const auto& effect : def.effects) {
                if (effect.type != E::Condition || level < effect.minLevel) continue;
                if (!isTarget && (effect.radius <= 0 || at.distanceTo(centre) > effect.radius)) continue;
                conditions |= effect.condition;
                if (effect.condition & kPoisoned) poisonTicks = std::max(poisonTicks, effect.rounds);
                conditionRounds = std::max(conditionRounds, effect.rounds);
            }
            if (conditions)
                v += conditionValue(c, i, conditions, conditionRounds, at, poisonTicks);
        }
    }
    // Zones of one kind merge, as the engine merges them.
    std::vector<std::string> zonesDone;
    HexCoord stepTo = casterAt;
    for (size_t k = 0; k < def.effects.size(); ++k) {
        const AbilityEffect& e = def.effects[k];
        if (level < e.minLevel) continue;
        switch (e.type) {
        case E::PlaceObstacle: v += wallValue(c, e, c.eng.obstacleCells(e, use.target)); break;
        case E::ClearObstacle: v += clearValue(c, use.target); break;
        case E::EntryStrike:
            // Brace as the lines close. A foe already beside us need not enter,
            // and a shooter with a clear shot can stay outside our reach.
            for (int i = 0; i < (int)c.foes.size(); ++i) {
                const auto& foe = c.foes[i];
                if (foe.isDead() || c.eng.canShoot(foe)) continue;
                const int distance = casterAt.distanceTo(foe.pos);
                if (distance <= 1 || distance > foe.effectiveMove() + 1 + c.actor.effectiveMove()) continue;
                auto hit = CombatEngine::meleeRange(c.actor, foe);
                hit.min = std::max(1, hit.min * e.strikePct / 100);
                hit.max = std::max(1, hit.max * e.strikePct / 100);
                hit.avg *= e.strikePct / 100.0;
                const bool close = reachesNextTo(c, foe.pos, foe.effectiveMove(), casterAt);
                v += (close ? 1.0 : kZoneInWay) * killValue(c, i, hit);
            }
            break;
        case E::IceBolt:
            if (use.foe >= 0 && !use.targetFalls) {
                const auto& foe = c.foes[use.foe];
                const int d = foe.afterIceResistance(e.damage);
                v += killValue(c, use.foe, {d, d, double(d)});
                if (d < foe.totalHp()) v += iceValue(c, use.foe, def, landed);
            }
            break;
        case E::Scatter: {
            const auto pattern = c.eng.scatter(e, use.target);
            for (const auto& landing : pattern.landings) {
                const double chance = double(landing.weight) / pattern.faces;
                for (int i = 0; i < (int)c.foes.size(); ++i) {
                    if (c.foes[i].isDead()) continue;
                    const int d = pattern.damageAt(landing, c.foes[i].pos);
                    if (d) v += chance * killValue(c, i, {d, d, double(d)});
                }
                for (size_t j = 0; j < c.own.size(); ++j) {
                    if (c.own[j].isDead()) continue;
                    const int d = pattern.damageAt(landing, c.own[j].pos);
                    const int hp = c.own[j].totalHp();
                    v -= chance * c.allyThreat[j] * (double(std::min(d, hp)) / hp + (d >= hp ? kWipeBonus : 0));
                }
            }
            break;
        }
        case E::Mark:
            if (e.aroundCaster) {
                for (int i = 0; i < (int)c.foes.size(); ++i)
                    if (!c.foes[i].isDead() && c.foes[i].pos.distanceTo(casterAt) <= e.radius)
                        v += markValue(c, i, c.foes[i].pos, casterAt, e.rounds);
            } else if (use.foe >= 0 && !use.targetFalls)
                v += markValue(c, use.foe, landed, casterAt, e.rounds);
            break;
        case E::Zone: {
            if (e.grows) break;
            AbilityEffect z = e;
            for (size_t m = k + 1; m < def.effects.size(); ++m) {
                const AbilityEffect& g = def.effects[m];
                if (g.type != E::Zone || !g.grows || g.zone != e.zone || level < g.minLevel) continue;
                z.damage += g.damage;
                z.rounds = std::max(z.rounds, g.rounds);
                if (g.length > 0 && z.length > 0) z.length = std::max(z.length, g.length);
                z.radius = std::max(z.radius, g.radius);
                z.condition |= g.condition;
            }
            const bool onCaster = def.target == AbilityDef::Target::Self || def.target == AbilityDef::Target::None;
            v += zoneValue(c, z, c.eng.zoneCells(z, onCaster ? casterAt : use.target));
            break;
        }
        case E::StepIn: {
            // Into the hex its target stood on, if that is free then (pushed away or destroyed).
            const bool freed = use.targetFalls || landed != use.target;
            if (freed && casterAt.distanceTo(use.target) == 1) {
                v += holdValue(c, use.target) - holdValue(c, casterAt);
                stepTo = use.target;
            }
            break;
        }
        case E::FreeStep:
            if (stepGains)
                for (const auto& [j, gain] : *stepGains)
                    if (c.own[j].pos.distanceTo(stepTo) <= e.radius) v += kFollowUp * gain;
            break;
        default: break;
        }
    }
    return v;
}

// Compare the best two-strike route with ordinary actions. Keeping only one
// prevents a large number of similar paths from biasing the softmax draw.
void scoreDoubleCharge(const Ctx& c, const AbilityDef& def, std::vector<CombatAI::Candidate>& out) {
    std::optional<CombatAI::Candidate> best;
    for (const auto& plan : c.eng.doubleCharges(def.id)) {
        const auto first = c.eng.previewAttackUnchecked(plan.first, plan.from);
        const auto second = c.eng.previewAttackUnchecked(plan.second, plan.finish);
        if (!first.valid || !second.valid) continue;
        const double counter = first.retaliation ? first.retaliationDamage.avg : 0.;
        const int survivors = afterDamage(c.actor, counter).count;
        if (survivors <= 0) continue;
        // Count the ending position once, and reduce the expected second
        // hit by the number of Riders lost on the first counterattack.
        double score = attackScore(c, plan.second, plan.finish, second);
        score -= killValue(c, plan.second, second.damage) * (1. - double(survivors) / c.actor.count);
        score += killValue(c, plan.first, first.damage) * survivesVolley(c, plan.from) - lossValue(c, counter);
        if (!best || score > best->score)
            best = CombatAI::Candidate{CombatAI::Candidate::Kind::Ability, plan.first, c.foes[plan.first].pos,
                                       score, def.id, false, plan.from, plan.finish, true, plan.second};
    }
    if (best) out.push_back(*best);
}

// Every use of the actor's active abilities worth more than nothing.
void scoreAbilities(const Ctx& c, std::vector<CombatAI::Candidate>& out) {
    using T = AbilityDef::Target;
    using E = AbilityEffect::Type;
    const double stay = c.patience * positionValue(c, c.actor.pos) - c.dangerWeight * exposureAt(c, c.actor.pos, false)
                        + auraValueAt(c, c.actor.pos) + standValue(c, c.actor.pos);
    double reserve = -1;   // an encounter power's opportunity cost, computed when one is seen
    for (const AbilityDef* def : c.actor.abilities) {
        if (def->kind != AbilityDef::Kind::Active) continue;
        if (def->doubleCharge()) {
            scoreDoubleCharge(c, *def, out);
            continue;
        }
        const double chance = def->rollDie > 0 ? double(def->rollDie - def->rollSuccess + 1) / def->rollDie : 1.0;
        const auto targets = c.eng.abilityTargets(def->id);
        if (targets.empty()) continue;
        if (def->encounter && reserve < 0) reserve = encounterReserve(c);
        // Preserve the threshold for marginal casts. Once a cast is worth
        // twice the reserve, compare its full payoff with ordinary attacks.
        auto spendValue = [&](double value) {
            // A poisoned shot still deals normal damage. Saving it for a later
            // turn risks losing the shot to engagement or the Riders moving on.
            if (!def->encounter || (def->shotInterval && std::any_of(def->effects.begin(), def->effects.end(),
                    [](const AbilityEffect& e) { return e.type == E::Condition && e.condition == kPoisoned; })))
                return value;
            return value - std::clamp(2 * reserve - value, 0.0, reserve);
        };
        // Friends a free step would move: what each would make of it.
        std::vector<std::pair<int, double>> stepGains;
        for (const AbilityEffect& e : def->effects) {
            if (e.type != E::FreeStep || c.actor.scLevel < e.minLevel) continue;
            for (int j = 0; j < (int)c.own.size(); ++j) {
                if (j == c.actorIdx || c.own[j].isDead()) continue;
                const int distance = std::min(e.distance, c.own[j].effectiveMove());
                if (distance <= 0 || c.own[j].pos.distanceTo(c.actor.pos) > e.radius + c.actor.effectiveMove()) continue;
                const double gain = bestFreeStep(c.eng, c.side, j, distance).first;
                if (gain > 0) stepGains.push_back({j, gain});
            }
        }
        auto push = [&](HexCoord target, int foe, HexCoord from, std::optional<HexCoord> dest, double score) {
            CombatAI::Candidate cand;
            cand.kind = CombatAI::Candidate::Kind::Ability;
            cand.hex = target;
            cand.target = foe;
            cand.ability = def->id;
            cand.from = from;
            if (dest) { cand.dest = *dest; cand.hasDest = true; }
            cand.free = !def->endsTurn;
            cand.score = score;
            out.push_back(std::move(cand));
        };
        for (const HexCoord& target : targets) {
            int foe = -1, friendIdx = -1;
            if (def->target == T::Enemy)
                for (int i = 0; i < (int)c.foes.size(); ++i)
                    if (!c.foes[i].isDead() && c.foes[i].pos == target) foe = i;
            if (def->target == T::Friend)
                for (int j = 0; j < (int)c.own.size(); ++j)
                    if (j != c.actorIdx && !c.own[j].isDead() && c.own[j].pos == target) friendIdx = j;
            if (def->attack != AbilityDef::Attack::None) {
                // The blow as an attack candidate scores it, plus what its riders add.
                if (foe < 0) continue;
                const auto mode = def->attack == AbilityDef::Attack::Shot ? CombatEngine::StrikeMode::Shot
                                                                          : CombatEngine::StrikeMode::Melee;
                for (const HexCoord& from : c.eng.abilityStrikeHexes(def->id, target)) {
                    const AttackPreview p = c.eng.previewAttackUnchecked(foe, from, mode, def);
                    if (!p.valid) continue;
                    if (p.chargePct && p.secondary.empty()
                        && c.eng.previewAttackUnchecked(foe, from).killsMin >= c.foes[foe].count)
                        continue;   // keep the charge if an ordinary blow already guarantees the kill
                    Use use;
                    use.foe = foe;
                    use.target = target;
                    use.casterAt = from;
                    use.targetFalls = p.killsMin >= c.foes[foe].count;
                    const double rider = spendValue(chance * effectsValue(c, *def, use, &stepGains));
                    // Impact damage is already in the attack preview. A completely
                    // blocked push can be valuable even with no displacement.
                    if (def->encounter && rider <= 1e-9 && !p.collisionPct) continue;
                    push(target, foe, from, std::nullopt, attackScore(c, foe, from, p, def) + rider);
                }
                continue;
            }
            Use use;
            use.foe = foe;
            use.friendIdx = friendIdx;
            use.target = target;
            use.casterAt = c.actor.pos;
            std::vector<std::optional<HexCoord>> dests{std::nullopt};
            if (c.eng.abilityDestinations(def->id, target).size()) {
                dests.clear();
                for (const HexCoord& d : c.eng.abilityDestinations(def->id, target)) dests.push_back(d);
            }
            for (const auto& dest : dests) {
                use.dest = dest;
                const double v = spendValue(chance * effectsValue(c, *def, use, &stepGains));
                if (v <= 1e-9) continue;
                push(target, foe, c.actor.pos, dest, !def->endsTurn ? v : v + stay);
            }
        }
    }
}
} // namespace

// ── Public ────────────────────────────────────────────────────────────────────

std::vector<CombatAI::Candidate> CombatAI::scoreActions(const CombatEngine& engine) {
    std::vector<Candidate> out;
    if (engine.isOver()) return out;
    Ctx c(engine);
    prepare(c);
    const HexCoord here = c.actor.pos;
    const double w = c.dangerWeight;

    // Attacks: a shot or strike from where we stand, or (melee) a walk to any
    // standing hex next to the target followed by a strike — one candidate
    // per (standing hex, target) pair.
    // Parting shot: after a shot, the best step of up to two hexes (as a free step).
    double parting = 0;
    if (c.shooter && c.actor.type->hasAbility("parting_shot"))
        parting = bestFreeStep(engine, c.side, c.actorIdx, std::min(CombatEngine::kPartingStep, c.actor.effectiveMove())).first;
    if (c.shooter && c.actor.type->hasAbility("mounted_archery")) {
        scoreMountedShots(c, out);
    } else for (int i = 0; i < (int)c.foes.size(); ++i) {
        if (!engine.canAttack(i)) continue;
        std::vector<HexCoord> spots = c.shooter ? std::vector<HexCoord>{here}
                                                : engine.attackHexesFor(i);
        for (const HexCoord& from : spots) {
            const AttackPreview p = engine.previewAttackUnchecked(i, from);
            if (!p.valid) continue;
            out.push_back({Candidate::Kind::Attack, i, from, attackScore(c, i, from, p) + (p.ranged ? parting : 0.0)});
        }
    }
    if (engine.hasPendingFrenzy()) {
        // Passing gives neither defence nor healing. Compare the real cost of
        // the approach and counterattack with simply staying on the kill hex.
        out.push_back({Candidate::Kind::Defend, -1, here, holdValue(c, here)});
        return out;
    }
    const bool canStrike = !out.empty();

    // Moves.  A shooter with a clear shot never walks away from it.
    bool anyShot = false;
    for (const auto& k : out)
        anyShot |= c.shooter && c.foes[k.target].pos.distanceTo(here) > 1;
    if (!anyShot) {
        for (const HexCoord& h : engine.reachableTiles()) {
            // Walking costs a little (less than one hex of approach), so
            // equal-value shuffling loses to holding but advancing does not.
            double v = c.patience * survivesVolley(c, h) * positionValue(c, h) - w * exposureAt(c, h, false)
                       - 0.3 * kApproach * c.ownThreat - reactionLoss(c, h) + auraValueAt(c, h) + standValue(c, h);
            out.push_back({Candidate::Kind::Move, -1, h, v});
        }
    }

    // Hold position: same prospects as staying, a little less damage taken.
    // Defending while a strike is available is only a tie-breaker loser.
    const double stay = c.patience * positionValue(c, here);
    const double exposed = exposureAt(c, here, false);
    const double shielded = exposureAt(c, here, true);
    const double defend = canStrike ? stay - w * exposed - kCrowdPenalty * c.ownThreat
                                    : stay - w * shielded + kDefendShield * std::max(0.0, exposed - shielded);
    const auto pillars = engine.stonewallCells();
    const double cover = pillars.empty() ? 0. : wallValue(c, AbilityEffect{}, pillars);
    out.push_back({Candidate::Kind::Defend, -1, here, defend + auraValueAt(c, here) + standValue(c, here) + cover});
    scoreAbilities(c, out);
    return out;
}

CombatAI::Candidate CombatAI::chooseAction(CombatEngine& engine) {
    std::vector<Candidate> all = scoreActions(engine);
    // An ability that leaves the turn open is not a way to spend it (takeTurn uses those first).
    all.erase(std::remove_if(all.begin(), all.end(), [](const Candidate& a) { return a.free; }), all.end());
    if (all.empty()) return {};
    double best = all[0].score;
    for (const auto& a : all) best = std::max(best, a.score);
    double scale = std::abs(best);
    for (const auto& a : all) scale = std::max(scale, std::abs(a.score) * 0.25);
    scale = std::max(scale, 1e-6);

    // Softmax over the near-best pool: varied play, never a blunder.
    std::vector<const Candidate*> pool;
    std::vector<double> weights;
    for (const auto& a : all) {
        if (a.score < best - kPoolFraction * scale) continue;
        pool.push_back(&a);
        weights.push_back(std::exp((a.score - best) / (kTemperature * scale)));
    }
    std::discrete_distribution<int> pick(weights.begin(), weights.end());
    return *pool[pick(engine.aiRng())];
}

namespace {

// The cheapest way from the active stack to a hex next to a living foe: an
// open hex costs a step, an obstacle also the turns it takes to break it; one
// that cannot be broken is a wall, and stacks are ignored (they move). The
// way runs from the first step to the goal; nothing if every foe is walled off.
std::optional<std::vector<HexCoord>> cheapestWay(const CombatEngine& engine) {
    const CombatUnit& actor = engine.activeUnit();
    const auto& foes = actor.isPlayer ? engine.enemyArmy().stacks : engine.playerArmy().stacks;
    const CombatMap& map = engine.map();
    std::unordered_set<HexCoord> goals;   // hexes next to a living foe
    for (const auto& f : foes)
        if (!f.isDead())
            for (int dir = 0; dir < 6; ++dir)
                if (map.inBounds(f.pos.neighbor(dir))) goals.insert(f.pos.neighbor(dir));
    if (goals.empty()) return std::nullopt;
    const double perTurn = std::max(1.0, CombatEngine::obstacleDamage(actor, true).avg);
    auto cost = [&](HexCoord h) {
        const auto* o = engine.obstacleAt(h);
        if (!o) return 1;
        if (o->maxHp <= 0) return -1;
        return 1 + static_cast<int>(std::ceil(o->hp / perTurn));
    };
    std::unordered_map<HexCoord, int> dist{{actor.pos, 0}};
    std::unordered_map<HexCoord, HexCoord> previous;
    using Entry = std::pair<int, HexCoord>;
    auto later = [](const Entry& a, const Entry& b) {
        if (a.first != b.first) return a.first > b.first;
        return a.second.q != b.second.q ? a.second.q > b.second.q : a.second.r > b.second.r;
    };
    std::priority_queue<Entry, std::vector<Entry>, decltype(later)> frontier(later);
    frontier.push({0, actor.pos});
    std::optional<HexCoord> reached;
    while (!frontier.empty()) {
        const auto [d, h] = frontier.top();
        frontier.pop();
        if (d > dist[h]) continue;
        if (goals.count(h)) { reached = h; break; }
        for (int dir = 0; dir < 6; ++dir) {
            const HexCoord n = h.neighbor(dir);
            const int step = map.inBounds(n) ? cost(n) : -1;
            if (step < 0) continue;
            auto it = dist.find(n);
            if (it != dist.end() && it->second <= d + step) continue;
            dist[n] = d + step;
            previous[n] = h;
            frontier.push({d + step, n});
        }
    }
    if (!reached) return std::nullopt;
    std::vector<HexCoord> way;
    for (HexCoord h = *reached; h != actor.pos; h = previous.at(h)) way.push_back(h);
    std::reverse(way.begin(), way.end());
    return way;
}

// Break the obstacle on `wall`, or walk toward it over open ground (hold if
// nothing is closer).
void breakThrough(CombatEngine& engine, HexCoord wall) {
    if (engine.doAttackObstacle(wall)) return;
    const CombatMap& map = engine.map();
    std::unordered_map<HexCoord, int> toWall;
    std::queue<HexCoord> frontier;
    frontier.push(wall);
    toWall[wall] = 0;
    while (!frontier.empty()) {
        const HexCoord h = frontier.front(); frontier.pop();
        for (int dir = 0; dir < 6; ++dir) {
            const HexCoord n = h.neighbor(dir);
            if (!map.inBounds(n) || engine.obstacleAt(n) || toWall.count(n)) continue;
            toWall[n] = toWall[h] + 1;
            frontier.push(n);
        }
    }
    const HexCoord here = engine.activeUnit().pos;
    HexCoord best = here;
    int bestDist = toWall.count(here) ? toWall[here] : kFar;
    for (const HexCoord& h : engine.reachableTiles())
        if (toWall.count(h) && toWall[h] < bestDist) { bestDist = toWall[h]; best = h; }
    if (best != here) engine.doMove(best);
    else engine.doDefend();
}

// A reckless stack's turn (UnitType::isReckless): strike the nearest enemy it
// can reach this turn; otherwise follow the cheapest way to the nearest enemy,
// breaking the first obstacle on it (through, not round, when that is cheaper),
// or walking as far along it as it can.
void charge(CombatEngine& engine) {
    const CombatUnit& actor = engine.activeUnit();
    const HexCoord here = actor.pos;
    const auto& foes = actor.isPlayer ? engine.enemyArmy().stacks : engine.playerArmy().stacks;
    int target = -1;
    for (int i = 0; i < static_cast<int>(foes.size()); ++i)
        if (engine.canAttack(i) && (target < 0 || foes[i].pos.distanceTo(here) < foes[target].pos.distanceTo(here)))
            target = i;
    if (target >= 0) {
        if (!engine.doAttackFrom(engine.bestAttackHex(target), target)) engine.doAttack(target);
        return;
    }
    const auto way = cheapestWay(engine);
    if (!way) { engine.doDefend(); return; }
    for (const HexCoord& h : *way)
        if (engine.obstacleAt(h)) { breakThrough(engine, h); return; }
    const auto reach = engine.reachableTiles();
    for (auto it = way->rbegin(); it != way->rend(); ++it)
        if (std::find(reach.begin(), reach.end(), *it) != reach.end()) { engine.doMove(*it); return; }
    // The way is held by stacks: get as close to its end as the field allows.
    const HexCoord goal = way->empty() ? here : way->back();
    HexCoord best = here;
    for (const HexCoord& h : reach)
        if (h.distanceTo(goal) < best.distanceTo(goal)) best = h;
    if (best != here) engine.doMove(best);
    else engine.doDefend();
}

} // namespace

std::optional<HexCoord> CombatAI::breachTarget(const CombatEngine& engine) {
    if (engine.isOver()) return std::nullopt;
    const CombatUnit& actor = engine.activeUnit();
    if (actor.flies()) return std::nullopt;
    const auto& foes = actor.isPlayer ? engine.enemyArmy().stacks : engine.playerArmy().stacks;
    for (int i = 0; i < (int)foes.size(); ++i)
        if (engine.canAttack(i)) return std::nullopt;
    const CombatMap& map = engine.map();
    std::unordered_set<HexCoord> goals;   // hexes next to a living foe
    for (const auto& f : foes)
        if (!f.isDead())
            for (int dir = 0; dir < 6; ++dir)
                if (map.inBounds(f.pos.neighbor(dir))) goals.insert(f.pos.neighbor(dir));
    if (goals.empty()) return std::nullopt;
    // Can it get there around the obstacles? Then it walks (the scorer's job).
    std::unordered_set<HexCoord> open{actor.pos};
    std::queue<HexCoord> walk;
    walk.push(actor.pos);
    while (!walk.empty()) {
        const HexCoord h = walk.front(); walk.pop();
        if (goals.count(h)) return std::nullopt;
        for (int dir = 0; dir < 6; ++dir) {
            const HexCoord n = h.neighbor(dir);
            if (!map.inBounds(n) || engine.obstacleAt(n) || open.count(n)) continue;
            open.insert(n);
            walk.push(n);
        }
    }
    // The obstacle nearest the actor on the cheapest way to a goal.
    const auto way = cheapestWay(engine);
    if (!way) return std::nullopt;
    for (const HexCoord& h : *way)
        if (engine.obstacleAt(h)) return h;
    return std::nullopt;
}

void CombatAI::stepFriends(CombatEngine& engine) {
    // Each friend takes its best step (or none), in the order they were offered.
    for (int n = 0; n < 16 && engine.hasPendingSteps(); ++n) {
        const auto step = engine.pendingSteps().front();
        const auto [gain, where] = bestFreeStep(engine, engine.freeStepSide(), step.stackIndex, step.distance);
        const HexCoord here = (engine.freeStepSide() ? engine.playerArmy() : engine.enemyArmy()).stacks[step.stackIndex].pos;
        if (gain <= 0 || where == here || !engine.doFreeStep(step.stackIndex, where)) {
            engine.endFreeSteps();   // the rest stand: give the steps up
            return;
        }
    }
    engine.endFreeSteps();
}

bool CombatAI::useCandidate(CombatEngine& engine, const Candidate& c) {
    const std::optional<HexCoord> dest = c.hasDest ? std::optional<HexCoord>(c.dest) : std::nullopt;
    if (!engine.useAbilityFrom(c.ability, c.from, c.hex, dest, c.secondTarget)) return false;
    if (engine.hasPendingSteps()) stepFriends(engine);
    return true;
}

void CombatAI::takeTurn(CombatEngine& engine) {
    if (!engine.hasPendingFrenzy()) playTurn(engine);
    if (engine.hasPendingFrenzy()) {
        const auto choice = chooseAction(engine);
        if (choice.kind != Candidate::Kind::Attack || !engine.doAttackFrom(choice.hex, choice.target))
            engine.endFrenzy();
    }
    // A parting shot's step (or an ability's free steps) left waiting: take them now.
    if (!engine.isOver() && engine.hasPendingSteps()) stepFriends(engine);
}

void CombatAI::playTurn(CombatEngine& engine) {
    if (engine.isOver()) return;
    if (engine.hasPendingSteps()) { stepFriends(engine); return; }   // an ability's free steps wait
    if (engine.doMadTurn()) return;   // a mad stack goes for whatever is nearest
    // A reckless stack charges, whoever commands its side.
    if (engine.activeUnit().type->isReckless()) { charge(engine); return; }
    // Abilities that leave the turn open come first, best first, each once
    // (a use puts it on cooldown for the turn, so this cannot go round).
    const int serial = engine.lastTurn().serial;
    for (int n = 0; n < 8; ++n) {
        const std::vector<Candidate> all = scoreActions(engine);
        const Candidate* best = nullptr;
        for (const auto& a : all)
            if (a.free && (!best || a.score > best->score)) best = &a;
        if (!best || !useCandidate(engine, *best)) break;
        if (engine.isOver() || engine.lastTurn().serial != serial) return;   // it ended the turn after all
    }
    // Walled off from every enemy: break through instead of idling (a stack
    // that can simply remove the obstacle does that).
    if (const auto wall = breachTarget(engine)) {
        for (const AbilityDef* def : engine.activeUnit().abilities)
            if (def->has(AbilityEffect::Type::ClearObstacle) && engine.useAbility(def->id, *wall)) return;
        breakThrough(engine, *wall);
        return;
    }
    const Candidate choice = chooseAction(engine);
    // Break defensive loops after four quiet rounds. Keep attacks and useful casts.
    if (engine.stalled() && (choice.kind == Candidate::Kind::Move || choice.kind == Candidate::Kind::Defend)) {
        charge(engine);
        return;
    }
    switch (choice.kind) {
    case Candidate::Kind::Attack:
        if (!engine.doAttackFrom(choice.hex, choice.target)) engine.doAttack(choice.target);
        return;
    case Candidate::Kind::Move:   engine.doMove(choice.hex);      return;
    case Candidate::Kind::Defend: engine.doDefend();              return;
    case Candidate::Kind::Ability:
        if (!useCandidate(engine, choice)) engine.doDefend();
        return;
    }
}
