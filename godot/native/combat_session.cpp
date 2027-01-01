#include "combat_session.h"
#include "combat/CombatAI.h"
#include "combat/Skirmish.h"
#include "combat/Playtest.h"
#include <algorithm>
#include <map>
#include <queue>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

using Json = CombatSession::Json;
namespace {
Json hex(HexCoord cell) { return {cell.q, cell.r}; }
// Count die faces, including misses, without consuming a battle roll.
Json scatter_preview(const CombatEngine::Scatter& pattern, HexCoord aim) {
    struct Odds { int direct = 0, splash = 0; };
    std::map<std::pair<int, int>, Odds> odds;
    int miss = 0;
    for (const auto& landing : pattern.landings) {
        if (landing.cells.empty()) miss += landing.weight;
        for (auto h : landing.cells) {
            auto& at = odds[{h.q, h.r}];
            (h == landing.centre ? at.direct : at.splash) += landing.weight;
        }
    }
    Json cells = Json::array();
    for (const auto& [pos, at] : odds)
        cells.push_back({{"cell", hex({pos.first, pos.second})}, {"direct", at.direct}, {"splash", at.splash}});
    return {{"target", hex(aim)}, {"faces", pattern.faces}, {"aim_weight", pattern.landings.front().weight}, {"miss", miss}, {"cells", cells},
            {"damage", pattern.direct}, {"splash", pattern.splash}};
}

std::string key(bool player, int index) { return std::string(player ? "p" : "e") + std::to_string(index); }
const char* result_name(CombatResult result) {
    switch (result) {
    case CombatResult::PlayerWon: return "victory";
    case CombatResult::EnemyWon: return "defeat";
    case CombatResult::Retreated: return "retreat";
    default: return "ongoing";
    }
}
const char* side_name(bool player) { return player ? "player" : "enemy"; }
}

ArmySpec CombatSession::army_spec(const Json& input) {
    // Troop stacks {"id", "count"}, companions {"id", "level", "companion": true} and
    // class characters {"class", "level", "branches": [...]}; ArmyRule says how many.
    // A character's "morale_cut": the percent its unpaid wages take off attack and defence.
    if (!input.is_array() || input.empty()) throw std::runtime_error(ArmyRule::problem(0, 0));
    ArmySpec spec;
    for (const auto& entry : input) {
        ArmyPiece piece;
        if (entry.contains("class")) {
            piece = ArmyPiece::character(entry.at("class").get<std::string>(), entry.value("level", 1),
                                         entry.value("branches", std::vector<std::string>{}));
            piece.morale = entry.value("morale", 0);
            piece.moraleCut = entry.value("morale_cut", 0);
        } else if (entry.value("companion", false)) {
            piece = ArmyPiece::companion(entry.at("id").get<std::string>(), entry.value("level", 1));
            piece.morale = entry.value("morale", 0);
            piece.moraleCut = entry.value("morale_cut", 0);
        } else {
            piece = ArmyPiece::stack(entry.at("id").get<std::string>(), entry.at("count").get<int>());
            // Commander's items and town buildings (e.g. Drill Yard) help every troop stack.
            piece.attackBonus  = entry.value("attack_bonus", 0);
            piece.defenseBonus = entry.value("defense_bonus", 0);
            piece.speedBonus   = entry.value("speed_bonus", 0);
            piece.readiedShot  = entry.value("readied_shot", false);
            piece.bitten       = entry.value("bitten", false);
        }
        spec.pieces.push_back(std::move(piece));
    }
    return spec;
}

CombatArmy CombatSession::make_army(const Json& input, bool player) const {
    CombatArmy army;
    if (auto error = buildArmy(army_spec(input), *resources_, player, army)) throw std::runtime_error(*error);
    army.ownerName = player ? "Expedition" : "Dungeon guards";
    return army;
}

Json CombatSession::start(const std::string& data_dir, const Json& army, const Json& encounter) {
    return begin(data_dir, army, encounter, nullptr);
}

const ResourceManager* CombatSession::setup_resources(const std::string& data_dir, std::string& error) {
    if (setup_ && setup_dir_ == data_dir) return setup_.get();
    auto loaded = std::make_unique<ResourceManager>();
    if (auto problem = loaded->load(data_dir)) { error = *problem; return nullptr; }
    setup_ = std::move(loaded);
    setup_dir_ = data_dir;
    return setup_.get();
}

Json CombatSession::skirmish_catalog(const std::string& data_dir) {
    std::string error;
    const ResourceManager* resources = setup_resources(data_dir, error);
    if (!resources) return failure(error);
    Json out = Skirmish::catalog(*resources);
    out["playtests"] = Playtest::series(out);
    out["ok"] = true;
    return out;
}

Json CombatSession::skirmish_check(const std::string& data_dir, const Json& army, int budget) {
    std::string error;
    const ResourceManager* resources = setup_resources(data_dir, error);
    if (!resources) return {{"ok", false}, {"cost", 0}, {"left", budget}, {"error", error}, {"detail", error}};
    try {
        const Skirmish::Check check = Skirmish::check(army_spec(army), *resources, budget);
        return {{"ok", check.ok}, {"cost", check.cost}, {"left", check.left}, {"error", check.error}, {"detail", check.detail}};
    } catch (const std::exception& problem) {   // a malformed entry, or no army at all
        return {{"ok", false}, {"cost", 0}, {"left", budget}, {"error", problem.what()}, {"detail", problem.what()}};
    }
}

Json CombatSession::army_json(const ArmySpec& spec) {
    Json out = Json::array();
    for (const ArmyPiece& piece : spec.pieces) {
        switch (piece.kind) {
        case ArmyPiece::Kind::Stack:          out.push_back({{"id", piece.id}, {"count", piece.count}}); break;
        case ArmyPiece::Kind::Companion:      out.push_back({{"id", piece.id}, {"level", piece.level}, {"companion", true}}); break;
        case ArmyPiece::Kind::ClassCharacter: out.push_back({{"class", piece.id}, {"level", piece.level}, {"branches", piece.branches}}); break;
        }
    }
    return out;
}

Json CombatSession::skirmish_suggest(const std::string& data_dir, const std::string& faction, int budget, uint32_t seed) {
    std::string error;
    const ResourceManager* resources = setup_resources(data_dir, error);
    if (!resources) return {{"ok", false}, {"army", Json::array()}, {"cost", 0}, {"left", budget}, {"error", error}};
    const Skirmish::Suggestion made = Skirmish::suggest(*resources, faction, budget, seed);
    return {{"ok", made.check.ok}, {"army", army_json(made.army)}, {"cost", made.check.cost}, {"left", made.check.left},
            {"error", made.check.error}};
}

Json CombatSession::skirmish_start(const std::string& data_dir, const Json& first, const Json& second, const Json& options) {
    try {
        const int budget = options.value("budget", 0);
        const bool swap = options.value("swap_sides", false);
        Json costs = {{"first", 0}, {"second", 0}};
        if (budget > 0) {   // both armies must fit the purse they were given
            const Json a = skirmish_check(data_dir, first, budget), b = skirmish_check(data_dir, second, budget);
            if (!a.value("ok", false)) return failure("First army: " + a.value("error", std::string{}));
            if (!b.value("ok", false)) return failure("Second army: " + b.value("error", std::string{}));
            costs = {{"first", a.at("cost")}, {"second", b.at("cost")}};
        }
        Json encounter = {{"guards", swap ? first : second}, {"layout", options.value("layout", std::string("field"))}};
        if (options.contains("seed")) encounter["seed"] = options.at("seed");
        if (options.contains("control")) encounter["control"] = options.at("control");
        const Json skirmish = {{"swap_sides", swap}, {"first_army", side_name(!swap)}, {"second_army", side_name(swap)},
                               {"budget", budget}, {"cost", costs}};
        return begin(data_dir, swap ? second : first, encounter, skirmish);
    } catch (const std::exception& error) {
        return failure(error.what());
    }
}

