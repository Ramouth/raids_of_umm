// test_control.cpp — control after D&D 4e (docs/special_characters.md, Ability.h):
// conditions, marks, zones, slides, swaps, attacks with riders,
// encounter powers and free steps, as data in this file's own ability book,
// and how the battle computer scores them.
//
// Every ability here is granted by hand to a plain troop stack (abilities work
// on any stack), on a 13 x 7 open field, fixed initiative (speed alone; ties go
// to the player side), seed 7.
#include "test_runner.h"
#include "combat/Ability.h"
#include "core/ResourceManager.h"
#include "combat/CombatAI.h"
#include "combat/CombatEngine.h"
#include <algorithm>
#include <deque>

namespace {

const char* kControl = R"json({"abilities": [
  {"id": "slow_it", "name": "Slow", "kind": "active", "targeting": "enemy",
   "effects": [{"type": "condition", "condition": "slowed"}]},
  {"id": "daze_it", "name": "Daze", "kind": "active", "targeting": "enemy",
   "effects": [{"type": "condition", "condition": "dazed"}]},
  {"id": "weaken_it", "name": "Weaken", "kind": "active", "targeting": "enemy",
   "effects": [{"type": "condition", "condition": "weakened"}]},
  {"id": "roots", "name": "Grasping Roots", "kind": "active", "targeting": "enemy", "encounter": true,
   "effects": [{"type": "condition", "condition": "immobilized"}]},
  {"id": "taunt", "name": "Taunt", "kind": "active", "targeting": "none",
   "effects": [{"type": "mark", "around": "caster", "radius": 1}]},
  {"id": "challenge", "name": "Challenge", "kind": "active", "targeting": "enemy", "attack": "strike",
   "effects": [{"type": "mark"}]},
  {"id": "lucky_challenge", "name": "Lucky Challenge", "kind": "active", "targeting": "enemy", "attack": "strike",
   "roll": {"die": 6, "success": 4}, "effects": [{"type": "mark"}, {"type": "condition", "condition": "slowed"}]},
  {"id": "caltrops", "name": "Caltrops", "kind": "active", "targeting": "hex", "encounter": true,
   "effects": [{"type": "zone", "zone": "caltrops", "shape": "line", "length": 3, "rounds": 2,
                "on_enter": true, "damage": 7, "condition": "slowed"}]},
  {"id": "fire_pots", "name": "Fire Pots", "kind": "active", "targeting": "hex", "range": 6,
   "effects": [{"type": "zone", "zone": "fire", "rounds": 1, "on_start": true, "damage": 9},
               {"type": "zone", "zone": "fire", "damage": 5, "min_level": 3}]},
  {"id": "bog", "name": "Bog", "kind": "active", "targeting": "hex",
   "effects": [{"type": "zone", "zone": "bog", "shape": "area", "radius": 1, "rounds": 2,
                "stops_walk": true, "on_enter": true, "on_start": true, "condition": "slowed"}]},
  {"id": "pit", "name": "Pit", "kind": "active", "targeting": "hex",
   "effects": [{"type": "zone", "zone": "pit", "shape": "area", "radius": 1, "rounds": 3, "on_enter": true, "damage": 40}]},
  {"id": "shove", "name": "Shove", "kind": "active", "targeting": "enemy", "range": 1,
   "effects": [{"type": "push", "distance": 2}]},
  {"id": "hurl", "name": "Hurl", "kind": "active", "targeting": "enemy", "range": 1,
   "effects": [{"type": "slide", "distance": 3}]},
  {"id": "othismos", "name": "Othismos", "kind": "active", "targeting": "enemy", "attack": "strike",
   "effects": [{"type": "push", "distance": 1}, {"type": "step_in"}]},
  {"id": "next_blow_test", "name": "Next Blow", "kind": "active", "targeting": "enemy", "attack": "strike",
   "effects": [{"type": "status", "affects": "friends", "radius": 3, "pick": "next", "until": "strike",
                "rounds": 2, "attack": 2}]},
  {"id": "signal", "name": "Signal Note", "kind": "active", "targeting": "enemy", "attack": "strike",
   "effects": [{"type": "free_step", "radius": 1, "distance": 1}]},
  {"id": "leap", "name": "Shield Leap", "kind": "active", "targeting": "friend", "range": 3, "encounter": true,
   "effects": [{"type": "swap"}, {"type": "mark", "around": "caster", "radius": 1}]},
  {"id": "thorn_lash", "name": "Thorn Lash", "kind": "active", "targeting": "enemy", "attack": "shot", "range": 4,
   "effects": [{"type": "condition", "condition": "slowed"}]}
]})json";

const AbilityBook& book() {
    static AbilityBook b;
    static bool loaded = false;
    if (!loaded) {
        const auto error = parseAbilities(kControl, "control.json", nullptr, b);
        if (error) std::cerr << "  (control book: " << *error << ")\n";
        loaded = true;
    }
    return b;
}

std::deque<UnitType> s_types;

// A plain troop: attack 5 against defence 5, damage the roll itself (fixed).
const UnitType* troop(const std::string& name, int speed, int dmg, int hp, int move = 3, int shots = 0,
                      std::vector<std::string> traits = {}) {
    UnitType t;
    t.id = t.name = name;
    t.speed = speed; t.minDamage = t.maxDamage = dmg; t.hitPoints = hp;
    t.attack = 5; t.defense = 5; t.moveRange = move; t.shots = shots;
    t.abilities = std::move(traits);
    s_types.push_back(std::move(t));
    return &s_types.back();
}

CombatUnit stack(const UnitType* t, int n, bool player, std::vector<std::string> abilities = {}) {
    CombatUnit u = CombatUnit::make(t, n, player);
    for (const auto& id : abilities) {
        const AbilityDef* def = book().find(id);
        if (def) u.grant(def);
        else std::cerr << "  (no ability '" << id << "' in the control book)\n";
    }
    return u;
}

CombatLayout wide(std::vector<HexCoord> trees = {}) {
    CombatLayout l = CombatLayout::field();
    l.id = "control";
    l.width = 13;
    l.height = 7;
    for (const HexCoord& h : trees) l.obstacles.push_back({h, "tree", 30, true});
    return l;
}

CombatEngine battle(std::vector<CombatUnit> player, std::vector<CombatUnit> enemy,
                    const CombatLayout& layout = wide(), uint32_t seed = 7) {
    CombatArmy p, e;
    p.isPlayer = true;
    p.stacks = std::move(player);
    e.stacks = std::move(enemy);
    return CombatEngine(std::move(p), std::move(e), 0, seed, layout, &book());
}

HexCoord at(int col, int row) { return CombatMap::toHex(col, row); }
HexCoord step(HexCoord h, int dir, int n = 1) {
    for (int i = 0; i < n; ++i) h = h.neighbor(dir);
    return h;
}
bool contains(const std::vector<HexCoord>& v, HexCoord h) { return std::find(v.begin(), v.end(), h) != v.end(); }
int count(const std::vector<CombatEvent>& events, CombatEvent::Type type) {
    int n = 0;
    for (const auto& e : events) n += e.type == type;
    return n;
}
bool isTurn(const CombatEngine& eng, bool player, int index) {
    return !eng.isOver() && eng.currentTurn().isPlayer == player && eng.currentTurn().stackIndex == index;
}
// Defend until it is that stack's turn (at most a few rounds).
void until(CombatEngine& eng, bool player, int index) {
    for (int n = 0; n < 40 && !isTurn(eng, player, index); ++n) eng.doDefend();
}
std::string parseError(const std::string& ability) {
    AbilityBook b;
    const auto e = parseAbilities(R"({"abilities": [)" + ability + "]}", "control.json", nullptr, b);
    return e ? *e : std::string{};
}
bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

} // namespace

namespace {
CombatUnit elite(const UnitType* type, const std::string& skill) {
    static ResourceManager resources;
    static const auto problem = resources.loadAbilitiesFile("data/trials/elite_troops.json");
    REQUIRE(!problem);
    auto u = stack(type, 1, true);
    const auto* def = resources.abilities().find(skill);
    REQUIRE(def);
    u.grant(def);
    return u;
}
}

SUITE("Elite trials — third and sixth arrows ignite ground, ordinary arrows and waiting do not") {
    const auto archer = elite(troop("Archer", 10, 4, 50, 4, 6), "fire_arrows");
    auto eng = battle({archer}, {stack(troop("Guard", 3, 5, 500), 1, false)});
    const auto centre = at(6, 3);
    eng.teleportUnit(true, 0, at(2, 3));
    eng.teleportUnit(false, 0, centre);
    for (int shot = 1; shot <= 6; ++shot) {
        if (shot == 2) { eng.doDefend(); until(eng, true, 0); }
        REQUIRE(isTurn(eng, true, 0));
        const bool fire = shot % 3 == 0;
        CHECK_EQ(eng.canUseAbility("fire_arrows", centre), fire);
        eng.drainEvents();
        if (shot == 3) CombatAI::takeTurn(eng);
        else if (fire) REQUIRE(eng.useAbility("fire_arrows", centre));
        else REQUIRE(eng.doAttackFrom(eng.activeUnit().pos, 0));
        CHECK_EQ(eng.playerArmy().stacks[0].shotsLeft, 6 - shot);
        const auto events = eng.drainEvents();
        CHECK_EQ(count(events, CombatEvent::Type::ZonePlaced), fire ? 1 : 0);
        CHECK_EQ(count(events, CombatEvent::Type::ZoneTriggered), (fire || shot == 4) ? 1 : 0);
        if (fire) {
            REQUIRE(eng.zones().size() == 1);
            const auto& z = eng.zones().front();
            CHECK(z.cells.size() == 3 && z.has(centre) && z.has(at(6, 2)) && z.has(at(6, 4)));
            CHECK(z.onStart && z.onEnter && z.damage == 5 && !z.affects(true));
        }
        until(eng, true, 0);
        if (shot == 4) CHECK(eng.zones().empty());
    }
    CHECK(!eng.canUseAbility("fire_arrows", centre));
}

SUITE("Elite trials — Cruth fire stays on the hex when its target leaves and burns a new occupant") {
    auto archer = elite(troop("Archer", 10, 4, 50, 4, 12), "fire_arrows");
    archer.shotsLeft -= 2;
    auto eng = battle({archer}, {stack(troop("First", 6, 1, 100), 1, false),
                                 stack(troop("Second", 5, 1, 100), 1, false)});
    const auto centre = at(6, 3);
    eng.teleportUnit(true, 0, at(2, 3));
    eng.teleportUnit(false, 0, centre);
    eng.teleportUnit(false, 1, step(centre, 0));
    REQUIRE(eng.useAbility("fire_arrows", centre));
    REQUIRE(isTurn(eng, false, 0));
    const auto& foes = eng.enemyArmy().stacks;
    const int afterImpact = foes[0].totalHp();
    eng.doMove(step(centre, 3));
    REQUIRE(isTurn(eng, false, 1));
    REQUIRE(eng.zones().size() == 1 && eng.zones()[0].has(centre));
    CHECK(!eng.zones()[0].has(foes[0].pos));
    eng.doMove(centre);
    CHECK_EQ(foes[1].totalHp(), 95);   // entry
    until(eng, false, 1);
    CHECK_EQ(foes[0].totalHp(), afterImpact);
    CHECK_EQ(foes[1].totalHp(), 90);   // next start
    eng.doDefend();
    CHECK(eng.zones().empty());
    until(eng, false, 1);
    CHECK_EQ(foes[1].totalHp(), 90);
}

SUITE("Elite trials — fire spreads beside the ford without jumping a tree") {
    const auto archer = elite(troop("Archer", 10, 4, 50, 4, 6), "fire_arrows");
    const auto ford = wide({at(6, 0), at(6, 1), at(6, 3), at(6, 5), at(6, 6)});
    auto eng = battle({archer}, {stack(troop("Guard", 3, 5, 500), 1, false)}, ford);
    const auto impact = at(6, 4);
    const auto cells = eng.zoneCells(archer.abilities.front()->effects.front(), impact);
    REQUIRE(cells.size() == 3);
    CHECK(contains(cells, impact));
    for (auto h : cells) {
        CHECK(h.distanceTo(impact) <= 1);
        CHECK(!eng.obstacleAt(h));
    }
}

SUITE("Elite trials — activated charge uses the run-up only on turns one and four") {
    auto knight = elite(troop("Knight", 10, 20, 200, 7), "knight_charge");
    auto eng = battle({knight}, {stack(troop("Defender", 4, 1, 500), 1, false)});
    const auto victim = at(6, 3);
    const auto strike = victim.neighbor(2);
    eng.teleportUnit(true, 0, at(1, 3));
    eng.teleportUnit(false, 0, victim);
    CHECK_EQ(eng.previewAttack(0, strike).damage.min, 20);
    const auto* charge = knight.abilities.front();
    CHECK_EQ(eng.previewAttackUnchecked(0, strike, CombatEngine::StrikeMode::Melee, charge).damage.min, 30);
    REQUIRE(eng.useAbilityFrom("knight_charge", strike, victim));
    CHECK_EQ(eng.enemyArmy().stacks[0].totalHp(), 470);
    for (int n : {2, 1, 0}) {
        until(eng, true, 0);
        CHECK_EQ(eng.activeUnit().cooldowns.front(), n);
        CHECK_EQ(eng.canUseAbility("knight_charge", victim), n == 0);
        if (n) REQUIRE(eng.doAttackFrom(strike, 0));
    }
    auto easy = battle({knight}, {stack(troop("Weak", 4, 1, 5), 1, false)});
    easy.teleportUnit(false, 0, at(3, 3));
    CombatAI::takeTurn(easy);
    CHECK(easy.isOver());
    CHECK_EQ(count(easy.drainEvents(), CombatEvent::Type::AbilityUsed), 0);
}

