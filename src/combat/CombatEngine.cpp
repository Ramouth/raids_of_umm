#include "CombatEngine.h"
#include <numeric>
#include <algorithm>
#include <iostream>
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <climits>

CombatEngine::CombatEngine(CombatArmy player, CombatArmy enemy, int initiativeDie,
                           std::optional<uint32_t> seed, const CombatLayout& layout,
                           const AbilityBook* abilities, std::optional<TurnSlot> vacant)
    : m_layoutId(layout.id)
    , m_playerZone(layout.playerZone)
    , m_enemyZone(layout.enemyZone)
    , m_fieldworkZone(layout.fieldworkZone)
    , m_firstMove(layout.firstMove)
    , m_player(std::move(player))
    , m_enemy(std::move(enemy))
    , m_map(layout.width, layout.height)
    , m_rng(std::random_device{}())
    , m_aiRng(std::random_device{}())
{
    if (seed) setSeed(*seed);
    // Initiative has its own random stream so rolls never shift damage or AI dice.
    std::mt19937 initiativeRng(seed ? (*seed ^ 0x85EBCA6Bu) : std::random_device{}());
    if (initiativeDie > 0) {
        std::uniform_int_distribution<int> roll(1, initiativeDie);
        for (auto* army : {&m_player, &m_enemy})
            for (auto& unit : army->stacks)
                if (!unit.isDead()) unit.initiativeRoll = roll(initiativeRng);
        // Rolled after the stacks' dice, so a seed's rolls are what they always were.
        m_tieCoin = std::uniform_int_distribution<int>(0, 1)(initiativeRng) == 1;
    }
    for (const auto& o : layout.obstacles)
        if (m_map.inBounds(o.cell) && !obstacleAt(o.cell))
            m_obstacles.push_back({o.cell, o.kind, o.opaque, o.hp, o.hp, false});
    placeArmies();
    if (vacant) {
        auto& side = vacant->isPlayer ? m_player : m_enemy;
        auto& unit = side.stacks.at(vacant->stackIndex);
        unit.count = unit.hpLeft = 0;
    }
    for (auto* army : {&m_player, &m_enemy})
        for (int i = 0; i < static_cast<int>(army->stacks.size()); ++i) army->stacks[i].battleIndex = i;
    bindAbilities(abilities ? *abilities : AbilityBook::builtin());
    for (const auto& unit : m_player.stacks) m_stats.player.push_back({unit.count});
    for (const auto& unit : m_enemy.stacks)  m_stats.enemy.push_back({unit.count});
    refreshAuras();
    buildQueue();
    std::cout << "[CombatEngine] Round 1 start — "
              << m_queue.size() << " stacks in initiative order\n";
    // Catch degenerate cases (empty army passed in) before any action is taken.
    checkWinCondition();
    // Award per-turn XP to the first active unit (if SC).
    if (!isOver() && !m_queue.empty()) {
        TurnSlot& first = m_queue[m_turn];
        CombatUnit& firstUnit = first.isPlayer ? m_player.stacks[first.stackIndex]
                                               : m_enemy.stacks[first.stackIndex];
        awardScXp(firstUnit, first, firstUnit.perTurnXp);
        rollMadness(first);
    }
}

void CombatEngine::setSeed(uint32_t seed) {
    m_rng.seed(seed);
    m_aiRng.seed(seed ^ 0x9E3779B9u);
}

const CombatEngine::Obstacle* CombatEngine::obstacleAt(HexCoord cell) const {
    for (const auto& o : m_obstacles) if (o.cell == cell) return &o;
    return nullptr;
}

std::vector<CombatEngine::Obstacle> CombatEngine::fieldworks() const {
    std::vector<Obstacle> out;
    for (const auto& o : m_obstacles) if (o.fieldwork) out.push_back(o);
    return out;
}

std::unordered_set<HexCoord> CombatEngine::blockedHexes(const CombatUnit* except) const {
    std::unordered_set<HexCoord> out;
    for (const auto& o : m_obstacles) out.insert(o.cell);
    for (const auto* army : {&m_player, &m_enemy})
        for (const auto& s : army->stacks)
            if (!s.isDead() && &s != except) out.insert(s.pos);
    return out;
}

bool CombatEngine::placeFieldwork(HexCoord cell, bool opaque) {
    return placeFieldwork(cell, ObstacleKind{opaque ? "barricade" : "stakes", 0, opaque});
}

bool CombatEngine::placeFieldwork(HexCoord cell, const ObstacleKind& kind) {
    if (!m_map.inBounds(cell) || obstacleAt(cell)
        || std::find(m_fieldworkZone.begin(), m_fieldworkZone.end(), cell) == m_fieldworkZone.end()) return false;
    for (const auto* army : {&m_player, &m_enemy})
        for (const auto& unit : army->stacks)
            if (!unit.isDead() && unit.pos == cell) return false;
    m_obstacles.push_back({cell, kind.id, kind.opaque, kind.hp, kind.hp, true});
    // Leave every open hex connected, so a fortification cannot make a battle unwinnable.
    const auto all = m_map.allHexes();
    std::unordered_set<HexCoord> reached;
    std::queue<HexCoord> frontier;
    for (const auto& h : all) if (!obstacleAt(h)) { frontier.push(h); reached.insert(h); break; }
    while (!frontier.empty()) {
        const auto at = frontier.front(); frontier.pop();
        for (int d = 0; d < 6; ++d) {
            const auto next = at.neighbor(d);
            if (!m_map.inBounds(next) || obstacleAt(next) || reached.count(next)) continue;
            reached.insert(next); frontier.push(next);
        }
    }
    if (reached.size() + m_obstacles.size() != all.size()) {
        m_obstacles.pop_back(); return false;
    }
    return true;
}

bool CombatEngine::removeFieldwork(HexCoord cell) {
    auto it = std::find_if(m_obstacles.begin(), m_obstacles.end(),
                           [&](const Obstacle& o) { return o.cell == cell && o.fieldwork; });
    if (it == m_obstacles.end()) return false;
    m_obstacles.erase(it);
    return true;
}

bool CombatEngine::clearTerrainSight(HexCoord from, HexCoord to) const {
    for (int nudge : {1, -1}) {
        const auto line = from.lineTo(to, nudge);
        bool clear = true;
        for (size_t i = 1; i + 1 < line.size() && clear; ++i) {
            const Obstacle* o = obstacleAt(line[i]);
            clear = !(o && o->opaque);
        }
        if (clear) return true;
    }
    return false;
}

// ── Obstacle attacks ──────────────────────────────────────────────────────────

std::vector<HexCoord> CombatEngine::obstacleAttackHexes(HexCoord cell) const {
    std::vector<HexCoord> out;
    if (isOver() || hasPendingFrenzy()) return out;
    const Obstacle* o = obstacleAt(cell);
    if (!o || o->maxHp <= 0) return out;
    const CombatUnit& actor = activeUnit();
    if (actor.pos.distanceTo(cell) == 1) out.push_back(actor.pos);
    if (canShoot(actor)) return out;   // shooters with ammo shoot, they do not walk and strike
    if (actor.strikeMove() == 0) return out;   // dazed: walks or strikes, not both
    for (const HexCoord& h : reachableTiles())
        if (h.distanceTo(cell) == 1) out.push_back(h);
    return out;
}

bool CombatEngine::canAttackObstacle(HexCoord cell) const {
    if (isOver() || hasPendingChoice() || hasPendingSteps() || hasPendingFrenzy()) return false;
    const Obstacle* o = obstacleAt(cell);
    if (!o || o->maxHp <= 0) return false;
    const CombatUnit& actor = activeUnit();
    if (canShoot(actor)) return clearTerrainSight(actor.pos, cell);
    return !obstacleAttackHexes(cell).empty();
}

bool CombatEngine::canAttackObstacleFrom(HexCoord from, HexCoord cell) const {
    if (!canAttackObstacle(cell)) return false;
    const CombatUnit& actor = activeUnit();
    if (from == actor.pos && canShoot(actor)) return true;
    for (const HexCoord& h : obstacleAttackHexes(cell)) if (h == from) return true;
    return false;
}

std::vector<HexCoord> CombatEngine::attackableObstacles() const {
    std::vector<HexCoord> out;
    for (const auto& o : m_obstacles) if (canAttackObstacle(o.cell)) out.push_back(o.cell);
    return out;
}

bool CombatEngine::doAttackObstacle(HexCoord cell) {
    if (!canAttackObstacle(cell)) return false;
    const CombatUnit& actor = activeUnit();
    if (canShoot(actor)) return doAttackObstacleFrom(actor.pos, cell);
    // The shortest walk to a hex next to it.
    HexCoord best = actor.pos;
    size_t bestLen = SIZE_MAX;
    for (const HexCoord& h : obstacleAttackHexes(cell)) {
        const size_t len = h == actor.pos ? 0 : walkTo(actor, h).size();
        if (len < bestLen) { bestLen = len; best = h; }
    }
    return doAttackObstacleFrom(best, cell);
}

bool CombatEngine::doAttackObstacleFrom(HexCoord from, HexCoord cell) {
    if (!canAttackObstacleFrom(from, cell)) return false;
    if (from != activeUnit().pos && !arrive(from, {})) { advance(); return true; }   // cut down on the way
    resolveObstacleAttack(cell);
    return true;
}

bool CombatEngine::doAttackObstacleAlong(const std::vector<HexCoord>& route, HexCoord cell) {
    if (route.empty()) return doAttackObstacleFrom(activeUnit().pos, cell);
    if (!isLegalRoute(route) || !canAttackObstacleFrom(route.back(), cell)) return false;
    if (arrive(route.back(), route)) resolveObstacleAttack(cell);
    else advance();
    return true;
}

// static
// Full strength through four hexes. Combine cover and range before rounding.
int CombatEngine::shotPercent(int distance) {
    return std::max(75, 100 - 3 * std::max(0, distance - 4));
}

int CombatEngine::shotDamage(int raw, int distance, bool blocked) {
    return std::max(1, int(1LL * raw * shotPercent(distance) / (blocked ? 200 : 100)));
}

DamageRange CombatEngine::shotDamage(DamageRange raw, int distance, bool blocked) {
    const int low = shotDamage(raw.min, distance, blocked);
    const int high = shotDamage(raw.max, distance, blocked);
    return {low, high, std::clamp(raw.avg * shotPercent(distance) / (blocked ? 200 : 100), double(low), double(high))};
}

DamageRange CombatEngine::obstacleDamage(const CombatUnit& attacker, bool melee) {
    DamageRange out;
    if (attacker.isDead()) return out;
    const double curse = attacker.damageFactor();
    const double half = melee && meleePenalty(attacker) ? 0.5 : 1.0;
    const int n = attacker.count, bonus = attacker.damageBonus;
    out.min = std::max(1, static_cast<int>(n * (attacker.type->minDamage + bonus) * curse * half));
    out.max = std::max(1, static_cast<int>(n * (attacker.type->maxDamage + bonus) * curse * half));
    out.avg = std::max(1.0, n * (0.5 * (attacker.type->minDamage + attacker.type->maxDamage) + bonus) * curse * half);
    return out;
}

void CombatEngine::resolveObstacleAttack(HexCoord cell) {
    TurnSlot& slot = m_queue[m_turn];
    CombatUnit& attacker = slot.isPlayer ? m_player.stacks[slot.stackIndex] : m_enemy.stacks[slot.stackIndex];
    auto it = std::find_if(m_obstacles.begin(), m_obstacles.end(), [&](const Obstacle& o) { return o.cell == cell; });
    if (it == m_obstacles.end() || attacker.isDead()) { advance(); return; }
    const bool ranged = canShoot(attacker) && attacker.pos.distanceTo(cell) > 1;
    if (ranged) --attacker.shotsLeft;
    CombatEvent ev;
    ev.type       = CombatEvent::Type::ObstacleAttacked;
    ev.isPlayer   = slot.isPlayer;
    ev.stackIndex = slot.stackIndex;
    ev.from       = attacker.pos;
    ev.to         = cell;
    ev.ranged     = ranged;
    m_events.push_back(ev);
    // The creatures' own damage roll: an obstacle has no defence and no bodies to kill.
    std::uniform_int_distribution<int> roll(attacker.type->minDamage, attacker.type->maxDamage);
    int base = 0;
    for (int i = 0; i < attacker.count; ++i) base += roll(m_rng) + attacker.damageBonus;
    int damage = static_cast<int>(base * attacker.damageFactor());
    if (ranged) damage = shotDamage(damage, attacker.pos.distanceTo(cell));
    else if (meleePenalty(attacker)) damage /= 2;
    damage = std::max(1, damage);
    it->hp = std::max(0, it->hp - damage);
    CombatEvent hit;
    hit.type       = CombatEvent::Type::ObstacleDamaged;
    hit.isPlayer   = slot.isPlayer;
    hit.stackIndex = slot.stackIndex;
    hit.to         = cell;
    hit.damage     = damage;
    hit.remaining  = it->hp;
    m_events.push_back(hit);
    std::cout << "[CombatEngine] " << attacker.type->name << (ranged ? " shoots" : " strikes") << " the "
              << it->kind << " for " << damage << " (" << it->hp << " hp left)\n";
    if (it->hp == 0) {
        m_thisTurn.broken.push_back(*it);
        m_obstacles.erase(it);
    }
    advance();
}

// ── Deployment ────────────────────────────────────────────────────────────────

bool CombatEngine::canPlaceUnit(bool isPlayer, int stackIdx, HexCoord cell) const {
    if (isOver() || battleStarted()) return false;
    const auto& own = isPlayer ? m_player.stacks : m_enemy.stacks;
    const auto& zone = isPlayer ? m_playerZone : m_enemyZone;
    if (stackIdx < 0 || stackIdx >= static_cast<int>(own.size()) || own[stackIdx].isDead())
        return false;
    if (std::find(zone.begin(), zone.end(), cell) == zone.end() || obstacleAt(cell)) return false;
    for (const auto& s : isPlayer ? m_enemy.stacks : m_player.stacks) if (!s.isDead() && s.pos == cell) return false;
    return true;
}

bool CombatEngine::placeUnit(bool isPlayer, int stackIdx, HexCoord cell) {
    if (!canPlaceUnit(isPlayer, stackIdx, cell)) return false;
    auto& own = isPlayer ? m_player.stacks : m_enemy.stacks;
    CombatUnit& unit = own[stackIdx];
    for (auto& other : own)
        if (&other != &unit && !other.isDead() && other.pos == cell) other.pos = unit.pos;   // swap places
    unit.pos = cell;
    refreshAuras();
    return true;
}

// ── Queries ───────────────────────────────────────────────────────────────────

const CombatUnit& CombatEngine::activeUnit() const {
    const TurnSlot& slot = m_queue[m_turn];
    return slot.isPlayer ? m_player.stacks[slot.stackIndex]
                         : m_enemy.stacks[slot.stackIndex];
}

std::vector<HexCoord> CombatEngine::reachableTiles() const {
    if (isOver() || hasPendingFrenzy()) return {};
    return reachableFor(activeUnit());
}

bool CombatEngine::stopsWalk(const CombatUnit& unit, HexCoord at) const {
    // A unit already on rough ground may step off. Forced displacement ignores footing.
    if (at == unit.pos) return false;
    for (const auto& zone : m_zones)
        if (zone.stopsWalk && zone.affects(unit.isPlayer) && zone.has(at)) return true;
    return false;
}

std::vector<HexCoord> CombatEngine::walkTo(const CombatUnit& unit, HexCoord to) const {
    const std::unordered_set<HexCoord> occupied = blockedHexes(&unit);
    std::queue<HexCoord> frontier;
    std::unordered_map<HexCoord, HexCoord> previous{{unit.pos, unit.pos}};
    frontier.push(unit.pos);
    while (!frontier.empty() && !previous.count(to)) {
        const HexCoord at = frontier.front();
        frontier.pop();
        if (stopsWalk(unit, at)) continue;
        for (int dir = 0; dir < 6; ++dir) {
            const HexCoord nb = at.neighbor(dir);
            if (!m_map.inBounds(nb) || occupied.count(nb) || previous.count(nb)) continue;
            previous[nb] = at;
            frontier.push(nb);
        }
    }
    std::vector<HexCoord> path;
    if (!previous.count(to)) return path;
    for (HexCoord c = to; c != unit.pos; c = previous.at(c)) path.push_back(c);
    std::reverse(path.begin(), path.end());
    return path;
}

std::vector<HexCoord> CombatEngine::reachableFor(const CombatUnit& unit, int distance,
                                                std::optional<HexCoord> origin) const {
    if (distance < 0) distance = unit.effectiveMove();
    const auto start = origin.value_or(unit.pos);
    if (unit.flies()) {
        std::vector<HexCoord> landings;
        const auto blocked = blockedHexes(&unit);
        for (auto h : m_map.allHexes())
            if (h != start && start.distanceTo(h) <= distance && !blocked.count(h)) landings.push_back(h);
        return landings;
    }

    // Build a set of all occupied hexes (any living stack, friend or foe).
    // A unit cannot move through or onto an occupied hex.
    std::unordered_set<HexCoord> occupied = blockedHexes();
    occupied.erase(unit.pos);

    // BFS flood-fill up to moveRange steps from the unit's current position.
    // State: (hex, steps_used).  We never step onto an occupied hex.
    struct Node { HexCoord hex; int steps; };
    std::queue<Node> frontier;
    std::unordered_set<HexCoord> visited;

    frontier.push({ start, 0 });
    visited.insert(start);

    std::vector<HexCoord> result;

    while (!frontier.empty()) {
        auto [hex, steps] = frontier.front();
        frontier.pop();

        if (steps >= distance || stopsWalk(unit, hex)) continue;

        for (int dir = 0; dir < 6; ++dir) {
            HexCoord nb = hex.neighbor(dir);
            if (!m_map.inBounds(nb)) continue;
            if (visited.count(nb)) continue;
            visited.insert(nb);

            if (occupied.count(nb)) continue;  // blocked — cannot enter or pass through

            result.push_back(nb);
            frontier.push({ nb, steps + 1 });
        }
    }
    return result;
}

std::vector<HexCoord> CombatEngine::attackableTiles() const {
    if (isOver()) return {};
    const CombatUnit& unit = activeUnit();
    const auto& enemies = unit.isPlayer ? m_enemy.stacks : m_player.stacks;
    std::vector<HexCoord> result;
    for (int i = 0; i < static_cast<int>(enemies.size()); ++i)
        if (canAttack(i)) result.push_back(enemies[i].pos);
    return result;
}

bool CombatEngine::isEngaged(const CombatUnit& u) const {
    const auto& foes = u.isPlayer ? m_enemy.stacks : m_player.stacks;
    for (const auto& f : foes)
        if (!f.isDead() && f.pos.distanceTo(u.pos) == 1) return true;
    return false;
}

bool CombatEngine::canShoot(const CombatUnit& u) const {
    return u.type->isRanged() && u.shotsLeft > 0 && !isEngaged(u);
}

bool CombatEngine::stormReach(HexCoord from, HexCoord to) const {
    if (from.distanceTo(to) != 2) return false;
    for (int nudge : {1, -1}) {
        const auto mid = from.lineTo(to, nudge)[1];
        const auto* o = obstacleAt(mid);
        if (m_map.inBounds(mid) && (!o || !o->opaque || o->kind == "palisade")) return true;
    }
    return false;
}

std::vector<HexCoord> CombatEngine::attackHexesFor(int targetIndex) const {
    if (hasPendingFrenzy()) return strikeHexesFor(targetIndex);
    std::vector<HexCoord> out;
    if (isOver()) return out;
    const CombatUnit& actor = activeUnit();
    const auto& enemies = actor.isPlayer ? m_enemy.stacks : m_player.stacks;
    if (targetIndex < 0 || targetIndex >= static_cast<int>(enemies.size())) return out;
    const CombatUnit& target = enemies[targetIndex];
    if (target.isDead()) return out;
    if (actor.pos.distanceTo(target.pos) == 1) out.push_back(actor.pos);
    if (actor.type->hasAbility("storm_bolt")) {
        if (!isEngaged(actor) && stormReach(actor.pos, target.pos)) out.push_back(actor.pos);
        return out;
    }
    if (canShoot(actor)) {
        if (!actor.type->hasAbility("mounted_archery")) return out;
        if (clearTerrainSight(actor.pos, target.pos)) out.push_back(actor.pos);
        for (auto h : reachableFor(actor, mountedShotMove(actor))) {
            const bool engaged = std::any_of(enemies.begin(), enemies.end(), [&](const CombatUnit& foe) {
                return !foe.isDead() && foe.pos.distanceTo(h) == 1;
            });
            if (!engaged && clearTerrainSight(h, target.pos)) out.push_back(h);
        }
        return out;
    }
    if (actor.strikeMove() == 0) return out;   // dazed: walks or strikes, not both
    for (const HexCoord& h : reachableFor(actor, actor.strikeMoveAgainst(target)))
        if (h.distanceTo(target.pos) == 1) out.push_back(h);
    return out;
}