Json CombatSession::begin(const std::string& data_dir, const Json& army, const Json& encounter, const Json& skirmish) {
    if (engine_ && (!engine_->isOver() || awaiting_animation_))
        return failure("Finish the current battle first.");
    engine_.reset();
    resources_ = std::make_unique<ResourceManager>();
    try {
        if (auto error = resources_->load(data_dir)) return failure(*error);
        reward_ = encounter.value("reward", std::string{});
        // Who orders each side: the player side a human; the enemy side the AI, or a second human (hotseat).
        const Json control = encounter.value("control", Json::object());
        const std::string playerControl = control.value("player", std::string("human"));
        const std::string enemyControl = control.value("enemy", std::string("ai"));
        if (playerControl != "human") return failure("control.player must be \"human\".");
        if (enemyControl != "human" && enemyControl != "ai") return failure("control.enemy must be \"human\" or \"ai\".");
        hotseat_ = enemyControl == "human";
        auto_[0] = auto_[1] = false;
        deploying_player_ = true;
        skirmish_ = skirmish;
        if (!reward_.empty() && !resources_->item(reward_))
            return failure("Unknown encounter reward: " + reward_);
        auto player = make_army(army, true);
        auto enemy = make_army(encounter.at("guards"), false);
        // Commander equipment belongs to the fielded side, never a custom skirmish purchase.
        if (skirmish.is_null()) {
            auto grantItems = [&](CombatArmy& army, const char* key) {
                for (const auto& id : encounter.value(key, std::vector<std::string>{})) {
                    const auto* def = resources_->abilities().find(id);
                    if (!def || !def->armyItem) throw std::runtime_error("Invalid item power: " + id);
                    for (auto& stack : army.stacks)
                        if (!stack.isSpecialCharacter) stack.grant(def);
                }
            };
            grantItems(player, "item_powers");
            grantItems(enemy, "enemy_item_powers");
        }
        const std::optional<uint32_t> seed = encounter.contains("seed")
            ? std::optional<uint32_t>(encounter.at("seed").get<uint32_t>()) : std::nullopt;
        // The battlefield: a combat_layouts.json id; "field" (the default) is the open field.
        const std::string layout = encounter.value("layout", std::string("field"));
        const CombatLayout* shape = resources_->combatLayouts().find(layout);
        if (!shape && layout != "field") return failure("Unknown combat layout: " + layout);
        engine_ = std::make_unique<CombatEngine>(std::move(player), std::move(enemy), 6, seed,
                                                 shape ? *shape : CombatLayout::field(), &resources_->abilities());
        const Json works = encounter.value("fieldworks", Json::object());
        barricades_ = std::clamp(works.value("barricade", 0), 0, 3);
        stakes_ = std::clamp(works.value("stakes", 0), 0, 3 - barricades_);
        deploying_ = true;   // every battle opens with deployment (units, and fieldworks if any)
        for (bool side : {true, false}) {   // where each stack stands before anyone deploys
            auto& cells = start_cells_[side ? 0 : 1];
            cells.clear();
            for (const auto& unit : (side ? engine_->playerArmy() : engine_->enemyArmy()).stacks) cells.push_back(unit.pos);
        }
        opening_ = std::clamp(encounter.value("tactics", 0), 0, 3);   // commander's Tactics rank
        // Companion tips: the adventure's "tip_context" ({map, shown}); none without a map.
        const Json tips = encounter.value("tips", Json::object());
        const auto shown = tips.value("shown", std::vector<std::string>{});
        tips_ = CombatTipWatch(&resources_->combatTips(), tips.value("map", std::string{}),
                               {shown.begin(), shown.end()}, *engine_);
        return response();
    } catch (const std::exception& error) {
        engine_.reset();
        return failure(error.what());
    }
}

std::vector<HexCoord> CombatSession::legal_targets() const {
    // Shots, adjacent strikes and (HoMM3) walk-then-strike targets.
    if (!engine_ || engine_->isOver()) return {};
    return engine_->attackableTiles();
}

Json CombatSession::failure(const std::string& error) const {
    return {{"ok", false}, {"error", error}};
}

std::string CombatSession::order_refusal(const std::string& side) const {
    const bool active = engine_->currentTurn().isPlayer;
    if (!side.empty() && side != "player" && side != "enemy") return "Unknown side: " + side;
    if (!hotseat_) {
        if (side == "enemy") return "The enemy is commanded by the AI.";
        if (!active) return "It is the enemy's turn.";
    } else if (!side.empty() && (side == "player") != active)
        return active ? "It is the player's turn." : "It is the enemy's turn.";
    if (engine_->activeUnit().mad) return "That stack has gone mad and takes no orders this turn.";
    if (auto_turn()) return engine_->activeUnit().type->name + " charges on his own and takes no orders.";
    return {};
}

std::string CombatSession::deploy_refusal(const std::string& side) const {
    if (!side.empty() && side != "player" && side != "enemy") return "Unknown side: " + side;
    if (!hotseat_) return side == "enemy" ? "The enemy is commanded by the AI." : "";
    if (!side.empty() && (side == "player") != deploying_player_)
        return deploying_player_ ? "It is the player's deployment." : "It is the enemy's deployment.";
    return {};
}

Json CombatSession::set_auto(const std::string& side, bool enabled) {
    if (!engine_) return failure("No battle has started.");
    if (side != "player" && side != "enemy") return failure("Unknown side: " + side);
    if (side == "enemy" && !hotseat_) return failure("The enemy is commanded by the AI.");
    auto_[side == "player" ? 0 : 1] = enabled;
    return {{"ok", true}, {"state", snapshot()}};
}