SUITE("Elite trials — a Knight charging a pin doubles damage even on a short ride") {
    const auto knight = elite(troop("Knight", 10, 20, 200, 6), "pin_charge");
    const auto guard = troop("Guard", 4, 5, 200);
    const auto centre = at(7, 3), from = centre.neighbor(3);
    for (bool pin : {false, true}) for (int ride : {1, 2, 5}) {
        auto eng = battle({knight, stack(guard, 1, true)}, {stack(guard, 1, false)});
        eng.teleportUnit(true, 0, step(from, 3, ride));
        eng.teleportUnit(true, 1, pin ? centre.neighbor(0) : at(3, 0));
        eng.teleportUnit(false, 0, centre);
        const auto* skill = knight.abilities.front();
        const auto preview = eng.previewAttackUnchecked(0, from, CombatEngine::StrikeMode::Melee, skill);
        const int expected = pin ? 40 : 20 + 2 * ride;
        CHECK_EQ(preview.pinned, pin);
        CHECK_EQ(preview.damage.min, expected);
        CHECK_EQ(preview.damage.max, expected);
        CHECK_EQ(eng.previewAttack(0, from).damage.min, pin ? 30 : 20);
        REQUIRE(eng.useAbilityFrom("pin_charge", from, centre));
        CHECK_EQ(eng.enemyArmy().stacks[0].totalHp(), 200 - expected);
        CHECK_EQ(eng.playerArmy().stacks[0].totalHp(), pin ? 200 : 195);
        const auto events = eng.drainEvents();
        CHECK_EQ(count(events, CombatEvent::Type::UnitAttacked), pin ? 1 : 2);
        for (const auto& event : events) CHECK(!event.collision);
    }
}

SUITE("Elite trials — Ice Arrow spends ammo, bursts beside the target and cools down") {
    auto archer = elite(troop("Archer", 10, 20, 50, 3, 5), "ice_arrow");
    auto ice = *archer.abilities.front();
    CHECK_EQ(ice.slowChance, 25);
    CHECK_EQ(ice.cooldown, 3);
    CHECK_EQ(ice.iceTurns, 1);
    ice.slowChance = 100;
    archer.grant(&ice);
    const auto guard = troop("Guard", 4, 5, 200, 6);
    const auto centre = at(6, 3), from = at(2, 3);
    for (bool side : {true, false}) {
        archer.isPlayer = side;
        std::vector<CombatUnit> own{archer, stack(guard, 1, side)};
        std::vector<CombatUnit> foes(2, stack(guard, 1, !side));
        auto eng = side ? battle(own, foes) : battle(foes, own);
        eng.teleportUnit(side, 0, from);
        eng.teleportUnit(side, 1, centre.neighbor(1));
        eng.teleportUnit(!side, 0, centre);
        eng.teleportUnit(!side, 1, centre.neighbor(0));
        const auto p = eng.previewAttackUnchecked(0, from, CombatEngine::StrikeMode::Shot, &ice);
        REQUIRE(p.ranged && p.secondary.size() == 2);
        CHECK_EQ(p.chargePct, 0);
        CHECK_EQ(p.secondary[0].damage.min, 10);
        CHECK_EQ(p.secondary[1].damage.min, 10);
        REQUIRE(eng.useAbility("ice_arrow", centre));
        const auto& allies = (side ? eng.playerArmy() : eng.enemyArmy()).stacks;
        const auto& enemies = (side ? eng.enemyArmy() : eng.playerArmy()).stacks;
        CHECK_EQ(allies[0].shotsLeft, 4);
        CHECK_EQ(allies[0].totalHp(), 50);
        CHECK_EQ(enemies[0].totalHp(), 200 - p.damage.min);
        CHECK_EQ(allies[1].totalHp(), 190);
        CHECK_EQ(enemies[1].totalHp(), 190);
        CHECK_EQ(count(eng.drainEvents(), CombatEvent::Type::StatusApplied), 3);
        for (int turns : {3, 2, 1, 0}) {
            until(eng, side, 0);
            CHECK_EQ(eng.canUseAbility("ice_arrow", centre), turns == 0);
            REQUIRE(eng.doAttackFrom(from, 0));
            CHECK_EQ(allies[1].totalHp(), 190);
            CHECK_EQ(enemies[1].totalHp(), 190);
        }
        until(eng, side, 0);
        CHECK_EQ(allies[0].shotsLeft, 0);
        CHECK(!eng.canUseAbility("ice_arrow", centre));
    }
}

SUITE("Elite trials — Ice Arrow rolls Slow or Freeze per survivor, including allies") {
    AbilityBook spells;
    REQUIRE(!parseAbilities(R"({"abilities":[{"id":"ice_arrow","name":"Ice Arrow","kind":"active",
        "targeting":"enemy","attack":"shot","shot_interval":1,"range":20,"slow_chance":100,
        "freeze_chance":25,"ice_turns":1,"effects":[{"type":"ice_burst"}]}]})",
        "arrows", nullptr, spells));
    const auto* ice = spells.find("ice_arrow");
    REQUIRE(ice);
    auto archer = stack(troop("Archer", 10, 4, 100, 4, 6), 1, true);
    archer.grant(ice);
    const auto guard = troop("Guard", 5, 2, 200, 6);
    auto protectedUnit = stack(guard, 1, false);
    StatMods ward;
    ward.iceResist = 40;
    protectedUnit.statuses.push_back({"ward", ward, 2});
    CHECK_EQ(protectedUnit.iceChances(*ice).slow, 45);
    CHECK_EQ(protectedUnit.iceChances(*ice).freeze, 15);
    protectedUnit.statuses[0].mods.iceResist = 100;
    const auto centre = at(6, 3);
    int frozen = 0, mixed = 0;
    for (unsigned seed = 1; seed <= 32; ++seed) {
        auto eng = battle({archer, stack(guard, 1, true)},
                          {stack(guard, 1, false), stack(guard, 1, false), protectedUnit}, wide(), seed);
        eng.teleportUnit(true, 0, at(2, 3));
        eng.teleportUnit(true, 1, centre.neighbor(1));
        eng.teleportUnit(false, 0, centre);
        eng.teleportUnit(false, 1, centre.neighbor(0));
        eng.teleportUnit(false, 2, centre.neighbor(5));
        REQUIRE(eng.useAbility("ice_arrow", centre));
        const auto& foes = eng.enemyArmy().stacks;
        const auto& friends = eng.playerArmy().stacks;
        int locks = 0;
        for (const auto* victim : {&foes[0], &foes[1], &friends[1]}) {
            CHECK(victim->hasCondition(kFrozen) != victim->hasCondition(kSlowed));
            CHECK_EQ(victim->effectiveMove(), victim->hasCondition(kFrozen) ? 0 : 2);
            locks += victim->hasCondition(kFrozen);
        }
        CHECK(!foes[2].hasCondition(kSlowed | kFrozen));
        CHECK(!friends[0].hasCondition(kSlowed | kFrozen));
        frozen += locks;
        mixed += locks > 0 && locks < 3;
    }
    CHECK(frozen > 0 && frozen < 96);
    CHECK(mixed > 0);
    CHECK(has(parseError(R"({"id":"bad","name":"Bad","kind":"active","targeting":"enemy","attack":"shot",
        "shot_interval":1,"range":20,"slow_chance":25,"freeze_chance":30,"effects":[{"type":"ice_burst"}]})"),
        "freeze_chance"));
}

SUITE("Elite trials — Freeze prevents the next move but still allows a shot") {
    auto archer = elite(troop("Archer", 10, 4, 100, 4, 6), "ice_arrow");
    auto ice = *archer.abilities.front();
    ice.freezeChance = ice.slowChance = 100;
    archer.grant(&ice);
    auto eng = battle({archer}, {stack(troop("Bow", 5, 3, 100, 4, 6), 1, false)});
    const auto from = at(2, 3), target = at(6, 3);
    eng.teleportUnit(true, 0, from);
    eng.teleportUnit(false, 0, target);
    REQUIRE(eng.useAbility("ice_arrow", target));
    REQUIRE(isTurn(eng, false, 0));
    CHECK_EQ(eng.activeUnit().effectiveMove(), 0);
    CHECK(!contains(eng.reachableTiles(), target.neighbor(0)));
    REQUIRE(eng.doAttackFrom(target, 0));
    CHECK(eng.playerArmy().stacks[0].totalHp() < 100);
    until(eng, false, 0);
    CHECK_EQ(eng.activeUnit().effectiveMove(), 4);
    CHECK(!eng.activeUnit().hasCondition(kFrozen | kSlowed));
}

SUITE("Elite trials — Ice Charge hits the full ring on either side, excluding the Knight") {
    auto knight = elite(troop("Knight", 10, 20, 200, 6), "ice_charge");
    auto ice = *knight.abilities.front();
    CHECK_EQ(ice.slowChance, 25);
    CHECK_EQ(ice.iceTurns, 1);
    CHECK_EQ(ice.cooldown, 3);
    ice.slowChance = 100;
    knight.grant(&ice);
    const auto guard = troop("Guard", 4, 5, 100, 6);
    const auto centre = at(6, 3), from = centre.neighbor(3);
    for (bool side : {true, false}) {
        knight.isPlayer = side;
        auto ally = stack(guard, 1, side);
        auto warded = ally;
        StatMods ward;
        ward.iceResist = 100;
        warded.statuses.push_back({"ward", ward, 2});
        std::vector<CombatUnit> own{knight, ally, warded, ally};
        std::vector<CombatUnit> foes(5, stack(guard, 1, !side));
        auto eng = side ? battle(own, foes) : battle(foes, own);
        eng.teleportUnit(side, 0, step(from, 3, 2));
        eng.teleportUnit(side, 1, centre.neighbor(1));
        eng.teleportUnit(side, 2, centre.neighbor(5));  // avoid pinning the centre
        eng.teleportUnit(side, 3, at(2, 0));
        eng.teleportUnit(!side, 0, centre);
        eng.teleportUnit(!side, 1, centre.neighbor(0));
        eng.teleportUnit(!side, 2, centre.neighbor(2));
        eng.teleportUnit(!side, 3, centre.neighbor(4));
        eng.teleportUnit(!side, 4, at(10, 5));
        const auto p = eng.previewAttackUnchecked(0, from, CombatEngine::StrikeMode::Melee, &ice);
        CHECK_EQ(p.chargePct, 20);
        CHECK_EQ(p.damage.min, 24);
        REQUIRE(p.secondary.size() == 5);
        int friends = 0;
        for (const auto& hit : p.secondary) {
            friends += hit.friendly;
            CHECK_EQ(hit.damage.min, 10);
            CHECK_EQ(hit.damage.max, 10);
        }
        CHECK_EQ(friends, 2);
        CHECK(eng.previewAttack(0, from).secondary.empty());
        eng.drainEvents();
        REQUIRE(eng.useAbilityFrom("ice_charge", from, centre));
        const auto& allies = (side ? eng.playerArmy() : eng.enemyArmy()).stacks;
        const auto& enemies = (side ? eng.enemyArmy() : eng.playerArmy()).stacks;
        CHECK_EQ(allies[0].totalHp(), 195);  // only the central defender retaliates
        CHECK(!allies[0].hasCondition(kSlowed));
        CHECK_EQ(allies[1].totalHp(), 90);
        CHECK_EQ(allies[1].effectiveMove(), 2);
        CHECK_EQ(allies[2].totalHp(), 90);
        CHECK_EQ(allies[2].effectiveMove(), 6);
        CHECK_EQ(allies[3].totalHp(), 100);
        CHECK_EQ(enemies[0].totalHp(), 76);
        for (int i = 1; i < 4; ++i) CHECK_EQ(enemies[i].totalHp(), 90);
        for (int i = 0; i < 4; ++i) CHECK_EQ(enemies[i].effectiveMove(), 2);
        CHECK_EQ(enemies[4].totalHp(), 100);
        CHECK_EQ(count(eng.drainEvents(), CombatEvent::Type::StatusApplied), 5);
        until(eng, side, 0);
        CHECK_EQ(allies[1].effectiveMove(), 6);
        CHECK_EQ(enemies[0].effectiveMove(), 6);
    }
}

SUITE("Elite trials — Ice Charge bursts on a killing blow and sits out three Knight turns") {
    auto knight = elite(troop("Knight", 10, 20, 200, 6), "ice_charge");
    auto ice = *knight.abilities.front();
    ice.slowChance = 100;
    knight.grant(&ice);
    const auto guard = troop("Guard", 3, 2, 200, 6);
    auto eng = battle({knight, stack(guard, 1, true)},
                      {stack(troop("Weak", 5, 1, 1), 1, false), stack(guard, 1, false)});
    const auto centre = at(6, 3), from = centre.neighbor(3);
    eng.teleportUnit(true, 0, from);
    eng.teleportUnit(true, 1, centre.neighbor(1));
    eng.teleportUnit(false, 0, centre);
    eng.teleportUnit(false, 1, centre.neighbor(0));
    CHECK(!eng.useAbilityFrom("ice_charge", from, centre));
    eng.teleportUnit(true, 0, step(from, 3, 2));
    REQUIRE(eng.useAbilityFrom("ice_charge", from, centre));
    CHECK(eng.enemyArmy().stacks[0].isDead());
    CHECK(!eng.enemyArmy().stacks[0].hasCondition(kSlowed));
    CHECK_EQ(eng.enemyArmy().stacks[1].totalHp(), 190);
    CHECK_EQ(eng.playerArmy().stacks[1].totalHp(), 190);
    for (int left : {3, 2, 1, 0}) {
        until(eng, true, 0);
        CHECK_EQ(eng.activeUnit().cooldowns.front(), left);
        CHECK_EQ(eng.canUseAbility("ice_charge", centre.neighbor(0)), left == 0);
        if (left) REQUIRE(eng.doAttackFrom(centre, 1));
    }
    CHECK_EQ(eng.playerArmy().stacks[1].totalHp(), 190);
}

