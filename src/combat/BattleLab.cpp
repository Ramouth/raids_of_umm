#include "Skirmish.h"
#include "BattleLab.h"
#include "CombatAI.h"
#include "CombatEngine.h"
#include "core/ResourceManager.h"
#include <algorithm>
#include <cmath>
#include <iostream>

namespace {
constexpr int kTurnCap = 4000;        // turns before a battle counts as unfinished
constexpr int kInitiativeDie = 6;     // as CombatSession's battles

// The engine narrates every blow on std::cout; a bench of thousands of battles does not.
struct Quiet {
    std::ios::iostate was = std::cout.rdstate();
    Quiet()  { std::cout.setstate(std::ios::failbit); }
    ~Quiet() { std::cout.clear(was); }
};
}

std::optional<bool> BattleLab::playOne(const ResourceManager& resources, const CombatArmy& a, const CombatArmy& b,
                                       const CombatLayout& layout, uint32_t seed, int* rounds,
                                       bool* playerLostSpecial, bool* enemyLostSpecial) {
    Quiet quiet;
    CombatEngine engine(a, b, kInitiativeDie, seed, layout, &resources.abilities());
    for (int n = 0; n < kTurnCap && !engine.isOver(); ++n) CombatAI::takeTurn(engine);
    if (rounds) *rounds = engine.roundNumber();
    auto lostSpecial = [](const CombatArmy& army) {
        for (const auto& u : army.stacks) if (u.isSpecialCharacter && u.isDead()) return true;
        return false;
    };
    if (playerLostSpecial) *playerLostSpecial = lostSpecial(engine.playerArmy());
    if (enemyLostSpecial)  *enemyLostSpecial  = lostSpecial(engine.enemyArmy());
    if (!engine.isOver()) return std::nullopt;
    return engine.result() == CombatResult::PlayerWon;
}

MatchTally BattleLab::playMatch(const ResourceManager& resources, const ArmySpec& a, const ArmySpec& b,
                                const CombatLayout& layout, int runs, uint32_t seed, std::string* error) {
    MatchTally tally;
    CombatArmy player, enemy;
    if (auto e = buildArmy(a, resources, true, player))  { if (error) *error = *e; return tally; }
    if (auto e = buildArmy(b, resources, false, enemy))  { if (error) *error = *e; return tally; }
    for (int i = 0; i < runs; ++i) {
        int rounds = 0;
        bool fell = false;
        const auto won = playOne(resources, player, enemy, layout, seed + static_cast<uint32_t>(i), &rounds, &fell);
        ++tally.runs;
        tally.rounds += rounds;
        tally.specialFell += fell;
        if (!won) ++tally.unfinished;
        else if (*won) ++tally.wins;
        else ++tally.losses;
    }
    return tally;
}

SideSwap BattleLab::playBothSides(const ResourceManager& resources, const ArmySpec& a, const ArmySpec& b,
                                  const CombatLayout& layout, int runs, uint32_t seed, std::string* error) {
    SideSwap out;
    std::string problem;
    out.asPlayer = playMatch(resources, a, b, layout, runs, seed, &problem);
    if (!problem.empty()) { if (error) *error = problem; return out; }
    // The same games with the zones exchanged, told from A's side again.
    // (played one by one here: the tally is A's, and A is the enemy army this time)
    CombatArmy player, enemy;
    if (auto e = buildArmy(b, resources, true, player))  { if (error) *error = *e; return out; }
    if (auto e = buildArmy(a, resources, false, enemy))  { if (error) *error = *e; return out; }
    for (int i = 0; i < runs; ++i) {
        int rounds = 0;
        bool fell = false;
        const auto won = playOne(resources, player, enemy, layout, seed + static_cast<uint32_t>(i), &rounds, nullptr, &fell);
        ++out.asEnemy.runs;
        out.asEnemy.rounds += rounds;
        out.asEnemy.specialFell += fell;
        if (!won) ++out.asEnemy.unfinished;
        else if (*won) ++out.asEnemy.losses;
        else ++out.asEnemy.wins;
    }
    return out;
}

AbilityTally BattleLab::abilityUse(const ResourceManager& resources, const ArmySpec& a, const ArmySpec& b,
                                   const CombatLayout& layout, int runs, uint32_t seed, std::string* error) {
    AbilityTally tally;
    CombatArmy player, enemy;
    if (auto e = buildArmy(a, resources, true, player))  { if (error) *error = *e; return tally; }
    if (auto e = buildArmy(b, resources, false, enemy))  { if (error) *error = *e; return tally; }
    Quiet quiet;
    for (int i = 0; i < runs; ++i) {
        CombatEngine engine(player, enemy, kInitiativeDie, seed + static_cast<uint32_t>(i), layout, &resources.abilities());
        for (const CombatArmy* army : {&engine.playerArmy(), &engine.enemyArmy()})
            for (const auto& u : army->stacks)
                for (const AbilityDef* def : u.abilities)
                    if (def->kind == AbilityDef::Kind::Active) tally.byId[def->id];
        std::map<std::string, bool> usedBy[2];
        for (int n = 0; n < kTurnCap && !engine.isOver(); ++n) {
            const CombatUnit& actor = engine.activeUnit();
            const int side = actor.isPlayer ? 0 : 1;
            // What stood in the way of each active ability this turn, before the AI plays it.
            std::map<std::string, int AbilityUse::*> reason;
            std::vector<CombatAI::Candidate> scored;
            bool haveScores = false;
            for (size_t k = 0; k < actor.abilities.size(); ++k) {
                const AbilityDef* def = actor.abilities[k];
                if (def->kind != AbilityDef::Kind::Active) continue;
                ++tally.byId[def->id].turns;
                if (actor.cooldowns[k] > 0 || actor.spent[k]) { reason[def->id] = &AbilityUse::onCooldown; continue; }
                if (!engine.abilityBlocked(def->id).empty()) { reason[def->id] = &AbilityUse::engaged; continue; }
                if (engine.abilityTargets(def->id).empty()) { reason[def->id] = &AbilityUse::noTarget; continue; }
                if (!haveScores) { scored = CombatAI::scoreActions(engine); haveScores = true; }
                bool candidate = false;
                for (const auto& c : scored) candidate = candidate || c.ability == def->id;
                reason[def->id] = candidate ? &AbilityUse::outscored : &AbilityUse::worthless;
            }
            CombatAI::takeTurn(engine);
            for (const CombatEvent& ev : engine.drainEvents()) {
                if (ev.type != CombatEvent::Type::AbilityUsed) continue;
                ++tally.byId[ev.abilityId].uses[ev.isPlayer ? 0 : 1];
                usedBy[ev.isPlayer ? 0 : 1][ev.abilityId] = true;
                if (ev.isPlayer == (side == 0)) reason.erase(ev.abilityId);
            }
            for (const auto& [id, why] : reason) ++(tally.byId[id].*why);
        }
        for (int side = 0; side < 2; ++side)
            for (const auto& [id, used] : usedBy[side]) tally.byId[id].battles[side] += used;
        ++tally.battles;
    }
    return tally;
}