std::vector<HexCoord> CombatEngine::strikeHexesFor(int targetIndex) const {
    std::vector<HexCoord> out;
    if (isOver()) return out;
    const CombatUnit& actor = activeUnit();
    const auto& enemies = actor.isPlayer ? m_enemy.stacks : m_player.stacks;
    if (targetIndex < 0 || targetIndex >= static_cast<int>(enemies.size()) || enemies[targetIndex].isDead()) return out;
    const HexCoord at = enemies[targetIndex].pos;
    if (actor.pos.distanceTo(at) == 1) out.push_back(actor.pos);
    if (actor.strikeMove() == 0) return out;
    for (const HexCoord& h : m_frenzy ? reachableFor(actor, frenzyMove()) : reachableTiles())
        if (h.distanceTo(at) == 1) out.push_back(h);
    return out;
}

bool CombatEngine::canAttackFrom(HexCoord from, int targetIndex) const {
    if (isOver() || hasPendingSteps()) return false;
    const CombatUnit& actor = activeUnit();
    const auto& enemies = actor.isPlayer ? m_enemy.stacks : m_player.stacks;
    if (targetIndex < 0 || targetIndex >= static_cast<int>(enemies.size())) return false;
    if (enemies[targetIndex].isDead()) return false;
    if (from == actor.pos && canShoot(actor)) return clearTerrainSight(from, enemies[targetIndex].pos);
    for (const HexCoord& h : attackHexesFor(targetIndex))
        if (h == from) return true;
    return false;
}

HexCoord CombatEngine::bestAttackHex(int targetIndex) const {
    const CombatUnit& actor = activeUnit();
    if (canShoot(actor)) {
        if (!actor.type->hasAbility("mounted_archery")) return actor.pos;
        const auto spots = attackHexesFor(targetIndex);
        return spots.empty() ? actor.pos : spots.front();
    }
    const auto hexes = attackHexesFor(targetIndex);
    if (hexes.empty()) return actor.pos;
    return chooseStrikeHex(hexes, targetIndex);
}

HexCoord CombatEngine::chooseStrikeHex(const std::vector<HexCoord>& hexes, int targetIndex) const {
    const CombatUnit& actor = activeUnit();
    if (hexes.front() == actor.pos) return actor.pos;   // already adjacent: stay
    const auto& enemies = actor.isPlayer ? m_enemy.stacks : m_player.stacks;
    std::vector<CombatUnit> friends = actor.isPlayer ? m_player.stacks : m_enemy.stacks;
    const int self = currentTurn().stackIndex;
    // Walking distance from the actor over free hexes (BFS, same rules as reachableTiles).
    const std::unordered_set<HexCoord> occupied = blockedHexes();
    std::unordered_map<HexCoord, int> dist{{actor.pos, 0}};
    std::queue<HexCoord> frontier;
    frontier.push(actor.pos);
    while (!frontier.empty()) {
        HexCoord h = frontier.front(); frontier.pop();
        if (stopsWalk(actor, h)) continue;
        for (int dir = 0; dir < 6; ++dir) {
            HexCoord n = h.neighbor(dir);
            if (!m_map.inBounds(n) || occupied.count(n) || dist.count(n)) continue;
            dist[n] = dist[h] + 1;
            frontier.push(n);
        }
    }
    HexCoord best = hexes.front();
    int bestKey = INT_MAX;
    for (const HexCoord& h : hexes) {
        friends[self].pos = h;
        const bool pin = isFlanked(enemies[targetIndex], friends);
        const int key = (pin ? 0 : 1000) + (dist.count(h) ? dist[h] : 999);
        if (key < bestKey) { bestKey = key; best = h; }
    }
    return best;
}

// ── Movement ──────────────────────────────────────────────────────────────────

bool CombatEngine::canMoveTo(HexCoord dest) const {
    if (isOver()) return false;
    const auto reachable = reachableTiles();
    for (const auto& h : reachable)
        if (h == dest) return true;
    return false;
}

void CombatEngine::doMove(HexCoord dest) {
    if (hasPendingSteps() || hasPendingFrenzy()) return;
    // A longer attack path never licenses a stand-alone rush.
    if ((activeUnit().flies() || activeUnit().infested ||
         activeUnit().hasEffect(AbilityEffect::Type::PredatoryRush)) && !canMoveTo(dest)) return;
    TurnSlot& slot = m_queue[m_turn];
    CombatUnit& actor = slot.isPlayer ? m_player.stacks[slot.stackIndex]
                                      : m_enemy.stacks[slot.stackIndex];
    std::cout << "[CombatEngine] " << actor.type->name
              << " moves " << actor.pos.q << "," << actor.pos.r
              << " → " << dest.q << "," << dest.r << "\n";

    arrive(dest, {});
    advance();
}

bool CombatEngine::isLegalRoute(const std::vector<HexCoord>& route) const {
    if (isOver()) return false;
    return routeFits(route, m_frenzy ? frenzyMove() : activeUnit().effectiveMove());
}

bool CombatEngine::routeFits(const std::vector<HexCoord>& route, int distance) const {
    if (route.empty() || hasPendingSteps()) return false;
    const CombatUnit& actor = activeUnit();
    if (actor.flies()) return route.size() == 1 && canMoveTo(route.back());
    if (static_cast<int>(route.size()) > distance) return false;
    if (obstacleAt(route.back())) return false;
    const auto occupied = blockedHexes(&actor);
    std::unordered_set<HexCoord> seen{actor.pos};
    HexCoord last = actor.pos;
    for (const HexCoord& h : route) {
        if (stopsWalk(actor, last) || last.distanceTo(h) != 1 || !m_map.inBounds(h) || occupied.count(h) || seen.count(h))
            return false;
        seen.insert(h);
        last = h;
    }
    return true;
}

bool CombatEngine::doMoveAlong(const std::vector<HexCoord>& route) {
    if (hasPendingFrenzy() || !isLegalRoute(route)) return false;
    arrive(route.back(), route);
    advance();
    return true;
}

bool CombatEngine::doAttackAlong(const std::vector<HexCoord>& route, int targetIndex) {
    if (route.empty()) {
        if (!canAttackFrom(activeUnit().pos, targetIndex)) return false;
        resolveAttack(targetIndex);
        return true;
    }
    if (!canAttackFrom(route.back(), targetIndex)) return false;
    const auto& enemies = activeUnit().isPlayer ? m_enemy.stacks : m_player.stacks;
    if (!routeFits(route, m_frenzy ? frenzyMove() : activeUnit().strikeMoveAgainst(enemies[targetIndex]))) return false;
    if (activeUnit().type->hasAbility("mounted_archery") && canShoot(activeUnit())
        && int(route.size()) > mountedShotMove(activeUnit())) return false;
    m_strikeOrigin = activeUnit().pos;
    if (arrive(route.back(), route)) resolveAttack(targetIndex);
    else { m_strikeOrigin.reset(); advance(); }   // shot down on the way in
    return true;
}

bool CombatEngine::doAttackAt(HexCoord targetHex) {
    if (isOver()) return false;

    const CombatUnit& actor = activeUnit();
    auto& enemies = actor.isPlayer ? m_enemy.stacks : m_player.stacks;

    for (int i = 0; i < static_cast<int>(enemies.size()); ++i) {
        if (!enemies[i].isDead() && enemies[i].pos == targetHex) {
            if (hasPendingFrenzy() && !canAttack(i)) return false;
            doAttack(i);
            return true;
        }
    }
    return false;
}

// ── Actions ───────────────────────────────────────────────────────────────────

void CombatEngine::doAttack(int targetIndex) {
    if (isOver() || hasPendingSteps()) return;
    if (canAttack(targetIndex)) {
        doAttackFrom(bestAttackHex(targetIndex), targetIndex);
        return;
    }
    if (!hasPendingFrenzy()) resolveAttack(targetIndex);   // unreachable: legacy strike in place
}

bool CombatEngine::doAttackFrom(HexCoord from, int targetIndex) {
    if (!canAttackFrom(from, targetIndex)) return false;
    if (from != activeUnit().pos && activeUnit().type->hasAbility("mounted_archery") && canShoot(activeUnit())) {
        const auto path = routeTo(from, mountedShotMove(activeUnit()));
        return !path.empty() && doAttackAlong(path, targetIndex);
    }
    m_strikeOrigin = activeUnit().pos;
    if (from != activeUnit().pos && !arrive(from, {})) {
        m_strikeOrigin.reset();
        advance();                         // shot down on the way in
        return true;
    }
    resolveAttack(targetIndex);
    return true;
}

void CombatEngine::resolveAttack(int targetIndex) {
    if (isOver()) return;
    resolveAttackOn(!currentTurn().isPlayer, targetIndex);
}

void CombatEngine::resolveAttackOn(bool targetIsPlayer, int targetIndex) {
    if (isOver()) return;
    if (!strikeOnce(targetIsPlayer, targetIndex, StrikeMode::Normal)) return;
    strikeReturn();
    if (!m_freeSteps.empty()) return;   // a parting shot's step first; it ends the turn
    const auto& actor = activeUnit();
    if (!m_frenzy && !actor.isDead() && actor.isPlayer != targetIsPlayer && !actor.type->isRanged()
        && (targetIsPlayer ? m_player : m_enemy).stacks[targetIndex].isDead() && beginFrenzy()) return;
    advance();
}

int CombatEngine::frenzyMove() const {
    return std::min(activeUnit().strikeMove(), m_frenzy->effects.front().distance);
}

int CombatEngine::frenzyDamage(int damage) const {
    return std::max(1, damage * m_frenzy->effects.front().strikePct / 100);
}

bool CombatEngine::beginFrenzy() {
    m_frenzy = activeUnit().abilityWithEffect(AbilityEffect::Type::BloodFrenzy);
    if (!m_frenzy) return false;
    const auto slot = currentTurn();
    auto& hunter = (slot.isPlayer ? m_player : m_enemy).stacks[slot.stackIndex];
    const auto& foes = (slot.isPlayer ? m_enemy : m_player).stacks;
    CombatEvent ev;
    ev.type = CombatEvent::Type::BloodFrenzy;
    ev.isPlayer = slot.isPlayer;
    ev.stackIndex = slot.stackIndex;
    ev.abilityId = m_frenzy->id;
    // Recompute after the kill. The vacated hex can open a path to another enemy.
    for (int i = 0; i < int(foes.size()); ++i) {
        if (!canAttack(i)) continue;
        ev.how = "pursue";
        m_events.push_back(ev);
        return true;
    }
    ev.how = "feed";
    const int amount = hunter.maxHp() * m_frenzy->effects.front().healPct / 100;
    ev.healed = std::min(amount, hunter.maxHp() - hunter.hpLeft);
    hunter.hpLeft += ev.healed;
    m_events.push_back(ev);
    m_frenzy = nullptr;
    return false;
}

void CombatEngine::endFrenzy() {
    if (m_frenzy) advance();
}

int CombatEngine::chargeBonus(const AbilityDef* skill, int walked, bool pinned) const {
    if (!skill || !skill->has(AbilityEffect::Type::Charge)) return 0;
    for (const auto& effect : skill->effects)
        if (pinned && effect.type == AbilityEffect::Type::Charge && effect.fullOnPin) return 50;
    return 10 * std::min(walked, 5);
}

// Preview and execution use the same line from the chosen striking hex.
// Legacy charges already include a 25% impact when their push is blocked.
int CombatEngine::collisionBonus(const AbilityDef* skill, HexCoord from, const CombatUnit& target) const {
    if (!skill) return 0;
    for (const auto& effect : skill->effects) {
        if (effect.type != AbilityEffect::Type::Push || effect.minLevel > activeUnit().scLevel) continue;
        const int pct = effect.collisionPct ? effect.collisionPct : skill->has(AbilityEffect::Type::Charge) ? 25 : 0;
        if (pct && int(shovePath(from, target, effect.distance, false).size()) < effect.distance) return pct;
    }
    return 0;
}

// A sweep touches both flanks, lightning jumps once and Ice Charge reaches
// the whole ring. The impact hex remains the centre even on a killing blow.
std::vector<AttackPreview::Secondary> CombatEngine::secondaryHits(const CombatUnit& attacker, int primary,
                                                                  const AbilityDef& skill) const {
    std::vector<AttackPreview::Secondary> hits;
    const auto& foes = attacker.isPlayer ? m_enemy.stacks : m_player.stacks;
    const bool chain = skill.has(AbilityEffect::Type::Chain);
    const bool burst = skill.has(AbilityEffect::Type::IceBurst);
    const auto centre = foes[primary].pos;
    double best = -1;
    auto collect = [&](const std::vector<CombatUnit>& army, bool friendly) {
        for (int i = 0; i < int(army.size()); ++i) {
            const auto& victim = army[i];
            if (friendly && i == attacker.battleIndex) continue;
            if (victim.isDead() || victim.pos.distanceTo(centre) != 1) continue;
            if (!chain && !burst && victim.pos.distanceTo(attacker.pos) != 1) continue;
            const auto full = damageRange(attacker, victim, false, !chain && skill.attack != AbilityDef::Attack::Shot);
            DamageRange half{std::max(1, full.min / 2), std::max(1, full.max / 2), std::max(1., full.avg / 2)};
            if (chain) {
                const double harm = std::min(half.avg, double(victim.totalHp()));
                if (harm <= best) continue;
                best = harm;
                hits.clear();
            }
            hits.push_back({i, half, friendly});
        }
    };
    collect(foes, false);
    if (burst) collect(attacker.isPlayer ? m_player.stacks : m_enemy.stacks, true);
    return hits;
}

void CombatEngine::rollIce(bool side, int index, const AbilityDef& skill, std::vector<const CombatUnit*>& cleared) {
    const auto& victim = (side ? m_player : m_enemy).stacks[index];
    if (!skill.slowChance || victim.isDead()) return;
    const auto chance = victim.iceChances(skill);
    if (!chance.slow && !chance.freeze) return;
    const int roll = std::uniform_int_distribution<int>(1, 100)(m_rng);
    if (roll <= chance.slow + chance.freeze)
        landCondition(side, index, skill.id, roll <= chance.freeze ? kFrozen : kSlowed, skill.iceTurns, cleared);
}

void CombatEngine::resolveSweep(const CombatUnit& attacker, int primary, const AbilityDef& skill, bool retaliation) {
    const bool chain = skill.has(AbilityEffect::Type::Chain);
    std::vector<const CombatUnit*> cleared;
    if (!chain) rollIce(!attacker.isPlayer, primary, skill, cleared);
    for (const auto& hit : secondaryHits(attacker, primary, skill)) {
        const bool side = hit.friendly ? attacker.isPlayer : !attacker.isPlayer;
        const auto& victim = (side ? m_player : m_enemy).stacks[hit.index];
        CombatEvent ev;
        ev.type = CombatEvent::Type::UnitAttacked;
        ev.isPlayer = attacker.isPlayer;
        ev.stackIndex = attacker.battleIndex;
        ev.isRetaliation = retaliation;
        ev.targetIsPlayer = side;
        ev.targetIndex = hit.index;
        ev.abilityId = chain ? "lightning_jump" : skill.id;
        m_events.push_back(ev);
        const bool melee = !chain && skill.attack != AbilityDef::Attack::Shot;
        const int half = std::max(1, calcDamage(attacker, victim, m_rng, melee) / 2);
        hitStack(side, hit.index, half, false, &attacker);
        if (!chain) rollIce(side, hit.index, skill, cleared);
    }
}