SUITE("Elite trials — the Knight AI avoids a lethal ice burst on a valuable ally") {
    auto knight = elite(troop("Knight", 10, 20, 200, 6), "ice_charge");
    const auto centre = at(6, 3);
    auto eng = battle({knight, stack(troop("Ally", 5, 30, 5), 1, true)},
                      {stack(troop("Guard", 4, 3, 100), 1, false)});
    eng.teleportUnit(true, 0, step(centre, 3, 4));
    eng.teleportUnit(true, 1, centre.neighbor(1));
    eng.teleportUnit(false, 0, centre);
    REQUIRE(eng.canUseAbility("ice_charge", centre));
    CombatAI::takeTurn(eng);
    CHECK_EQ(eng.playerArmy().stacks[1].totalHp(), 5);
    CHECK_EQ(count(eng.drainEvents(), CombatEvent::Type::AbilityUsed), 0);
}

SUITE("Elite trials — Ride-by shares a movement budget and cannot double back or hit one target twice") {
    const auto guard = stack(troop("Guard", 4, 3, 100), 1, false);
    const auto start = at(4, 0), first = at(4, 2), finish = at(4, 5);
    const auto a = first.neighbor(3), b = finish.neighbor(0);
    for (int move : {4, 5}) {
        const auto rider = elite(troop("Rider", 10, 10, 100, move), "ride_by");
        auto eng = battle({rider}, {guard, guard});
        eng.teleportUnit(true, 0, start);
        eng.teleportUnit(false, 0, a);
        eng.teleportUnit(false, 1, b);
        for (const auto& charge : eng.doubleCharges("ride_by")) {
            auto path = eng.routeTo(charge.from);
            CHECK(!path.empty() && !charge.continuation.empty());
            path.insert(path.end(), charge.continuation.begin(), charge.continuation.end());
            CHECK(eng.isLegalRoute(path));
            CHECK(charge.first != charge.second);
        }
        CHECK(!eng.useAbilityFrom("ride_by", first, a, finish, 0));
        CHECK(!eng.useAbilityFrom("ride_by", first, a, first, 1));
        eng.drainEvents();
        CHECK_EQ(eng.useAbilityFrom("ride_by", first, a, finish, 1), move == 5);
        if (move == 4) {
            CHECK(eng.activeUnit().pos == start);
            CHECK_EQ(eng.activeUnit().cooldowns.front(), 0);
            continue;
        }
        CHECK_EQ(count(eng.drainEvents(), CombatEvent::Type::UnitMoved), 2);
        CHECK(eng.playerArmy().stacks[0].pos == finish);
        CHECK_EQ(eng.playerArmy().stacks[0].totalHp(), 94);
        for (const auto& foe : eng.enemyArmy().stacks) CHECK_EQ(foe.totalHp(), 90);
    }
}

SUITE("Elite trials — both Rider charges sit out three own turns and stop on a lethal counter") {
    const auto start = at(4, 0), first = at(4, 2), a = first.neighbor(3);
    const auto guard = stack(troop("Guard", 4, 3, 500), 1, false);
    for (std::string id : {"ride_by", "double_engagement"}) {
        const auto finish = id == "ride_by" ? at(4, 5) : first;
        const auto b = finish.neighbor(0);
        for (int hp : {1, 200}) {
            const auto rider = elite(troop("Riders", 10, 10, hp, 7), id);
            auto eng = battle({rider}, {guard, guard});
            eng.teleportUnit(true, 0, start);
            eng.teleportUnit(false, 0, a);
            eng.teleportUnit(false, 1, b);
            CHECK(!eng.useAbilityFrom(id, start, a, finish, 1));
            REQUIRE(eng.useAbilityFrom(id, first, a, finish, 1));
            CHECK_EQ(eng.enemyArmy().stacks[0].totalHp(), 490);
            CHECK_EQ(eng.enemyArmy().stacks[1].totalHp(), hp == 1 ? 500 : 490);
            if (hp == 1) {
                CHECK(eng.isOver());
                CHECK(eng.playerArmy().stacks[0].pos == first);
                continue;
            }
            CHECK_EQ(eng.playerArmy().stacks[0].totalHp(), 194);
            for (int left : {3, 2, 1, 0}) {
                until(eng, true, 0);
                eng.teleportUnit(true, 0, start);
                CHECK_EQ(eng.activeUnit().cooldowns.front(), left);
                CHECK_EQ(eng.canUseAbility(id, a), left == 0);
                if (left) REQUIRE(eng.doAttackFrom(first, 0));
            }
            REQUIRE(eng.useAbilityFrom(id, first, a, finish, 1));
        }
        // A pair of guaranteed kills should beat the ordinary single strike.
        const auto rider = elite(troop("Riders", 10, 10, 100, 7), id);
        const auto weak = stack(troop("Weak", 4, 3, 5), 1, false);
        auto easy = battle({rider}, {weak, weak});
        easy.teleportUnit(true, 0, start);
        easy.teleportUnit(false, 0, a);
        easy.teleportUnit(false, 1, b);
        easy.drainEvents();
        CombatAI::takeTurn(easy);
        CHECK(easy.isOver());
        CHECK_EQ(count(easy.drainEvents(), CombatEvent::Type::AbilityUsed), 1);
    }
}

SUITE("Elite trials — a shared landing is required for Double Engagement, and both charges need two foes") {
    const auto guard = stack(troop("Guard", 4, 3, 100), 1, false);
    for (std::string id : {"ride_by", "double_engagement"}) {
        const auto rider = elite(troop("Riders", 10, 10, 100, 7), id);
        auto eng = battle({rider}, {guard, guard});
        eng.teleportUnit(true, 0, at(4, 0));
        eng.teleportUnit(false, 0, at(3, 2));
        eng.teleportUnit(false, 1, at(5, 5));
        CHECK_EQ(eng.doubleCharges(id).empty(), id == "double_engagement");
        auto solo = battle({rider}, {guard});
        solo.teleportUnit(false, 0, at(3, 2));
        CHECK(solo.canAttack(0));
        CHECK(solo.abilityTargets(id).empty());
    }
}

SUITE("Elite trials — Blood Frenzy uses the vacated hex and grants one three-step strike") {
    const auto here = at(3, 2), kill = here.neighbor(0), from = step(here, 0, 3);
    auto hunter = elite(troop("Hunter", 10, 20, 55, 6), "blood_frenzy");
    hunter.hpLeft = 30;
    const auto prey = stack(troop("Prey", 3, 1, 15), 1, false);
    for (bool side : {true, false}) {
        hunter.isPlayer = side;
        auto victim = prey;
        victim.isPlayer = !side;
        std::vector<CombatUnit> pack{hunter}, targets(3, victim);
        auto e = side ? battle(pack, targets) : battle(targets, pack);
        e.teleportUnit(side, 0, here);
        e.teleportUnit(!side, 0, kill);
        e.teleportUnit(!side, 1, step(here, 0, 4));
        e.teleportUnit(!side, 2, step(here, 0, 5));
        REQUIRE(e.doAttackFrom(here, 0));
        REQUIRE(e.hasPendingFrenzy() && isTurn(e, side, 0));
        CHECK_EQ(e.activeUnit().hpLeft, 30);
        CHECK(!e.canAttack(0) && !e.canAttack(2));
        CHECK(!e.canMoveTo(kill) && !e.doMoveAlong({kill}));
        CHECK(!e.doAttackAlong({here.neighbor(1), kill, step(here, 0, 2), from}, 1));
        e.doAttack(2);
        CHECK(e.hasPendingFrenzy());
        const auto p = e.previewAttack(1, from);
        REQUIRE(p.valid);
        CHECK_EQ(p.damage.min, 15);
        CHECK_EQ(p.damage.max, 15);
        CHECK(!p.retaliation);
        auto passed = e;
        passed.doDefend();
        const auto& rested = (side ? passed.playerArmy() : passed.enemyArmy()).stacks[0];
        CHECK(!passed.hasPendingFrenzy() && !rested.isDefending);
        CHECK_EQ(rested.hpLeft, 30);
        auto ended = e;
        if (side) ended.doRetreat();
        else ended.doEnemyConcede();
        CHECK(ended.isOver() && !ended.hasPendingFrenzy());
        REQUIRE(e.doAttackFrom(from, 1));
        CHECK(!e.hasPendingFrenzy() && isTurn(e, !side, 2));
        const auto& foes = (side ? e.enemyArmy() : e.playerArmy()).stacks;
        CHECK(foes[1].isDead() && !foes[2].isDead());
        const auto events = e.drainEvents();
        CHECK_EQ(count(events, CombatEvent::Type::BloodFrenzy), 1);
        CHECK_EQ(count(events, CombatEvent::Type::UnitAttacked), 2);
        for (const auto& event : events) if (event.type == CombatEvent::Type::UnitMoved) {
            REQUIRE(event.path.size() == 3);
            CHECK(event.path.front() == kill);
        }
    }
}

SUITE("Elite trials — Blood Frenzy heals only the wounded lead Hunter when no strike is legal") {
    const auto here = at(3, 2);
    const auto prey = stack(troop("Prey", 3, 1, 15), 1, false);
    for (int hp : {30, 50, 55}) {
        auto hunter = elite(troop("Hunter", 10, 20, 55, 6), "blood_frenzy");
        hunter.hpLeft = hp;
        auto e = battle({hunter}, {prey, prey}, wide({step(here, 0, 2)}));
        e.teleportUnit(true, 0, here);
        e.teleportUnit(false, 0, here.neighbor(0));
        e.teleportUnit(false, 1, step(here, 0, 4)); // a detour needs a fourth step
        REQUIRE(e.doAttackFrom(here, 0));
        CHECK(!e.hasPendingFrenzy() && isTurn(e, false, 1));
        const auto& healed = e.playerArmy().stacks[0];
        CHECK_EQ(healed.hpLeft, std::min(hp + 11, 55));
        CHECK_EQ(healed.count, 1);
        const auto events = e.drainEvents();
        CHECK_EQ(count(events, CombatEvent::Type::BloodFrenzy), 1);
        for (const auto& event : events) if (event.type == CombatEvent::Type::BloodFrenzy) {
            CHECK_EQ(event.how, "feed");
            CHECK_EQ(event.healed, healed.hpLeft - hp);
        }
    }
    CHECK(has(parseError(R"({"id":"bad","name":"Bad","kind":"passive","effects":[{"type":"blood_frenzy","heal_pct":101}]})"), "heal_pct"));
    CHECK(has(parseError(R"({"id":"bad","name":"Bad","kind":"passive","effects":[{"type":"blood_frenzy","strike_pct":0}]})"), "strike_pct"));
}

SUITE("Elite trials — Blood Frenzy respects control, permits counters and skips retaliation kills") {
    const auto here = at(3, 2);
    const auto prey = stack(troop("Prey", 3, 1, 15), 1, false);
    const auto big = stack(troop("Big", 2, 4, 70), 1, false);
    for (auto condition : {kSlowed, kFrozen}) {
        auto hunter = elite(troop("Hunter", 10, 20, 55, 6), "blood_frenzy");
        hunter.hpLeft = 30;
        hunter.statuses.push_back({"ice_arrow", {}, 1, false, condition});
        auto e = battle({hunter}, {prey, big});
        e.teleportUnit(true, 0, here);
        e.teleportUnit(false, 0, here.neighbor(0));
        e.teleportUnit(false, 1, step(here, 0, 4));
        REQUIRE(e.doAttackFrom(here, 0));
        CHECK(!e.hasPendingFrenzy());
        CHECK_EQ(e.playerArmy().stacks[0].hpLeft, 41);
    }
    auto hunter = elite(troop("Hunter", 10, 20, 55, 6), "blood_frenzy");
    hunter.hpLeft = 30;
    auto e = battle({hunter}, {prey, big});
    e.teleportUnit(true, 0, here);
    e.teleportUnit(false, 0, here.neighbor(0));
    e.teleportUnit(false, 1, here.neighbor(3));
    REQUIRE(e.doAttackFrom(here, 0));
    REQUIRE(e.hasPendingFrenzy());
    CHECK(e.previewAttack(1, here).retaliation);
    auto automatic = e;
    CombatAI::takeTurn(automatic);
    CHECK(!automatic.hasPendingFrenzy() && isTurn(automatic, false, 1));
    REQUIRE(e.doAttackFrom(here, 1));
    CHECK_EQ(e.enemyArmy().stacks[1].hpLeft, 55);
    CHECK_EQ(e.playerArmy().stacks[0].hpLeft, 26);
    auto quick = stack(troop("Fast", 12, 1, 10), 1, false);
    auto counter = battle({hunter}, {quick, big});
    counter.teleportUnit(true, 0, here);
    counter.teleportUnit(false, 0, here.neighbor(0));
    REQUIRE(counter.doAttackFrom(here.neighbor(0), 0));
    CHECK(counter.enemyArmy().stacks[0].isDead());
    CHECK_EQ(count(counter.drainEvents(), CombatEvent::Type::BloodFrenzy), 0);
}