Json CombatSession::command(const std::string& action, int q, int r, int fq, int fr, const std::string& side) {
    if (!engine_) return failure("No battle has started.");
    if (awaiting_animation_) return failure("Wait for the current action to finish.");
    if (engine_->isOver()) return failure("The battle has already ended.");
    if (engine_->hasPendingChoice()) return failure("Resolve the pending character choice first.");
    const bool deployAction = action == "deploy_done" || action == "remove_fieldwork" || action == "place_unit"
                              || action == "place_barricade" || action == "place_stakes";
    if (!deploying_ && deployAction) return failure("The battle has already begun.");
    if (deploying_ && action != "retreat") {
        const HexCoord at{q, r};
        if (const std::string refused = deploy_refusal(side); !refused.empty()) return failure(refused);
        const bool deployer = !hotseat_ || deploying_player_;   // the side deploying now
        if (hotseat_ && !deployAction)
            return failure(std::string("Finish deploying first: it is the ") + side_name(deployer) + "'s deployment.");
        if (!deployer && action != "deploy_done" && action != "place_unit")
            return failure("Only the player side builds fieldworks.");
        if (action == "deploy_done") {
            // Hotseat: the player side deploys, then the enemy side; then the battle begins.
            if (hotseat_ && deploying_player_) deploying_player_ = false;
            else deploying_ = false;
        } else if (action == "place_unit") {
            // The deploying side's stack on (fq, fr) moves to (q, r) in its deployment zone.
            int index = -1;
            const auto& own = (deployer ? engine_->playerArmy() : engine_->enemyArmy()).stacks;
            for (int i = 0; i < static_cast<int>(own.size()); ++i)
                if (!own[i].isDead() && own[i].pos == HexCoord{fq, fr}) index = i;
            if (index < 0) return failure("Choose one of your own stacks to place.");
            if (!engine_->placeUnit(deployer, index, at)) return failure("Place your stacks on a free hex of your deployment zone.");
        } else if (action == "remove_fieldwork") {
            if (!engine_->removeFieldwork(at)) return failure("There is no fieldwork on that hex.");
        } else if (action == "place_barricade" || action == "place_stakes") {
            const std::string kind = action == "place_barricade" ? "barricade" : "stakes";
            int used = 0;
            for (const auto& work : engine_->fieldworks()) if (work.kind == kind) ++used;
            if (used >= (kind == "barricade" ? barricades_ : stakes_)) return failure("All of those fieldworks are already placed.");
            const ObstacleKind* data = resources_->combatLayouts().kind(kind);
            const bool placed = data ? engine_->placeFieldwork(at, *data) : engine_->placeFieldwork(at, kind == "barricade");
            if (!placed) return failure("Place on an empty highlighted hex and leave a route through the battlefield.");
        } else if (fieldwork_stock() > 0) return failure("Finish placing your fieldworks first.");
        else {
            // Nothing to build: a battle order accepts the placement as it stands
            // (headless sims and auto-battle never need a click). A refused order
            // leaves the deployment open.
            deploying_ = false;
            if (auto_turn()) return response();   // a reckless stack opens: it charges, the order is not given
            Json reply = command(action, q, r, fq, fr, side);
            if (!reply.value("ok", false)) deploying_ = true;
            return reply;
        }
        return response();
    }
    if (opening_ > 0 && action != "retreat") return failure("Give your opening orders first (or skip them).");
    const HexCoord cell{q, r};
    if (action == "retreat") {
        // The player side retreats; in a hotseat battle side "enemy" gives the battle up instead.
        if (side == "enemy") {
            if (!hotseat_) return failure("The enemy is commanded by the AI.");
            engine_->doEnemyConcede();
        } else engine_->doRetreat();
    } else if (action == "ai") {
        // Hotseat: the AI plays a turn only for a side that asked (set_auto) or a mad stack.
        const bool active = engine_->currentTurn().isPlayer;
        if (hotseat_ && !engine_->activeUnit().mad && !auto_[active ? 0 : 1])
            return failure(std::string("It is the ") + side_name(active) + "'s turn, and auto-battle is off for that side.");
        CombatAI::takeTurn(*engine_);
    } else {
        if (const std::string refused = order_refusal(side); !refused.empty()) return failure(refused);
        if (engine_->hasPendingSteps() && action != "free_step" && action != "end_free_steps")
            return failure("Finish the free steps first (free_step, or end_free_steps).");
        if (action == "free_step") {
            // The stack on (fq, fr) takes its free step to (q, r).
            int index = -1;
            const auto& own = (engine_->freeStepSide() ? engine_->playerArmy() : engine_->enemyArmy()).stacks;
            for (int i = 0; i < static_cast<int>(own.size()); ++i)
                if (!own[i].isDead() && own[i].pos == HexCoord{fq, fr}) index = i;
            if (!engine_->hasPendingSteps()) return failure("There are no free steps to take.");
            if (index < 0 || !engine_->doFreeStep(index, cell)) return failure("That stack cannot step there.");
            return response();
        }
        if (action == "end_free_steps") {
            if (!engine_->hasPendingSteps()) return failure("There are no free steps to take.");
            engine_->endFreeSteps();
            return response();
        }
        if (action == "move") {
            if (!engine_->canMoveTo(cell)) return failure("That hex is not reachable.");
            engine_->doMove(cell);
        } else if (action == "curse") {
            int target = -1;
            const auto& foes = (engine_->currentTurn().isPlayer ? engine_->enemyArmy() : engine_->playerArmy()).stacks;
            for (int i = 0; i < static_cast<int>(foes.size()); ++i)
                if (!foes[i].isDead() && foes[i].pos == cell) target = i;
            // The old name for use_ability("binding_thread", q, r).
            if (!engine_->doCurse(target)) return failure("Binding Thread needs an enemy within four hexes and no adjacent enemies.");
        } else if (action == "attack") {
            if (engine_->obstacleAt(cell)) {
                if (!engine_->doAttackObstacle(cell)) return failure("That obstacle is out of reach.");
                return response();
            }
            const auto targets = legal_targets();
            if (std::find(targets.begin(), targets.end(), cell) == targets.end())
                return failure("That enemy is out of range.");
            engine_->doAttackAt(cell);
        } else if (action == "strike") {
            if (engine_->obstacleAt(cell)) {
                if (!engine_->doAttackObstacleFrom(HexCoord{fq, fr}, cell))
                    return failure("You cannot strike that obstacle from there.");
                return response();
            }
            // Move-and-attack from an explicit standing hex (fq, fr).
            const auto& foes = engine_->currentTurn().isPlayer ? engine_->enemyArmy() : engine_->playerArmy();
            int target = -1;
            for (int i = 0; i < static_cast<int>(foes.stacks.size()); ++i)
                if (!foes.stacks[i].isDead() && foes.stacks[i].pos == cell) target = i;
            if (target < 0) return failure("There is no enemy there.");
            if (!engine_->doAttackFrom(HexCoord{fq, fr}, target))
                return failure("You cannot strike that enemy from there.");
        } else if (action == "defend") {
            engine_->doDefend();
        } else return failure("Unknown combat action.");
    }
    return response();
}

Json CombatSession::use_ability(const std::string& id, int q, int r, const std::string& side) {
    return use_ability_at(id, {{"target", {q, r}}}, side);
}

Json CombatSession::use_ability_at(const std::string& id, const Json& where, const std::string& side) {
    if (!engine_) return failure("No battle has started.");
    HexCoord target, from;
    std::optional<HexCoord> dest;
    bool hasFrom = false;
    try {
        target = {where.at("target").at(0).get<int>(), where.at("target").at(1).get<int>()};
        if (where.contains("from")) { from = {where["from"].at(0).get<int>(), where["from"].at(1).get<int>()}; hasFrom = true; }
        if (where.contains("to")) dest = HexCoord{where["to"].at(0).get<int>(), where["to"].at(1).get<int>()};
    } catch (const std::exception&) { return failure("An ability's hexes are [q, r]: target, and optional from and to."); }
    const int q = target.q, r = target.r;
    if (awaiting_animation_) return failure("Wait for the current action to finish.");
    if (engine_->isOver()) return failure("The battle has already ended.");
    if (engine_->hasPendingChoice()) return failure("Resolve the pending character choice first.");
    if (deploying_) {
        if (hotseat_) return failure(std::string("Finish deploying first: it is the ") + side_name(deploying_player_) + "'s deployment.");
        if (fieldwork_stock() > 0) return failure("Finish placing your fieldworks first.");
        deploying_ = false;   // nothing to build: the order accepts the placement as it stands
        if (auto_turn()) return response();
        Json reply = use_ability_at(id, where, side);
        if (!reply.value("ok", false)) deploying_ = true;
        return reply;
    }
    if (opening_ > 0) return failure("Give your opening orders first (or skip them).");
    if (const std::string refused = order_refusal(side); !refused.empty()) return failure(refused);
    if (const std::string blocked = engine_->abilityBlocked(id); !blocked.empty()) return failure(blocked);
    if (!engine_->canUseAbility(id, HexCoord{q, r})) return failure("That is not a target for it.");
    if (!engine_->abilityDestinations(id, HexCoord{q, r}).empty() && !dest)
        return failure("Choose where to slide it (\"to\").");
    const bool used = hasFrom ? engine_->useAbilityFrom(id, from, HexCoord{q, r}, dest) : engine_->useAbility(id, HexCoord{q, r}, dest);
    if (!used) return failure(hasFrom ? "It cannot be used from there (or to there)." : "That is not a target for it.");
    return response();
}