bool CombatEngine::strikeOnce(bool targetIsPlayer, int targetIndex, StrikeMode mode, bool followUp, const AbilityDef* skill) {
    TurnSlot& slot = m_queue[m_turn];
    CombatUnit& attacker = slot.isPlayer ? m_player.stacks[slot.stackIndex]
                                         : m_enemy.stacks[slot.stackIndex];
    auto& enemyStacks = targetIsPlayer ? m_player.stacks : m_enemy.stacks;
    const bool friendlyFire = targetIsPlayer == slot.isPlayer;   // a mad stack turns on its own

    // Bounds and liveness guard — silently ignore invalid or dead targets.
    if (targetIndex < 0 || targetIndex >= static_cast<int>(enemyStacks.size())) return false;
    CombatUnit& target = enemyStacks[targetIndex];
    if (target.isDead() || &target == &attacker) return false;

    // Determine if ranged: unit has shots, has ammo, and target is not adjacent
    // (an attack ability says so itself: its own shot needs no ammunition).
    const bool bolt = mode == StrikeMode::Normal && attacker.type->hasAbility("storm_bolt")
                      && stormReach(attacker.pos, target.pos);
    bool isRanged = bolt || mode == StrikeMode::Shot
                    || (mode == StrikeMode::Normal && canShoot(attacker) && attacker.pos.distanceTo(target.pos) > 1);
    if (isRanged && !bolt && mode != StrikeMode::Shot) {
        --attacker.shotsLeft;
    }

    // Line of sight: a shot through another stack loses half its force.
    const bool blocked = isRanged && !bolt && !hasLineOfSight(attacker.pos, target.pos);

    // Flanking / Pinned: target has attackers on two opposite hex sides.
    // Pinned units take 150% damage and lose their retaliation.
    const auto& friendlyStacks = slot.isPlayer ? m_player.stacks : m_enemy.stacks;
    bool pinned = !isRanged && !friendlyFire && isFlanked(target, friendlyStacks);
    if (pinned) {
        target.hasRetaliated = true;  // suppress retaliation before it fires
        std::cout << "[CombatEngine] " << target.type->name << " is PINNED — no retaliation, +50% damage\n";
    }

    const bool rush = !friendlyFire && !isRanged && attacker.canRush(target);
    const int combo = friendlyFire ? 0 : comboPct(attacker, isRanged, target.conditions(), target.mark() != nullptr)
                                         + (rush && target.infested ? CombatUnit::kHuntBonus : 0);
    if (rush)
        target.statuses.erase(std::remove_if(target.statuses.begin(), target.statuses.end(),
            [](const auto& s) { return s.scentSource >= 0; }), target.statuses.end());
    const int impact = collisionBonus(skill, attacker.pos, target);
    const int charge = chargeBonus(skill, m_walked, pinned) + impact;
    const bool marked = !friendlyFire && target.ancestralMark(&attacker);
    if (marked)
        target.statuses.erase(std::remove_if(target.statuses.begin(), target.statuses.end(),
            [](const auto& s) { return CombatUnit::isAncestralMark(s.id); }), target.statuses.end());
    // ── Attack event ─────────────────────────────────────────────────────────
    {
        CombatEvent ev;
        ev.type           = CombatEvent::Type::UnitAttacked;
        ev.isPlayer       = slot.isPlayer;
        ev.stackIndex     = slot.stackIndex;
        ev.targetIsPlayer = targetIsPlayer;
        ev.targetIndex    = targetIndex;
        ev.wasFlanked     = pinned;
        ev.comboPct       = combo;
        ev.isDoubleStrike = followUp;
        if (m_frenzy) ev.abilityId = m_frenzy->id;
        if (skill) ev.abilityId = skill->id;
        if (bolt) ev.abilityId = "storm_bolt";
        if (rush) ev.abilityId = "predatory_rush";
        ev.ancestralMark  = marked;
        ev.chargePct      = charge;
        ev.collision      = impact > 0;
        ev.collisionPct   = impact;
        ev.ranged         = isRanged;
        ev.blockedShot    = blocked;
        m_events.push_back(ev);
    }

    int damage = calcDamage(attacker, target, m_rng, !isRanged);
    damage = comboDamage(damage, 50 * (int(pinned) + int(marked)) + charge);
    if (attacker.type->hasAbility("lone_wolf") && fightsAlone(friendlyStacks, slot.stackIndex, attacker.pos))
        damage = loneWolfDamage(damage);
    damage = comboDamage(damage, combo);
    if (!isRanged && !followUp && attacker.type->hasAbility("charge")) damage = damage * (100 + chargePct(m_walked)) / 100;
    if (!isRanged && meleePenalty(attacker)) damage = std::max(1, damage / 2);   // shooter hand to hand
    if (isRanged) damage = shotDamage(damage, attacker.pos.distanceTo(target.pos), blocked);
    if (m_frenzy) damage = frenzyDamage(damage);

    // Build attack-type annotation for the log.
    static const char* kAttackTypeNames[] = { "physical", "piercing", "magical" };
    const bool knife = !isRanged && attacker.type->hasAbility("witch_knife");
    const char* atName = knife ? "physical knife" : kAttackTypeNames[static_cast<int>(attacker.type->attackType)];
    int rawDef    = target.effectiveDefense();
    int reducedDef = knife ? rawDef : static_cast<int>(rawDef * (1.0f - attacker.type->defBypassRatio));

    const bool targetKilled = hitStack(targetIsPlayer, targetIndex, damage, !isRanged, &attacker);
    if (!friendlyFire) {
        std::vector<const CombatUnit*> cleared;
        if (const auto* tag = !targetKilled && isRanged ? attacker.markOnShot() : nullptr) {
            AbilityDef mark;
            mark.id = tag;
            AbilityEffect duration;
            duration.rounds = 2;
            landStatus(targetIsPlayer, targetIndex, mark, duration, cleared);
        }
        if (!targetKilled && isRanged && damage > 0) {
            if (const auto* scent = attacker.abilityWithEffect(AbilityEffect::Type::ScentOfBlood)) {
                AbilityEffect duration;
                duration.rounds = 1;
                landStatus(targetIsPlayer, targetIndex, *scent, duration, cleared);
            }
        }
        if (!targetKilled && !isRanged && attacker.type->hasAbility("venom_strike"))
            landCondition(targetIsPlayer, targetIndex, "venom_strike", kPoisoned, kPoisonTurns, cleared);
        if (skill && (skill->has(AbilityEffect::Type::Chain) || skill->has(AbilityEffect::Type::IceBurst)))
            resolveSweep(attacker, targetIndex, *skill, false);
        else if (!isRanged) {
            if (const auto* sweep = attacker.abilityWithEffect(AbilityEffect::Type::FrostSweep))
                resolveSweep(attacker, targetIndex, *sweep, false);
        }
    }

    std::cout << "[CombatEngine] " << attacker.type->name
              << " attacks " << target.type->name
              << " for " << damage << " damage"
              << " [" << atName << " | effDef " << rawDef << "→" << reducedDef << "]"
              << " (" << target.count << " survivors)\n";

    if (targetKilled && !friendlyFire) {
        awardScXp(attacker, slot, attacker.killXp);   // kill XP if the attacker is an SC
        gainRenown(attacker);
    }
    // A blow that was meant for someone else: the marker answers it.
    if (!attacker.statuses.empty()) punishMark(slot, targetIsPlayer, targetIndex);

    // ── Melee retaliation ────────────────────────────────────────────────────
    if (!isRanged && !target.isDead() && !attacker.isDead() && !target.hasRetaliated
        && !attacker.type->hasAbility("no_retaliation")) {

        {
            CombatEvent ev;
            ev.type           = CombatEvent::Type::UnitAttacked;
            ev.isPlayer       = targetIsPlayer;   // retaliator
            ev.stackIndex     = targetIndex;
            ev.targetIsPlayer = slot.isPlayer;
            ev.targetIndex    = slot.stackIndex;
            ev.isRetaliation  = true;
            m_events.push_back(ev);
        }

        int retDamage = calcDamage(target, attacker, m_rng, true);
        if (meleePenalty(target)) retDamage = std::max(1, retDamage / 2);        // a shooter strikes back weakly
        target.hasRetaliated = true;
        if (hitStack(slot.isPlayer, slot.stackIndex, retDamage, true, &target) && !friendlyFire) gainRenown(target);
        if (!friendlyFire) {
            if (const auto* sweep = target.abilityWithEffect(AbilityEffect::Type::FrostSweep))
                resolveSweep(target, slot.stackIndex, *sweep, true);
        }

        std::cout << "[CombatEngine] " << target.type->name
                  << " retaliates for " << retDamage << " damage"
                  << " (" << attacker.type->name << ": " << attacker.count << " left)\n";
    }

    // Mounted Archery spends only the unused part of the shooting move.
    const bool mounted = isRanged && attacker.type->hasAbility("mounted_archery");
    if (isRanged && !attacker.isDead() && (mounted || attacker.type->hasAbility("parting_shot"))
        && !(slot.isPlayer ? m_enemy : m_player).allDead()) {
        int distance = mounted ? mountedShotMove(attacker) - m_walked : std::min(kPartingStep, attacker.effectiveMove());
        if (mounted && m_walked > 0)
            for (const auto& z : m_zones)
                if (z.stopsWalk && z.affects(attacker.isPlayer) && z.has(attacker.pos)) distance = 0;
        if (distance > 0) {
            m_freeSteps.push_back({slot.stackIndex, distance});
            m_freeStepSide = slot.isPlayer;
            m_freeStepsEndTurn = true;
        }
    }
    // A bonus "until its next strike" is used up.
    if (!attacker.statuses.empty())
        attacker.statuses.erase(std::remove_if(attacker.statuses.begin(), attacker.statuses.end(),
                                               [](const CombatUnit::Status& st) { return st.untilStrike; }),
                                attacker.statuses.end());
    if (!m_frenzy && !followUp && !isRanged && !friendlyFire && !attacker.isDead() && !target.isDead()
        && attacker.auraDoubleStrikePct > 0
        && std::uniform_int_distribution<int>(1, 100)(m_rng) <= attacker.auraDoubleStrikePct) {
        strikeOnce(targetIsPlayer, targetIndex, StrikeMode::Melee, true);
    }
    return true;
}

void CombatEngine::strikeReturn() {
    TurnSlot& slot = m_queue[m_turn];
    CombatUnit& attacker = slot.isPlayer ? m_player.stacks[slot.stackIndex]
                                         : m_enemy.stacks[slot.stackIndex];
    // Hit and run: back to where the walk began.
    if (m_strikeOrigin && !attacker.isDead() && attacker.type->hasAbility("strike_and_return")
        && *m_strikeOrigin != attacker.pos) {
        bool free = true;
        for (const auto* army : {&m_player, &m_enemy})
            for (const auto& s : army->stacks) free = free && (s.isDead() || s.pos != *m_strikeOrigin);
        if (free) {
            CombatEvent back;
            back.type       = CombatEvent::Type::UnitMoved;
            back.isPlayer   = slot.isPlayer;
            back.stackIndex = slot.stackIndex;
            back.from       = attacker.pos;
            back.to         = *m_strikeOrigin;
            back.path       = walkTo(attacker, *m_strikeOrigin);
            m_events.push_back(back);
            attacker.pos = *m_strikeOrigin;
            refreshAuras();
        }
    }
    m_strikeOrigin.reset();
}

void CombatEngine::punishMark(const TurnSlot& slot, bool targetIsPlayer, int targetIndex) {
    CombatUnit& attacker = (slot.isPlayer ? m_player : m_enemy).stacks[slot.stackIndex];
    const CombatUnit::Status* mark = attacker.mark();
    if (!mark || attacker.isDead()) return;
    if (targetIsPlayer == mark->markerIsPlayer && targetIndex == mark->markerIndex) return;   // it struck its marker
    auto& markers = mark->markerIsPlayer ? m_player.stacks : m_enemy.stacks;
    if (mark->markerIndex >= static_cast<int>(markers.size())) return;
    const int markerIndex = mark->markerIndex;
    const bool markerSide = mark->markerIsPlayer;
    CombatUnit& marker = markers[markerIndex];
    if (marker.isDead() || marker.hasPunished || &marker == &attacker) return;
    // Next to it, a strike; else a shot, if the marker can shoot it.
    const bool melee = marker.pos.distanceTo(attacker.pos) == 1;
    if (!melee && !(canShoot(marker) && clearTerrainSight(marker.pos, attacker.pos))) return;
    marker.hasPunished = true;
    const bool blocked = !melee && !hasLineOfSight(marker.pos, attacker.pos);
    if (!melee) --marker.shotsLeft;
    CombatEvent ev;
    ev.type           = CombatEvent::Type::UnitAttacked;
    ev.isPlayer       = markerSide;
    ev.stackIndex     = markerIndex;
    ev.targetIsPlayer = slot.isPlayer;
    ev.targetIndex    = slot.stackIndex;
    ev.isPunish       = true;
    ev.ranged         = !melee;
    ev.blockedShot    = blocked;
    m_events.push_back(ev);
    int damage = calcDamage(marker, attacker, m_rng, melee);
    if (melee && meleePenalty(marker)) damage /= 2;
    if (blocked) damage /= 2;
    std::cout << "[CombatEngine] " << marker.type->name << " punishes the marked " << attacker.type->name << "\n";
    hitStack(slot.isPlayer, slot.stackIndex, std::max(1, damage), melee, &marker);
}

// ── Rabies ────────────────────────────────────────────────────────────────────

void CombatEngine::maybeBite(const CombatUnit* striker, bool targetIsPlayer, int targetIndex) {
    if (!striker || !isRabid(*striker) || !targetIsPlayer) return;
    CombatUnit& victim = m_player.stacks[targetIndex];
    if (victim.isDead() || victim.isSpecialCharacter || victim.bitten) return;
    if (std::uniform_int_distribution<int>(1, 100)(m_rng) > kBiteChance) return;
    victim.bitten = true;
    CombatEvent ev;
    ev.type           = CombatEvent::Type::Bitten;
    ev.isPlayer       = true;
    ev.stackIndex     = targetIndex;
    ev.targetIsPlayer = striker->isPlayer;
    ev.targetIndex    = static_cast<int>(striker - (striker->isPlayer ? m_player.stacks.data() : m_enemy.stacks.data()));
    m_events.push_back(ev);
    std::cout << "[CombatEngine] " << victim.type->name << " is bitten\n";
}

void CombatEngine::rollMadness(const TurnSlot& slot) {
    CombatUnit& unit = (slot.isPlayer ? m_player : m_enemy).stacks[slot.stackIndex];
    unit.mad = false;
    if (!unit.bitten || unit.isDead() || unit.isSpecialCharacter) return;
    if (std::uniform_int_distribution<int>(1, 100)(m_rng) > kMadnessChance) return;
    unit.mad = true;
    CombatEvent ev;
    ev.type       = CombatEvent::Type::Madness;
    ev.isPlayer   = slot.isPlayer;
    ev.stackIndex = slot.stackIndex;
    m_events.push_back(ev);
    std::cout << "[CombatEngine] " << unit.type->name << " goes mad\n";
}

bool CombatEngine::doMadTurn() {
    if (isOver() || hasPendingChoice() || hasPendingSteps() || hasPendingFrenzy() || !activeUnit().mad) return false;
    const TurnSlot slot = currentTurn();
    CombatUnit& actor = (slot.isPlayer ? m_player : m_enemy).stacks[slot.stackIndex];
    // The nearest living stack, friend or foe.
    bool victimSide = true;
    int victim = -1, nearest = INT_MAX;
    for (bool side : {true, false}) {
        const auto& stacks = side ? m_player.stacks : m_enemy.stacks;
        for (int i = 0; i < static_cast<int>(stacks.size()); ++i) {
            if (stacks[i].isDead() || &stacks[i] == &actor) continue;
            const int d = stacks[i].pos.distanceTo(actor.pos);
            if (d < nearest) { nearest = d; victimSide = side; victim = i; }
        }
    }
    if (victim < 0) { advance(); return true; }
    const HexCoord at = (victimSide ? m_player : m_enemy).stacks[victim].pos;
    if (nearest == 1 || (canShoot(actor) && clearTerrainSight(actor.pos, at))) {
        resolveAttackOn(victimSide, victim);
        return true;
    }
    // Walk next to it if it can (shortest walk), else as close as it can get.
    HexCoord best = actor.pos;
    int bestKey = INT_MAX;
    for (const HexCoord& h : reachableFor(actor)) {
        const int key = h.distanceTo(at) * 1000 + static_cast<int>(walkTo(actor, h).size());
        if (key < bestKey) { bestKey = key; best = h; }
    }
    if (best.distanceTo(at) >= nearest) { advance(); return true; }   // nowhere closer: it snarls in place
    const bool strike = best.distanceTo(at) == 1 && actor.strikeMove() > 0;
    if (!arrive(best, {})) { advance(); return true; }                // cut down on the way
    if (strike && !(victimSide ? m_player : m_enemy).stacks[victim].isDead()) resolveAttackOn(victimSide, victim);
    else advance();
    return true;
}

void CombatEngine::gainRenown(CombatUnit& victor) {
    if (victor.isDead()) return;
    if (victor.type->hasAbility("great_renown")) victor.renown += 2 * kRenownGain;
    else if (victor.type->hasAbility("renown"))  victor.renown += kRenownGain;
}

bool CombatEngine::fightsAlone(const std::vector<CombatUnit>& friends, int self, HexCoord at) {
    for (int j = 0; j < static_cast<int>(friends.size()); ++j)
        if (j != self && !friends[j].isDead() && friends[j].pos.distanceTo(at) == 1) return false;
    return true;
}

// static
bool CombatEngine::isFlanked(const CombatUnit& target,
                               const std::vector<CombatUnit>& attackers) {
    // Opposite-direction pairs on a hex grid: (0,3), (1,4), (2,5).
    // Pinned = at least one pair where both opposite neighbours are occupied
    // by a living attacker.
    for (int dir = 0; dir < 3; ++dir) {
        HexCoord sideA = target.pos.neighbor(dir);
        HexCoord sideB = target.pos.neighbor(dir + 3);
        bool hasA = false, hasB = false;
        for (const auto& s : attackers) {
            if (!s.isDead()) {
                if (s.pos == sideA) hasA = true;
                if (s.pos == sideB) hasB = true;
            }
        }
        if (hasA && hasB) return true;
    }
    return false;
}

// static
double CombatEngine::damageMultiplier(const CombatUnit& attacker, const CombatUnit& defender, bool melee) {
    // Effective attack and defense incorporate item bonuses.
    int effAtk = attacker.effectiveAttack() - attacker.markPenaltyAgainst(defender);
    int effDef = defender.effectiveDefense();
    if (defender.isDefending)
        effDef += effDef / 4;

    // Attack-type armor bypass: Physical=0%, Piercing=50% (default), Magical=100%.
    // defBypassRatio is data-driven per unit so it can be tuned in units.json.
    int effDefReduced = effDef;
    if (attacker.type->defBypassRatio > 0.0f && !(melee && attacker.type->hasAbility("witch_knife")))
        effDefReduced = static_cast<int>(effDef * (1.0f - attacker.type->defBypassRatio));

    int diff = effAtk - effDefReduced;
    if (diff >= 0)
        return 1.0 + 0.05 * std::min(diff, 20);
    return std::max(0.3, 1.0 + 0.025 * diff);
}

// static
int CombatEngine::calcDamage(const CombatUnit& attacker, const CombatUnit& defender,
                              std::mt19937& rng, bool melee) {
    // Base damage roll: each creature in the stack rolls [minDmg, maxDmg],
    // then adds a flat per-creature bonus from equipped items.
    const bool knife = melee && attacker.type->hasAbility("witch_knife");
    std::uniform_int_distribution<int> dist(knife ? 4 : attacker.type->minDamage, knife ? 7 : attacker.type->maxDamage);
    int baseDmg = 0;
    for (int i = 0; i < attacker.count; ++i)
        baseDmg += dist(rng) + (knife ? std::max(0, attacker.scLevel - 1) : attacker.damageBonus);

    return std::max(1, static_cast<int>(baseDmg * damageMultiplier(attacker, defender, melee) * attacker.damageFactor()));
}

// static
// Only direct attacks exploit an opening. A setup never boosts itself:
// attack riders apply after the hit. Multiple conditions give one bonus.
int CombatEngine::specialistPct(const CombatUnit& u) {
    const int rank = u.isSpecialCharacter ? u.scLevel : u.type->tier;
    return rank < 3 ? 0 : std::min(55, 15 + (rank - 3) * 6);
}

int CombatEngine::comboPct(const CombatUnit& u, bool ranged, unsigned conditions, bool marked) {
    if (!conditions && !marked) return 0;
    const unsigned opening = kImmobilized | kFrozen | (ranged ? kSlowed | kPoisoned : kDazed | kWeakened);
    const int special = marked || (conditions & opening) ? specialistPct(u) : 0;
    return u.type->hasAbility("ride_down") ? std::max(25, special) : special;
}

DamageRange CombatEngine::damageRange(const CombatUnit& attacker, const CombatUnit& defender,
                                      bool pinned, bool melee) {
    DamageRange out;
    if (attacker.isDead()) return out;
    const double mult = damageMultiplier(attacker, defender, melee);
    const bool knife = melee && attacker.type->hasAbility("witch_knife");
    const double curseFactor = attacker.damageFactor();
    const int minimum = knife ? 4 : attacker.type->minDamage;
    const int maximum = knife ? 7 : attacker.type->maxDamage;
    const int bonus = knife ? std::max(0, attacker.scLevel - 1) : attacker.damageBonus;
    const int n = attacker.count;
    auto finish = [&](double base) {
        int dmg = std::max(1, static_cast<int>(base * mult * curseFactor));
        return pinned ? dmg * 3 / 2 : dmg;
    };
    out.min = finish(double(n) * (minimum + bonus));
    out.max = finish(double(n) * (maximum + bonus));
    const double avgBase = double(n) * (0.5 * (minimum + maximum) + bonus);
    out.avg = std::max(1.0, avgBase * mult * curseFactor) * (pinned ? 1.5 : 1.0);
    return out;
}

// static
DamageRange CombatEngine::meleeRange(const CombatUnit& attacker, const CombatUnit& defender, bool pinned) {
    DamageRange d = damageRange(attacker, defender, pinned, true);
    if (!meleePenalty(attacker)) return d;
    return {std::max(1, d.min / 2), std::max(1, d.max / 2), std::max(1.0, d.avg / 2)};
}

// static
int CombatEngine::killsFor(const CombatUnit& target, int damage) {
    CombatUnit copy = target;
    applyDamage(copy, damage);
    return target.count - copy.count;
}

bool CombatEngine::canCurse(int targetIndex) const {
    if (isOver()) return false;
    const auto& foes = activeUnit().isPlayer ? m_enemy.stacks : m_player.stacks;
    if (targetIndex < 0 || targetIndex >= static_cast<int>(foes.size()) || foes[targetIndex].isDead()) return false;
    return canUseAbility("binding_thread", foes[targetIndex].pos);
}

bool CombatEngine::doCurse(int targetIndex) {
    if (!canCurse(targetIndex)) return false;
    const auto& foes = activeUnit().isPlayer ? m_enemy.stacks : m_player.stacks;
    return useAbility("binding_thread", foes[targetIndex].pos);
}

// ── Abilities ─────────────────────────────────────────────────────────────────

void CombatEngine::bindAbilities(const AbilityBook& book) {
    for (auto* army : {&m_player, &m_enemy})
        for (auto& u : army->stacks) u.bindAbilities(book);
}