SUITE("Elite trials — rhino AI can charge, push and collide without pushing on normal hits") {
    const auto rhino = elite(troop("Rhino", 10, 20, 200, 6), "rhino_charge");
    for (int blocked : {0, 1}) {
        auto eng = battle({rhino}, {stack(troop("Defender", 4, 1, 500), 1, false)});
        const auto victim = at(6, 2 - blocked);
        eng.teleportUnit(true, 0, at(6, 6));
        eng.teleportUnit(false, 0, victim);
        const auto from = victim.neighbor(5);
        REQUIRE(eng.useAbilityFrom("rhino_charge", from, victim));
        CHECK(eng.enemyArmy().stacks[0].pos == at(6, 0));
        CHECK_EQ(eng.enemyArmy().stacks[0].totalHp(), blocked ? 467 : 474);
        until(eng, true, 0);
        REQUIRE(eng.doAttackFrom(at(6, 1), 0));
        CHECK(eng.enemyArmy().stacks[0].pos == at(6, 0));
    }
    auto ai = battle({rhino}, {stack(troop("Guard", 4, 2, 60), 1, false)});
    ai.teleportUnit(true, 0, at(1, 3));
    ai.teleportUnit(false, 0, at(7, 3));
    CombatAI::takeTurn(ai);
    CHECK_EQ(count(ai.drainEvents(), CombatEvent::Type::AbilityUsed), 1);
}

SUITE("Elite trials — ancestral mark stacks additively with a pin and is consumed once") {
    auto eng = battle({stack(troop("Shaman", 12, 10, 50, 4, 12, {"ancestral_mark"}), 1, true),
                       stack(troop("Blade", 10, 20, 50), 1, true), stack(troop("Flanker", 9, 20, 50), 1, true)},
                      {stack(troop("Guard", 1, 5, 200), 1, false)});
    const auto target = at(6, 3);
    eng.teleportUnit(true, 0, at(6, 0));
    eng.teleportUnit(true, 1, target.neighbor(0));
    eng.teleportUnit(true, 2, target.neighbor(3));
    eng.teleportUnit(false, 0, target);
    REQUIRE(eng.doAttackFrom(at(6, 0), 0));
    const auto& foe = eng.enemyArmy().stacks[0];
    CHECK_EQ(foe.totalHp(), 190);
    CHECK(foe.ancestralMark() && !foe.mark());
    auto p = eng.previewAttack(0);
    CHECK(p.pinned && p.ancestralMark && !p.retaliation);
    CHECK_EQ(p.damage.min, 40);
    CombatAI::takeTurn(eng);
    CHECK_EQ(foe.totalHp(), 150);
    CHECK(!foe.ancestralMark());
    CHECK_EQ(eng.previewAttack(0).damage.min, 30);
}

SUITE("Elite trials — a reserved mark survives a different ally's hit and rewards one Rhino hit") {
    const auto shaman = stack(troop("Shaman", 12, 10, 50, 4, 12, {"rhino_mark"}), 1, true);
    const auto blade = stack(troop("Blade", 11, 20, 50), 1, true);
    const auto rhino = elite(troop("Rhino", 10, 20, 200, 6), "rhino_charge");
    const auto guard = stack(troop("Guard", 1, 1, 500), 1, false);
    const auto target = at(6, 3);
    for (bool charge : {false, true}) {
        auto eng = battle({shaman, blade, rhino}, {guard});
        eng.teleportUnit(true, 0, at(6, 0));
        eng.teleportUnit(true, 1, target.neighbor(0));
        eng.teleportUnit(true, 2, step(target, 3, 3));
        eng.teleportUnit(false, 0, target);
        REQUIRE(eng.doAttackFrom(at(6, 0), 0));
        const auto& foe = eng.enemyArmy().stacks[0];
        CHECK(foe.ancestralMark());
        CHECK(!eng.previewAttack(0).ancestralMark);
        REQUIRE(eng.doAttackFrom(target.neighbor(0), 0));
        CHECK_EQ(foe.totalHp(), 470);
        CHECK(foe.ancestralMark());
        const auto from = target.neighbor(3);
        const auto p = charge ? eng.previewAttackUnchecked(0, from, CombatEngine::StrikeMode::Melee, rhino.abilities.front())
                              : eng.previewAttack(0, from);
        CHECK(p.ancestralMark && p.pinned && !p.retaliation);
        CHECK_EQ(p.damage.min, charge ? 49 : 40); // +50% mark, +50% pin, +20% run and +25% collision
        if (charge) REQUIRE(eng.useAbilityFrom("rhino_charge", from, target));
        else REQUIRE(eng.doAttackFrom(from, 0));
        CHECK_EQ(foe.totalHp(), 470 - p.damage.min);
        CHECK(!foe.ancestralMark());
    }

    auto eng = battle({shaman, blade}, {guard});
    eng.teleportUnit(true, 0, at(6, 0));
    eng.teleportUnit(false, 0, target);
    REQUIRE(eng.doAttackFrom(at(6, 0), 0));
    until(eng, true, 0);
    CHECK(eng.enemyArmy().stacks[0].ancestralMark());
    eng.doDefend();
    until(eng, true, 0);
    CHECK(!eng.enemyArmy().stacks[0].ancestralMark());
}

SUITE("Elite trials — Scorpion poisons one victim without a cloud") {
    const auto guard = troop("Guard", 4, 1, 100);
    auto eng = battle({stack(troop("Scorpion", 10, 5, 50, 4, 0, {"venom_strike"}), 1, true)},
                      {stack(guard, 1, false), stack(guard, 1, false)});
    eng.teleportUnit(true, 0, at(6, 2));
    eng.teleportUnit(false, 0, at(6, 3));
    eng.teleportUnit(false, 1, at(6, 4));
    REQUIRE(eng.doAttackFrom(at(6, 2), 0));
    CHECK(eng.zones().empty());
    CHECK(eng.enemyArmy().stacks[0].hasCondition(kPoisoned));
    CHECK(!eng.enemyArmy().stacks[1].hasCondition(kPoisoned));
    until(eng, true, 0);
    CHECK_EQ(eng.enemyArmy().stacks[0].totalHp(), 90);
}

SUITE("Elite trials — lightning arcs over a friendly screen or palisade but stops at a wall") {
    const auto caster = troop("Storm", 10, 20, 50, 4, 0, {"storm_bolt"});
    const auto guard = troop("Guard", 5, 5, 100);
    for (std::string screen : {"palisade", "wall", "friend"}) {
        auto layout = wide();
        if (screen != "friend") layout.obstacles.push_back({at(6, 3), screen, 50, true});
        auto eng = battle({stack(caster, 1, true), stack(guard, 1, true)}, {stack(guard, 1, false)}, layout);
        eng.teleportUnit(true, 0, at(6, 2));
        eng.teleportUnit(true, 1, screen == "friend" ? at(6, 3) : at(1, 1));
        eng.teleportUnit(false, 0, at(6, 5));
        CHECK(!eng.canAttack(0));
        eng.teleportUnit(false, 0, at(6, 4));
        CHECK_EQ(eng.canAttack(0), screen != "wall");
        if (screen == "wall") continue;
        const auto p = eng.previewAttack(0);
        CHECK(p.ranged && !p.retaliation && !p.blocked);
        CombatAI::takeTurn(eng);
        CHECK_EQ(eng.enemyArmy().stacks.front().totalHp(), 80);
        CHECK_EQ(eng.playerArmy().stacks.front().totalHp(), 50);
    }
}

SUITE("Elite trials — Djinn AI flies over a screen, lands legally and jumps to just one neighbour") {
    const auto djinn = elite(troop("Djinn", 10, 20, 100, 5, 0, {"flight"}), "chain_lightning");
    const auto guard = troop("Guard", 5, 1, 100);
    std::vector<HexCoord> trees;
    for (int i = 0; i < 7; ++i) trees.push_back(at(4, i));
    auto eng = battle({djinn, stack(guard, 1, true)}, {stack(guard, 1, false), stack(guard, 1, false),
                       stack(guard, 1, false)}, wide(trees));
    eng.teleportUnit(true, 0, at(2, 3));
    eng.teleportUnit(true, 1, at(3, 3));
    for (int i = 0; i < 3; ++i) eng.teleportUnit(false, i, at(7, 2 + i));
    CHECK(!eng.canMoveTo(at(3, 3)) && !eng.canMoveTo(at(4, 3)) && !eng.canMoveTo(at(7, 3)));
    CHECK(eng.canMoveTo(at(6, 3)) && !eng.canMoveTo(at(9, 3)));
    CombatAI::takeTurn(eng);
    CHECK(eng.playerArmy().stacks.front().pos.q > 4);
    CHECK_EQ(count(eng.drainEvents(), CombatEvent::Type::AbilityUsed), 1);
    int total = 0;
    for (const auto& foe : eng.enemyArmy().stacks) total += foe.totalHp();
    CHECK_EQ(total, 270);
    until(eng, true, 0);
    CHECK(!eng.abilityBlocked("chain_lightning").empty());
}

SUITE("Elite trials — Frost Giant AI chooses the three-hex sweep, only the centre answers") {
    const auto giant = elite(troop("Frost", 10, 20, 100, 2), "frost_sweep");
    CHECK_EQ(giant.abilities.front()->slowChance, 25);
    CHECK_EQ(giant.abilities.front()->iceTurns, 1);
    const auto guard = troop("Guard", 5, 5, 100);
    auto eng = battle({giant}, {stack(guard, 1, false), stack(guard, 1, false), stack(guard, 1, false)});
    const auto centre = at(6, 3);
    eng.teleportUnit(true, 0, centre);
    for (int i = 0; i < 3; ++i) eng.teleportUnit(false, i, centre.neighbor(i));
    REQUIRE(eng.previewAttack(1, centre).secondary.size() == 2);
    CombatAI::takeTurn(eng);
    CHECK_EQ(eng.playerArmy().stacks.front().totalHp(), 95);
    CHECK_EQ(eng.enemyArmy().stacks[0].totalHp(), 90);
    CHECK_EQ(eng.enemyArmy().stacks[1].totalHp(), 80);
    CHECK_EQ(eng.enemyArmy().stacks[2].totalHp(), 90);
}

SUITE("Elite trials — Frost Sweep checks each survivor's Ice Ward and counts the victim's turns") {
    auto giant = elite(troop("Frost", 10, 20, 100, 2), "frost_sweep");
    auto sweep = *giant.abilities.front();
    sweep.slowChance = 100;
    sweep.iceTurns = 2;
    giant.grant(&sweep);
    auto guard = stack(troop("Guard", 5, 1, 100, 6), 1, false);
    auto immune = guard;
    StatMods ward;
    ward.iceResist = 100;
    immune.statuses.push_back({"ward", ward, 2});
    const auto centre = at(6, 3);
    auto eng = battle({giant}, {immune, guard, guard});
    eng.teleportUnit(true, 0, centre);
    for (int i = 0; i < 3; ++i) eng.teleportUnit(false, i, centre.neighbor(i));
    REQUIRE(eng.doAttackFrom(centre, 1));
    const auto& foes = eng.enemyArmy().stacks;
    CHECK_EQ(foes[0].effectiveMove(), 6);
    CHECK_EQ(foes[1].effectiveMove(), 2);
    CHECK_EQ(foes[2].effectiveMove(), 2);
    CHECK_EQ(count(eng.drainEvents(), CombatEvent::Type::StatusApplied), 2);
    until(eng, true, 0);
    CHECK_EQ(foes[1].effectiveMove(), 2);
    eng.doDefend();
    until(eng, true, 0);
    CHECK_EQ(foes[1].effectiveMove(), 6);
    CHECK_EQ(foes[2].effectiveMove(), 6);

    sweep.slowChance = 0;
    auto dry = battle({giant}, {guard});
    dry.teleportUnit(true, 0, centre);
    dry.teleportUnit(false, 0, centre.neighbor(1));
    REQUIRE(dry.doAttackFrom(centre, 0));
    CHECK_EQ(dry.activeUnit().effectiveMove(), 6);
}