Json CombatSession::ability_list(const CombatUnit& unit, bool active) const {
    // Every ability the stack carries; for the active stack also whether it can
    // be used now and on which hexes.
    Json out = Json::array();
    for (int i = 0; i < static_cast<int>(unit.abilities.size()); ++i) {
        const AbilityDef& def = *unit.abilities[i];
        Json entry = {{"id", def.id}, {"name", def.name}, {"description", def.description},
                      {"kind", AbilityDef::kindName(def.kind)}, {"targeting", AbilityDef::targetName(def.target)},
                      {"range", def.range}, {"cooldown", def.cooldown}, {"cooldown_left", unit.cooldowns[i]},
                      {"unengaged", def.unengaged}, {"ends_turn", def.endsTurn},
                      {"encounter", def.encounter}, {"army_item", def.armyItem}, {"spent", unit.spent[i] != 0},
                      {"attack", def.attack == AbilityDef::Attack::Strike ? "strike" : def.attack == AbilityDef::Attack::Shot ? "shot" : ""}};
        int radius = 0;   // of its aura, or of the area a status takes around its target
        for (const auto& e : def.effects) radius = std::max(radius, e.radius);
        entry["radius"] = radius;
        if (def.kind == AbilityDef::Kind::Aura) entry["aura"] = Skirmish::auraJson(def, unit.scLevel);   // what it gives, at this level
        if (active) {
            const std::string blocked = engine_->abilityBlocked(def.id);
            entry["targets"] = Json::array();
            entry["strike_from"] = Json::array();   // attack abilities: per target, the standing hexes
            entry["slide"] = Json::array();         // slides: per target, where it may be put
            // Show the exact footprint, including clipped edges and skipped obstacles.
            // Growth can extend a zone's length or radius at higher levels.
            std::vector<AbilityEffect> zones;
            for (const auto& effect : def.effects) {
                if (effect.type != AbilityEffect::Type::Zone || effect.minLevel > std::max(1, unit.scLevel)) continue;
                if (effect.affectsAll && effect.onStart) entry["all_start_damage"] = effect.damage;
                if (!effect.grows) zones.push_back(effect);
                else for (auto& zone : zones) {
                    if (zone.zone != effect.zone) continue;
                    if (zone.length > 0) zone.length = std::max(zone.length, effect.length);
                    zone.radius = std::max(zone.radius, effect.radius);
                }
            }
            for (const HexCoord& cell : engine_->abilityTargets(def.id)) {
                if (!zones.empty()) {
                    Json cells = Json::array();
                    for (const auto& zone : zones)
                        for (const auto& h : engine_->zoneCells(zone, cell)) cells.push_back(hex(h));
                    entry["footprints"].push_back({{"target", hex(cell)}, {"cells", cells}});
                }
                entry["targets"].push_back(hex(cell));
                if (def.has(AbilityEffect::Type::Scatter))
                    entry["scatter"].push_back(scatter_preview(engine_->scatter(def.effects.front(), cell), cell));
                if (def.attack != AbilityDef::Attack::None) {
                    const auto spots = engine_->abilityStrikeHexes(def.id, cell);
                    Json from = Json::array();
                    for (const auto& h : spots) from.push_back(hex(h));
                    entry["strike_from"].push_back({{"target", hex(cell)}, {"from", from}});
                    // A change of approach can turn a push into an impact.
                    for (const auto& effect : def.effects) {
                        if (!effect.collisionPct || effect.minLevel > unit.scLevel) continue;
                        const auto& foes = unit.isPlayer ? engine_->enemyArmy().stacks : engine_->playerArmy().stacks;
                        for (int j = 0; j < int(foes.size()); ++j) {
                            if (foes[j].isDead() || foes[j].pos != cell) continue;
                            for (const auto& h : spots) {
                                const auto p = engine_->previewAttackUnchecked(j, h, CombatEngine::StrikeMode::Melee, &def);
                                const auto path = engine_->shovePath(h, foes[j], effect.distance, false);
                                entry["impacts"].push_back({{"target", hex(cell)}, {"from", hex(h)},
                                    {"steps", path.size()}, {"collision_pct", p.collisionPct},
                                    {"damage_min", p.damage.min}, {"damage_max", p.damage.max},
                                    {"pinned", p.pinned}, {"retaliation", p.retaliation}});
                            }
                        }
                    }
                }
                const auto dests = engine_->abilityDestinations(def.id, cell);
                if (!dests.empty()) {
                    Json to = Json::array();
                    for (const HexCoord& h : dests) to.push_back(hex(h));
                    entry["slide"].push_back({{"target", hex(cell)}, {"to", to}});
                }
            }
            entry["usable"] = def.kind == AbilityDef::Kind::Active && blocked.empty() && !entry["targets"].empty();
            entry["reason"] = def.kind != AbilityDef::Kind::Active ? std::string{}
                              : !blocked.empty() ? blocked
                              : entry["targets"].empty() ? std::string("Nothing in range to use it on.") : std::string{};
        }
        out.push_back(std::move(entry));
    }
    return out;
}

Json CombatSession::command_route(const std::string& action, const Json& route, int q, int r, const std::string& side) {
    if (!engine_) return failure("No battle has started.");
    if (awaiting_animation_) return failure("Wait for the current action to finish.");
    if (engine_->isOver()) return failure("The battle has already ended.");
    if (deploying_) {
        if (hotseat_) return failure(std::string("Finish deploying first: it is the ") + side_name(deploying_player_) + "'s deployment.");
        if (fieldwork_stock() > 0) return failure("Finish placing your fieldworks first.");
        deploying_ = false;   // nothing to build: the order accepts the placement as it stands
        if (auto_turn()) return response();   // a reckless stack opens: it charges, the order is not given
        Json reply = command_route(action, route, q, r, side);
        if (!reply.value("ok", false)) deploying_ = true;
        return reply;
    }
    std::vector<HexCoord> path;
    try {
        for (const auto& cell : route) path.push_back({cell.at(0).get<int>(), cell.at(1).get<int>()});
    } catch (const std::exception&) { return failure("A route is a list of [q, r] hexes."); }
    if (action == "opening") {
        if (opening_ == 0) return failure("There are no opening orders to give.");
        std::vector<int> order;
        const auto& own = engine_->playerArmy().stacks;
        for (const HexCoord& cell : path) {
            int index = -1;
            for (int i = 0; i < static_cast<int>(own.size()); ++i)
                if (!own[i].isDead() && own[i].pos == cell) index = i;
            if (index < 0) return failure("Opening orders name your own stacks.");
            order.push_back(index);
        }
        if (!engine_->setOpeningOrder(order, opening_)) return failure("Those opening orders are not allowed.");
        opening_ = 0;
        return response();
    }
    if (opening_ > 0) return failure("Give your opening orders first (or skip them).");
    if (const std::string refused = order_refusal(side); !refused.empty()) return failure(refused);
    if (action == "move") {
        if (!engine_->doMoveAlong(path)) return failure("That route is blocked or too long.");
    } else if (action == "strike" && engine_->obstacleAt(HexCoord{q, r})) {
        if (!engine_->doAttackObstacleAlong(path, HexCoord{q, r})) return failure("You cannot strike that obstacle along that route.");
    } else if (action == "strike") {
        const auto& foes = engine_->currentTurn().isPlayer ? engine_->enemyArmy() : engine_->playerArmy();
        int target = -1;
        for (int i = 0; i < static_cast<int>(foes.stacks.size()); ++i)
            if (!foes.stacks[i].isDead() && foes.stacks[i].pos == HexCoord{q, r}) target = i;
        if (target < 0) return failure("There is no enemy there.");
        if (!engine_->doAttackAlong(path, target)) return failure("You cannot strike that enemy along that route.");
    } else return failure("Unknown route action.");
    return response();
}

bool CombatSession::acknowledge(int64_t ticket) {
    if (!awaiting_animation_ || ticket != ticket_) return false;
    awaiting_animation_ = false;
    return true;
}