std::string CombatEngine::abilityBlocked(const std::string& id) const {
    if (isOver()) return "The battle has already ended.";
    if (hasPendingChoice()) return "Resolve the pending character choice first.";
    if (hasPendingSteps()) return "Finish the free steps first.";
    if (hasPendingFrenzy()) return "Take the Blood Frenzy strike or pass first.";
    const CombatUnit& actor = activeUnit();
    const int index = actor.abilityIndex(id);
    if (index < 0 || actor.isDead()) return actor.type->name + " does not have that ability.";
    const AbilityDef& def = *actor.abilities[index];
    if (def.kind != AbilityDef::Kind::Active) return def.name + " is always in effect: there is nothing to use.";
    if (actor.spent[index] && def.armyItem) return "Your army already used an item this battle.";
    if (actor.spent[index]) return def.name + " has been used this battle.";
    if (def.attack == AbilityDef::Attack::Shot && isEngaged(actor))
        return def.name + " is a shot: not with an enemy next to the caster.";
    if (def.shotInterval) {
        if (!canShoot(actor)) return "No arrows left.";
        const int next = actor.type->shots - actor.shotsLeft + 1;
        if (next % def.shotInterval) return def.name + " needs more ordinary shots.";
    }
    if (actor.cooldowns[index] > 0)
        return def.name + " is ready again in " + std::to_string(actor.cooldowns[index])
               + (actor.cooldowns[index] == 1 ? " turn." : " turns.");
    if (def.unengaged && isEngaged(actor)) return def.name + " cannot be used with an enemy next to the caster.";
    return {};
}

std::vector<HexCoord> CombatEngine::shovePath(HexCoord caster, const CombatUnit& stack, int distance, bool pull) const {
    std::vector<HexCoord> out;
    if (distance <= 0 || stack.isDead() || stack.pos == caster) return out;
    // The line from the caster through the stack, carried on past it (push), or
    // the line back to the caster (pull): one hex per step, always adjacent.
    std::vector<HexCoord> line;
    if (pull) line = stack.pos.lineTo(caster);
    else {
        const HexCoord away = stack.pos - caster;
        const int reach = distance / std::max(1, away.length()) + 1;
        line = stack.pos.lineTo(stack.pos + away * reach);
    }
    const std::unordered_set<HexCoord> blocked = blockedHexes(&stack);
    for (int i = 1; i <= distance && i < static_cast<int>(line.size()); ++i) {
        if (!m_map.inBounds(line[i]) || blocked.count(line[i])) break;   // the edge, an obstacle, a stack: it stops here
        out.push_back(line[i]);
    }
    return out;
}

std::vector<HexCoord> CombatEngine::obstacleCells(const AbilityEffect& effect, HexCoord target) const {
    std::vector<HexCoord> out;
    const std::unordered_set<HexCoord> blocked = blockedHexes();
    auto take = [&](HexCoord h) {
        if (static_cast<int>(out.size()) < effect.length && m_map.inBounds(h) && !blocked.count(h)) out.push_back(h);
    };
    take(target);
    if (effect.shape != AbilityEffect::Shape::Line) return out;
    // Down the target's column: below, above, two below, two above...
    int col, row;
    CombatMap::toOffset(target, col, row);
    for (int k = 1; k < m_map.height(); ++k) {
        take(CombatMap::toHex(col, row + k));
        take(CombatMap::toHex(col, row - k));
    }
    return out;
}

namespace {
// The farthest a slide of `def` carries at `level` (0 = it has no slide open there).
int slideReach(const AbilityDef& def, int level) {
    int reach = 0;
    for (const auto& e : def.effects)
        if (e.type == AbilityEffect::Type::Slide && level >= e.minLevel) reach = std::max(reach, e.distance);
    return reach;
}
bool immobilizes(const AbilityDef& def, int level) {
    for (const auto& e : def.effects)
        if (e.type == AbilityEffect::Type::Condition && (e.condition & kImmobilized) && level >= e.minLevel) return true;
    return false;
}
} // namespace

std::vector<HexCoord> CombatEngine::zoneCells(const AbilityEffect& effect, HexCoord centre) const {
    std::vector<HexCoord> out;
    auto take = [&](HexCoord h) {
        if (m_map.inBounds(h) && !obstacleAt(h) && std::find(out.begin(), out.end(), h) == out.end()) out.push_back(h);
    };
    using S = AbilityEffect::Shape;
    if (effect.shape == S::Single) take(centre);
    else if (effect.shotLine) {
        // Grow along the column while it is open. If a tree or wall
        // splits the column, spread from the impact instead of jumping it.
        take(centre);
        bool above = true, below = true;
        auto extend = [&](HexCoord h) {
            const auto prior = out.size();
            if (int(prior) < effect.length) take(h);
            return out.size() != prior;
        };
        for (int k = 1; below || above; ++k) {
            if (below) below = extend({centre.q, centre.r + k});
            if (above) above = extend({centre.q, centre.r - k});
        }
        for (size_t i = 0; i < out.size() && int(out.size()) < effect.length; ++i)
            for (auto delta : HexCoord::directions()) extend(out[i] + delta);
    }
    else if (effect.shape == S::Line) {
        // As place_obstacle: down the centre's column, below and above by turns.
        int col, row;
        CombatMap::toOffset(centre, col, row);
        take(centre);
        for (int k = 1; k < m_map.height() && static_cast<int>(out.size()) < effect.length; ++k) {
            take(CombatMap::toHex(col, row + k));
            if (static_cast<int>(out.size()) < effect.length) take(CombatMap::toHex(col, row - k));
        }
    } else {
        // Ring: the hexes `radius` away, an arc of `length` of them (0 = all) facing
        // the caster; area: every hex within `radius`, the centre first.
        std::vector<HexCoord> cells;
        for (const HexCoord& h : m_map.allHexes()) {
            const int d = h.distanceTo(centre);
            if (effect.shape == S::Ring ? d == std::max(1, effect.radius) : d <= effect.radius) cells.push_back(h);
        }
        const HexCoord facing = isOver() ? centre : activeUnit().pos;
        std::stable_sort(cells.begin(), cells.end(), [&](HexCoord x, HexCoord y) {
            return effect.shape == S::Ring ? x.distanceTo(facing) < y.distanceTo(facing) : x.distanceTo(centre) < y.distanceTo(centre);
        });
        for (const HexCoord& h : cells) {
            if (effect.shape == S::Ring && effect.length > 0 && static_cast<int>(out.size()) >= effect.length) break;
            take(h);
        }
    }
    return out;
}

std::vector<HexCoord> CombatEngine::slideDestinations(const CombatUnit& stack, int distance) const {
    std::vector<HexCoord> out;
    if (stack.isDead() || distance <= 0) return out;
    const std::unordered_set<HexCoord> blocked = blockedHexes(&stack);
    std::unordered_map<HexCoord, int> steps{{stack.pos, 0}};
    std::queue<HexCoord> frontier;
    frontier.push(stack.pos);
    while (!frontier.empty()) {
        const HexCoord h = frontier.front(); frontier.pop();
        if (steps[h] >= distance) continue;
        for (int dir = 0; dir < 6; ++dir) {
            const HexCoord n = h.neighbor(dir);
            if (!m_map.inBounds(n) || blocked.count(n) || steps.count(n)) continue;
            steps[n] = steps[h] + 1;
            out.push_back(n);
            frontier.push(n);
        }
    }
    return out;
}

std::vector<HexCoord> CombatEngine::slidePath(const CombatUnit& stack, HexCoord dest, int distance) const {
    const std::unordered_set<HexCoord> blocked = blockedHexes(&stack);
    std::unordered_map<HexCoord, HexCoord> previous{{stack.pos, stack.pos}};
    std::unordered_map<HexCoord, int> steps{{stack.pos, 0}};
    std::queue<HexCoord> frontier;
    frontier.push(stack.pos);
    while (!frontier.empty() && !previous.count(dest)) {
        const HexCoord h = frontier.front(); frontier.pop();
        if (steps[h] >= distance) continue;
        for (int dir = 0; dir < 6; ++dir) {
            const HexCoord n = h.neighbor(dir);
            if (!m_map.inBounds(n) || blocked.count(n) || previous.count(n)) continue;
            previous[n] = h;
            steps[n] = steps[h] + 1;
            frontier.push(n);
        }
    }
    std::vector<HexCoord> path;
    if (!previous.count(dest) || dest == stack.pos) return path;
    for (HexCoord c = dest; c != stack.pos; c = previous.at(c)) path.push_back(c);
    std::reverse(path.begin(), path.end());
    return path;
}

CombatEngine::Scatter CombatEngine::scatter(const AbilityEffect& effect, HexCoord aim) const {
    const int count = activeUnit().count;
    // Reduce the weights to the smallest die, preserving Shatterstone's seeded d12.
    const int drift = 100 - effect.accuracy;
    const int divisor = std::gcd(600, drift);
    Scatter out{{}, effect.damage * count, effect.splash * count, 600 / divisor};
    out.landings.reserve(7);
    auto open = [&](HexCoord h) { return m_map.inBounds(h) && !obstacleAt(h); };
    auto add = [&](HexCoord centre, int weight) {
        out.landings.push_back({centre, weight, {}});
        if (!open(centre)) return;
        auto& cells = out.landings.back().cells;
        cells.reserve(7);
        cells.push_back(centre);
        for (auto delta : HexCoord::directions())
            if (open(centre + delta)) cells.push_back(centre + delta);
    };
    add(aim, 6 * effect.accuracy / divisor);
    if (drift)
        for (auto delta : HexCoord::directions()) add(aim + delta, drift / divisor);
    return out;
}

// A charge is one walk. Use the usual route to the first blow, then search
// only the remaining movement, without doubling back through a visited hex.
std::vector<CombatEngine::DoubleCharge> CombatEngine::doubleCharges(const std::string& id) const {
    std::vector<DoubleCharge> out;
    if (!abilityBlocked(id).empty()) return out;
    const auto& actor = activeUnit();
    const auto& def = *actor.abilities[actor.abilityIndex(id)];
    if (!def.doubleCharge() || !actor.strikeMove() || actor.flies()) return out;
    const auto& foes = actor.isPlayer ? m_enemy.stacks : m_player.stacks;
    const bool ride = def.has(AbilityEffect::Type::RideBy);
    const auto blocked = blockedHexes(&actor);
    for (HexCoord from : reachableTiles()) {
        std::vector<int> first;
        for (int i = 0; i < int(foes.size()); ++i)
            if (!foes[i].isDead() && from.distanceTo(foes[i].pos) == 1) first.push_back(i);
        if (first.empty()) continue;
        if (!ride) {
            for (int i : first) for (int j : first)
                if (i != j) out.push_back({i, j, from, from, {}});
            continue;
        }
        const auto approach = routeTo(from);
        const int remaining = actor.strikeMove() - int(approach.size());
        if (approach.empty() || remaining <= 0) continue;
        std::unordered_map<HexCoord, HexCoord> prev{{actor.pos, actor.pos}};
        for (auto h : approach) prev[h] = h;
        std::queue<std::pair<HexCoord, int>> frontier;
        frontier.push({from, remaining});
        while (!frontier.empty()) {
            const auto [h, left] = frontier.front();
            frontier.pop();
            if (!left || stopsWalk(actor, h)) continue;
            for (int dir = 0; dir < 6; ++dir) {
                const auto next = h.neighbor(dir);
                if (!m_map.inBounds(next) || blocked.count(next) || prev.count(next)) continue;
                prev[next] = h;
                frontier.push({next, left - 1});
                if (obstacleAt(next)) continue;
                for (int j = 0; j < int(foes.size()); ++j) {
                    if (foes[j].isDead() || next.distanceTo(foes[j].pos) != 1) continue;
                    std::vector<HexCoord> path;
                    for (auto at = next; at != from; at = prev.at(at)) path.push_back(at);
                    std::reverse(path.begin(), path.end());
                    for (int i : first) if (i != j) out.push_back({i, j, from, next, path});
                }
            }
        }
    }
    return out;
}

std::vector<HexCoord> CombatEngine::abilityTargets(const std::string& id) const {
    std::vector<HexCoord> out;
    if (!abilityBlocked(id).empty()) return out;
    const CombatUnit& actor = activeUnit();
    const AbilityDef& def = *actor.abilities[actor.abilityIndex(id)];
    auto inRange = [&](HexCoord h) { return def.range == 0 || actor.pos.distanceTo(h) <= def.range; };
    using T = AbilityDef::Target;
    switch (def.target) {
    case T::Self:
    case T::None:
        out.push_back(actor.pos);
        break;
    case T::Enemy:
    case T::Friend: {
        const bool side = def.target == T::Friend ? actor.isPlayer : !actor.isPlayer;
        const auto& stacks = side ? m_player.stacks : m_enemy.stacks;
        if (def.doubleCharge()) {
            for (const auto& plan : doubleCharges(id)) {
                const auto h = stacks[plan.first].pos;
                if (std::find(out.begin(), out.end(), h) == out.end()) out.push_back(h);
            }
            break;
        }
        if (def.attack != AbilityDef::Attack::None) {
            // The unit's own blow: what it could strike (walking up), or shoot from here within range.
            for (int i = 0; i < static_cast<int>(stacks.size()); ++i) {
                const CombatUnit& s = stacks[i];
                if (s.isDead()) continue;
                bool reaches = inRange(s.pos) && clearTerrainSight(actor.pos, s.pos);
                if (def.attack == AbilityDef::Attack::Strike) {
                    auto spots = strikeHexesFor(i);
                    if (def.has(AbilityEffect::Type::Charge))
                        spots.erase(std::remove(spots.begin(), spots.end(), actor.pos), spots.end());
                    reaches = !spots.empty();
                    if (def.has(AbilityEffect::Type::Chain) && secondaryHits(actor, i, def).empty()) reaches = false;
                }
                if (reaches) out.push_back(s.pos);
            }
            break;
        }
        const int slide = slideReach(def, actor.scLevel);
        const bool holds = immobilizes(def, actor.scLevel);
        for (const auto& s : stacks) {
            if (s.isDead() || &s == &actor || !inRange(s.pos)) continue;
            // A shove that cannot move the stack a single hex is not offered.
            bool moves = true;
            for (const auto& e : def.effects)
                if (actor.scLevel >= e.minLevel
                    && (e.type == AbilityEffect::Type::Push || e.type == AbilityEffect::Type::Pull))
                    moves = moves && !shovePath(actor.pos, s, e.distance, e.type == AbilityEffect::Type::Pull).empty();
            if (slide > 0 && slideDestinations(s, slide).empty()) moves = false;   // nowhere to slide it
            if (holds && s.immobilizedOnce) moves = false;                          // immobilized once: never again
            if (moves) out.push_back(s.pos);
        }
        break;
    }
    case T::EmptyHex: {
        const std::unordered_set<HexCoord> blocked = blockedHexes();
        for (const HexCoord& h : m_map.allHexes())
            if (inRange(h) && !blocked.count(h)) out.push_back(h);
        break;
    }
    case T::Hex:
        for (const HexCoord& h : m_map.allHexes())
            if (inRange(h) && !obstacleAt(h)
                && (!def.has(AbilityEffect::Type::Scatter) || actor.pos.distanceTo(h) >= 3)) out.push_back(h);
        break;
    case T::Obstacle:
        for (const auto& o : m_obstacles) if (inRange(o.cell)) out.push_back(o.cell);
        break;
    }
    return out;
}

bool CombatEngine::canUseAbility(const std::string& id, HexCoord target) const {
    const auto targets = abilityTargets(id);
    if (targets.empty()) return false;
    const AbilityDef& def = *activeUnit().abilities[activeUnit().abilityIndex(id)];
    if (def.target == AbilityDef::Target::Self || def.target == AbilityDef::Target::None) return true;
    return std::find(targets.begin(), targets.end(), target) != targets.end();
}

std::vector<HexCoord> CombatEngine::abilityStrikeHexes(const std::string& id, HexCoord target) const {
    if (!canUseAbility(id, target)) return {};
    const CombatUnit& actor = activeUnit();
    const AbilityDef& def = *actor.abilities[actor.abilityIndex(id)];
    if (def.attack == AbilityDef::Attack::None) return {};
    if (def.attack == AbilityDef::Attack::Shot) return {actor.pos};
    const auto& foes = actor.isPlayer ? m_enemy.stacks : m_player.stacks;
    if (def.doubleCharge()) {
        std::vector<HexCoord> spots;
        for (const auto& plan : doubleCharges(id))
            if (foes[plan.first].pos == target && std::find(spots.begin(), spots.end(), plan.from) == spots.end())
                spots.push_back(plan.from);
        return spots;
    }
    for (int i = 0; i < static_cast<int>(foes.size()); ++i)
        if (!foes[i].isDead() && foes[i].pos == target) {
            auto spots = strikeHexesFor(i);
            if (def.has(AbilityEffect::Type::Charge))
                spots.erase(std::remove(spots.begin(), spots.end(), actor.pos), spots.end());
            return spots;
        }
    return {};
}

std::vector<HexCoord> CombatEngine::abilityDestinations(const std::string& id, HexCoord target) const {
    if (!canUseAbility(id, target)) return {};
    const CombatUnit& actor = activeUnit();
    const AbilityDef& def = *actor.abilities[actor.abilityIndex(id)];
    const int reach = slideReach(def, actor.scLevel);
    if (reach <= 0) return {};
    const bool side = def.target == AbilityDef::Target::Friend ? actor.isPlayer : !actor.isPlayer;
    for (const auto& s : side ? m_player.stacks : m_enemy.stacks)
        if (!s.isDead() && s.pos == target) return slideDestinations(s, reach);
    return {};
}

void CombatEngine::landStatus(bool targetIsPlayer, int index, const AbilityDef& def, const AbilityEffect& effect,
                              std::vector<const CombatUnit*>& cleared) {
    CombatUnit& unit = (targetIsPlayer ? m_player : m_enemy).stacks[index];
    if (unit.isDead()) return;
    auto& list = unit.statuses;
    // Cast again, it refreshes; two effects of one cast make one status.
    if (std::find(cleared.begin(), cleared.end(), &unit) == cleared.end()) {
        list.erase(std::remove_if(list.begin(), list.end(), [&](const CombatUnit::Status& s) { return s.id == def.id; }), list.end());
        cleared.push_back(&unit);
    }
    auto it = std::find_if(list.begin(), list.end(), [&](const CombatUnit::Status& s) {
        return s.id == def.id && s.conditions == 0 && s.markerIndex < 0;
    });
    if (it == list.end()) {
        list.push_back({def.id, {}, 0, &unit == &activeUnit()});
        it = list.end() - 1;
    }
    if (effect.type == AbilityEffect::Type::EntryStrike)
        it->entryStrikePct = effect.strikePct;
    if (def.has(AbilityEffect::Type::ScentOfBlood))
        it->scentSource = currentTurn().stackIndex;
    it->mods.attack    += effect.mods.attack;
    it->mods.defense   += effect.mods.defense;
    it->mods.speed     += effect.mods.speed;
    it->mods.move      += effect.mods.move;
    it->mods.damagePct += effect.mods.damagePct;
    it->mods.fireResist = std::max(it->mods.fireResist, effect.mods.fireResist);
    it->mods.iceResist = std::max(it->mods.iceResist, effect.mods.iceResist);
    it->mods.poisonResist = std::max(it->mods.poisonResist, effect.mods.poisonResist);
    it->turns = std::max(it->turns, effect.rounds);
    it->untilStrike = it->untilStrike || effect.untilStrike;
    CombatEvent ev;
    ev.type       = CombatEvent::Type::StatusApplied;
    ev.isPlayer   = targetIsPlayer;
    ev.stackIndex = index;
    ev.abilityId  = def.id;
    ev.turns      = it->turns;
    m_events.push_back(ev);
}

void CombatEngine::landCondition(bool side, int index, const std::string& id, unsigned condition, int rounds,
                                 std::vector<const CombatUnit*>& cleared, std::optional<bool> fresh) {
    CombatUnit& unit = (side ? m_player : m_enemy).stacks[index];
    if (unit.isDead()) return;
    if (condition == kImmobilized) {
        if (unit.immobilizedOnce) return;   // the big one: once per stack per battle
        unit.immobilizedOnce = true;
    }
    auto& list = unit.statuses;
    if (std::find(cleared.begin(), cleared.end(), &unit) == cleared.end()) {
        list.erase(std::remove_if(list.begin(), list.end(), [&](const CombatUnit::Status& s) { return s.id == id; }), list.end());
        cleared.push_back(&unit);
    }
    auto it = std::find_if(list.begin(), list.end(), [&](const CombatUnit::Status& s) { return s.id == id && s.conditions == condition; });
    if (it == list.end()) {
        CombatUnit::Status st;
        st.id = id;
        st.fresh = fresh ? *fresh : &unit == &activeUnit();
        st.conditions = condition;
        list.push_back(st);
        it = list.end() - 1;
    }
    it->turns = std::max(it->turns, rounds);
    CombatEvent ev;
    ev.type       = CombatEvent::Type::StatusApplied;
    ev.isPlayer   = side;
    ev.stackIndex = index;
    ev.abilityId  = id;
    ev.turns      = it->turns;
    ev.condition  = conditionName(condition);
    m_events.push_back(ev);
    std::cout << "[CombatEngine] " << unit.type->name << " is " << ev.condition << "\n";
}