ArmySpec BattleLab::withExtraGold(const ResourceManager& resources, const ArmySpec& base, int gold, int* spent) {
    ArmySpec out = base;
    double total = 0;
    auto price = [&](const ArmyPiece& p) {
        const UnitType* u = p.special() ? nullptr : resources.unit(p.id);
        return u ? Skirmish::stackCost(*u, 1) : 0;
    };
    for (const auto& p : base.pieces) total += double(price(p)) * p.count;
    int used = 0;
    if (total > 0 && gold > 0) {
        // Each stack's share in whole troops, then the change on whatever it still
        // buys, dearest first: within one of the cheapest troop of `gold`.
        for (auto& p : out.pieces) {
            const int each = price(p);
            if (each <= 0) continue;
            const int more = static_cast<int>(gold * (each * p.count / total) / each);
            p.count += more;
            used += more * each;
        }
        std::vector<ArmyPiece*> dearest;
        for (auto& p : out.pieces) if (price(p) > 0) dearest.push_back(&p);
        std::stable_sort(dearest.begin(), dearest.end(), [&](const ArmyPiece* a, const ArmyPiece* b) { return price(*a) > price(*b); });
        for (ArmyPiece* p : dearest) {
            const int more = (gold - used) / price(*p);
            p->count += more;
            used += more * price(*p);
        }
    }
    if (spent) *spent = used;
    return out;
}

WorthResult BattleLab::worth(const ResourceManager& resources, const ArmySpec& base, const ArmyPiece& character,
                             const CombatLayout& layout, int runs, uint32_t seed, std::string* error) {
    WorthResult out;
    ArmySpec with = base;
    with.pieces.push_back(character);
    std::string problem;
    // The character's side against the base army grown by `gold`.
    auto rate = [&](int gold, int* spent) {
        const ArmySpec foe = withExtraGold(resources, base, gold, spent);
        const SideSwap played = playBothSides(resources, with, foe, layout, runs, seed, &problem);
        out.battles += 2 * runs;
        return played.combined();
    };
    int spent = 0;
    double at = rate(0, &spent);
    if (!problem.empty()) { if (error) *error = problem; return out; }
    out.opponent = base;
    out.winRate = at;
    if (at <= 0.5) return out;   // no better than the troops alone: worth nothing (or less)

    // Grow the other side until it wins, then halve the gap.
    int lo = 0, hi = std::max(100, base.gold(resources) / 4);
    double loRate = at, hiRate = 1;
    const int cap = std::max(1000, base.gold(resources) * 8);
    for (;;) {
        hiRate = rate(hi, &spent);
        if (hiRate <= 0.5 || hi >= cap) break;
        lo = hi; loRate = hiRate;
        hi *= 2;
    }
    if (hiRate > 0.5) {   // never matched
        out.gold = spent; out.winRate = hiRate; out.bounded = false;
        out.opponent = withExtraGold(resources, base, hi);
        return out;
    }
    int cheapest = 0;   // a gap below one of the cheapest troops cannot be told apart
    for (const auto& p : base.pieces)
        if (const UnitType* u = p.special() ? nullptr : resources.unit(p.id); u && Skirmish::stackCost(*u, 1) > 0)
            cheapest = cheapest ? std::min(cheapest, Skirmish::stackCost(*u, 1)) : Skirmish::stackCost(*u, 1);
    for (int step = 0; step < 12 && hi - lo > std::max(1, cheapest); ++step) {
        const int mid = (lo + hi) / 2;
        const double midRate = rate(mid, &spent);
        if (midRate > 0.5) { lo = mid; loRate = midRate; }
        else               { hi = mid; hiRate = midRate; }
    }
    // Between the last army it beat and the first it did not, by where 50% falls.
    const double span = loRate - hiRate;
    const int gold = span > 1e-9 ? lo + static_cast<int>(std::lround((hi - lo) * (loRate - 0.5) / span)) : (lo + hi) / 2;
    out.opponent = withExtraGold(resources, base, gold, &spent);
    out.gold = spent;
    out.winRate = std::abs(loRate - 0.5) < std::abs(hiRate - 0.5) ? loRate : hiRate;
    return out;
}