Json CombatSession::snapshot() const {
    if (!engine_) return Json::object();
    Json state = {{"result", result_name(engine_->result())}, {"round", engine_->roundNumber()},
        {"ties", {{"this_round", side_name(engine_->tiesGoToPlayer(engine_->roundNumber()))},
                  {"next_round", side_name(engine_->tiesGoToPlayer(engine_->roundNumber() + 1))}}},
        {"units", Json::array()}, {"initiative", Json::array()}, {"reachable", Json::array()},
        {"attackable", Json::array()}, {"survivors", Json::array()}, {"rewards", Json::array()},
        {"fallen", Json::array()}, {"enemy_survivors", Json::array()},
        {"deploying", deploying_}, {"fieldwork_stock", {{"barricade", barricades_}, {"stakes", stakes_}}},
        {"fieldworks", Json::array()},
        {"active", ""}, {"player_turn", false}, {"opening", opening_},
        {"layout", engine_->layoutId()},
        {"width", engine_->map().width()}, {"height", engine_->map().height()},
        {"obstacles", Json::array()}, {"deploy_zone", Json::array()}, {"fieldwork_zone", Json::array()},
        {"first_move", CombatLayout::firstMoveName(engine_->firstMove())},
        {"enemy_first", engine_->firstMove() == CombatLayout::FirstMove::EnemyFirst},
        {"unit_placement", deploying_ && !engine_->isOver() && !engine_->battleStarted()},
        {"control", {{"player", "human"}, {"enemy", hotseat_ ? "human" : "ai"}}}, {"hotseat", hotseat_},
        {"auto", {{"player", auto_[0]}, {"enemy", auto_[1]}}},
        {"deploying_side", deploying_ && !engine_->isOver() ? side_name(!hotseat_ || deploying_player_) : ""},
        {"active_side", ""}, {"actions_side", ""}, {"human_turn", false}, {"ai_turn", false},
        {"conceded", engine_->enemyConceded() ? "enemy" : (engine_->result() == CombatResult::Retreated ? "player" : "")},
        {"skirmish", skirmish_}};
    // A hotseat deployment is veiled: the side deploying sees the other only where
    // it stood before anyone deployed ("hidden": true), and nothing that would
    // give its real placement away (reach, targets, forecasts, threats).
    const bool veiled = hotseat_ && deploying_ && !engine_->isOver();
    const bool deployer = !hotseat_ || deploying_player_;
    for (const auto& work : engine_->fieldworks())
        state["fieldworks"].push_back({{"cell", hex(work.cell)}, {"kind", work.kind}});
    for (const auto& o : engine_->obstacles())
        state["obstacles"].push_back({{"cell", hex(o.cell)}, {"kind", o.kind}, {"hp", o.hp}, {"max_hp", o.maxHp},
                                      {"opaque", o.opaque}, {"fieldwork", o.fieldwork}});
    state["zones"] = Json::array();
    for (const auto& zone : engine_->zones()) {
        Json cells = Json::array(), conditions = Json::array();
        for (const auto& cell : zone.cells) cells.push_back(hex(cell));
        for (unsigned bit : kControlConditions)
            if (zone.condition & bit) conditions.push_back(conditionName(bit));
        const auto& owner = (zone.ownerIsPlayer ? engine_->playerArmy() : engine_->enemyArmy()).stacks.at(zone.ownerIndex);
        const int index = owner.abilityIndex(zone.ability);
        const AbilityDef* def = index >= 0 ? owner.abilities[index] : resources_->abilities().find(zone.ability);
        state["zones"].push_back({{"id", zone.id}, {"kind", zone.kind}, {"ability", zone.ability},
            {"ability_name", def ? def->name : zone.ability}, {"side", side_name(zone.ownerIsPlayer)},
            {"owner", key(zone.ownerIsPlayer, zone.ownerIndex)}, {"cells", cells}, {"rounds_left", zone.roundsLeft},
            {"affects_all", zone.affectsAll}, {"stops_walk", zone.stopsWalk}, {"on_enter", zone.onEnter}, {"on_start", zone.onStart}, {"damage", zone.damage}, {"conditions", conditions}});
    }
    state["free_steps"] = Json::array();
    if (engine_->hasPendingFrenzy()) state["blood_frenzy"] = true;
    for (const auto& step : engine_->pendingSteps()) {
        Json targets = Json::array();
        for (const auto& cell : engine_->freeStepTargets(step.stackIndex)) targets.push_back(hex(cell));
        state["free_steps"].push_back({{"unit", key(engine_->freeStepSide(), step.stackIndex)}, {"distance", step.distance},
                                       {"targets", targets}});
    }
    for (const auto& cell : deployer ? engine_->deployZone() : engine_->enemyZone()) state["deploy_zone"].push_back(hex(cell));
    for (const auto& cell : engine_->fieldworkZone()) state["fieldwork_zone"].push_back(hex(cell));
    for (bool player : {true, false}) {
        const auto& army = player ? engine_->playerArmy() : engine_->enemyArmy();
        for (int index = 0; index < static_cast<int>(army.stacks.size()); ++index) {
            const auto& unit = army.stacks[index];
            const bool hidden = veiled && player != deployer;
            state["units"].push_back({{"key", key(player, index)}, {"id", unit.type->id},
                {"name", unit.type->name}, {"player", player}, {"side", side_name(player)},
                {"cell", hex(hidden ? start_cells_[player ? 0 : 1][index] : unit.pos)}, {"hidden", hidden},
                {"count", unit.count}, {"hp", unit.totalHp()}, {"unit_hp", unit.maxHp()},
                {"companion", unit.isSpecialCharacter}, {"level", unit.scLevel},
                {"sc_class", unit.scClass},
                {"style", resources_->scClass(unit.scClass) ? resources_->scClass(unit.scClass)->style : std::string{}},
                {"aura_radius", unit.type->auraRadius}, {"aura_defense", unit.type->auraDefense},
                {"infested", unit.infested}, {"scented", unit.scented()},
                {"aura_bonus", unit.auraBonus}, {"aura_attack", unit.auraAttack},
                {"aura_double_strike_pct", unit.auraDoubleStrikePct}, {"aura_speed", unit.auraSpeed}, {"aura_damage_pct", unit.auraDamagePct},
                {"ability_list", ability_list(unit, false)},
                {"statuses", [&] {
                    Json list = Json::array();
                    for (const auto& st : unit.statuses) {
                        const AbilityDef* def = resources_->abilities().find(st.id);
                        std::string condition = st.markerIndex >= 0 ? "marked" : "";
                        for (unsigned bit : kControlConditions)
                            if (st.conditions & bit) condition += std::string(condition.empty() ? "" : ",") + conditionName(bit);
                        list.push_back({{"id", st.id}, {"name", def ? def->name : st.id}, {"turns", st.turns},
                                        {"attack", st.mods.attack}, {"defense", st.mods.defense}, {"speed", st.mods.speed},
                                        {"move", st.mods.move}, {"damage_pct", st.mods.damagePct},
                                        {"condition", condition}, {"until_strike", st.untilStrike},
                                        {"marker", st.markerIndex >= 0 ? key(st.markerIsPlayer, st.markerIndex) : std::string{}}});
                    }
                    return list;
                }()},
                {"bodyguard", [&] {
                    const int guard = CombatEngine::bodyguardFor(army.stacks, index);
                    return guard >= 0 ? key(player, guard) : std::string{};
                }()},
                {"hp_left", unit.hpLeft}, {"shots", unit.shotsLeft}, {"shots_max", unit.type->shots},
                {"ranged", unit.type->isRanged()},
                {"engaged", unit.type->isRanged() && !unit.isDead() && engine_->isEngaged(unit)},
                {"readied_shot", CombatEngine::hasReadiedShot(unit)},
                {"attack", unit.effectiveAttack()}, {"defense", unit.effectiveDefense()}, {"resistance", unit.type->resistance},
                {"min_damage", unit.type->minDamage + unit.damageBonus},
                {"max_damage", unit.type->maxDamage + unit.damageBonus},
                {"weakened_turns", unit.curseTurns()}, {"bound_turns", unit.slowedTurns()}, {"curse_slows", unit.curseSlows()}, {"move", unit.effectiveMove()}, {"abilities", unit.type->abilities},
                {"retaliated", unit.hasRetaliated},
                {"specialist_pct", CombatEngine::specialistPct(unit)}, {"speed", unit.effectiveSpeed()}, {"initiative_roll", unit.initiativeRoll},
                {"initiative_score", unit.initiativeScore()}, {"defending", unit.isDefending},
                {"bitten", unit.bitten}, {"mad", unit.mad}, {"reckless", unit.type->isReckless()},
                {"conditions", [&] {
                    Json list = Json::array();
                    for (unsigned bit : kControlConditions)
                        if (unit.hasCondition(bit)) list.push_back(conditionName(bit));
                    return list;
                }()},
                {"marked_by", unit.mark() ? key(unit.mark()->markerIsPlayer, unit.mark()->markerIndex) : std::string{}},
                {"immobilized_once", unit.immobilizedOnce}});
            if (player && unit.isSpecialCharacter) {
                if (unit.isDead()) state["fallen"].push_back(unit.scId);
                else {
                    // Enemies that can reach this companion on their next turn.
                    Json threats = Json::array();
                    if (!engine_->isOver() && !veiled)
                        for (int foe : engine_->threatsTo(true, index)) threats.push_back(key(false, foe));
                    state["units"].back()["threats"] = threats;
                }
            } else if (!unit.isDead()) {
                state[player ? "survivors" : "enemy_survivors"].push_back({{"id", unit.type->id}, {"count", unit.count}, {"bitten", unit.bitten}});
                // Hotseat: the enemy side's characters are someone's to keep alive too.
                if (hotseat_ && unit.isSpecialCharacter && !engine_->isOver() && !veiled) {
                    Json threats = Json::array();
                    for (int foe : engine_->threatsTo(false, index)) threats.push_back(key(true, foe));
                    state["units"].back()["threats"] = threats;
                }
            }
        }
    }
    if (!engine_->isOver()) {
        const auto& turn = engine_->currentTurn();
        state["active"] = key(turn.isPlayer, turn.stackIndex);
        // A mad stack's turn is played by the AI ("ai"), whichever side it is on.
        state["mad_turn"] = engine_->activeUnit().mad;
        // A reckless stack of the player's is played by the session itself (see response()).
        // (with two humans, of either side's)
        state["auto_turn"] = human(turn.isPlayer) && engine_->activeUnit().type->isReckless();
        state["player_turn"] = turn.isPlayer && !engine_->activeUnit().mad && !engine_->activeUnit().type->isReckless();
        // Whose turn it is, and whose the legal actions below are (reachable, attackable,
        // active_abilities, previews: always the active stack's). human_turn: that side's
        // human orders it now; ai_turn: "ai" plays it (an AI side, a side on auto-battle, a mad stack).
        const bool ordered = human(turn.isPlayer) && !engine_->activeUnit().mad && !engine_->activeUnit().type->isReckless();
        state["active_side"] = side_name(turn.isPlayer);
        state["actions_side"] = side_name(turn.isPlayer);
        state["human_turn"] = ordered && !deploying_;
        state["ai_turn"] = !deploying_ && !state["auto_turn"].get<bool>() && (!ordered || auto_[turn.isPlayer ? 0 : 1]);
        state["reaction_fire"] = Json::array();   // hexes whose approach draws enemy shots
        state["curse_targets"] = Json::array();
        state["curse_range"] = Json::array();
        state["active_abilities"] = Json::array();
        state["attackable_obstacles"] = Json::array();
        state["obstacle_previews"] = Json::array();
        state["previews"] = Json::array();
        for (auto cell : veiled ? std::vector<HexCoord>{} : engine_->reachableTiles()) {
            state["reachable"].push_back(hex(cell));
            Json shots = reactions(cell);
            if (!shots.empty()) state["reaction_fire"].push_back({{"cell", hex(cell)}, {"shots", shots}});
        }
        const auto& actor = engine_->activeUnit();
        // What the active stack can do beyond moving and striking (use_ability).
        if (!veiled) state["active_abilities"] = ability_list(actor, true);
        for (auto& entry : state["active_abilities"]) entry["side"] = side_name(turn.isPlayer);
        // Binding Thread under its old keys, until the client reads active_abilities.
        if (const int thread = actor.abilityIndex("binding_thread"); thread >= 0 && !engine_->isEngaged(actor) && !veiled) {
            const int range = actor.abilities[thread]->range;
            for (const auto& cell : engine_->map().allHexes())
                if (range == 0 || actor.pos.distanceTo(cell) <= range) state["curse_range"].push_back(hex(cell));
            for (const HexCoord& cell : engine_->abilityTargets("binding_thread")) state["curse_targets"].push_back(hex(cell));
        }
        if (!veiled) for (auto cell : legal_targets()) state["attackable"].push_back(hex(cell));
        // Obstacles it can break this turn (attack / strike on their hex).
        for (auto cell : veiled ? std::vector<HexCoord>{} : engine_->attackableObstacles()) {
            state["attackable"].push_back(hex(cell));
            state["attackable_obstacles"].push_back(hex(cell));
            state["obstacle_previews"].push_back(obstacle_preview(cell));
        }
        int index = 0;
        for (const auto& slot : engine_->turnOrder()) {
            const auto& unit = (slot.isPlayer ? engine_->playerArmy() : engine_->enemyArmy()).stacks[slot.stackIndex];
            if (!unit.isDead()) state["initiative"].push_back({{"key", key(slot.isPlayer, slot.stackIndex)},
                {"acted", index < engine_->turnIndex()}});
            ++index;
        }
        state["next_round"] = next_round();
        if (!veiled) state["previews"] = previews();
        for (auto& entry : state["previews"]) entry["side"] = side_name(turn.isPlayer);
    }
    state["battle"] = battle();
    state["battle"]["tips"] = tips_.shownHere();   // resolve_encounter remembers them for the campaign
    state["tip"] = tip_;
    state["exchanges"] = exchanges_;
    if (engine_->result() == CombatResult::PlayerWon && !reward_.empty()) {
        const auto* item = resources_->item(reward_);
        state["rewards"].push_back({{"id", item->id}, {"name", item->name}, {"description", item->description}});
    }
    return state;
}