void CombatEngine::landMark(bool side, int index, const AbilityDef& def, bool markerSide, int markerIndex, int rounds,
                            std::vector<const CombatUnit*>& cleared) {
    CombatUnit& unit = (side ? m_player : m_enemy).stacks[index];
    if (unit.isDead()) return;
    // Cast again, it refreshes (the use's other effects on this stack stay).
    if (std::find(cleared.begin(), cleared.end(), &unit) == cleared.end()) {
        unit.statuses.erase(std::remove_if(unit.statuses.begin(), unit.statuses.end(),
                                           [&](const CombatUnit::Status& s) { return s.id == def.id; }), unit.statuses.end());
        cleared.push_back(&unit);
    }
    // A new mark replaces the old, whoever made it.
    unit.statuses.erase(std::remove_if(unit.statuses.begin(), unit.statuses.end(),
                                       [](const CombatUnit::Status& s) { return s.markerIndex >= 0; }), unit.statuses.end());
    CombatUnit::Status st;
    st.id = def.id;
    st.turns = rounds;
    st.fresh = &unit == &activeUnit();
    st.markerIsPlayer = markerSide;
    st.markerIndex = markerIndex;
    unit.statuses.push_back(st);
    CombatEvent ev;
    ev.type           = CombatEvent::Type::StatusApplied;
    ev.isPlayer       = side;
    ev.stackIndex     = index;
    ev.targetIsPlayer = markerSide;
    ev.targetIndex    = markerIndex;
    ev.abilityId      = def.id;
    ev.turns          = rounds;
    ev.condition      = "marked";
    m_events.push_back(ev);
}

bool CombatEngine::useAbility(const std::string& id, HexCoord target, std::optional<HexCoord> dest) {
    if (!canUseAbility(id, target)) return false;
    const CombatUnit& actor = activeUnit();
    const AbilityDef& def = *actor.abilities[actor.abilityIndex(id)];
    HexCoord from = actor.pos;
    if (def.attack == AbilityDef::Attack::Strike) {
        const auto hexes = abilityStrikeHexes(id, target);
        if (hexes.empty()) return false;
        const auto& foes = actor.isPlayer ? m_enemy.stacks : m_player.stacks;
        int foe = -1;
        for (int i = 0; i < static_cast<int>(foes.size()); ++i) if (!foes[i].isDead() && foes[i].pos == target) foe = i;
        from = chooseStrikeHex(hexes, foe);
    }
    return useAbilityFrom(id, from, target, dest);
}

bool CombatEngine::useAbilityFrom(const std::string& id, HexCoord from, HexCoord target,
                                  std::optional<HexCoord> dest, int secondTarget) {
    if (!canUseAbility(id, target)) return false;
    const TurnSlot slot = currentTurn();
    CombatUnit& caster = (slot.isPlayer ? m_player : m_enemy).stacks[slot.stackIndex];
    const int abilityIndex = caster.abilityIndex(id);
    const AbilityDef& def = *caster.abilities[abilityIndex];
    using T = AbilityDef::Target;
    std::optional<DoubleCharge> charge;
    if (def.doubleCharge()) {
        const auto& foes = slot.isPlayer ? m_enemy.stacks : m_player.stacks;
        for (const auto& plan : doubleCharges(id)) {
            if (plan.from != from || foes[plan.first].pos != target) continue;
            if (dest && plan.finish != *dest) continue;
            if (secondTarget >= 0 && plan.second != secondTarget) continue;
            charge = plan;
            break;
        }
        if (!charge) return false;
    } else if (def.attack == AbilityDef::Attack::None) {
        if (from != caster.pos) return false;
    } else {
        const auto hexes = abilityStrikeHexes(id, target);
        if (std::find(hexes.begin(), hexes.end(), from) == hexes.end()) return false;
    }
    if (def.target == T::Self || def.target == T::None) target = caster.pos;

    // The stack the ability is aimed at, if it is aimed at one.
    bool subjectSide = slot.isPlayer;
    int subject = -1;
    if (def.target == T::Self) subject = slot.stackIndex;
    else if (def.target == T::Enemy || def.target == T::Friend) {
        subjectSide = def.target == T::Friend ? slot.isPlayer : !slot.isPlayer;
        const auto& stacks = subjectSide ? m_player.stacks : m_enemy.stacks;
        for (int i = 0; i < static_cast<int>(stacks.size()); ++i)
            if (!stacks[i].isDead() && stacks[i].pos == target) subject = i;
    }
    // A slide goes where the user says, chosen before anything moves.
    if (slideReach(def, caster.scLevel) > 0) {
        const auto dests = abilityDestinations(id, target);
        if (!dest || std::find(dests.begin(), dests.end(), *dest) == dests.end()) return false;
    }

    // Spent whether or not the roll is made; the turn's own end counts one down.
    caster.cooldowns[abilityIndex] = def.cooldown + 1;
    if (def.encounter) caster.spent[abilityIndex] = 1;
    const auto& pool = def.sharedUse.empty() ? def.id : def.sharedUse;
    for (size_t i = 0; i < caster.abilities.size(); ++i) {
        const auto& other = *caster.abilities[i];
        if (other.id == pool || other.sharedUse == pool) {
            caster.spent[i] = caster.spent[abilityIndex];
            caster.cooldowns[i] = caster.cooldowns[abilityIndex];
        }
    }
    if (def.armyItem) {
        for (auto& stack : (slot.isPlayer ? m_player : m_enemy).stacks)
            for (size_t i = 0; i < stack.abilities.size(); ++i)
                if (stack.abilities[i]->armyItem) stack.spent[i] = 1;
    }

    CombatEvent used;
    used.type           = CombatEvent::Type::AbilityUsed;
    used.isPlayer       = slot.isPlayer;
    used.stackIndex     = slot.stackIndex;
    used.targetIsPlayer = subjectSide;
    used.targetIndex    = subject;
    used.from           = caster.pos;
    used.to             = target;
    used.abilityId      = def.id;
    if (def.rollDie > 0) {
        used.curseRoll = std::uniform_int_distribution<int>(1, def.rollDie)(m_rng);
        used.success   = used.curseRoll >= def.rollSuccess;
    }
    const size_t usedAt = m_events.size();
    m_events.push_back(used);
    std::cout << "[CombatEngine] " << caster.type->name << " uses " << def.name
              << (used.success ? "" : " (it fails)") << "\n";

    const HexCoord subjectStart = subject >= 0 ? (subjectSide ? m_player : m_enemy).stacks[subject].pos : target;
    // An attack: the blow first (walking up for a strike); cut down on the way, nothing follows.
    if (def.attack != AbilityDef::Attack::None && !abilityStrike(def, from, subject)) {
        advance();
        return true;
    }
    if (charge) {
        // The first counter can kill a Rider or slow the stack. Pay for
        // the next leg out of the surviving stack's current move allowance.
        const auto& path = charge->continuation;
        if (!caster.isDead() && (path.empty() ||
            (m_walked + int(path.size()) <= caster.strikeMove() && arrive(charge->finish, path))))
            strikeOnce(!slot.isPlayer, charge->second, StrikeMode::Melee, true, &def);
        advance();
        return true;
    }
    applyEffects(def, slot, subjectSide, subject, target, subjectStart, dest, usedAt);
    refreshAuras();
    if (!m_freeSteps.empty()) {   // the friends step first; then the turn goes on as the ability says
        m_freeStepSide = slot.isPlayer;
        m_freeStepsEndTurn = def.endsTurn;
        return true;
    }
    if (def.endsTurn) advance();
    else checkWinCondition();
    return true;
}

bool CombatEngine::abilityStrike(const AbilityDef& def, HexCoord from, int subject) {
    const TurnSlot slot = currentTurn();
    m_strikeOrigin = activeUnit().pos;
    if (from != activeUnit().pos && !arrive(from, {})) {
        m_strikeOrigin.reset();
        return false;
    }
    if (def.shotInterval) --(slot.isPlayer ? m_player : m_enemy).stacks[slot.stackIndex].shotsLeft;
    strikeOnce(!slot.isPlayer, subject, def.attack == AbilityDef::Attack::Shot ? StrikeMode::Shot : StrikeMode::Melee, false, &def);
    strikeReturn();
    return true;
}

void CombatEngine::applyEffects(const AbilityDef& def, const TurnSlot& slot, bool subjectSide, int subject,
                                HexCoord target, HexCoord subjectStart, std::optional<HexCoord> dest, size_t usedAt) {
    using T = AbilityDef::Target;
    using E = AbilityEffect::Type;
    CombatUnit& caster = (slot.isPlayer ? m_player : m_enemy).stacks[slot.stackIndex];
    const int level = caster.scLevel;
    // The stack it is aimed at, while it lives.
    auto subjectUnit = [&]() -> CombatUnit* {
        if (subject < 0) return nullptr;
        CombatUnit& u = (subjectSide ? m_player : m_enemy).stacks[subject];
        return u.isDead() ? nullptr : &u;
    };
    auto shoved = [&](bool side, int index, HexCoord from, HexCoord to, const std::vector<HexCoord>& path, const char* how) {
        CombatEvent ev;
        ev.type       = CombatEvent::Type::UnitShoved;
        ev.isPlayer   = side;
        ev.stackIndex = index;
        ev.abilityId  = def.id;
        ev.from       = from;
        ev.to         = to;
        ev.path       = path;
        ev.how        = how;
        m_events.push_back(ev);
    };
    std::vector<const CombatUnit*> cleared;
    bool slid = false;
    for (size_t k = 0; k < def.effects.size(); ++k) {
        const AbilityEffect& e = def.effects[k];
        if (!m_events[usedAt].success || level < e.minLevel) continue;
        switch (e.type) {
        case E::EntryStrike:
            landStatus(slot.isPlayer, slot.stackIndex, def, e, cleared);
            break;
        case E::Status: {
            // On the stack it is aimed at and its side around it; or (no target,
            // or friends on an attack) on one side around the caster.
            const bool aroundCaster = e.friends || def.target == T::None;
            const bool side = e.friends ? slot.isPlayer : def.target == T::None ? (e.foes ? !slot.isPlayer : slot.isPlayer) : subjectSide;
            const HexCoord centre = e.friends ? caster.pos : target;
            const auto& stacks = side ? m_player.stacks : m_enemy.stacks;
            std::vector<int> hits;
            for (int i = 0; i < static_cast<int>(stacks.size()); ++i) {
                if (stacks[i].isDead() || (e.friends && i == slot.stackIndex)) continue;
                const bool hit = (!aroundCaster && i == subject)
                                 || (e.radius > 0 && stacks[i].pos.distanceTo(centre) <= e.radius);
                if (hit) hits.push_back(i);
            }
            if (e.pickNext && hits.size() > 1) {
                // The one who acts soonest: later this round, else first next round.
                int next = -1;
                for (int q = m_turn + 1; q < static_cast<int>(m_queue.size()) && next < 0; ++q)
                    if (m_queue[q].isPlayer == side && std::find(hits.begin(), hits.end(), m_queue[q].stackIndex) != hits.end())
                        next = m_queue[q].stackIndex;
                if (next < 0) {
                    next = hits.front();
                    for (int i : hits) if (stacks[i].initiativeScore() > stacks[next].initiativeScore()) next = i;
                }
                hits = {next};
            }
            for (int i : hits) {
                landStatus(side, i, def, e, cleared);
                if (e.mods.speed < 0 || e.mods.move < 0) m_events[usedAt].curseSlows = true;
            }
            break;
        }
        case E::Condition: {
            // A level upgrade extends the same condition. Apply it once so
            // the battle log and animation only announce the final duration.
            const bool superseded = std::any_of(def.effects.begin(), def.effects.end(), [&](const AbilityEffect& other) {
                return other.type == E::Condition && other.minLevel <= level
                    && other.condition == e.condition && other.radius == e.radius
                    && other.rounds > e.rounds;
            });
            if (superseded) break;
            const bool foeSide = !slot.isPlayer;
            const auto& stacks = foeSide ? m_player.stacks : m_enemy.stacks;
            const CombatUnit* aimed = subjectUnit();
            const HexCoord centre = def.target == T::None ? caster.pos : aimed ? aimed->pos : target;
            for (int i = 0; i < static_cast<int>(stacks.size()); ++i) {
                if (stacks[i].isDead()) continue;
                const bool hit = (def.target != T::None && i == subject)
                                 || (e.radius > 0 && stacks[i].pos.distanceTo(centre) <= e.radius);
                if (!hit) continue;
                landCondition(foeSide, i, def.id, e.condition, e.rounds, cleared);
                if (e.condition & (kSlowed | kImmobilized)) m_events[usedAt].curseSlows = true;
            }
            break;
        }
        case E::Mark: {
            if (caster.isDead()) break;
            const bool foeSide = !slot.isPlayer;
            if (e.aroundCaster) {
                const auto& stacks = foeSide ? m_player.stacks : m_enemy.stacks;
                for (int i = 0; i < static_cast<int>(stacks.size()); ++i)
                    if (!stacks[i].isDead() && stacks[i].pos.distanceTo(caster.pos) <= e.radius)
                        landMark(foeSide, i, def, slot.isPlayer, slot.stackIndex, e.rounds, cleared);
            } else if (subjectUnit() && subjectSide == foeSide)
                landMark(foeSide, subject, def, slot.isPlayer, slot.stackIndex, e.rounds, cleared);
            break;
        }
        case E::Zone: {
            if (e.grows) break;   // added to the first zone of its kind, below
            AbilityEffect z = e;
            for (size_t m = k + 1; m < def.effects.size(); ++m) {
                const AbilityEffect& g = def.effects[m];
                if (g.type != E::Zone || !g.grows || g.zone != e.zone || level < g.minLevel) continue;
                z.damage += g.damage;
                z.rounds = std::max(z.rounds, g.rounds);
                if (g.length > 0 && z.length > 0) z.length = std::max(z.length, g.length);
                z.radius = std::max(z.radius, g.radius);
                z.condition |= g.condition;
                z.conditionRounds = std::max(z.conditionRounds, g.conditionRounds);
            }
            const HexCoord centre = def.target == T::Self || def.target == T::None ? caster.pos : target;
            Zone zone;
            zone.cells = zoneCells(z, centre);
            if (zone.cells.empty()) break;
            zone.id = m_nextZone++;
            zone.ability = def.id;
            zone.kind = z.zone;
            zone.ownerIsPlayer = slot.isPlayer;
            zone.ownerIndex = slot.stackIndex;
            zone.roundsLeft = z.rounds;
            zone.spreadChance = def.spreadChance;
            zone.stopsWalk = z.stopsWalk;
            zone.onEnter = z.onEnter;
            zone.affectsAll = z.affectsAll;
            zone.onStart = z.onStart;
            zone.damage = z.damage;
            zone.condition = z.condition;
            zone.conditionRounds = z.conditionRounds;
            CombatEvent ev;
            ev.type         = CombatEvent::Type::ZonePlaced;
            ev.isPlayer     = slot.isPlayer;
            ev.stackIndex   = slot.stackIndex;
            ev.abilityId    = def.id;
            ev.obstacleKind = zone.kind;
            ev.zoneId       = zone.id;
            ev.to           = centre;
            ev.path         = zone.cells;
            ev.turns        = zone.roundsLeft;
            ev.damage       = zone.damage;
            m_events.push_back(ev);
            m_zones.push_back(std::move(zone));
            break;
        }
        case E::Push:
        case E::Pull: {
            if (subject < 0) break;
            CombatUnit& moved = (subjectSide ? m_player : m_enemy).stacks[subject];
            const bool pull = e.type == E::Pull;
            const auto path = shovePath(caster.pos, moved, e.distance, pull);
            if (path.empty()) break;
            CombatEvent ev;
            ev.type         = CombatEvent::Type::UnitShoved;
            ev.isPlayer     = subjectSide;
            ev.stackIndex   = subject;
            ev.abilityId    = def.id;
            ev.from         = moved.pos;
            ev.to           = path.back();
            ev.path         = path;
            ev.pull         = pull;
            ev.how          = pull ? "pull" : "push";
            // Short of the distance, unless a pull simply brought it next to the caster.
            ev.stoppedShort = static_cast<int>(path.size()) < e.distance
                              && !(pull && path.back().distanceTo(caster.pos) == 1);
            m_events.push_back(ev);
            moved.pos = path.back();
            if (!m_zones.empty()) forcedThroughZones(subjectSide, subject, ev.from, path);
            rollIce(subjectSide, subject, def, cleared);
            break;
        }
        case E::Slide: {
            CombatUnit* moved = subjectUnit();
            if (slid || !dest || !moved) break;
            slid = true;
            const auto path = slidePath(*moved, *dest, slideReach(def, level));
            if (path.empty()) break;
            const HexCoord from = moved->pos;
            shoved(subjectSide, subject, from, *dest, path, "slide");
            moved->pos = *dest;
            forcedThroughZones(subjectSide, subject, from, path);
            break;
        }
        case E::Swap: {
            CombatUnit* other = subjectUnit();
            if (!other || caster.isDead() || other == &caster) break;
            const HexCoord a = caster.pos, b = other->pos;
            shoved(slot.isPlayer, slot.stackIndex, a, b, {b}, "swap");
            shoved(subjectSide, subject, b, a, {a}, "swap");
            caster.pos = b;
            other->pos = a;
            forcedThroughZones(slot.isPlayer, slot.stackIndex, a, {b});
            forcedThroughZones(subjectSide, subject, b, {a});
            break;
        }
        case E::StepIn: {
            if (caster.isDead() || caster.pos.distanceTo(subjectStart) != 1 || blockedHexes(&caster).count(subjectStart)) break;
            const HexCoord from = caster.pos;
            shoved(slot.isPlayer, slot.stackIndex, from, subjectStart, {subjectStart}, "step_in");
            caster.pos = subjectStart;
            forcedThroughZones(slot.isPlayer, slot.stackIndex, from, {subjectStart});
            break;
        }
        case E::FreeStep: {
            if (caster.isDead()) break;
            const auto& own = slot.isPlayer ? m_player.stacks : m_enemy.stacks;
            for (int i = 0; i < static_cast<int>(own.size()); ++i) {
                if (i == slot.stackIndex || own[i].isDead() || own[i].pos.distanceTo(caster.pos) > e.radius) continue;
                const int distance = std::min(e.distance, own[i].effectiveMove());
                if (distance <= 0) continue;
                auto it = std::find_if(m_freeSteps.begin(), m_freeSteps.end(), [&](const FreeStep& f) { return f.stackIndex == i; });
                if (it == m_freeSteps.end()) m_freeSteps.push_back({i, distance});
                else it->distance = std::max(it->distance, distance);
            }
            break;
        }
        case E::PlaceObstacle:
            for (const HexCoord& cell : obstacleCells(e, target)) {
                m_obstacles.push_back({cell, e.obstacle, e.opaque, e.hp, e.hp, false});
                CombatEvent ev;
                ev.type         = CombatEvent::Type::ObstaclePlaced;
                ev.isPlayer     = slot.isPlayer;
                ev.stackIndex   = slot.stackIndex;
                ev.abilityId    = def.id;
                ev.to           = cell;
                ev.obstacleKind = e.obstacle;
                ev.remaining    = e.hp;
                m_events.push_back(ev);
            }
            break;
        case E::IceBolt: {
            auto* victim = subjectUnit();
            if (!victim) break;
            const int damage = victim->afterIceResistance(e.damage);
            if (damage > 0 && hitStack(subjectSide, subject, damage, false, &caster)) break;
            rollIce(subjectSide, subject, def, cleared);
            break;
        }
        case E::Scatter: {
            const auto pattern = scatter(e, target);
            int face = pattern.faces == 1 ? 1 : std::uniform_int_distribution<int>(1, pattern.faces)(m_rng);
            for (const auto& landing : pattern.landings) {
                face -= landing.weight;
                if (face > 0) continue;
                m_events[usedAt].impact = landing.centre;
                m_events[usedAt].path = landing.cells;
                m_events[usedAt].success = !landing.cells.empty();
                for (auto* army : {&m_player, &m_enemy}) {
                    for (auto& stack : army->stacks) {
                        if (stack.isDead()) continue;
                        const int damage = pattern.damageAt(landing, stack.pos);
                        if (damage) hitStack(stack.isPlayer, stack.battleIndex, damage, false, &caster);
                    }
                }
                break;
            }
            break;
        }
        case E::ClearObstacle: {
            auto it = std::find_if(m_obstacles.begin(), m_obstacles.end(), [&](const Obstacle& o) { return o.cell == target; });
            if (it == m_obstacles.end()) break;
            CombatEvent ev;
            ev.type         = CombatEvent::Type::ObstacleCleared;
            ev.isPlayer     = slot.isPlayer;
            ev.stackIndex   = slot.stackIndex;
            ev.abilityId    = def.id;
            ev.to           = target;
            ev.obstacleKind = it->kind;
            m_events.push_back(ev);
            m_obstacles.erase(it);
            break;
        }
        case E::RideBy:
        case E::DoubleEngagement:
        case E::IceBurst:
        case E::Charge:
        case E::Chain:  // resolved as part of the blow, before retaliation
        case E::Aura:
        case E::FrostSweep:
        case E::BloodFrenzy:
        case E::Infestation:
        case E::ScentOfBlood:
        case E::PredatoryRush:
        case E::FeedingStride:
        case E::OpportunityStrike:
            break;   // always in effect: never part of an active ability
        }
    }
}