SUITE("Elite trials — a higher ice rank can freeze on retaliation without spending root") {
    AbilityBook spells;
    REQUIRE(!parseAbilities(R"({"abilities":[{"id":"frost_sweep","name":"Frost Sweep","kind":"passive",
        "slow_chance":100,"ice_turns":2,"freeze":true,"effects":[{"type":"frost_sweep"}]}]})",
        "ice.json", nullptr, spells));
    auto giant = stack(troop("Frost", 5, 1, 100, 2), 1, false);
    giant.grant(spells.find("frost_sweep"));
    auto eng = battle({stack(troop("Rider", 10, 1, 100, 6), 1, true)}, {giant});
    const auto centre = at(6, 3);
    eng.teleportUnit(true, 0, centre);
    eng.teleportUnit(false, 0, centre.neighbor(0));
    REQUIRE(eng.doAttackFrom(centre, 0));
    for (int turn : {1, 2}) {
        until(eng, true, 0);
        CHECK_EQ(eng.roundNumber(), turn + 1);
        CHECK(eng.activeUnit().hasCondition(kFrozen));
        CHECK(!eng.activeUnit().immobilizedOnce);
        CHECK_EQ(eng.activeUnit().effectiveMove(), 0);
        CHECK(eng.canAttackFrom(centre, 0));
        eng.doDefend();
    }
    until(eng, true, 0);
    CHECK_EQ(eng.activeUnit().effectiveMove(), 6);
    CHECK(!eng.activeUnit().hasCondition(kFrozen));
    CHECK(has(parseError(R"({"id":"f","name":"F","kind":"passive","slow_chance":101,
        "effects":[{"type":"frost_sweep"}]})"), "slow_chance"));
    CHECK(has(parseError(R"({"id":"f","name":"F","kind":"passive","ice_turns":0,
        "effects":[{"type":"frost_sweep"}]})"), "ice_turns"));
}

SUITE("Elite trials — Stonewall skips occupied cells and expires before the guard acts") {
    const auto guard = troop("Stone Guard", 10, 20, 100, 2, 0, {"stonewall"});
    auto eng = battle({stack(guard, 1, true)}, {stack(troop("Archer", 5, 1, 50, 4, 10), 1, false)});
    eng.teleportUnit(true, 0, at(6, 3));
    eng.teleportUnit(false, 0, at(6, 2));
    CHECK(eng.stonewallCells() == std::vector<HexCoord>{at(6, 4)});
    eng.teleportUnit(false, 0, at(6, 0));
    CHECK_EQ(eng.stonewallCells().size(), 2u);
    eng.doDefend();
    CHECK(!eng.clearTerrainSight(at(6, 0), at(6, 3)));
    CHECK(!eng.clearTerrainSight(at(6, 3), at(6, 0)));
    CHECK(!eng.canMoveTo(at(6, 2)));
    eng.doDefend();
    CHECK(eng.obstacles().empty());
    CHECK(eng.clearTerrainSight(at(6, 0), at(6, 3)));
}

SUITE("Control — the schema loads, and its rules are named errors") {
    REQUIRE(book().find("thorn_lash") && book().find("signal") && book().find("fire_pots"));
    CHECK(book().find("roots")->encounter);
    CHECK(book().find("challenge")->attack == AbilityDef::Attack::Strike);
    CHECK(book().find("thorn_lash")->attack == AbilityDef::Attack::Shot);
    CHECK(book().find("fire_pots")->effects[1].grows);
    // Immobilized is the big one: only an encounter power, on one stack.
    CHECK(has(parseError(R"({"id": "x", "name": "X", "kind": "active", "targeting": "enemy",
        "effects": [{"type": "condition", "condition": "immobilized"}]})"), "only in an encounter power"));
    CHECK(has(parseError(R"({"id": "x", "name": "X", "kind": "active", "targeting": "enemy", "encounter": true,
        "effects": [{"type": "condition", "condition": "immobilized", "radius": 1}]})"), "one stack"));
    CHECK(has(parseError(R"({"id": "x", "name": "X", "kind": "active", "targeting": "hex",
        "effects": [{"type": "zone", "zone": "z", "rounds": 2, "on_enter": true, "condition": "immobilized"}]})"), "never immobilizes"));
    CHECK(has(parseError(R"({"id": "x", "name": "X", "kind": "active", "targeting": "hex",
        "effects": [{"type": "zone", "zone": "z", "rounds": 2, "damage": 3}]})"), "on_enter or on_start"));
    CHECK(has(parseError(R"({"id": "x", "name": "X", "kind": "active", "targeting": "enemy", "encounter": true, "cooldown": 2,
        "effects": [{"type": "condition", "condition": "slowed"}]})"), "no cooldown"));
    CHECK(has(parseError(R"({"id": "x", "name": "X", "kind": "active", "targeting": "enemy", "attack": "strike", "range": 3,
        "effects": [{"type": "mark"}]})"), "no range"));
    CHECK(has(parseError(R"({"id": "x", "name": "X", "kind": "active", "targeting": "friend",
        "effects": [{"type": "condition", "condition": "slowed"}]})"), "lands on enemies"));
    CHECK(has(parseError(R"({"id": "x", "name": "X", "kind": "active", "targeting": "enemy",
        "effects": [{"type": "swap"}]})"), "swap needs targeting friend"));
}

SUITE("Control — slowed walks at most 2 hexes, until the end of its next turn") {
    CombatEngine eng = battle({stack(troop("Caster", 10, 1, 50), 1, true, {"slow_it"})},
                              {stack(troop("Runner", 5, 5, 50, 5), 1, false)});
    eng.teleportUnit(true, 0, at(1, 3));
    eng.teleportUnit(false, 0, at(9, 3));
    REQUIRE(eng.useAbility("slow_it", at(9, 3)));
    REQUIRE(isTurn(eng, false, 0));
    CHECK(eng.activeUnit().hasCondition(kSlowed));
    CHECK_EQ(eng.activeUnit().effectiveMove(), 2);
    const auto reach = eng.reachableTiles();
    CHECK(!reach.empty());
    for (const HexCoord& h : reach) CHECK(h.distanceTo(at(9, 3)) <= 2);
    eng.doDefend();
    until(eng, false, 0);
    CHECK(!eng.activeUnit().hasCondition(kSlowed));               // gone after its next turn
    CHECK_EQ(eng.activeUnit().effectiveMove(), 5);
}

SUITE("Control — immobilized cannot walk but strikes; once per stack per battle") {
    const UnitType* caster = troop("Root Caller", 10, 1, 50);
    const UnitType* bull = troop("Bull", 5, 10, 100, 4);
    CombatEngine eng = battle({stack(caster, 1, true, {"roots"}), stack(caster, 1, true, {"roots"})},
                              {stack(bull, 1, false), stack(bull, 1, false)});
    eng.teleportUnit(true, 0, at(1, 1));
    eng.teleportUnit(true, 1, at(6, 3));
    eng.teleportUnit(false, 0, step(at(6, 3), 0));                // next to the second caller
    eng.teleportUnit(false, 1, at(10, 5));
    REQUIRE(isTurn(eng, true, 0));
    REQUIRE(eng.useAbility("roots", eng.enemyArmy().stacks[0].pos));
    CHECK(eng.enemyArmy().stacks[0].hasCondition(kImmobilized));
    CHECK(eng.enemyArmy().stacks[0].immobilizedOnce);
    // The second caller cannot hold the same stack again: only the other is offered.
    REQUIRE(isTurn(eng, true, 1));
    const auto targets = eng.abilityTargets("roots");
    CHECK(!contains(targets, eng.enemyArmy().stacks[0].pos));
    CHECK(contains(targets, eng.enemyArmy().stacks[1].pos));
    CHECK(!eng.useAbility("roots", eng.enemyArmy().stacks[0].pos));
    eng.doDefend();
    REQUIRE(isTurn(eng, false, 0));
    CHECK(eng.reachableTiles().empty());                           // it cannot walk...
    CHECK(eng.canAttack(1));                                       // ...but strikes what stands next to it
    CHECK(!eng.canAttack(0));                                      // and walks to nothing
}

SUITE("Control — dazed walks or strikes, not both") {
    CombatEngine eng = battle({stack(troop("Dazer", 10, 1, 50), 1, true, {"daze_it"}), stack(troop("Target", 3, 1, 50), 1, true)},
                              {stack(troop("Brute", 5, 10, 100, 4), 1, false)});
    eng.teleportUnit(true, 0, at(1, 1));
    eng.teleportUnit(true, 1, at(5, 3));
    eng.teleportUnit(false, 0, at(8, 3));                          // three hexes off: a walk-and-strike without the daze
    REQUIRE(eng.useAbility("daze_it", at(8, 3)));
    REQUIRE(isTurn(eng, false, 0));
    CHECK(!eng.reachableTiles().empty());                          // it may walk
    CHECK(eng.attackHexesFor(1).empty());                          // but not walk and strike
    CHECK(!eng.canAttack(1));
}

SUITE("Control — weakened deals half damage") {
    CombatEngine eng = battle({stack(troop("Weakener", 10, 1, 50), 1, true, {"weaken_it"})},
                              {stack(troop("Brute", 5, 10, 100, 4), 4, false)});
    const double before = CombatEngine::damageRange(eng.enemyArmy().stacks[0], eng.playerArmy().stacks[0]).avg;
    REQUIRE(eng.useAbility("weaken_it", eng.enemyArmy().stacks[0].pos));
    const double after = CombatEngine::damageRange(eng.enemyArmy().stacks[0], eng.playerArmy().stacks[0]).avg;
    CHECK_NEAR(after / before, 0.5, 0.02);
}

SUITE("Control — a mark: -2 attack on others, the marker answers a blow on someone else, once per round") {
    const UnitType* guard = troop("Shield", 10, 6, 100);
    const UnitType* other = troop("Shield", 9, 6, 100);
    const UnitType* raider = troop("Raider", 5, 10, 100, 3);
    // The marker stands next to both raiders; the friend next to both as well.
    const HexCoord m = at(6, 3);
    CombatEngine eng = battle({stack(guard, 1, true, {"taunt"}), stack(other, 1, true)},
                              {stack(raider, 1, false), stack(raider, 1, false)});
    eng.teleportUnit(true, 0, m);
    eng.teleportUnit(false, 0, step(m, 0));
    eng.teleportUnit(false, 1, step(m, 1));
    const HexCoord f = step(step(m, 0), 1);                        // next to both raiders, not to the marker
    REQUIRE(f.distanceTo(step(m, 0)) == 1 && f.distanceTo(step(m, 1)) == 1 && f.distanceTo(m) > 1);
    eng.teleportUnit(true, 1, f);
    const double onFriend = CombatEngine::damageRange(eng.enemyArmy().stacks[0], eng.playerArmy().stacks[1]).avg;
    REQUIRE(eng.useAbility("taunt", m));
    const CombatUnit& r0 = eng.enemyArmy().stacks[0];
    REQUIRE(r0.mark() != nullptr);
    CHECK(r0.mark()->markerIsPlayer && r0.mark()->markerIndex == 0);
    CHECK(eng.enemyArmy().stacks[1].mark() != nullptr);
    CHECK(CombatEngine::damageRange(r0, eng.playerArmy().stacks[1]).avg < onFriend);   // -2 attack on the friend
    CHECK_NEAR(CombatEngine::damageRange(r0, eng.playerArmy().stacks[0]).avg, onFriend, 1e-9);   // none on its marker
    eng.drainEvents();
    eng.doDefend();                                                // the friend
    REQUIRE(isTurn(eng, false, 0));
    REQUIRE(eng.doAttackFrom(eng.activeUnit().pos, 1));            // it strikes the friend, not its marker
    const auto first = eng.drainEvents();
    int punish = 0;
    for (const auto& e : first)
        if (e.type == CombatEvent::Type::UnitAttacked && e.isPunish) {
            ++punish;
            CHECK(e.isPlayer && e.stackIndex == 0 && !e.targetIsPlayer && e.targetIndex == 0);
        }
    CHECK_EQ(punish, 1);
    CHECK(eng.playerArmy().stacks[0].hasPunished);
    REQUIRE(isTurn(eng, false, 1));
    REQUIRE(eng.doAttackFrom(eng.activeUnit().pos, 1));            // the second raider: the marker has answered this round
    int again = 0;
    for (const auto& e : eng.drainEvents()) again += e.type == CombatEvent::Type::UnitAttacked && e.isPunish;
    CHECK_EQ(again, 0);
}

SUITE("Control — a new mark replaces the old one") {
    const UnitType* guard = troop("Shield", 10, 6, 100);
    CombatEngine eng = battle({stack(guard, 1, true, {"taunt"}), stack(guard, 1, true, {"taunt"})},
                              {stack(troop("Raider", 5, 10, 100), 1, false)});
    const HexCoord r = at(6, 3);
    eng.teleportUnit(false, 0, r);
    eng.teleportUnit(true, 0, step(r, 3));
    eng.teleportUnit(true, 1, step(r, 0));
    REQUIRE(eng.useAbility("taunt", eng.playerArmy().stacks[0].pos));
    REQUIRE(isTurn(eng, true, 1));
    REQUIRE(eng.useAbility("taunt", eng.playerArmy().stacks[1].pos));
    int marks = 0;
    for (const auto& s : eng.enemyArmy().stacks[0].statuses) marks += s.markerIndex >= 0;
    CHECK_EQ(marks, 1);
    CHECK_EQ(eng.enemyArmy().stacks[0].mark()->markerIndex, 1);
}

SUITE("Control — the Hunter can lay a snare and pull prey into it in one turn") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    auto hunter = stack(troop("Hunter", 10, 1, 50, 4, 5), 1, true);
    for (const auto* id : {"barb_snare", "barbed_tongue"}) {
        const auto* power = rm.abilities().find(id);
        REQUIRE(power != nullptr);
        hunter.grant(power);
    }
    const auto* prey = troop("Prey", 5, 1, 100, 5);
    CombatEngine eng = battle({hunter}, {stack(prey, 1, false)});
    eng.teleportUnit(true, 0, at(2, 3));
    eng.teleportUnit(false, 0, at(6, 3));
    REQUIRE(eng.useAbility("barb_snare", at(5, 3)));
    CHECK(isTurn(eng, true, 0));
    CHECK(!eng.useAbility("barb_snare", at(5, 3)));
    REQUIRE(eng.useAbility("barbed_tongue", at(6, 3)));
    REQUIRE(isTurn(eng, false, 0));
    CHECK(eng.activeUnit().pos.distanceTo(at(2, 3)) == 3);
    CHECK(eng.activeUnit().hasCondition(kDazed));
    CHECK(eng.canMoveTo(at(3, 3)));
    CHECK(!eng.canAttack(0));
}

SUITE("Control — haste reaches nearby allies, leaves the caster free and expires on ally turns") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    for (const std::string id : {"quick_march", "tailwind"}) {
        const auto* power = rm.abilities().find(id);
        REQUIRE(power != nullptr);
        auto caster = stack(troop("Piper", 10, 1, 50), 1, true);
        caster.grant(power);
        const auto* soldier = troop("Soldier", 5, 1, 50, 4);
        CombatEngine eng = battle({caster, stack(soldier, 1, true), stack(soldier, 1, true)}, {stack(soldier, 1, false)});
        eng.teleportUnit(true, 0, at(4, 3));
        eng.teleportUnit(true, 1, at(6, 3));
        eng.teleportUnit(true, 2, at(7, 3));
        eng.teleportUnit(false, 0, at(5, 3));
        REQUIRE(eng.useAbility(id, at(4, 3)));
        CHECK(isTurn(eng, true, 0));
        CHECK(!eng.useAbility(id, at(4, 3)));
        const auto& allies = eng.playerArmy().stacks;
        CHECK_EQ(allies[0].effectiveMove(), id == "tailwind" ? 4 : 5);
        CHECK_EQ(allies[2].effectiveMove(), 4);
        CHECK_EQ(eng.enemyArmy().stacks[0].effectiveMove(), 4);
        for (int turn = 0; turn < (id == "tailwind" ? 2 : 1); ++turn) {
            until(eng, true, 1);
            CHECK_EQ(allies[1].effectiveMove(), id == "tailwind" ? 5 : 6);
            CHECK_EQ(allies[1].effectiveSpeed(), id == "tailwind" ? 7 : 5);
            eng.doDefend();
        }
        CHECK_EQ(allies[1].effectiveMove(), 4);
        CHECK_EQ(allies[1].effectiveSpeed(), 5);
    }
}

SUITE("Control — rough ground stops a walk at the edge, including explicit routes") {
    const UnitType* caster = troop("Warden", 10, 1, 50, 6);
    const UnitType* walker = troop("Walker", 5, 5, 100, 6);
    CombatEngine eng = battle({stack(caster, 1, true, {"bog"})}, {stack(walker, 1, false)});
    eng.teleportUnit(true, 0, at(1, 3));
    eng.teleportUnit(false, 0, at(8, 3));
    REQUIRE(eng.useAbility("bog", at(6, 3)));
    CHECK(eng.canMoveTo(at(7, 3)));
    CHECK(!eng.canMoveTo(at(6, 3)));
    CHECK(!eng.doMoveAlong({at(7, 3), at(6, 3)}));
    CHECK(eng.routeTo(at(6, 3)).empty());
    REQUIRE(eng.doMoveAlong({at(7, 3)}));
    until(eng, true, 0);
    CHECK(eng.canMoveTo(at(6, 3)));
    until(eng, false, 0);
    CHECK_EQ(eng.activeUnit().effectiveMove(), 2);
    CHECK(eng.canMoveTo(at(6, 3)));
    CHECK(!eng.canMoveTo(at(5, 3)));
}

SUITE("Control — a zone sets off on entering, never blocks, and the routed walk goes round it") {
    const UnitType* caster = troop("Trapper", 10, 1, 50);
    const UnitType* walker = troop("Walker", 5, 5, 100, 6);
    CombatEngine eng = battle({stack(caster, 1, true, {"caltrops"})}, {stack(walker, 1, false)});
    eng.teleportUnit(true, 0, at(1, 3));
    eng.teleportUnit(false, 0, at(9, 3));
    REQUIRE(eng.useAbility("caltrops", at(6, 3)));
    REQUIRE(eng.zones().size() == 1);
    const auto cells = eng.zones()[0].cells;
    CHECK_EQ(static_cast<int>(cells.size()), 3);
    CHECK(contains(cells, at(6, 3)) && contains(cells, at(6, 4)) && contains(cells, at(6, 2)));
    REQUIRE(isTurn(eng, false, 0));
    CHECK(contains(eng.reachableTiles(), at(6, 3)));               // zones do not block movement
    // Straight west runs through it; the routed walk to the far side goes round.
    const HexCoord beyond = at(5, 3);
    CHECK(eng.hazardAlong(false, at(9, 3), at(9, 3).lineTo(beyond)).triggers > 0);
    CHECK_EQ(eng.walkHazard(beyond).triggers, 0);
    eng.drainEvents();
    eng.doMove(beyond);
    CHECK_EQ(count(eng.drainEvents(), CombatEvent::Type::ZoneTriggered), 0);
    CHECK(eng.enemyArmy().stacks[0].pos == beyond);
    // Into it: it sets off — damage and slowed.
    until(eng, false, 0);
    const int hp = eng.enemyArmy().stacks[0].totalHp();
    eng.drainEvents();
    eng.doMove(at(6, 3));
    const auto events = eng.drainEvents();
    CHECK_EQ(count(events, CombatEvent::Type::ZoneTriggered), 1);
    CHECK_EQ(eng.enemyArmy().stacks[0].totalHp(), hp - 7);
    CHECK(eng.enemyArmy().stacks[0].hasCondition(kSlowed));
}

SUITE("Control — a zone on the hex a stack starts its turn on, for its rounds; it grows with level") {
    const UnitType* potter = troop("Potter", 10, 1, 50);
    CombatEngine eng = battle({stack(potter, 1, true, {"fire_pots"})}, {stack(troop("Squatter", 5, 5, 200, 3), 1, false)});
    eng.teleportUnit(true, 0, at(1, 3));
    eng.teleportUnit(false, 0, at(6, 3));
    REQUIRE(eng.useAbility("fire_pots", at(6, 3)));                // under the enemy: targeting hex takes held hexes
    REQUIRE(eng.zones().size() == 1);
    CHECK_EQ(eng.zones()[0].damage, 9);                            // level 1: the +5 opens at level 3
    // Round 1: its turn starts on the fire.
    CHECK_EQ(eng.enemyArmy().stacks[0].totalHp(), 200 - 9);
    eng.doDefend();
    // Round 2 (rounds 1: the rest of round 1 and one more).
    REQUIRE(eng.roundNumber() == 2);
    eng.doDefend();
    CHECK_EQ(eng.enemyArmy().stacks[0].totalHp(), 200 - 18);
    eng.drainEvents();
    eng.doDefend();
    REQUIRE(eng.roundNumber() == 3);
    CHECK(eng.zones().empty());
    CHECK_EQ(count(eng.drainEvents(), CombatEvent::Type::ZoneExpired), 1);
    eng.doDefend();
    CHECK_EQ(eng.enemyArmy().stacks[0].totalHp(), 200 - 18);       // gone: no third burn
    // At level 3 the same pots burn for 14.
    CombatUnit veteran = stack(potter, 1, true, {"fire_pots"});
    veteran.scLevel = 3;
    CombatEngine lvl = battle({veteran}, {stack(troop("Squatter", 5, 5, 200, 3), 1, false)});
    lvl.teleportUnit(false, 0, at(6, 3));
    REQUIRE(lvl.useAbility("fire_pots", at(6, 3)));
    CHECK_EQ(lvl.zones()[0].damage, 14);
}

SUITE("Control — forced movement into a zone sets it off") {
    const UnitType* caster = troop("Trapper", 10, 1, 50);
    const UnitType* shover = troop("Shover", 9, 1, 50);
    CombatEngine eng = battle({stack(caster, 1, true, {"caltrops"}), stack(shover, 1, true, {"shove"})},
                              {stack(troop("Victim", 5, 5, 100, 3), 1, false)});
    const HexCoord v = at(6, 3);
    eng.teleportUnit(false, 0, v);
    eng.teleportUnit(true, 1, step(v, 3));                         // west of it: a push runs east
    eng.teleportUnit(true, 0, at(1, 0));
    const HexCoord landing = step(v, 0, 2);
    REQUIRE(eng.useAbility("caltrops", landing));
    REQUIRE(eng.zones().size() == 1 && eng.zones()[0].has(landing));
    REQUIRE(isTurn(eng, true, 1));
    eng.drainEvents();
    REQUIRE(eng.useAbility("shove", v));
    const auto events = eng.drainEvents();
    CHECK_EQ(count(events, CombatEvent::Type::ZoneTriggered), 1);
    CHECK_EQ(eng.enemyArmy().stacks[0].totalHp(), 100 - 7);
    CHECK(eng.enemyArmy().stacks[0].hasCondition(kSlowed));
}

SUITE("Control — a slide goes where the user says, over open hexes within its distance") {
    const HexCoord e = at(6, 3), tree = step(e, 0);
    CombatEngine eng = battle({stack(troop("Hurler", 10, 1, 50), 1, true, {"hurl"}), stack(troop("Friend", 3, 1, 50), 1, true)},
                              {stack(troop("Victim", 5, 5, 100, 3), 1, false)}, wide({tree}));
    eng.teleportUnit(false, 0, e);
    eng.teleportUnit(true, 0, step(e, 3));
    eng.teleportUnit(true, 1, step(e, 1));
    const auto dests = eng.abilityDestinations("hurl", e);
    CHECK(!dests.empty());
    CHECK(!contains(dests, tree));                                  // never into an obstacle
    CHECK(!contains(dests, step(e, 1)) && !contains(dests, step(e, 3)));   // nor onto a stack
    for (const HexCoord& h : dests) CHECK(h.distanceTo(e) <= 3);
    CHECK(!contains(dests, step(e, 0, 4)));
    CHECK(!eng.useAbility("hurl", e));                             // a slide needs its destination
    const HexCoord pick = step(e, 5, 3);
    REQUIRE(contains(dests, pick));
    eng.drainEvents();
    REQUIRE(eng.useAbility("hurl", e, pick));
    CHECK(eng.enemyArmy().stacks[0].pos == pick);
    bool slid = false;
    for (const auto& ev : eng.drainEvents()) slid |= ev.type == CombatEvent::Type::UnitShoved && ev.how == "slide";
    CHECK(slid);
}

SUITE("Control — an at-will strike: the unit's own blow, riders only on a hit, no cooldown") {
    // The roll stands for "on a hit": over seeds, some uses mark and some do not; all strike.
    bool marked = false, unmarked = false;
    for (uint32_t seed = 1; seed <= 30 && !(marked && unmarked); ++seed) {
        CombatEngine eng = battle({stack(troop("Challenger", 10, 4, 60), 1, true, {"lucky_challenge"})},
                                  {stack(troop("Foe", 5, 4, 60), 3, false)}, wide(), seed);
        eng.teleportUnit(true, 0, at(5, 3));
        eng.teleportUnit(false, 0, at(8, 3));                      // a walk-and-strike
        REQUIRE(eng.useAbility("lucky_challenge", at(8, 3)));
        const auto events = eng.drainEvents();
        bool success = false, hit = false;
        for (const auto& ev : events) {
            if (ev.type == CombatEvent::Type::AbilityUsed) success = ev.success;
            hit |= ev.type == CombatEvent::Type::UnitDamaged && !ev.isPlayer && ev.stackIndex == 0;
        }
        CHECK(hit);
        CHECK(eng.playerArmy().stacks[0].pos.distanceTo(eng.enemyArmy().stacks[0].pos) == 1);   // it walked up
        const bool hasMark = eng.enemyArmy().stacks[0].mark() != nullptr;
        CHECK_EQ(hasMark, success);
        CHECK_EQ(eng.enemyArmy().stacks[0].hasCondition(kSlowed), success);   // both riders: one does not undo the other
        (success ? marked : unmarked) = true;
        // No cooldown: next turn it may strike so again.
        until(eng, true, 0);
        CHECK(eng.abilityBlocked("lucky_challenge").empty());
    }
    CHECK(marked);
    CHECK(unmarked);
}

SUITE("Control — an at-will shot: no ammunition, no retaliation, never engaged") {
    CombatEngine eng = battle({stack(troop("Lasher", 10, 5, 50), 1, true, {"thorn_lash"})},
                              {stack(troop("Charger", 5, 9, 100, 4), 2, false)});
    eng.teleportUnit(true, 0, at(3, 3));
    eng.teleportUnit(false, 0, at(6, 3));
    REQUIRE(eng.abilityStrikeHexes("thorn_lash", at(6, 3)) == std::vector<HexCoord>{at(3, 3)});
    const int hp = eng.playerArmy().stacks[0].totalHp();
    REQUIRE(eng.useAbility("thorn_lash", at(6, 3)));
    CHECK(eng.enemyArmy().stacks[0].totalHp() < 200);
    CHECK_EQ(eng.playerArmy().stacks[0].totalHp(), hp);            // no retaliation
    CHECK(eng.enemyArmy().stacks[0].hasCondition(kSlowed));
    CHECK(eng.playerArmy().stacks[0].pos == at(3, 3));             // it did not walk
    CombatEngine close = battle({stack(troop("Lasher", 10, 5, 50), 1, true, {"thorn_lash"})},
                                {stack(troop("Charger", 5, 9, 100, 4), 2, false), stack(troop("Far", 4, 9, 100, 4), 1, false)});
    close.teleportUnit(true, 0, at(3, 3));
    close.teleportUnit(false, 0, at(4, 3));
    close.teleportUnit(false, 1, at(6, 1));
    CHECK(!close.abilityBlocked("thorn_lash").empty());           // an enemy next to it: no shot
}

SUITE("Control — push and step into its place") {
    CombatEngine eng = battle({stack(troop("Promachos", 10, 3, 80), 1, true, {"othismos"})},
                              {stack(troop("Line", 5, 3, 80), 2, false)});
    const HexCoord e = at(6, 3);
    eng.teleportUnit(false, 0, e);
    eng.teleportUnit(true, 0, step(e, 3));
    REQUIRE(eng.useAbility("othismos", e));
    CHECK(eng.enemyArmy().stacks[0].pos == step(e, 0));
    CHECK(eng.playerArmy().stacks[0].pos == e);
}

SUITE("Carnyx War Note — range, level and one follow-up per melee attack") {
    ResourceManager resources;
    REQUIRE(!resources.load("data"));
    const auto* note = resources.abilities().find("war_note");
    REQUIRE(note && note->kind == AbilityDef::Kind::Aura);
    CombatUnit horn = stack(troop("Horn", 4, 1, 200), 1, true);
    horn.grant(note);
    const auto ally = stack(troop("Blade", 10, 4, 200), 1, true);
    const auto foe = stack(troop("Guard", 5, 1, 200), 1, false);
    const auto origin = at(5, 3);
    int doubles = 0;
    for (int level = 1; level <= 5; ++level) {
        horn.scLevel = level;
        const int expected = 15 + 5 * (level - 1);
        CHECK_EQ(auraSummary(*note, level).mods.doubleStrikePct, expected);
        for (int seed = 1; seed <= 30; ++seed) {
            auto fight = battle({ally, horn}, {foe}, wide(), seed);
            fight.teleportUnit(true, 0, origin);
            fight.teleportUnit(false, 0, step(origin, 0));
            fight.teleportUnit(true, 1, step(origin, 3, 4));
            CHECK_EQ(fight.previewAttack(0, origin).doubleStrikePct, 0);
            fight.teleportUnit(true, 1, step(origin, 3, 3));
            CHECK_EQ(fight.previewAttack(0, origin).doubleStrikePct, expected);
            CHECK_EQ(fight.playerArmy().stacks[1].auraDoubleStrikePct, 0);
            CHECK_EQ(fight.enemyArmy().stacks[0].auraDoubleStrikePct, 0);
            REQUIRE(fight.doAttackFrom(origin, 0));
            const auto events = fight.drainEvents();
            const int second = std::count_if(events.begin(), events.end(), [](const auto& e) { return e.isDoubleStrike; });
            CHECK(second <= 1);
            CHECK_EQ(count(events, CombatEvent::Type::UnitAttacked), 2 + second);
            CHECK_EQ(fight.enemyArmy().stacks[0].totalHp(), 200 - 4 * (1 + second));
            doubles += second;
        }
    }
    CHECK(doubles > 0 && doubles < 150);
}

SUITE("Control — +2 attack on the friend who acts next, until its strike") {
    const UnitType* friendly = troop("Spears", 9, 5, 50);
    CombatEngine eng = battle({stack(troop("Carnyx", 10, 2, 50), 1, true, {"next_blow_test"}), stack(friendly, 3, true),
                               stack(troop("Late", 3, 5, 50), 3, true)},
                              {stack(troop("Foe", 5, 5, 200), 1, false)});
    const HexCoord e = at(6, 3);
    eng.teleportUnit(false, 0, e);
    eng.teleportUnit(true, 0, step(e, 3));
    eng.teleportUnit(true, 1, step(e, 2));
    eng.teleportUnit(true, 2, step(e, 4));
    REQUIRE(eng.useAbility("next_blow_test", e));
    const CombatUnit& next = eng.playerArmy().stacks[1];
    CHECK(next.hasStatus("next_blow_test"));
    CHECK(!eng.playerArmy().stacks[2].hasStatus("next_blow_test"));
    CHECK_EQ(next.statusMods().attack, 2);
    REQUIRE(isTurn(eng, true, 1));
    REQUIRE(eng.doAttackFrom(next.pos, 0));
    CHECK(!eng.playerArmy().stacks[1].hasStatus("next_blow_test"));    // spent on that strike
}

SUITE("Control — free steps: friends next to him step 1 hex before the turn goes on") {
    CombatEngine eng = battle({stack(troop("Auletes", 10, 2, 50), 1, true, {"signal"}), stack(troop("Phalanx", 4, 5, 50), 2, true)},
                              {stack(troop("Foe", 5, 5, 200), 1, false)});
    const HexCoord e = at(6, 3);
    eng.teleportUnit(false, 0, e);
    eng.teleportUnit(true, 0, step(e, 3));
    eng.teleportUnit(true, 1, step(step(e, 3), 3));                // next to him, behind
    REQUIRE(eng.useAbility("signal", e));
    REQUIRE(eng.hasPendingSteps());
    CHECK_EQ(eng.pendingSteps().front().stackIndex, 1);
    CHECK_EQ(eng.pendingSteps().front().distance, 1);
    CHECK(isTurn(eng, true, 0));                                   // the turn waits
    eng.doDefend();
    CHECK(isTurn(eng, true, 0));                                   // nothing else is taken meanwhile
    const auto targets = eng.freeStepTargets(1);
    CHECK(!targets.empty());
    for (const HexCoord& h : targets) CHECK(h.distanceTo(eng.playerArmy().stacks[1].pos) == 1);
    const HexCoord to = targets.front();
    eng.drainEvents();
    REQUIRE(eng.doFreeStep(1, to));
    CHECK(eng.playerArmy().stacks[1].pos == to);
    bool free = false;
    for (const auto& ev : eng.drainEvents()) free |= ev.type == CombatEvent::Type::UnitMoved && ev.freeStep;
    CHECK(free);
    CHECK(!eng.hasPendingSteps());
    CHECK(!isTurn(eng, true, 0));                                  // and the turn has passed
}

SUITE("Control — a swap trades places, and marks the enemies around where he lands") {
    CombatEngine eng = battle({stack(troop("Tarian", 10, 3, 80), 1, true, {"leap"}), stack(troop("Slingers", 2, 5, 20, 3, 6), 4, true)},
                              {stack(troop("Raider", 5, 8, 60), 2, false)});
    const HexCoord s = at(5, 3), t = at(3, 3);
    eng.teleportUnit(true, 0, t);
    eng.teleportUnit(true, 1, s);
    eng.teleportUnit(false, 0, step(s, 0));
    REQUIRE(eng.useAbility("leap", s));
    CHECK(eng.playerArmy().stacks[0].pos == s);
    CHECK(eng.playerArmy().stacks[1].pos == t);
    REQUIRE(eng.enemyArmy().stacks[0].mark());
    CHECK_EQ(eng.enemyArmy().stacks[0].mark()->markerIndex, 0);
}

SUITE("Control — an encounter power is refused the second time, for the whole battle") {
    CombatEngine eng = battle({stack(troop("Root Caller", 10, 1, 50), 1, true, {"roots"})},
                              {stack(troop("Bull", 5, 10, 100, 4), 1, false), stack(troop("Ox", 4, 10, 100, 4), 1, false)});
    REQUIRE(eng.useAbility("roots", eng.enemyArmy().stacks[0].pos));
    until(eng, true, 0);
    CHECK(eng.roundNumber() == 2);
    CHECK(has(eng.abilityBlocked("roots"), "used this battle"));
    CHECK(eng.abilityTargets("roots").empty());
    CHECK(!eng.useAbility("roots", eng.enemyArmy().stacks[1].pos));
    eng.doDefend();
    until(eng, true, 0);
    CHECK(!eng.abilityBlocked("roots").empty());
}

// ── Troop traits ──────────────────────────────────────────────────────────────

namespace {
// The damage `side`'s stack `index` took in these events (its own UnitDamaged, not a bodyguard's).
int damageTo(const std::vector<CombatEvent>& events, bool side, int index) {
    int n = 0;
    for (const auto& e : events)
        if (e.type == CombatEvent::Type::UnitDamaged && e.isPlayer == side && e.stackIndex == index) n += e.damage;
    return n;
}
} // namespace

SUITE("Traits — ride_down: +25% on a stack that carries a condition or a mark") {
    const UnitType* slower = troop("Slower", 10, 1, 50);
    const UnitType* rider = troop("Gododdin", 9, 8, 40, 4, 0, {"ride_down"});
    auto blow = [&](bool slowFirst) {
        CombatEngine eng = battle({stack(slower, 1, true, {"slow_it"}), stack(rider, 5, true)},
                                  {stack(troop("Target", 5, 1, 1000), 1, false)});
        eng.teleportUnit(false, 0, at(6, 3));
        eng.teleportUnit(true, 0, at(1, 0));
        eng.teleportUnit(true, 1, step(at(6, 3), 3));
        if (slowFirst) eng.useAbility("slow_it", at(6, 3)); else eng.doDefend();
        const double preview = eng.previewAttack(0).damage.avg;
        eng.drainEvents();
        eng.doAttackFrom(eng.activeUnit().pos, 0);
        return std::make_pair(preview, damageTo(eng.drainEvents(), false, 0));
    };
    const auto plain = blow(false), down = blow(true);
    CHECK(plain.second > 0);
    CHECK_EQ(down.second, plain.second + plain.second / 4);
    CHECK_NEAR(down.first / plain.first, 1.25, 1e-9);              // the preview says so too
}

SUITE("Traits — shield_wall: +2 defence while a friend stands next to it") {
    const UnitType* wall = troop("Armoured", 5, 5, 30, 3, 0, {"shield_wall"});
    CombatEngine eng = battle({stack(wall, 5, true), stack(troop("Friend", 4, 5, 30), 5, true)},
                              {stack(troop("Foe", 3, 5, 30), 5, false)});
    eng.teleportUnit(true, 0, at(3, 3));
    eng.teleportUnit(true, 1, at(1, 0));
    const int alone = eng.playerArmy().stacks[0].effectiveDefense();
    CHECK_EQ(eng.playerArmy().stacks[0].auraBonus, 0);
    eng.teleportUnit(true, 1, step(at(3, 3), 1));
    CHECK_EQ(eng.playerArmy().stacks[0].auraBonus, 2);
    CHECK_EQ(eng.playerArmy().stacks[0].effectiveDefense(), alone + 2);
    CHECK_EQ(eng.playerArmy().stacks[1].auraBonus, 0);             // its own trait, not an aura for the friend
}

SUITE("Traits — parting_shot: a step of up to 2 hexes after a shot, then the turn ends") {
    const UnitType* archer = troop("Rider Archer", 10, 6, 20, 4, 8, {"parting_shot"});
    CombatEngine eng = battle({stack(archer, 4, true)}, {stack(troop("Foe", 5, 5, 60, 3), 3, false)});
    eng.teleportUnit(true, 0, at(3, 3));
    eng.teleportUnit(false, 0, at(8, 3));
    eng.doAttack(0);
    REQUIRE(eng.hasPendingSteps());
    CHECK_EQ(eng.pendingSteps().front().stackIndex, 0);
    CHECK_EQ(eng.pendingSteps().front().distance, 2);
    CHECK(isTurn(eng, true, 0));
    const HexCoord back = step(at(3, 3), 3, 2);
    REQUIRE(contains(eng.freeStepTargets(0), back));
    REQUIRE(eng.doFreeStep(0, back));
    CHECK(eng.playerArmy().stacks[0].pos == back);
    CHECK(isTurn(eng, false, 0));
    // The battle computer shoots and takes the step in one turn; a shot is worth the step.
    CombatEngine ai = battle({stack(archer, 4, true)}, {stack(troop("Foe", 5, 5, 60, 3), 3, false)});
    ai.teleportUnit(true, 0, at(3, 3));
    ai.teleportUnit(false, 0, at(8, 3));
    CombatAI::takeTurn(ai);
    CHECK(!ai.hasPendingSteps());
    CHECK(isTurn(ai, false, 0));
    CHECK(ai.enemyArmy().stacks[0].totalHp() < 180);
    const UnitType* plainArcher = troop("Plain Archer", 10, 6, 20, 4, 8);
    CombatEngine plain = battle({stack(plainArcher, 4, true)}, {stack(troop("Foe", 5, 5, 60, 3), 3, false)});
    plain.teleportUnit(true, 0, at(3, 3));
    plain.teleportUnit(false, 0, at(8, 3));
    CombatEngine traited = battle({stack(archer, 4, true)}, {stack(troop("Foe", 5, 5, 60, 3), 3, false)});
    traited.teleportUnit(true, 0, at(3, 3));
    traited.teleportUnit(false, 0, at(8, 3));
    auto shot = [](const CombatEngine& eng) {
        for (const auto& c : CombatAI::scoreActions(eng)) if (c.kind == CombatAI::Candidate::Kind::Attack) return c.score;
        return -1e9;
    };
    CHECK(shot(traited) >= shot(plain));
}

SUITE("Elite trials — Mounted Archery splits three hexes around one full-strength shot") {
    const auto archer = stack(troop("Rider Archer", 10, 10, 30, 6, 12, {"mounted_archery"}), 1, true);
    const auto foe = stack(troop("Foe", 5, 5, 100), 1, false);
    for (int walked : {0, 1, 2, 3}) {
        auto eng = battle({archer}, {foe});
        eng.teleportUnit(true, 0, at(5, 0));
        eng.teleportUnit(false, 0, at(5, 6));
        CHECK(eng.canMoveTo(at(5, 4)));  // normal movement remains six
        CHECK(!eng.canAttackFrom(at(5, 4), 0));
        const auto from = at(5, walked);
        const auto preview = eng.previewAttack(0, from);
        REQUIRE(preview.valid && preview.ranged);
        CHECK_EQ(preview.damage.min, CombatEngine::shotDamage(10, 6 - walked, false));
        eng.drainEvents();
        REQUIRE(eng.doAttackFrom(from, 0));
        CHECK_EQ(eng.enemyArmy().stacks[0].totalHp(), 100 - preview.damage.min);
        CHECK_EQ(eng.playerArmy().stacks[0].shotsLeft, 11);
        CHECK_EQ(eng.hasPendingSteps(), walked < 3);
        if (walked < 3) {
            CHECK_EQ(eng.pendingSteps().front().distance, 3 - walked);
            CHECK(!eng.doAttackFrom(from, 0));
            CHECK(!eng.doFreeStep(0, at(5, 4)));
            REQUIRE(eng.doFreeStep(0, at(5, 3)));
        }
        CHECK(isTurn(eng, false, 0));
        const auto events = eng.drainEvents();
        CHECK_EQ(count(events, CombatEvent::Type::UnitAttacked), 1);
        int steps = 0;
        for (const auto& ev : events)
            if (ev.type == CombatEvent::Type::UnitMoved) steps += int(ev.path.size());
        CHECK_EQ(steps, 3);
        until(eng, true, 0);
        CHECK(eng.canAttackFrom(at(5, 0), 0));  // usable on consecutive turns
    }
}

SUITE("Elite trials — Mounted Archery obeys engagement, route length and movement conditions") {
    auto archer = stack(troop("Rider Archer", 10, 10, 30, 6, 12, {"mounted_archery"}), 1, true);
    const auto foe = stack(troop("Foe", 5, 5, 100), 1, false);
    auto eng = battle({archer}, {foe, foe});
    eng.teleportUnit(true, 0, at(5, 0));
    eng.teleportUnit(false, 0, at(5, 6));
    eng.teleportUnit(false, 1, at(5, 3));
    CHECK(!eng.canAttackFrom(at(5, 2), 0));  // another enemy would engage the shooter
    eng.teleportUnit(false, 1, at(10, 4));
    const std::vector<HexCoord> detour = {at(4, 1), at(4, 2), at(4, 3), at(5, 2)};
    REQUIRE(eng.isLegalRoute(detour));
    CHECK(eng.canAttackFrom(detour.back(), 0));
    CHECK(!eng.doAttackAlong(detour, 0));
    eng.teleportUnit(false, 1, at(5, 1));
    CHECK(!eng.canShoot(eng.activeUnit()));
    CHECK(!eng.canAttackFrom(at(5, 3), 0));  // no Parthian Shot
    CHECK(!eng.previewAttack(1, at(5, 0)).ranged);
    for (auto condition : {kSlowed, kDazed, kFrozen}) {
        archer.statuses = {{"test", {}, 2, false, condition}};
        auto limited = battle({archer}, {foe});
        limited.teleportUnit(true, 0, at(5, 0));
        limited.teleportUnit(false, 0, at(5, 6));
        CHECK(!limited.canAttackFrom(at(5, 3), 0));
        REQUIRE(limited.doAttackFrom(at(5, 0), 0));
        CHECK_EQ(limited.hasPendingSteps(), condition == kSlowed);
        if (limited.hasPendingSteps()) CHECK_EQ(limited.pendingSteps().front().distance, 2);
    }
}

SUITE("Elite trials — Mounted Archery AI rides around a blocked line to fire") {
    const auto foe = stack(troop("Foe", 5, 5, 100), 1, false);
    for (std::string trait : {"parting_shot", "mounted_archery"}) {
        const auto archer = stack(troop("Rider Archer", 10, 10, 30, 6, 12, {trait}), 1, true);
        auto eng = battle({archer}, {foe}, wide({at(5, 3)}));
        eng.teleportUnit(true, 0, at(5, 0));
        eng.teleportUnit(false, 0, at(5, 6));
        CHECK(!eng.canAttackFrom(at(5, 0), 0));
        CHECK_EQ(eng.canAttack(0), trait == "mounted_archery");
        eng.drainEvents();
        CombatAI::takeTurn(eng);
        CHECK(!eng.hasPendingSteps());
        CHECK(isTurn(eng, false, 0));
        CHECK_EQ(eng.playerArmy().stacks[0].shotsLeft, trait == "mounted_archery" ? 11 : 12);
        CHECK_EQ(eng.enemyArmy().stacks[0].totalHp() < 100, trait == "mounted_archery");
    }
}

SUITE("Traits — charge: +5% per hex walked before the strike, at most +25%") {
    const UnitType* knight = troop("Rider Knight", 10, 10, 60, 8, 0, {"charge"});
    auto strike = [&](int walk) {
        CombatEngine eng = battle({stack(knight, 2, true)}, {stack(troop("Target", 5, 1, 1000), 1, false)});
        const HexCoord t = at(10, 3);
        eng.teleportUnit(false, 0, t);
        eng.teleportUnit(true, 0, step(t, 3, walk + 1));
        const HexCoord from = step(t, 3);
        const double preview = eng.previewAttack(0, from).damage.avg;
        eng.drainEvents();
        REQUIRE(eng.doAttackFrom(from, 0));
        return std::make_pair(preview, damageTo(eng.drainEvents(), false, 0));
    };
    const auto still = strike(0), three = strike(3), seven = strike(7);
    CHECK(still.second > 0);
    CHECK_EQ(three.second, still.second * 115 / 100);
    CHECK_EQ(seven.second, still.second * 125 / 100);             // capped
    CHECK_NEAR(three.first / still.first, 1.15, 0.01);
}

// ── The battle computer ───────────────────────────────────────────────────────

SUITE("AI — slides an enemy into its own side's zone") {
    // The pit (40 a stack walking in) lies three hexes from the brute; the hurler is weak.
    const UnitType* digger = troop("Digger", 10, 1, 50);
    const UnitType* hurler = troop("Hurler", 9, 1, 50);
    const UnitType* brute = troop("Brute", 5, 20, 50, 3);
    CombatEngine eng = battle({stack(digger, 1, true, {"pit"}), stack(hurler, 1, true, {"hurl"})}, {stack(brute, 1, false)});
    const HexCoord e = at(7, 3);
    eng.teleportUnit(false, 0, e);
    eng.teleportUnit(true, 1, step(e, 3));
    eng.teleportUnit(true, 0, at(1, 0));
    const HexCoord pit = at(7, 0);
    REQUIRE(eng.useAbility("pit", pit));
    REQUIRE(isTurn(eng, true, 1));
    const auto choice = CombatAI::chooseAction(eng);
    CHECK(choice.kind == CombatAI::Candidate::Kind::Ability);
    CHECK(choice.ability == "hurl");
    CHECK(choice.hasDest && eng.zones()[0].has(choice.dest));
    // Every hurl into the pit beats every hurl elsewhere.
    double into = -1e9, beside = -1e9;
    for (const auto& c : CombatAI::scoreActions(eng)) {
        if (c.ability != "hurl" || !c.hasDest) continue;
        (eng.zones()[0].has(c.dest) ? into : beside) = std::max(eng.zones()[0].has(c.dest) ? into : beside, c.score);
    }
    CHECK(into > beside);
    CombatAI::takeTurn(eng);
    CHECK_EQ(eng.enemyArmy().stacks[0].totalHp(), 50 - 40);
}

SUITE("AI — walks round an enemy zone when a free way exists, and scores standing in it low") {
    const UnitType* caster = troop("Trapper", 10, 1, 500);
    const UnitType* walker = troop("Walker", 5, 5, 100, 5);
    CombatEngine eng = battle({stack(caster, 1, true, {"caltrops"})}, {stack(walker, 4, false)});
    eng.teleportUnit(true, 0, at(1, 3));
    eng.teleportUnit(false, 0, at(10, 3));
    REQUIRE(eng.useAbility("caltrops", at(7, 3)));
    REQUIRE(isTurn(eng, false, 0));
    double inZone = -1e9, besideZone = -1e9;
    for (const auto& c : CombatAI::scoreActions(eng)) {
        if (c.kind != CombatAI::Candidate::Kind::Move) continue;
        if (c.hex == at(7, 3)) inZone = c.score;
        if (c.hex == at(7, 5)) besideZone = c.score;          // as far west, out of the line
    }
    CHECK(inZone > -1e8 && besideZone > -1e8);
    CHECK(besideZone > inZone);
    eng.drainEvents();
    CombatAI::takeTurn(eng);
    CHECK_EQ(count(eng.drainEvents(), CombatEvent::Type::ZoneTriggered), 0);
    CHECK(eng.enemyArmy().stacks[0].pos.distanceTo(at(1, 3)) < at(10, 3).distanceTo(at(1, 3)));   // it still came on
}

SUITE("AI — holds an encounter power for a better turn") {
    // Slingers behind; a mouse that can reach them (a small gain) and an ox far off.
    const UnitType* caller = troop("Root Caller", 10, 1, 50);
    const UnitType* sling = troop("Slingers", 2, 40, 20, 3, 8);
    const UnitType* mouse = troop("Mouse", 1, 2, 10, 4);
    const UnitType* ox = troop("Ox", 1, 60, 300, 4);
    auto setup = [&](HexCoord oxAt) {
        CombatEngine eng = battle({stack(caller, 1, true, {"roots"}), stack(sling, 10, true)},
                                  {stack(mouse, 1, false), stack(ox, 1, false)});
        eng.teleportUnit(true, 0, at(3, 0));
        eng.teleportUnit(true, 1, at(1, 3));
        eng.teleportUnit(false, 0, at(5, 3));                      // the mouse: within a walk of the slingers
        eng.teleportUnit(false, 1, oxAt);
        return eng;
    };
    auto rootsOn = [](const CombatEngine& eng, HexCoord h) {
        for (const auto& c : CombatAI::scoreActions(eng)) if (c.ability == "roots" && c.hex == h) return true;
        return false;
    };
    // Round one, only the mouse in reach: held.
    CombatEngine small = setup(at(12, 6));
    REQUIRE(isTurn(small, true, 0));
    CHECK(!rootsOn(small, at(5, 3)));
    CHECK(CombatAI::chooseAction(small).ability != "roots");
    // The ox within a walk of the slingers: worth it now.
    CombatEngine big = setup(at(5, 5));
    REQUIRE(isTurn(big, true, 0));
    const auto choice = CombatAI::chooseAction(big);
    CHECK(choice.ability == "roots");
    CHECK(choice.hex == at(5, 5));
    // By round 5 the reserve has faded: the small gain is taken.
    for (int n = 0; n < 200 && !(small.roundNumber() == 5 && isTurn(small, true, 0)); ++n) small.doDefend();
    REQUIRE(small.roundNumber() == 5 && isTurn(small, true, 0));
    CHECK(rootsOn(small, at(5, 3)));
}

SUITE("AI — displacing into a start-only hazard earns the next tick, crossing it does not") {
    auto caster = troop("Flame", 10, 1, 50);
    auto hurler = troop("Hurler", 9, 1, 50);
    auto brute = troop("Brute", 5, 20, 50, 3);
    auto eng = battle({stack(caster, 1, true, {"fire_pots"}), stack(hurler, 1, true, {"hurl"})},
                      {stack(brute, 1, false)});
    const auto origin = at(7, 3), flame = at(7, 1);
    eng.teleportUnit(true, 0, at(3, 1));
    eng.teleportUnit(true, 1, step(origin, 3));
    eng.teleportUnit(false, 0, origin);
    REQUIRE(eng.useAbility("fire_pots", flame));
    auto choice = CombatAI::chooseAction(eng);
    REQUIRE(choice.ability == "hurl");
    CHECK(choice.dest == flame);
    REQUIRE(CombatAI::useCandidate(eng, choice));
    CHECK_EQ(eng.enemyArmy().stacks[0].totalHp(), 41);
}

SUITE("Items — any troop may spend the shared power, without consuming its attack") {
    ResourceManager rm;
    REQUIRE(!rm.load("data"));
    auto u = troop("Guard", 10, 4, 50);
    auto a = stack(u, 1, true), b = stack(u, 1, true), enemy = stack(u, 1, false);
    for (auto* st : {&a, &b, &enemy})
        for (auto id : {"item_rally", "item_ward"}) {
            const auto* power = rm.abilities().find(id);
            REQUIRE(power && power->armyItem);
            st->grant(power);
        }
    auto eng = battle({a, b}, {enemy});
    eng.teleportUnit(true, 0, at(2, 1));
    eng.teleportUnit(true, 1, at(2, 2));
    REQUIRE(eng.useAbility("item_rally", {}));
    CHECK(isTurn(eng, true, 0));
    CHECK_EQ(eng.activeUnit().effectiveAttack(), 9);
    CHECK_EQ(eng.playerArmy().stacks[1].effectiveAttack(), 9);
    CHECK(!eng.useAbility("item_ward", {}));
    eng.doDefend();
    REQUIRE(isTurn(eng, true, 1));
    CHECK(!eng.useAbility("item_rally", {}));
    CHECK(!eng.useAbility("item_ward", {}));
    eng.doDefend();
    CHECK(eng.useAbility("item_ward", {}));
}

SUITE("AI — four quiet rounds trigger pursuit until damage resumes") {
    auto u = troop("Guard", 10, 4, 50);
    auto eng = battle({stack(u, 1, true)}, {stack(u, 1, false)});
    eng.teleportUnit(true, 0, at(1, 3));
    eng.teleportUnit(false, 0, at(11, 3));
    for (int i = 0; i < 8; ++i) {
        CHECK(!eng.stalled());
        eng.doDefend();
    }
    REQUIRE(eng.stalled());
    CombatAI::takeTurn(eng);
    CHECK(eng.playerArmy().stacks[0].pos != at(1, 3) || eng.enemyArmy().stacks[0].pos != at(11, 3));
    for (int i = 0; i < 5 && eng.stalled(); ++i) CombatAI::takeTurn(eng);
    CHECK(!eng.stalled());
}

SUITE("Combos — specialized follow-ups scale and the preview matches the hit") {
    auto caster = troop("Binder", 10, 1, 50);
    auto fighter = troop("Finisher", 9, 100, 50);
    auto enemy = troop("Target", 1, 1, 1000);
    for (int level : {1, 3, 5, 10}) {
        auto hero = CombatUnit::companion(fighter, level, true);
        auto eng = battle({stack(caster, 1, true, {"weaken_it"}), hero}, {stack(enemy, 1, false)});
        eng.teleportUnit(true, 0, at(1, 0));
        eng.teleportUnit(true, 1, at(5, 3));
        eng.teleportUnit(false, 0, at(6, 3));
        REQUIRE(eng.useAbility("weaken_it", at(6, 3)));
        const auto preview = eng.previewAttack(0);
        const int expected = level == 1 ? 0 : level == 3 ? 15 : level == 5 ? 27 : 55;
        CHECK_EQ(preview.comboPct, expected);
        CHECK_EQ(preview.damage.min, 100 + expected);
        CHECK_EQ(preview.damage.max, preview.damage.min);
        eng.drainEvents();
        eng.doAttackFrom(eng.activeUnit().pos, 0);
        CHECK_EQ(damageTo(eng.drainEvents(), false, 0), preview.damage.min);
    }
    UnitType elite = *fighter;
    elite.tier = 5;
    const auto u = stack(&elite, 1, true);
    CHECK_EQ(CombatEngine::comboPct(u, true, kSlowed, false), 27);
    CHECK_EQ(CombatEngine::comboPct(u, false, kSlowed, false), 0);
    CHECK_EQ(CombatEngine::comboPct(u, true, kWeakened, false), 0);
    CHECK_EQ(CombatEngine::comboPct(u, false, kDazed, false), 27);
    CHECK_EQ(CombatEngine::comboPct(u, true, kPoisoned | kImmobilized, true), 27);
    CHECK_EQ(CombatEngine::comboPct(u, false, 0, false), 0);
}