Json CombatSession::battle() const {
    // The result screen's record (BattleStats): damage is hit points taken.
    const BattleStats& stats = engine_->stats();
    auto unit = [&](bool player, int index) -> const CombatUnit& {
        return (player ? engine_->playerArmy() : engine_->enemyArmy()).stacks[index];
    };
    auto losses = [&](bool player) {
        Json out = Json::array();
        for (const auto& loss : engine_->losses(player))
            out.push_back({{"id", loss.unitId}, {"name", resources_->unit(loss.unitId) ? resources_->unit(loss.unitId)->name : loss.unitId},
                           {"count", loss.count}, {"companion", loss.companion}});
        return out;
    };
    Json perStack = Json::array();
    for (bool player : {true, false}) {
        const auto& rows = player ? stats.player : stats.enemy;
        for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
            const CombatUnit& u = unit(player, i);
            perStack.push_back({{"key", key(player, i)}, {"id", u.type->id}, {"name", u.type->name},
                                {"side", player ? "player" : "enemy"}, {"start", rows[i].startCount},
                                {"lost", rows[i].startCount - std::max(0, u.count)},
                                {"damage", rows[i].damage}, {"kills", rows[i].kills}, {"biggest_hit", rows[i].biggestHit}});
        }
    }
    Json maxHit = {{"amount", 0}, {"unit", ""}, {"name", ""}, {"key", ""}, {"side", ""}};
    if (stats.maxHit.stackIndex >= 0) {
        const CombatUnit& u = unit(stats.maxHit.isPlayer, stats.maxHit.stackIndex);
        maxHit = {{"amount", stats.maxHit.amount}, {"unit", u.type->id}, {"name", u.type->name},
                  {"key", key(stats.maxHit.isPlayer, stats.maxHit.stackIndex)},
                  {"side", stats.maxHit.isPlayer ? "player" : "enemy"}};
    }
    // What each side brought and lost, for a result screen: stacks = troop stacks,
    // characters = special characters; a stack is lost when its last troop falls.
    auto side = [&](bool player) {
        const auto& rows = player ? stats.player : stats.enemy;
        int stacks = 0, stacksLost = 0, characters = 0, charactersFallen = 0, troops = 0, troopsLost = 0;
        Json fallen = Json::array();
        for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
            const CombatUnit& u = unit(player, i);
            if (u.isSpecialCharacter) {
                ++characters;
                if (u.isDead()) { ++charactersFallen; fallen.push_back(u.type->name); }
            } else {
                ++stacks;
                stacksLost += u.isDead();
                troops += rows[i].startCount;
                troopsLost += rows[i].startCount - std::max(0, u.count);
            }
        }
        return Json{{"stacks", stacks}, {"stacks_lost", stacksLost}, {"characters", characters},
                    {"characters_fallen", charactersFallen}, {"fallen", fallen}, {"troops", troops}, {"troops_lost", troopsLost}};
    };
    return {{"result", result_name(engine_->result())},
            {"winner", engine_->result() == CombatResult::Ongoing ? "" : side_name(engine_->result() == CombatResult::PlayerWon)},
            {"sides", {{"player", side(true)}, {"enemy", side(false)}}},
            {"losses", {{"player", losses(true)}, {"enemy", losses(false)}}},
            {"total_damage", {{"player", stats.playerDamage}, {"enemy", stats.enemyDamage}}},
            {"max_hit", maxHit}, {"per_stack", perStack}};
}