// ── Zones ─────────────────────────────────────────────────────────────────────

bool CombatEngine::zonesAgainst(bool isPlayer, bool entering) const {
    for (const auto& z : m_zones)
        if (z.affects(isPlayer) && (!entering || z.onEnter)) return true;
    return false;
}

std::vector<std::pair<int, int>> CombatEngine::zoneEntries(bool side, HexCoord from, const std::vector<HexCoord>& path) const {
    std::vector<std::pair<int, int>> out;
    for (int zi = 0; zi < static_cast<int>(m_zones.size()); ++zi) {
        const Zone& z = m_zones[zi];
        if (!z.onEnter || !z.affects(side)) continue;
        HexCoord last = from;
        for (int k = 0; k < static_cast<int>(path.size()); ++k) {
            if (z.has(path[k]) && !z.has(last)) { out.push_back({k, zi}); break; }
            last = path[k];
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    return out;
}

CombatEngine::Hazard CombatEngine::hazardAlong(bool isPlayer, HexCoord from, const std::vector<HexCoord>& path) const {
    Hazard h;
    for (const auto& [step, zi] : zoneEntries(isPlayer, from, path)) {
        h.damage += m_zones[zi].damage;
        h.conditions |= m_zones[zi].condition;
        ++h.triggers;
    }
    return h;
}

CombatEngine::Hazard CombatEngine::hazardAt(bool isPlayer, HexCoord at) const {
    Hazard h;
    for (const auto& z : m_zones)
        if (z.onStart && z.affects(isPlayer) && z.has(at)) {
            h.damage += z.damage;
            h.conditions |= z.condition;
            ++h.triggers;
        }
    return h;
}

std::vector<HexCoord> CombatEngine::routeTo(HexCoord to, int distance) const {
    if (isOver()) return {};
    if (m_frenzy && (distance < 0 || distance > frenzyMove())) distance = frenzyMove();
    return routeFor(activeUnit(), to, distance);
}

CombatEngine::Hazard CombatEngine::walkHazard(HexCoord to) const {
    if (isOver() || !zonesAgainst(activeUnit().isPlayer, true) || to == activeUnit().pos) return {};
    return hazardAlong(activeUnit().isPlayer, activeUnit().pos, routeTo(to));
}

std::vector<HexCoord> CombatEngine::routeFor(const CombatUnit& unit, HexCoord to, int distance) const {
    if (distance < 0) distance = unit.effectiveMove();
    if (unit.flies()) {
        if (unit.pos.distanceTo(to) > distance || !m_map.inBounds(to) || blockedHexes().count(to)) return {};
        return {to};   // only the landing can set off a ground hazard
    }
    std::vector<HexCoord> plain = walkTo(unit, to);
    if (plain.empty() || m_zones.empty() || zoneEntries(unit.isPlayer, unit.pos, plain).empty()) return plain;
    // Fewest zones set off, then the fewest steps, within its move (or the
    // shortest way, if that is longer): a search by steps taken.
    const int cap = std::max(static_cast<int>(plain.size()), distance);
    const std::unordered_set<HexCoord> blocked = blockedHexes(&unit);
    auto entering = [&](HexCoord a, HexCoord b) {
        int n = 0;
        for (const auto& z : m_zones) n += z.onEnter && z.affects(unit.isPlayer) && z.has(b) && !z.has(a);
        return n;
    };
    std::vector<std::vector<HexCoord>> order(cap + 1);
    std::vector<std::unordered_map<HexCoord, std::pair<int, int>>> best(cap + 1);   // hex -> (zones, previous)
    order[0].push_back(unit.pos);
    best[0][unit.pos] = {0, -1};
    for (int s = 0; s < cap; ++s)
        for (int k = 0; k < static_cast<int>(order[s].size()); ++k) {
            const HexCoord h = order[s][k];
            if (stopsWalk(unit, h)) continue;
            const int cost = best[s][h].first;
            for (int dir = 0; dir < 6; ++dir) {
                const HexCoord n = h.neighbor(dir);
                if (!m_map.inBounds(n) || blocked.count(n)) continue;
                const int c = cost + entering(h, n);
                auto it = best[s + 1].find(n);
                if (it == best[s + 1].end()) { best[s + 1][n] = {c, k}; order[s + 1].push_back(n); }
                else if (c < it->second.first) it->second = {c, k};
            }
        }
    int steps = -1, fewest = INT_MAX;
    for (int s = 1; s <= cap; ++s) {
        auto it = best[s].find(to);
        if (it != best[s].end() && it->second.first < fewest) { fewest = it->second.first; steps = s; }
    }
    if (steps < 0) return plain;
    std::vector<HexCoord> path;
    HexCoord h = to;
    for (int s = steps; s >= 1; --s) {
        path.push_back(h);
        h = order[s - 1][best[s][h].second];
    }
    std::reverse(path.begin(), path.end());
    return path;
}

bool CombatEngine::triggerZone(const Zone& zone, bool side, int index, HexCoord at, bool startOfTurn) {
    CombatUnit& unit = (side ? m_player : m_enemy).stacks[index];
    if (unit.isDead()) return false;
    CombatEvent ev;
    ev.type         = CombatEvent::Type::ZoneTriggered;
    ev.isPlayer     = side;
    ev.stackIndex   = index;
    ev.abilityId    = zone.ability;
    ev.obstacleKind = zone.kind;
    ev.zoneId       = zone.id;
    ev.to           = at;
    const bool elemental = zone.kind == "fire" || zone.kind == "venom_gas" || zone.kind == "death_cloud";
    const auto ward = unit.statusMods();
    const int protection = zone.kind == "fire" ? ward.fireResist : zone.kind == "venom_gas" ? ward.poisonResist : 0;
    ev.damage       = elemental ? unit.resisted(zone.damage, protection) : zone.damage;
    for (unsigned bit : kControlConditions)
        if (zone.condition & bit) ev.condition += std::string(ev.condition.empty() ? "" : ",") + conditionName(bit);
    m_events.push_back(ev);
    std::cout << "[CombatEngine] " << unit.type->name << " sets off the " << zone.kind << "\n";
    if (ev.damage > 0 && hitStack(side, index, ev.damage, false, nullptr)) return false;
    std::vector<const CombatUnit*> cleared;
    for (unsigned bit : kControlConditions)
        if (zone.condition & bit)
            landCondition(side, index, zone.ability, bit, bit == kPoisoned ? kPoisonTurns : zone.conditionRounds, cleared,
                          startOfTurn ? std::optional<bool>(false) : std::nullopt);
    return !unit.isDead();
}

bool CombatEngine::forcedThroughZones(bool side, int index, HexCoord from, const std::vector<HexCoord>& path) {
    if (m_zones.empty() || path.empty()) return true;
    CombatUnit& unit = (side ? m_player : m_enemy).stacks[index];
    const HexCoord end = unit.pos;
    for (const auto& [step, zi] : zoneEntries(side, from, path)) {
        const Zone zone = m_zones[zi];
        unit.pos = path[step];
        if (!triggerZone(zone, side, index, path[step], false)) { refreshAuras(); return false; }
    }
    unit.pos = end;
    refreshAuras();
    return true;
}

// Each guard gets its own reaction against each opposing stack. A pass through
// the ring counts even if the route ends outside. Free steps and forced moves
// never ask for these reactions.
std::vector<CombatEngine::EntryStrike> CombatEngine::entryStrikes(
        HexCoord to, const std::vector<HexCoord>& path) const {
    std::vector<EntryStrike> strikes;
    const auto slot = currentTurn();
    const auto& guards = slot.isPlayer ? m_enemy.stacks : m_player.stacks;
    std::vector<HexCoord> preview;
    for (int i = 0; i < static_cast<int>(guards.size()); ++i) {
        const auto& guard = guards[i];
        if (guard.isDead()) continue;
        for (size_t j = 0; j < guard.statuses.size(); ++j) {
            const auto& st = guard.statuses[j];
            if (!st.entryStrikePct) continue;
            const auto& hit = st.struckThisRound;
            if (std::find(hit.begin(), hit.end(), slot.stackIndex) != hit.end()) continue;
            // Do not pathfind for every AI candidate when no guard is active.
            if (path.empty() && preview.empty()) preview = routeTo(to);
            const auto& steps = path.empty() ? preview : path;
            int distance = activeUnit().pos.distanceTo(guard.pos);
            for (int step = 0; step < static_cast<int>(steps.size()); ++step) {
                const int next = steps[step].distanceTo(guard.pos);
                if (distance > 1 && next == 1) {
                    strikes.push_back({step, i, j});
                    break;
                }
                distance = next;
            }
        }
    }
    std::stable_sort(strikes.begin(), strikes.end(),
                     [](auto a, auto b) { return a.step < b.step; });
    return strikes;
}

static int entryDamage(int damage, int pct) {
    return std::max(1, int(static_cast<int64_t>(damage) * pct / 100));
}

bool CombatEngine::resolveEntryStrike(const EntryStrike& strike) {
    const auto slot = currentTurn();
    auto& guard = (slot.isPlayer ? m_enemy : m_player).stacks[strike.guard];
    if (guard.isDead()) return true;
    auto& status = guard.statuses[strike.status];
    status.struckThisRound.push_back(slot.stackIndex);
    CombatEvent blow;
    blow.type = CombatEvent::Type::UnitAttacked;
    blow.isPlayer = !slot.isPlayer;
    blow.stackIndex = strike.guard;
    blow.targetIsPlayer = slot.isPlayer;
    blow.targetIndex = slot.stackIndex;
    blow.abilityId = status.id;
    blow.isOpportunity = true;
    m_events.push_back(blow);
    int damage = calcDamage(guard, activeUnit(), m_rng, true);
    if (meleePenalty(guard)) damage /= 2;
    return !hitStack(slot.isPlayer, slot.stackIndex, entryDamage(damage, status.entryStrikePct), true, &guard);
}

bool CombatEngine::walkThroughZones(bool side, int index, HexCoord from, const std::vector<HexCoord>& path,
                                    bool freeStep, const std::vector<EntryStrike>& strikes) {
    CombatUnit& unit = (side ? m_player : m_enemy).stacks[index];
    const auto entries = zoneEntries(side, from, path);
    size_t start = 0;
    HexCoord at = from;
    auto walk = [&](size_t last) {   // the steps start..last
        CombatEvent ev;
        ev.type       = CombatEvent::Type::UnitMoved;
        ev.isPlayer   = side;
        ev.stackIndex = index;
        ev.from       = at;
        ev.to         = path[last];
        ev.path.assign(path.begin() + start, path.begin() + last + 1);
        ev.freeStep   = freeStep;
        m_events.push_back(ev);
        unit.pos = at = path[last];
        start = last + 1;
        refreshAuras();
    };
    // Resolve hazards at the actual entry hex, before the next step or attack.
    size_t k = 0, j = 0;
    while (k < entries.size() || j < strikes.size()) {
        const int step = std::min(k < entries.size() ? entries[k].first : INT_MAX,
                                  j < strikes.size() ? strikes[j].step : INT_MAX);
        walk(step);
        for (; k < entries.size() && entries[k].first == step; ++k) {
            const Zone zone = m_zones[entries[k].second];
            if (!triggerZone(zone, side, index, path[step], false)) { refreshAuras(); return false; }
        }
        for (; j < strikes.size() && strikes[j].step == step; ++j)
            if (!resolveEntryStrike(strikes[j])) return false;
    }
    if (start < path.size()) walk(path.size() - 1);
    return true;
}

bool CombatEngine::startTurnHazards(const TurnSlot& slot) {
    CombatUnit& unit = (slot.isPlayer ? m_player : m_enemy).stacks[slot.stackIndex];
    // Tick once before exposure can refresh the dose. Count future ticks, even
    // after leaving the cloud, independently of ordinary end-of-turn effects.
    if (unit.hasCondition(kPoisoned)) {
        CombatEvent tick;
        tick.type = CombatEvent::Type::PoisonTick;
        tick.isPlayer = slot.isPlayer;
        tick.stackIndex = slot.stackIndex;
        tick.damage = unit.resisted(kPoisonDamage, unit.statusMods().poisonResist);
        m_events.push_back(tick);
        for (auto& st : unit.statuses)
            if (st.conditions & kPoisoned) --st.turns;
        unit.statuses.erase(std::remove_if(unit.statuses.begin(), unit.statuses.end(),
            [](const CombatUnit::Status& st) { return st.turns <= 0; }), unit.statuses.end());
        if (hitStack(slot.isPlayer, slot.stackIndex, tick.damage, false, nullptr)) return false;
    }
    for (size_t zi = 0; zi < m_zones.size(); ++zi) {
        const Zone zone = m_zones[zi];
        if (!zone.onStart || !zone.affects(slot.isPlayer) || !zone.has(unit.pos)) continue;
        if (!triggerZone(zone, slot.isPlayer, slot.stackIndex, unit.pos, true)) return false;
    }
    return true;
}

void CombatEngine::ageZones() {
    for (auto it = m_zones.begin(); it != m_zones.end();) {
        if (it->extended) {
            it->cells.pop_back();
            it->extended = false;
        }
        if (it->spreadChance && it->roundsLeft > 0) {
            const int roll = std::uniform_int_distribution<int>(0, 199)(m_rng);
            const int chance = it->spreadChance;
            it->spreadChance = 0;
            if (roll < 2 * chance) {
                const int dir = roll < chance ? -1 : 1;
                HexCoord cell = it->cells.front();
                while (it->has(cell)) cell.r += dir;
                const bool burning = std::any_of(m_zones.begin(), m_zones.end(),
                    [&](const Zone& z) { return z.kind == "fire" && z.has(cell); });
                if (m_map.inBounds(cell) && !blockedHexes().count(cell) && !burning) {
                    it->cells.push_back(cell);
                    it->extended = true;
                }
            }
        }
        if (it->roundsLeft > 0) { --it->roundsLeft; ++it; continue; }
        CombatEvent ev;
        ev.type         = CombatEvent::Type::ZoneExpired;
        ev.isPlayer     = it->ownerIsPlayer;
        ev.stackIndex   = it->ownerIndex;
        ev.abilityId    = it->ability;
        ev.obstacleKind = it->kind;
        ev.zoneId       = it->id;
        ev.path         = it->cells;
        m_events.push_back(ev);
        it = m_zones.erase(it);
    }
}

// ── Free steps ────────────────────────────────────────────────────────────────

std::vector<HexCoord> CombatEngine::freeStepTargets(int stackIndex) const {
    for (const auto& f : m_freeSteps)
        if (f.stackIndex == stackIndex)
            return reachableFor((m_freeStepSide ? m_player : m_enemy).stacks[stackIndex], f.distance);
    return {};
}

bool CombatEngine::doFreeStep(int stackIndex, HexCoord to) {
    auto it = std::find_if(m_freeSteps.begin(), m_freeSteps.end(), [&](const FreeStep& f) { return f.stackIndex == stackIndex; });
    if (it == m_freeSteps.end()) return false;
    const auto targets = freeStepTargets(stackIndex);
    if (std::find(targets.begin(), targets.end(), to) == targets.end()) return false;
    const CombatUnit& unit = (m_freeStepSide ? m_player : m_enemy).stacks[stackIndex];
    const int distance = it->distance;
    // Round enemy zones if a way as short as the step allows does; else the shortest.
    std::vector<HexCoord> path = routeFor(unit, to, distance);
    if (path.empty() || static_cast<int>(path.size()) > distance) return false;
    m_freeSteps.erase(it);
    walkThroughZones(m_freeStepSide, stackIndex, unit.pos, path, true);
    if (m_freeSteps.empty()) finishFreeSteps();
    return true;
}

void CombatEngine::endFreeSteps() {
    if (m_freeSteps.empty()) return;
    m_freeSteps.clear();
    finishFreeSteps();
}

void CombatEngine::finishFreeSteps() {
    refreshAuras();
    if (m_freeStepsEndTurn) advance();
    else checkWinCondition();
}

bool CombatEngine::canAttack(int targetIndex) const {
    if (isOver() || hasPendingSteps()) return false;
    const CombatUnit& actor = activeUnit();
    const auto& enemies = actor.isPlayer ? m_enemy.stacks : m_player.stacks;
    if (targetIndex < 0 || targetIndex >= static_cast<int>(enemies.size())) return false;
    if (enemies[targetIndex].isDead()) return false;
    if (canShoot(actor) && !actor.type->hasAbility("mounted_archery"))
        return clearTerrainSight(actor.pos, enemies[targetIndex].pos);
    return !attackHexesFor(targetIndex).empty();
}

AttackPreview CombatEngine::previewAttack(int targetIndex) const {
    if (!canAttack(targetIndex)) return {};
    return previewAttack(targetIndex, bestAttackHex(targetIndex));
}

AttackPreview CombatEngine::previewAttack(int targetIndex, HexCoord from) const {
    if (!canAttackFrom(from, targetIndex)) return {};
    return previewAttackUnchecked(targetIndex, from);
}

AttackPreview CombatEngine::previewAttackUnchecked(int targetIndex, HexCoord from, StrikeMode mode, const AbilityDef* skill) const {
    AttackPreview p;
    if (isOver()) return p;
    CombatUnit actor = activeUnit();
    actor.pos = from;
    const auto& enemies = actor.isPlayer ? m_enemy.stacks : m_player.stacks;
    if (targetIndex < 0 || targetIndex >= static_cast<int>(enemies.size())
        || enemies[targetIndex].isDead()) return p;
    std::vector<CombatUnit> friends = actor.isPlayer ? m_player.stacks : m_enemy.stacks;
    const int self = currentTurn().stackIndex;
    friends[self].pos = from;
    {   // the auras it would stand in there
        const StatMods aura = aurasAt(actor.isPlayer, self, from);
        actor.auraBonus = aura.defense; actor.auraAttack = aura.attack;
        actor.auraSpeed = aura.speed;   actor.auraDamagePct = aura.damagePct;
        actor.auraDoubleStrikePct = aura.doubleStrikePct;
    }
    const CombatUnit& target = enemies[targetIndex];

    // A companion's bodyguard takes half of a melee blow (rounded down).
    auto split = [](DamageRange& d, DamageRange& guard) {
        guard = {d.min / 2, d.max / 2, d.avg / 2};
        d = {d.min - guard.min, d.max - guard.max, d.avg - guard.avg};
    };

    p.valid  = true;
    // Engaged at `from`? (the previewed actor already stands there)
    bool engaged = false;
    for (const auto& f : enemies) engaged |= !f.isDead() && f.pos.distanceTo(from) == 1;
    const bool bolt = mode == StrikeMode::Normal && actor.type->hasAbility("storm_bolt") && stormReach(from, target.pos);
    p.ranged = bolt || mode == StrikeMode::Shot
               || (mode == StrikeMode::Normal && actor.type->isRanged() && actor.shotsLeft > 0 && !engaged
                   && actor.pos.distanceTo(target.pos) > 1);
    p.pinned = !p.ranged && isFlanked(target, friends);
    p.damage = damageRange(actor, target, false, !p.ranged);
    p.ancestralMark = target.ancestralMark(&actor);
    p.collisionPct = collisionBonus(skill, from, target);
    p.chargePct = p.collisionPct;
    if (skill && skill->has(AbilityEffect::Type::Charge))
        p.chargePct += chargeBonus(skill, m_walked + int(routeTo(from).size()), p.pinned);
    const int pct = 50 * (int(p.pinned) + int(p.ancestralMark)) + p.chargePct;
    if (pct) p.damage = {comboDamage(p.damage.min, pct), comboDamage(p.damage.max, pct), p.damage.avg * (100 + pct) / 100.};
    if (skill && (skill->has(AbilityEffect::Type::Chain) || skill->has(AbilityEffect::Type::IceBurst)))
        p.secondary = secondaryHits(actor, targetIndex, *skill);
    else if (!p.ranged)
        if (const auto* sweep = actor.abilityWithEffect(AbilityEffect::Type::FrostSweep))
            p.secondary = secondaryHits(actor, targetIndex, *sweep);
    if (actor.type->hasAbility("lone_wolf") && fightsAlone(friends, self, from))
        p.damage = {loneWolfDamage(p.damage.min), loneWolfDamage(p.damage.max), p.damage.avg * 1.25};
    p.comboPct = comboPct(actor, p.ranged, target.conditions(), target.mark() != nullptr);
    if (!p.ranged && actor.canRush(target) && target.infested) p.comboPct += CombatUnit::kHuntBonus;
    if (p.comboPct)
        p.damage = {comboDamage(p.damage.min, p.comboPct), comboDamage(p.damage.max, p.comboPct),
                    p.damage.avg * (100 + p.comboPct) / 100.0};
    if (!p.ranged && actor.type->hasAbility("charge")) {
        const int walked = m_walked + (from == activeUnit().pos ? 0 : static_cast<int>(routeTo(from).size()));
        const int pct = 100 + chargePct(walked);
        p.damage = {p.damage.min * pct / 100, p.damage.max * pct / 100, p.damage.avg * pct / 100.0};
    }
    p.blocked = p.ranged && !bolt && !hasLineOfSight(from, target.pos, &activeUnit());
    if (p.ranged) {
        const int distance = from.distanceTo(target.pos);
        p.rangePct = shotPercent(distance);
        p.damage = shotDamage(p.damage, distance, p.blocked);
    } else if (meleePenalty(actor))
        p.damage = {std::max(1, p.damage.min / 2), std::max(1, p.damage.max / 2), std::max(1.0, p.damage.avg / 2)};
    if (m_frenzy) {
        const int low = frenzyDamage(p.damage.min), high = frenzyDamage(p.damage.max);
        p.damage = {low, high, std::clamp(p.damage.avg * m_frenzy->effects.front().strikePct / 100., double(low), double(high))};
    }
    p.guarded = !p.ranged && bodyguardFor(enemies, targetIndex) >= 0;
    if (p.guarded) split(p.damage, p.guardDamage);
    p.killsMin = killsFor(target, p.damage.min);
    p.killsMax = killsFor(target, p.damage.max);

    if (!m_frenzy && !p.ranged && p.killsMin < target.count) p.doubleStrikePct = actor.auraDoubleStrikePct;

    const bool canRetaliate = !p.ranged && !p.pinned && !target.hasRetaliated
                              && !actor.type->hasAbility("no_retaliation");
    // Retaliation only happens if the target survives; the low roll leaves the most alive.
    if (canRetaliate && p.killsMin < target.count) {
        p.retaliation = true;
        CombatUnit strongest = target;   // survivors after the low roll
        applyDamage(strongest, p.damage.min);
        CombatUnit weakest = target;     // survivors after the high roll
        applyDamage(weakest, p.damage.max);
        CombatUnit expected = target;
        applyDamage(expected, static_cast<int>(p.damage.avg));
        DamageRange hi = meleeRange(strongest, actor);
        DamageRange lo = weakest.isDead() ? DamageRange{} : meleeRange(weakest, actor);
        DamageRange mid = expected.isDead() ? DamageRange{} : meleeRange(expected, actor);
        p.retaliationDamage.min = lo.min;
        p.retaliationDamage.max = hi.max;
        p.retaliationDamage.avg = mid.avg;
        p.retaliationGuarded = bodyguardFor(friends, self) >= 0;
        if (p.retaliationGuarded) {
            DamageRange ignored;
            split(p.retaliationDamage, ignored);
        }
        p.retKillsMin = killsFor(actor, lo.min);
        p.retKillsMax = killsFor(actor, hi.max);
    }
    return p;
}

// ── SC XP ─────────────────────────────────────────────────────────────────────

void CombatEngine::awardScXp(CombatUnit& unit, const TurnSlot& slot, int amount) {
    if (!unit.isSpecialCharacter || !unit.scDef || amount <= 0) return;
    if (m_pendingChoice) return;  // pause XP while waiting for a branch choice

    unit.scXp += amount;

    CombatEvent xpEv;
    xpEv.type       = CombatEvent::Type::ScXpGained;
    xpEv.isPlayer   = slot.isPlayer;
    xpEv.stackIndex = slot.stackIndex;
    xpEv.xpAmount   = amount;
    m_events.push_back(xpEv);

    processLevelUps(unit, slot);
}

void CombatEngine::processLevelUps(CombatUnit& unit, const TurnSlot& slot) {
    while (unit.scLevel < unit.scDef->maxLevel
           && unit.scXp >= unit.scDef->xpThresholds[unit.scLevel - 1]) {
        ++unit.scLevel;

        // Always: heal on level-up (SCDef-level, branch-independent).
        unit.hpLeft = std::min(unit.hpLeft + unit.scDef->levelUpHeal,
                               unit.type->hitPoints);

        // Walk tree nodes for this level; apply auto effects or emit a choice.
        bool hasChoice = false;
        for (const auto& node : unit.scDef->tree) {
            if (node.level != unit.scLevel) continue;
            if (!nodePassesBranchGate(node, unit)) continue;

            if (!node.choices.empty()) {
                // Choice point — emit event and pause further level-up.
                CombatEvent choiceEv;
                choiceEv.type          = CombatEvent::Type::ScChoicePending;
                choiceEv.isPlayer      = slot.isPlayer;
                choiceEv.stackIndex    = slot.stackIndex;
                choiceEv.choiceLevel   = unit.scLevel;
                choiceEv.branchOptions = node.choices;
                m_events.push_back(choiceEv);

                m_pendingChoice         = true;
                m_pendingChoiceIsPlayer = slot.isPlayer;
                m_pendingChoiceStackIdx = slot.stackIndex;
                hasChoice = true;
                break;
            }

            applyNodeEffects(unit, node.autoEffects);
        }

        // Emit ScLevelUp after applying effects (or before choice UI).
        CombatEvent lvEv;
        lvEv.type       = CombatEvent::Type::ScLevelUp;
        lvEv.isPlayer   = slot.isPlayer;
        lvEv.stackIndex = slot.stackIndex;
        lvEv.newLevel   = unit.scLevel;
        m_events.push_back(lvEv);

        std::cout << "[CombatEngine] " << unit.type->name
                  << " reached level " << unit.scLevel << "!\n";

        if (hasChoice) break;  // resume after resolveScChoice()
    }
}

void CombatEngine::resolveScChoice(bool isPlayer, int stackIdx, const std::string& branchId) {
    if (!m_pendingChoice
        || isPlayer != m_pendingChoiceIsPlayer
        || stackIdx != m_pendingChoiceStackIdx) return;

    auto& stacks = isPlayer ? m_player.stacks : m_enemy.stacks;
    if (stackIdx < 0 || stackIdx >= static_cast<int>(stacks.size())) return;
    CombatUnit& unit = stacks[stackIdx];
    if (!unit.scDef) return;

    for (const auto& node : unit.scDef->tree) {
        if (node.level != unit.scLevel || node.choices.empty()) continue;
        if (!nodePassesBranchGate(node, unit)) continue;

        for (const auto& opt : node.choices) {
            if (opt.id != branchId) continue;
            unit.scChosenBranches[unit.scLevel] = branchId;
            applyNodeEffects(unit, opt.effects);
            std::cout << "[CombatEngine] " << unit.type->name
                      << " chose \"" << opt.name
                      << "\" at level " << unit.scLevel << "\n";
            break;
        }
        break;
    }

    m_pendingChoice = false;

    // Resume level-up loop in case XP crossed more than one threshold.
    TurnSlot slot { isPlayer, stackIdx };
    processLevelUps(unit, slot);
}

void CombatEngine::applyNodeEffects(CombatUnit& unit,
                                    const std::vector<NodeEffect>& effects) {
    for (const auto& ef : effects) {
        if (ef.type == "stat_mod") {
            if      (ef.key == "attack")  unit.attackBonus  += ef.value;
            else if (ef.key == "defense") unit.defenseBonus += ef.value;
            else if (ef.key == "hp")      unit.hpLeft = std::min(
                                              unit.hpLeft + ef.value, unit.type->hitPoints);
            else if (ef.key == "speed")   unit.speedBonus   += ef.value;
            else                          unit.scExtraStats[ef.key] += ef.value;
        } else if (ef.type == "unlock") {
            auto& ul = unit.scUnlocked;
            if (std::find(ul.begin(), ul.end(), ef.key) == ul.end())
                ul.push_back(ef.key);
        } else if (ef.type == "passive") {
            std::string tag = "passive:" + ef.key + ":" + std::to_string(ef.value);
            auto& ul = unit.scUnlocked;
            if (std::find(ul.begin(), ul.end(), tag) == ul.end())
                ul.push_back(tag);
        } else if (ef.type == "aura_mod") {
            unit.scExtraStats[ef.key] += ef.value;
        } else {
            std::cout << "[CombatEngine] Unknown NodeEffect type: \"" << ef.type << "\"\n";
        }
    }
}

bool CombatEngine::nodePassesBranchGate(const SCLevelNode& node,
                                         const CombatUnit& unit) const {
    if (node.requiresBranch.empty()) return true;
    for (const auto& [level, branchId] : unit.scChosenBranches)
        if (branchId == node.requiresBranch) return true;
    return false;
}

void CombatEngine::teleportUnit(bool isPlayer, int stackIdx, HexCoord pos) {
    auto& stacks = isPlayer ? m_player.stacks : m_enemy.stacks;
    if (stackIdx >= 0 && stackIdx < static_cast<int>(stacks.size()))
        stacks[stackIdx].pos = pos;
    refreshAuras();
}

// static
void CombatEngine::applyDamage(CombatUnit& target, int damage) {
    while (damage > 0 && !target.isDead()) {
        if (damage >= target.hpLeft) {
            damage -= target.hpLeft;
            target.count--;
            target.hpLeft = (target.count > 0) ? target.maxHp() : 0;
        } else {
            target.hpLeft -= damage;
            break;
        }
    }
}

bool CombatEngine::hitStack(bool targetIsPlayer, int targetIndex, int damage, bool melee,
                            const CombatUnit* striker) {
    auto& stacks = targetIsPlayer ? m_player.stacks : m_enemy.stacks;
    CombatUnit& target = stacks[targetIndex];
    auto emitDamage = [&](int index, int amount, int before, bool guard) {
        if (amount > 0) m_lastDamageRound = m_round;
        CombatEvent ev;
        ev.type       = CombatEvent::Type::UnitDamaged;
        ev.isPlayer   = targetIsPlayer;
        ev.stackIndex = index;
        ev.damage     = amount;
        ev.kills      = before - stacks[index].count;
        ev.remaining  = stacks[index].count;
        ev.bodyguard  = guard;
        m_events.push_back(ev);
        if (stacks[index].isDead()) {
            CombatEvent died;
            died.type       = CombatEvent::Type::UnitDied;
            died.isPlayer   = targetIsPlayer;
            died.stackIndex = index;
            m_events.push_back(died);

            if (stacks[index].hasEffect(AbilityEffect::Type::ScentOfBlood))
                clearScentFrom(targetIsPlayer, index);
            // Consume triggers on a fallen enemy stack, even from a zone or
            // retaliation. Nearby feeders refresh the same short-lived status.
            const auto& foes = (targetIsPlayer ? m_enemy : m_player).stacks;
            for (const auto& feeder : foes) {
                if (feeder.isDead() || !feeder.type->hasAbility("consume")
                    || feeder.pos.distanceTo(stacks[index].pos) != 1) continue;
                AbilityDef consume;
                consume.id = "consume";
                AbilityEffect bonus;
                bonus.rounds = 1;
                bonus.mods.attack = 3;
                if (feeder.hasEffect(AbilityEffect::Type::FeedingStride)) bonus.mods.move = 1;
                std::vector<const CombatUnit*> cleared;
                landStatus(!targetIsPlayer, feeder.battleIndex, consume, bonus, cleared);
            }
        }
    };
    auto& received = targetIsPlayer ? m_stats.player : m_stats.enemy;
    if (received.size() < stacks.size()) received.resize(stacks.size());
    // A companion's bodyguard steps into half of any melee blow.
    const int guard = melee ? bodyguardFor(stacks, targetIndex) : -1;
    int hpLost = 0, kills = 0;
    if (guard >= 0) {
        const int share = damage / 2;
        damage -= share;
        const int before = stacks[guard].count, hpBefore = stacks[guard].totalHp();
        applyDamage(stacks[guard], share);
        received[guard].damageTaken += hpBefore - stacks[guard].totalHp();
        hpLost += hpBefore - stacks[guard].totalHp();
        kills  += before - stacks[guard].count;
        emitDamage(guard, share, before, true);
        maybeBite(striker, targetIsPlayer, guard);
    }
    const int before = target.count, hpBefore = target.totalHp();
    applyDamage(target, damage);
    received[targetIndex].damageTaken += hpBefore - target.totalHp();
    hpLost += hpBefore - target.totalHp();
    kills  += before - target.count;
    recordHit(striker, targetIsPlayer, hpLost, kills);
    emitDamage(targetIndex, damage, before, false);
    maybeBite(striker, targetIsPlayer, targetIndex);
    if (guard >= 0 && stacks[guard].isDead()) refreshAuras();
    if (target.isDead()) refreshAuras();
    return target.isDead();
}

void CombatEngine::recordHit(const CombatUnit* striker, bool targetIsPlayer, int hpLost, int kills) {
    if (!striker) return;
    auto& own = targetIsPlayer ? m_enemy.stacks : m_player.stacks;   // the striker's side
    auto& rows = targetIsPlayer ? m_stats.enemy : m_stats.player;
    // Find the striker by address (equality is defined across arrays; subtracting
    // pointers into different vectors is not). Not found = a mad stack striking
    // its own side, which is not credited.
    int index = -1;
    for (int i = 0; i < static_cast<int>(own.size()); ++i)
        if (&own[i] == striker) { index = i; break; }
    if (index < 0) return;
    if (index >= static_cast<int>(rows.size())) rows.resize(own.size());
    StackStats& row = rows[index];
    row.damage += hpLost;
    row.kills  += kills;
    row.biggestHit = std::max(row.biggestHit, hpLost);
    (targetIsPlayer ? m_stats.enemyDamage : m_stats.playerDamage) += hpLost;
    if (hpLost > m_stats.maxHit.amount) m_stats.maxHit = {hpLost, !targetIsPlayer, index};
}

std::vector<BattleLoss> CombatEngine::losses(bool isPlayer) const {
    const auto& stacks = isPlayer ? m_player.stacks : m_enemy.stacks;
    const auto& rows = isPlayer ? m_stats.player : m_stats.enemy;
    std::vector<BattleLoss> out;
    for (int i = 0; i < static_cast<int>(stacks.size()) && i < static_cast<int>(rows.size()); ++i) {
        const int lost = rows[i].startCount - std::max(0, stacks[i].count);
        if (lost <= 0) continue;
        auto it = std::find_if(out.begin(), out.end(),
                               [&](const BattleLoss& l) { return l.unitId == stacks[i].type->id; });
        if (it == out.end()) out.push_back({stacks[i].type->id, lost, stacks[i].isSpecialCharacter});
        else it->count += lost;
    }
    return out;
}

bool CombatEngine::arrive(HexCoord to, const std::vector<HexCoord>& path) {
    TurnSlot& slot = m_queue[m_turn];
    CombatUnit& actor = slot.isPlayer ? m_player.stacks[slot.stackIndex]
                                      : m_enemy.stacks[slot.stackIndex];
    const HexCoord from = actor.pos;
    auto& shooters = slot.isPlayer ? m_enemy.stacks : m_player.stacks;
    // Guardians strike first, as the stack turns its back to step away.
    for (int i : opportunityStrikers(to, path)) {
        CombatUnit& g = shooters[i];
        g.hasReacted = true;
        CombatEvent blow;
        blow.type           = CombatEvent::Type::UnitAttacked;
        blow.isPlayer       = !slot.isPlayer;
        blow.stackIndex     = i;
        blow.targetIsPlayer = slot.isPlayer;
        blow.targetIndex    = slot.stackIndex;
        blow.isOpportunity  = true;
        m_events.push_back(blow);
        int damage = calcDamage(g, actor, m_rng, true);
        if (meleePenalty(g)) damage /= 2;
        if (hitStack(slot.isPlayer, slot.stackIndex, std::max(1, damage), true, &g)) return false;   // cut down mid-step
    }
    // Who may react is judged before the mover arrives (it may end up adjacent).
    std::vector<int> ready;
    for (int i = 0; i < static_cast<int>(shooters.size()); ++i) {
        const CombatUnit& s = shooters[i];
        if (!s.isDead() && hasReadiedShot(s) && canShoot(s) && !s.hasReacted
            && s.pos.distanceTo(to) < s.pos.distanceTo(from) && clearTerrainSight(s.pos, to)) ready.push_back(i);
    }
    // Routed around the stacks as they stand now (and round enemy zones if it can).
    const std::vector<HexCoord> route = path.empty() ? routeTo(to) : path;
    m_walked += static_cast<int>(route.size());
    const auto strikes = entryStrikes(to, route);
    if (!strikes.empty() || (!m_zones.empty() && !zoneEntries(slot.isPlayer, from, route).empty())) {
        m_thisTurn.moved = true;
        if (!walkThroughZones(slot.isPlayer, slot.stackIndex, from, route, false, strikes)) return false;
    } else {
        CombatEvent ev;
        ev.type       = CombatEvent::Type::UnitMoved;
        ev.isPlayer   = slot.isPlayer;
        ev.stackIndex = slot.stackIndex;
        ev.from       = from;
        ev.to         = to;
        ev.path       = route;
        m_events.push_back(ev);
        actor.pos = to;
        m_thisTurn.moved = true;
        refreshAuras();
    }

    for (int i : ready) {
        if (actor.isDead()) break;
        CombatUnit& s = shooters[i];
        const bool blocked = !hasLineOfSight(s.pos, to);
        --s.shotsLeft;
        s.hasReacted = true;
        CombatEvent shot;
        shot.type           = CombatEvent::Type::UnitAttacked;
        shot.isPlayer       = !slot.isPlayer;
        shot.stackIndex     = i;
        shot.targetIsPlayer = slot.isPlayer;
        shot.targetIndex    = slot.stackIndex;
        shot.blockedShot    = blocked;
        shot.isReaction     = true;
        m_events.push_back(shot);
        int damage = static_cast<int>(calcDamage(s, actor, m_rng) * kReactionFactor);
        damage = shotDamage(damage, s.pos.distanceTo(to), blocked);
        hitStack(slot.isPlayer, slot.stackIndex, std::max(1, damage), false, &s);
    }
    return !actor.isDead();
}

std::vector<int> CombatEngine::opportunityStrikers(HexCoord to, const std::vector<HexCoord>& route) const {
    std::vector<int> out;
    if (isOver()) return out;
    const CombatUnit& actor = activeUnit();
    const auto& foes = actor.isPlayer ? m_enemy.stacks : m_player.stacks;
    std::vector<HexCoord> steps{actor.pos};
    if (route.empty()) steps.push_back(to);
    else for (const HexCoord& h : route) if (h != steps.back()) steps.push_back(h);
    for (int i = 0; i < static_cast<int>(foes.size()); ++i) {
        const CombatUnit& g = foes[i];
        if (g.isDead() || !hasOpportunityStrike(g) || g.hasReacted) continue;
        for (size_t k = 1; k < steps.size(); ++k)
            if (g.pos.distanceTo(steps[k - 1]) == 1 && g.pos.distanceTo(steps[k]) > 1) { out.push_back(i); break; }
    }
    return out;
}

std::vector<CombatEngine::ReactionPreview> CombatEngine::reactionsTo(HexCoord to) const {
    std::vector<ReactionPreview> out;
    if (isOver()) return out;
    const CombatUnit& actor = activeUnit();
    const auto& shooters = actor.isPlayer ? m_enemy.stacks : m_player.stacks;
    for (int i : opportunityStrikers(to)) {
        ReactionPreview r;
        r.shooter     = i;
        r.opportunity = true;
        r.damage      = meleeRange(shooters[i], actor);
        out.push_back(r);
    }
    for (const auto& strike : entryStrikes(to, {})) {
        const auto& guard = shooters[strike.guard];
        const int pct = guard.statuses[strike.status].entryStrikePct;
        const auto d = meleeRange(guard, actor);
        ReactionPreview r;
        r.shooter = strike.guard;
        r.opportunity = true;
        r.damage = {entryDamage(d.min, pct), entryDamage(d.max, pct), std::max(1.0, d.avg * pct / 100)};
        out.push_back(r);
    }
    for (int i = 0; i < static_cast<int>(shooters.size()); ++i) {
        const CombatUnit& s = shooters[i];
        if (s.isDead() || !hasReadiedShot(s) || !canShoot(s) || s.hasReacted) continue;
        if (s.pos.distanceTo(to) >= s.pos.distanceTo(actor.pos) || !clearTerrainSight(s.pos, to)) continue;
        CombatUnit moved = actor;
        moved.pos = to;
        ReactionPreview r;
        r.shooter = i;
        r.blocked = !hasLineOfSight(s.pos, to, &actor);
        DamageRange d = damageRange(s, moved);
        r.damage = shotDamage({int(d.min * kReactionFactor), int(d.max * kReactionFactor), d.avg * kReactionFactor},
                              s.pos.distanceTo(to), r.blocked);
        out.push_back(r);
    }
    return out;
}

bool CombatEngine::hasLineOfSight(HexCoord from, HexCoord to, const CombatUnit* mover) const {
    std::unordered_set<HexCoord> occupied;
    for (const auto& o : m_obstacles) if (o.opaque) occupied.insert(o.cell);
    for (const auto* army : {&m_player, &m_enemy})
        for (const auto& s : army->stacks)
            if (!s.isDead() && &s != mover) occupied.insert(s.pos);
    for (int nudge : {1, -1}) {
        const auto line = from.lineTo(to, nudge);
        bool clear = true;
        for (size_t i = 1; i + 1 < line.size() && clear; ++i)
            clear = !occupied.count(line[i]);
        if (clear) return true;
    }
    return false;
}

StatMods CombatEngine::aurasAt(bool isPlayer, int self, HexCoord pos) const {
    StatPool pool;
    for (bool side : {true, false}) {
        const auto& stacks = side ? m_player.stacks : m_enemy.stacks;
        for (int j = 0; j < static_cast<int>(stacks.size()); ++j) {
            const CombatUnit& s = stacks[j];
            if (s.isDead()) continue;
            for (const AbilityDef* ability : s.abilities) {
                if (ability->kind != AbilityDef::Kind::Aura) continue;
                for (const AbilityEffect& e : ability->effects) {
                    if (e.type != AbilityEffect::Type::Aura || s.scLevel < e.minLevel) continue;
                    const bool reaches = e.foes ? side != isPlayer : (side == isPlayer && j != self);
                    if (reaches && s.pos.distanceTo(pos) <= e.radius) pool.add(e.mods);
                }
            }
        }
    }
    StatMods out = pool.total();
    // Shield wall: its own trait, beside the auras (they do not take its place).
    const auto& own = isPlayer ? m_player.stacks : m_enemy.stacks;
    if (self >= 0 && self < static_cast<int>(own.size()) && own[self].type->hasAbility("shield_wall"))
        for (int j = 0; j < static_cast<int>(own.size()); ++j)
            if (j != self && !own[j].isDead() && own[j].pos.distanceTo(pos) == 1) { out.defense += kShieldWall; break; }
    return out;
}

int CombatEngine::bodyguardFor(const std::vector<CombatUnit>& friends, int self) {
    if (self < 0 || self >= static_cast<int>(friends.size())) return -1;
    const CombatUnit& ward = friends[self];
    if (!ward.isSpecialCharacter || ward.isDead()) return -1;
    int best = -1, bestHp = 0;
    for (int j = 0; j < static_cast<int>(friends.size()); ++j) {
        const CombatUnit& s = friends[j];
        if (j == self || s.isDead() || s.isSpecialCharacter || s.pos.distanceTo(ward.pos) != 1) continue;
        if (s.totalHp() > bestHp) { bestHp = s.totalHp(); best = j; }
    }
    return best;
}

void CombatEngine::clearScentFrom(bool player, int source) {
    for (auto& prey : (player ? m_enemy : m_player).stacks) {
        auto& list = prey.statuses;
        list.erase(std::remove_if(list.begin(), list.end(), [source](const auto& st) {
            return st.scentSource == source;
        }), list.end());
    }
}

void CombatEngine::refreshAuras() {
    for (auto* army : {&m_player, &m_enemy})
        for (int i = 0; i < static_cast<int>(army->stacks.size()); ++i) {
            CombatUnit& unit = army->stacks[i];
            const StatMods aura = aurasAt(army == &m_player, i, unit.pos);
            unit.auraBonus = aura.defense; unit.auraAttack = aura.attack;
            unit.auraSpeed = aura.speed;   unit.auraDamagePct = aura.damagePct;
            unit.auraDoubleStrikePct = aura.doubleStrikePct;
            const auto& foes = unit.isPlayer ? m_enemy.stacks : m_player.stacks;
            unit.infested = std::any_of(foes.begin(), foes.end(), [&](const CombatUnit& enemy) {
                return !enemy.isDead() && enemy.pos.distanceTo(unit.pos) == 1 &&
                       enemy.hasEffect(AbilityEffect::Type::Infestation);
            });
        }
}

std::vector<int> CombatEngine::threatsTo(bool isPlayer, int index) const {
    std::vector<int> out;
    const auto& own = isPlayer ? m_player.stacks : m_enemy.stacks;
    const auto& foes = isPlayer ? m_enemy.stacks : m_player.stacks;
    if (index < 0 || index >= static_cast<int>(own.size()) || own[index].isDead()) return out;
    const HexCoord at = own[index].pos;
    for (int i = 0; i < static_cast<int>(foes.size()); ++i) {
        const CombatUnit& f = foes[i];
        if (f.isDead()) continue;
        // A shooter counts only with a clear line: a blocked shot is half a threat.
        bool reaches = (canShoot(f) && hasLineOfSight(f.pos, at)) || f.pos.distanceTo(at) == 1;
        if (!reaches)
            for (const HexCoord& h : reachableFor(f, f.canRush(own[index]) ? f.rushMove() : f.effectiveMove()))
                if (h.distanceTo(at) == 1) { reaches = true; break; }
        if (reaches) out.push_back(i);
    }
    return out;
}

std::vector<HexCoord> CombatEngine::stonewallCells() const {
    std::vector<HexCoord> cells;
    if (isOver() || !activeUnit().type->hasAbility("stonewall")) return cells;
    const auto occupied = blockedHexes();
    for (int dr : {-1, 1}) {
        auto h = activeUnit().pos;
        h.r += dr;
        if (m_map.inBounds(h) && !occupied.count(h)) cells.push_back(h);
    }
    return cells;
}

void CombatEngine::expirePillars() {
    for (auto it = m_obstacles.begin(); it != m_obstacles.end();) {
        const auto owner = it->pillarOwner;
        if (owner.stackIndex < 0) { ++it; continue; }
        const auto& guard = (owner.isPlayer ? m_player : m_enemy).stacks[owner.stackIndex];
        if (!guard.isDead() && &guard != &activeUnit()) { ++it; continue; }
        CombatEvent ev;
        ev.type = CombatEvent::Type::ObstacleCleared;
        ev.isPlayer = owner.isPlayer;
        ev.stackIndex = owner.stackIndex;
        ev.abilityId = "stonewall";
        ev.to = it->cell;
        ev.obstacleKind = it->kind;
        m_events.push_back(ev);
        it = m_obstacles.erase(it);
    }
}

void CombatEngine::doDefend() {
    if (hasPendingSteps()) return;
    if (hasPendingFrenzy()) { endFrenzy(); return; }
    TurnSlot& slot = m_queue[m_turn];
    CombatUnit& actor = slot.isPlayer ? m_player.stacks[slot.stackIndex]
                                      : m_enemy.stacks[slot.stackIndex];
    actor.isDefending = true;
    std::cout << "[CombatEngine] " << actor.type->name << " defends\n";

    CombatEvent ev;
    ev.type       = CombatEvent::Type::UnitDefended;
    ev.isPlayer   = slot.isPlayer;
    ev.stackIndex = slot.stackIndex;
    m_events.push_back(ev);
    for (auto cell : stonewallCells()) {
        m_obstacles.push_back({cell, "pillar"});
        m_obstacles.back().pillarOwner = slot;
        ev.type = CombatEvent::Type::ObstaclePlaced;
        ev.to = cell;
        ev.abilityId = "stonewall";
        ev.obstacleKind = "pillar";
        m_events.push_back(ev);
    }

    advance();
}

void CombatEngine::doRetreat() {
    if (isOver()) return;
    m_frenzy = nullptr;
    std::cout << "[CombatEngine] Player retreats\n";
    m_result = CombatResult::Retreated;

    CombatEvent ev;
    ev.type   = CombatEvent::Type::BattleEnded;
    ev.result = CombatResult::Retreated;
    m_events.push_back(ev);
}

void CombatEngine::doEnemyConcede() {
    if (isOver()) return;
    m_frenzy = nullptr;
    std::cout << "[CombatEngine] " << m_enemy.ownerName << " concedes\n";
    m_result = CombatResult::PlayerWon;
    m_enemyConceded = true;
    CombatEvent ev;
    ev.type   = CombatEvent::Type::BattleEnded;
    ev.result = CombatResult::PlayerWon;
    m_events.push_back(ev);
}

std::vector<CombatEvent> CombatEngine::drainEvents() {
    std::vector<CombatEvent> out;
    out.swap(m_events);
    return out;
}

// ── Turn advancement ──────────────────────────────────────────────────────────

bool CombatEngine::setOpeningOrder(const std::vector<int>& playerStacks, int limit) {
    if (isOver() || battleStarted() || static_cast<int>(playerStacks.size()) > limit) return false;
    std::vector<TurnSlot> first;
    for (int i : playerStacks) {
        if (i < 0 || i >= static_cast<int>(m_player.stacks.size()) || m_player.stacks[i].isDead()) return false;
        for (const auto& f : first) if (f.stackIndex == i) return false;
        first.push_back({true, i});
    }
    std::vector<TurnSlot> rest;
    for (const auto& slot : m_queue) {
        bool chosen = false;
        for (const auto& f : first) chosen = chosen || (slot.isPlayer && slot.stackIndex == f.stackIndex);
        if (!chosen) rest.push_back(slot);
    }
    const TurnSlot before = m_queue[m_turn];
    m_queue = first;
    m_queue.insert(m_queue.end(), rest.begin(), rest.end());
    const TurnSlot& now = m_queue[0];
    if (now.isPlayer != before.isPlayer || now.stackIndex != before.stackIndex) {
        // The opening turn's experience goes to whoever actually opens.
        CombatUnit& opener = now.isPlayer ? m_player.stacks[now.stackIndex] : m_enemy.stacks[now.stackIndex];
        awardScXp(opener, m_queue[0], opener.perTurnXp);
        (before.isPlayer ? m_player : m_enemy).stacks[before.stackIndex].mad = false;   // it has not started its turn
        rollMadness(m_queue[0]);
    }
    return true;
}

void CombatEngine::advance() {
    if (isOver()) return;
    m_frenzy = nullptr;
    {   // the record of the turn that ends here (the winning blow's too)
        const auto& slot = currentTurn();
        m_thisTurn.serial     = m_lastTurn.serial + 1;
        m_thisTurn.isPlayer   = slot.isPlayer;
        m_thisTurn.stackIndex = slot.stackIndex;
        m_thisTurn.mad        = (slot.isPlayer ? m_player : m_enemy).stacks[slot.stackIndex].mad;
        m_lastTurn = std::move(m_thisTurn);
        m_thisTurn = TurnRecord{};
        m_walked = 0;
    }

    checkWinCondition();
    if (isOver()) return;

    const auto completed = currentTurn();
    auto& actor = (completed.isPlayer ? m_player : m_enemy).stacks[completed.stackIndex];
    // Its statuses count one turn down (one cast on this very turn does not);
    // so do its abilities' cooldowns.
    for (auto& status : actor.statuses) {
        if (status.scentSource >= 0 || status.entryStrikePct || (status.conditions & kPoisoned)) continue;
        if (status.fresh) status.fresh = false;
        else --status.turns;
    }
    actor.statuses.erase(std::remove_if(actor.statuses.begin(), actor.statuses.end(),
                                        [](const CombatUnit::Status& st) { return st.turns <= 0; }), actor.statuses.end());
    for (int& left : actor.cooldowns) if (left > 0) --left;
    actor.mad = false;   // madness lasts one turn
    ++m_turn;

    for (;;) {
        // Skip any stacks that died mid-round (retaliation, splash, etc.)
        while (m_turn < static_cast<int>(m_queue.size())) {
            const TurnSlot& s = m_queue[m_turn];
            const CombatUnit& u = s.isPlayer ? m_player.stacks[s.stackIndex]
                                             : m_enemy.stacks[s.stackIndex];
            if (!u.isDead()) break;
            ++m_turn;
        }

        if (m_turn >= static_cast<int>(m_queue.size())) {
            // All living stacks have acted — start next round
            ++m_round;
            m_turn = 0;

            for (auto* army : {&m_player, &m_enemy}) {
                for (auto& s : army->stacks) {
                    s.hasRetaliated = s.hasReacted = s.hasPunished = false;
                    auto& list = s.statuses;
                    for (auto& st : list) {
                        if (!st.entryStrikePct) continue;
                        st.struckThisRound.clear();
                        --st.turns;
                    }
                    list.erase(std::remove_if(list.begin(), list.end(), [](const auto& st) {
                        return st.entryStrikePct && st.turns <= 0;
                    }), list.end());
                }
            }

            ageZones();
            buildQueue();
            std::cout << "[CombatEngine] --- Round " << m_round << " ---\n";
        }
        expirePillars();
        if (activeUnit().hasEffect(AbilityEffect::Type::ScentOfBlood))
            clearScentFrom(currentTurn().isPlayer, currentTurn().stackIndex);
        // A lethal poison or zone tick costs the stack its turn.
        if (startTurnHazards(m_queue[m_turn])) break;
        checkWinCondition();
        if (isOver()) return;
        ++m_turn;
    }

    // Per-turn XP for the newly active SC (fires each time a unit becomes active,
    // including the first turn of each round after queue rebuild).
    if (!isOver()) {
        TurnSlot& newSlot = m_queue[m_turn];
        CombatUnit& newActive = newSlot.isPlayer ? m_player.stacks[newSlot.stackIndex]
                                                 : m_enemy.stacks[newSlot.stackIndex];
        newActive.isDefending = false;   // a defensive stance lasts until the stack's next turn (HoMM3)
        awardScXp(newActive, newSlot, newActive.perTurnXp);
        rollMadness(newSlot);
    }
}

// ── Private ───────────────────────────────────────────────────────────────────

void CombatEngine::placeArmies() {
    // Companions take the zone's first hexes (on the field: the back line,
    // centre outwards).  Troops then wall them in — the free zone hexes around
    // a companion, front ones (nearest the other side's zone) first — and fill
    // the rest of the zone in its order.
    // The enemy side looks around its companions in the image of the player's
    // direction order (FieldSymmetry), so two like armies on a symmetric layout
    // stand as each other's images.
    const int width = m_map.width();
    auto place = [width](CombatArmy& army, const std::vector<HexCoord>& spawns, const std::vector<HexCoord>& foeZone, bool imaged) {
        auto front = [&](HexCoord h) {
            int d = INT_MAX;
            for (const HexCoord& f : foeZone) d = std::min(d, h.distanceTo(f));
            return d;
        };
        std::vector<HexCoord> taken;
        size_t next = 0;
        for (auto& s : army.stacks)
            if (s.isSpecialCharacter && next < spawns.size()) taken.push_back(s.pos = spawns[next++]);
        std::vector<HexCoord> order;
        auto add = [&](HexCoord h) {
            if (std::find(spawns.begin(), spawns.end(), h) == spawns.end()) return;   // not a deployment hex
            if (std::find(taken.begin(), taken.end(), h) != taken.end()) return;
            if (std::find(order.begin(), order.end(), h) != order.end()) return;
            order.push_back(h);
        };
        std::vector<HexCoord> around;
        for (const HexCoord& c : taken)
            for (int dir = 0; dir < 6; ++dir) around.push_back(c.neighbor(imaged ? FieldSymmetry::imageDir(width, dir) : dir));
        std::stable_sort(around.begin(), around.end(), [&](HexCoord a, HexCoord b) {
            return front(a) < front(b);   // front first
        });
        for (const HexCoord& h : around) add(h);
        for (const HexCoord& h : spawns) add(h);
        size_t k = 0;
        for (auto& s : army.stacks)
            if (!s.isSpecialCharacter && k < order.size()) s.pos = order[k++];
    };
    place(m_player, m_playerZone, m_enemyZone, false);
    place(m_enemy, m_enemyZone, m_playerZone, true);
}

void CombatEngine::buildQueue() {
    m_queue.clear();

    for (int i = 0; i < static_cast<int>(m_player.stacks.size()); ++i)
        if (!m_player.stacks[i].isDead())
            m_queue.push_back({ true, i });

    for (int i = 0; i < static_cast<int>(m_enemy.stacks.size()); ++i)
        if (!m_enemy.stacks[i].isDead())
            m_queue.push_back({ false, i });

    // Higher speed + battle roll acts first; ties between the sides go by the
    // round's coin (tiesGoToPlayer), ties within a side by army order.
    const bool playerTies = tiesGoToPlayer(m_round);
    std::stable_sort(m_queue.begin(), m_queue.end(),
        [&](const TurnSlot& a, const TurnSlot& b) {
            const CombatUnit& ua = a.isPlayer ? m_player.stacks[a.stackIndex]
                                              : m_enemy.stacks[a.stackIndex];
            const CombatUnit& ub = b.isPlayer ? m_player.stacks[b.stackIndex]
                                              : m_enemy.stacks[b.stackIndex];
            // An ambush (or a surprise of our own): one whole side opens round one.
            if (m_round == 1 && a.isPlayer != b.isPlayer && m_firstMove != CombatLayout::FirstMove::Normal)
                return a.isPlayer == (m_firstMove == CombatLayout::FirstMove::PlayerFirst);
            int sa = ua.initiativeScore();
            int sb = ub.initiativeScore();
            if (sa != sb) return sa > sb;
            return a.isPlayer != b.isPlayer && a.isPlayer == playerTies;
        });
}

void CombatEngine::checkWinCondition() {
    if (m_enemy.allDead()) {
        m_result = CombatResult::PlayerWon;
        std::cout << "[CombatEngine] " << m_player.ownerName << " wins!\n";
        CombatEvent ev;
        ev.type   = CombatEvent::Type::BattleEnded;
        ev.result = CombatResult::PlayerWon;
        m_events.push_back(ev);
    } else if (m_player.allDead()) {
        m_result = CombatResult::EnemyWon;
        std::cout << "[CombatEngine] " << m_enemy.ownerName << " wins!\n";
        CombatEvent ev;
        ev.type   = CombatEvent::Type::BattleEnded;
        ev.result = CombatResult::EnemyWon;
        m_events.push_back(ev);
    }
}