Json CombatSession::next_round() const {
    // Same battle rolls as round one; Marshal overrides expire after that round.
    struct Slot { bool player; int index; int speed; };
    std::vector<Slot> order;
    for (bool player : {true, false}) {
        const auto& army = player ? engine_->playerArmy() : engine_->enemyArmy();
        for (int i = 0; i < static_cast<int>(army.stacks.size()); ++i)
            if (!army.stacks[i].isDead()) order.push_back({player, i, army.stacks[i].initiativeScore()});
    }
    const bool playerTies = engine_->tiesGoToPlayer(engine_->roundNumber() + 1);
    std::stable_sort(order.begin(), order.end(), [&](const Slot& a, const Slot& b) {
        if (a.speed != b.speed) return a.speed > b.speed;
        return a.player != b.player && a.player == playerTies;
    });
    Json out = Json::array();
    for (const auto& slot : order) out.push_back(key(slot.player, slot.index));
    return out;
}

Json CombatSession::previews() const {
    // Hover forecast for every stack the active unit may attack this turn.
    // Each entry lists every standing hex it could strike from ("options",
    // each with its walk path and exact forecast — pinning depends on the
    // hex) and the one a plain "attack" order would pick ("best").
    Json out = Json::array();
    const auto& turn = engine_->currentTurn();
    const auto& actor = engine_->activeUnit();
    const auto& enemies = actor.isPlayer ? engine_->enemyArmy() : engine_->playerArmy();
    auto forecast = [](const AttackPreview& p) {
        return Json{{"ranged", p.ranged}, {"range_pct", p.rangePct}, {"pinned", p.pinned}, {"combo_pct", p.comboPct}, {"blocked", p.blocked},
            {"guarded", p.guarded}, {"guard_min", p.guardDamage.min}, {"guard_max", p.guardDamage.max},
            {"retaliation_guarded", p.retaliationGuarded},
            {"damage_min", p.damage.min}, {"damage_max", p.damage.max},
            {"kills_min", p.killsMin}, {"kills_max", p.killsMax},
            {"retaliation", p.retaliation},
            {"double_strike_pct", p.doubleStrikePct}, {"retaliation_min", p.retaliationDamage.min}, {"retaliation_max", p.retaliationDamage.max},
            {"retaliation_kills_min", p.retKillsMin}, {"retaliation_kills_max", p.retKillsMax}};
    };
    for (int i = 0; i < static_cast<int>(enemies.stacks.size()); ++i) {
        if (!engine_->canAttack(i)) continue;
        const HexCoord best = engine_->bestAttackHex(i);
        Json entry = forecast(engine_->previewAttack(i, best));
        entry["key"] = key(!actor.isPlayer, i);
        entry["cell"] = hex(enemies.stacks[i].pos);
        entry["best"] = hex(best);
        entry["options"] = Json::array();
        std::vector<HexCoord> spots = engine_->attackHexesFor(i);
        if (spots.empty()) spots.push_back(actor.pos);   // a shot from where it stands
        for (const HexCoord& from : spots) {
            const AttackPreview p = engine_->previewAttackUnchecked(i, from);
            if (!p.valid) continue;
            Json option = forecast(p);
            option["predatory_rush"] = actor.canRush(enemies.stacks[i]);
            option["from"] = hex(from);
            option["path"] = from == actor.pos ? Json::array()
                : movement_path(actor.pos, from, turn.isPlayer, turn.stackIndex);
            option["reactions"] = from == actor.pos ? Json::array() : reactions(from);
            entry["options"].push_back(std::move(option));
        }
        out.push_back(std::move(entry));
    }
    return out;
}

Json CombatSession::obstacle_preview(HexCoord cell) const {
    // Like previews(): where the active stack could stand to strike the
    // obstacle (each with its walk path; "best" = what "attack" picks, the
    // shortest walk), or a shot from where it stands; and the damage range.
    const auto& turn = engine_->currentTurn();
    const auto& actor = engine_->activeUnit();
    const bool ranged = engine_->canShoot(actor) && actor.pos.distanceTo(cell) > 1;
    DamageRange damage = CombatEngine::obstacleDamage(actor, !ranged);
    if (ranged) damage = CombatEngine::shotDamage(damage, actor.pos.distanceTo(cell));
    Json entry = {{"cell", hex(cell)}, {"ranged", ranged}, {"damage_min", damage.min}, {"damage_max", damage.max},
                  {"options", Json::array()}};
    std::vector<HexCoord> spots = engine_->obstacleAttackHexes(cell);
    if (spots.empty()) spots.push_back(actor.pos);   // a shot from where it stands
    size_t shortest = SIZE_MAX;
    for (const HexCoord& from : spots) {
        const Json path = from == actor.pos ? Json::array() : movement_path(actor.pos, from, turn.isPlayer, turn.stackIndex);
        entry["options"].push_back({{"from", hex(from)}, {"path", path},
                                    {"reactions", from == actor.pos ? Json::array() : reactions(from)}});
        if (path.size() < shortest) { shortest = path.size(); entry["best"] = hex(from); }
    }
    return entry;
}

Json CombatSession::reactions(HexCoord to) const {
    Json out = Json::array();
    const bool player = engine_->activeUnit().isPlayer;
    for (const auto& r : engine_->reactionsTo(to))
        out.push_back({{"key", key(!player, r.shooter)}, {"damage_min", r.damage.min},
                       {"damage_max", r.damage.max}, {"blocked", r.blocked}, {"opportunity", r.opportunity}});
    return out;
}

Json CombatSession::movement_path(HexCoord from, HexCoord to, bool player, int index) const {
    std::unordered_set<HexCoord> occupied;
    for (const auto& o : engine_->obstacles()) occupied.insert(o.cell);
    for (bool side : {true, false}) {
        const auto& army = side ? engine_->playerArmy() : engine_->enemyArmy();
        for (int i = 0; i < static_cast<int>(army.stacks.size()); ++i)
            if (!(side == player && i == index) && !army.stacks[i].isDead()) occupied.insert(army.stacks[i].pos);
    }
    std::queue<HexCoord> queue;
    std::unordered_map<HexCoord, HexCoord> previous;
    queue.push(from);
    previous[from] = from;
    while (!queue.empty()) {
        const auto current = queue.front(); queue.pop();
        if (current == to) break;
        for (int dir = 0; dir < 6; ++dir) {
            const auto next = current.neighbor(dir);
            if (!engine_->map().inBounds(next) || occupied.count(next) || previous.count(next)) continue;
            previous[next] = current;
            queue.push(next);
        }
    }
    if (!previous.count(to)) throw std::runtime_error("Combat movement has no traversable animation path.");
    std::vector<HexCoord> reversed;
    for (auto cell = to; cell != from; cell = previous.at(cell)) reversed.push_back(cell);
    Json path = Json::array();
    for (auto it = reversed.rbegin(); it != reversed.rend(); ++it) path.push_back(hex(*it));
    return path;
}

bool CombatSession::auto_turn() const {
    return engine_ && !engine_->isOver() && !deploying_ && opening_ == 0 && !engine_->hasPendingChoice()
        && human(engine_->currentTurn().isPlayer) && engine_->activeUnit().type->isReckless();
}

Json CombatSession::response() {
    static const char* names[] = {"move", "attack", "damage", "death", "defend", "end", "xp", "level", "ability", "choice",
                                  "bitten", "madness", "obstacle_attack", "obstacle_damage",
                                  "status", "obstacle_placed", "obstacle_cleared", "shove",
                                  "zone_placed", "zone", "zone_expired", "poison", "blood_frenzy"};
    Json events = Json::array();
    // Each action's events are read right after it (paths and shots follow the
    // field as it stands then); `automatic` marks a turn the session played itself.
    auto drain = [&](bool automatic) {
        for (const auto& event : engine_->drainEvents()) {
            Json item = {{"type", names[static_cast<int>(event.type)]}, {"unit", key(event.isPlayer, event.stackIndex)},
                {"target", key(event.targetIsPlayer, event.targetIndex)}, {"damage", event.damage},
                {"retaliation", event.isRetaliation}, {"flanked", event.wasFlanked}, {"combo_pct", event.comboPct},
                {"blocked", event.blockedShot}, {"bodyguard", event.bodyguard}, {"reaction", event.isReaction}, {"opportunity", event.isOpportunity},
                {"punish", event.isPunish}, {"free_step", event.freeStep},
                {"from", hex(event.from)}, {"to", hex(event.to)},
                {"roll", event.curseRoll}, {"slows", event.curseSlows}, {"kills", event.kills}, {"remaining", event.remaining},
                {"auto", automatic}};
            if (event.type == CombatEvent::Type::UnitAttacked) {
                // Shot abilities use their own range even on a melee character.
                item["double_strike"] = event.isDoubleStrike;
                if (event.collisionPct) item["collision_pct"] = event.collisionPct;
                item["ranged"] = event.isReaction || event.ranged;
            }
            if (event.type == CombatEvent::Type::ObstacleAttacked) item["ranged"] = event.ranged;
            if (!event.abilityId.empty()) {
                const AbilityDef* def = resources_->abilities().find(event.abilityId);
                if (!def) {
                    const auto& stacks = (event.isPlayer ? engine_->playerArmy() : engine_->enemyArmy()).stacks;
                    if (event.stackIndex >= 0 && event.stackIndex < static_cast<int>(stacks.size())) {
                        const auto& source = stacks[event.stackIndex];
                        const int index = source.abilityIndex(event.abilityId);
                        if (index >= 0) def = source.abilities[index];
                    }
                }
                item["ability"] = event.abilityId;
                if (event.type == CombatEvent::Type::AbilityUsed && def && def->attack != AbilityDef::Attack::None)
                    item["attack"] = def->attack == AbilityDef::Attack::Shot ? "shot" : "strike";
                item["ability_name"] = def ? def->name : event.abilityId;
            }
            switch (event.type) {
            case CombatEvent::Type::BloodFrenzy:
                item["how"] = event.how;
                item["healed"] = event.healed;
                break;
            case CombatEvent::Type::ScXpGained:
                item["xp"] = event.xpAmount;
                break;
            case CombatEvent::Type::ScLevelUp:
                item["level"] = event.newLevel;
                break;
            case CombatEvent::Type::AbilityUsed:
                item["cell"] = hex(event.to);
                item["success"] = event.success;
                if (event.impact) {
                    item["impact"] = hex(*event.impact);
                    item["cells"] = Json::array();
                    for (auto h : event.path) item["cells"].push_back(hex(h));
                }
                if (event.targetIndex < 0) item["target"] = "";
                // Binding Thread keeps the event name the client already animates.
                if (event.abilityId == "binding_thread") item["type"] = "curse";
                break;
            case CombatEvent::Type::StatusApplied:
                item["turns"] = event.turns;
                item["condition"] = event.condition;   // "" = stat changes; "marked": target = its marker
                item["target"] = event.condition == "marked" ? key(event.targetIsPlayer, event.targetIndex) : std::string{};
                break;
            case CombatEvent::Type::ZonePlaced:
            case CombatEvent::Type::ZoneTriggered:
            case CombatEvent::Type::ZoneExpired:
                item["zone"] = event.zoneId;
                item["kind"] = event.obstacleKind;
                item["cell"] = hex(event.to);
                item["condition"] = event.condition;
                item["turns"] = event.turns;
                item["target"] = "";
                item["cells"] = Json::array();
                for (const auto& cell : event.path) item["cells"].push_back(hex(cell));
                break;
            case CombatEvent::Type::ObstaclePlaced:
            case CombatEvent::Type::ObstacleCleared:
                item["cell"] = hex(event.to);
                item["kind"] = event.obstacleKind;
                item["hp"] = event.remaining;
                item["target"] = "";
                break;
            case CombatEvent::Type::UnitShoved:
                item["how"] = event.how;
                item["pull"] = event.pull;
                item["stopped_short"] = event.stoppedShort;
                item["target"] = "";
                item["path"] = Json::array();
                for (const auto& cell : event.path) item["path"].push_back(hex(cell));
                break;
            default: break;
            }
            if (event.type == CombatEvent::Type::ObstacleAttacked || event.type == CombatEvent::Type::ObstacleDamaged) {
                item["cell"] = hex(event.to);   // the obstacle's hex
                item["target"] = "";
            }
            if (event.type == CombatEvent::Type::UnitMoved) {
                if (!event.path.empty()) {
                    item["path"] = Json::array();
                    for (const auto& cell : event.path) item["path"].push_back(hex(cell));
                } else item["path"] = movement_path(event.from, event.to, event.isPlayer, event.stackIndex);
            }
            events.push_back(std::move(item));
        }
    };
    // A tip is due after the action that made it so; "after_event" = how many of
    // this reply's events come before it.
    exchanges_ = Json::array();
    auto listen = [&] {
        if ((deploying_ && fieldwork_stock() > 0) || opening_ != 0) return;
        const CombatTip* tip = tips_.check(*engine_);
        if (!tip) return;
        Json reply = Json::array(), lines = Json::array();
        for (size_t i = 0; i < tips_.lines().size(); ++i) {
            const auto& line = tips_.lines()[i];
            lines.push_back({{"speaker", line.speaker}, {"text", line.text}});
            if (i > 0) reply.push_back(lines.back());
        }
        exchanges_.push_back({{"id", tip->id}, {"speaker", tip->speaker}, {"text", tip->text}, {"reply", reply},
                              {"lines", lines}, {"after_event", events.size()}});
    };
    drain(false);
    listen();
    // A reckless stack of the player's charges on its own turn: the session plays it
    // (CombatAI), so the client and headless runs agree. Bounded: a turn always passes.
    for (int n = 0; n < 16 && auto_turn(); ++n) {
        CombatAI::takeTurn(*engine_);
        drain(true);
        listen();
    }
    tip_ = exchanges_.empty() ? Json(nullptr) : exchanges_[0];   // a tip shows in the reply of the action that made it due
    awaiting_animation_ = true;
    return {{"ok", true}, {"ticket", ++ticket_}, {"state", snapshot()}, {"events", events}};
}
