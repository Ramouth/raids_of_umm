#pragma once
#include "combat/ArmySpec.h"
#include "combat/CombatEngine.h"
#include "combat/CombatTips.h"
#include "hero/Hero.h"
#include "core/ResourceManager.h"
#include <nlohmann/json.hpp>
#include <memory>

// Owns the registry for longer than the engine's non-owning UnitType pointers.
// No Godot, SDL, or rendering dependency: also exercised by native tests.
class CombatSession {
public:
    using Json = nlohmann::json;
    // army: seven slots (ArmyRule): five troop stacks {"id", "count"} and two flexible
    // slots, each a special character or one more stack. A special character is a
    // named companion {"id", "level", "companion": true} or a class character
    // {"class": <sc_classes.json id>, "level", "branches": [<option id>, ...]}; the
    // enemy's "guards" take the same entries. encounter: {guards, seed?,
    // reward?, fieldworks?, tactics?, tips?, layout?}; layout = a combat_layouts.json
    // id (default "field"). Every battle opens deploying ("deploying": true): the
    // player may "place_unit" in "deploy_zone" and build fieldworks, then
    // "deploy_done". With no fieldworks to build, any battle order (or "ai")
    // accepts the placement as it stands. tips = the adventure snapshot's
    // "tip_context" {map, shown}. The snapshot's "tip" is {id, speaker, text} in the
    // reply of the action that made a companion tip due (null otherwise; decided by
    // CombatTipWatch, never twice), and "battle"."tips" lists the ids shown so far.
    // "exchanges" lists every tip due in this reply, in order (usually 0 or 1; "tip"
    // is the first): {id, speaker, text, reply: [{speaker, text}], lines: the whole
    // exchange in order [{speaker, text}], after_event: how many of the reply's
    // events come before it}. A reply line whose speaker is not standing is dropped.
    // Reckless stacks (units.json ability "reckless"): on such a player stack's turn
    // the session plays it itself (CombatAI) right after the action before it, in
    // the same reply (its events carry "auto": true); orders for it are refused.
    // Units carry "reckless"; "auto_turn" is true (and "player_turn" false) only
    // while one waits, which only a pending character choice can cause.
    //
    // Hotseat: encounter "control": {"player": "human", "enemy": "human" | "ai"}
    // (default "ai": everything above, unchanged). With two humans:
    //  - Deployment is two turns: the player side deploys ("deploying_side":
    //    "player"), "deploy_done", then the enemy side ("deploying_side": "enemy"),
    //    "deploy_done", and the battle begins. Each places its own stacks in its
    //    own zone ("deploy_zone" is the deploying side's). While either deploys,
    //    the other side's units are reported where they stood before anyone
    //    deployed, with "hidden": true, and reachable / attackable / previews /
    //    abilities / threats are empty: the second to deploy learns nothing from
    //    the first. Zones never overlap, so neither can block the other. Only the
    //    player side builds fieldworks (the encounter's stock is the player's).
    //    Nothing but deploy actions (and "retreat") is accepted until both are done.
    //  - Each side orders its own stacks on its own turns, with every order the
    //    player side has (move, attack, strike, defend, routes, use_ability).
    //    Every order takes an optional `side` ("player" | "enemy"): the side giving
    //    it. With a side, an order on the other side's turn is refused ("It is the
    //    player's turn."); with none ("") it is the active side's.
    //  - "ai" plays the active stack only for a side that asked for auto-battle
    //    (set_auto) or for a mad stack; a reckless stack of either side is played
    //    by the session itself, as the player's always was.
    //  - "retreat" is the player side's; "retreat" with side "enemy" is the enemy
    //    side giving up ("result": "victory", "conceded": "enemy").
    // Snapshot keys for it (always present): "control" {player, enemy}, "hotseat",
    // "active_side" (whose stack acts: "player" | "enemy"), "actions_side" (whose the
    // legal actions are: reachable, attackable, attackable_obstacles, curse_targets;
    // each entry of "active_abilities" and "previews" carries "side" too),
    // "human_turn" (the active side's human orders it now), "ai_turn" (the caller
    // plays it with "ai"), "auto" {player, enemy}, "deploying_side", "conceded",
    // and per unit "side" and "hidden". "player_turn" keeps its meaning: a stack
    // of the player side awaits a human order.
    // "ties": {"this_round", "next_round"}: the side ("player" | "enemy") whose stack
    // acts first when one of each has the same initiative, in the current round
    // and in the one after (CombatEngine::tiesGoToPlayer: a coin for round one,
    // changing hands every round).
    // "battle" also has "winner" ("player" | "enemy" | "") and "sides": {player, enemy},
    // each {stacks, stacks_lost, characters, characters_fallen, fallen: [names],
    // troops, troops_lost}.
    Json start(const std::string& data_dir, const Json& army, const Json& encounter);
    // Auto-battle for one side ("player" | "enemy"): while on, "ai" may play that
    // side's turns in a hotseat battle (the snapshot's "ai_turn" says when).
    // Against the AI, "ai" is accepted on any turn as it always was, and the flag
    // is only reported. Returns {ok, state} (no ticket: nothing to animate).
    Json set_auto(const std::string& side, bool enabled);

    // ── Battle skirmish (Skirmish.h): even gold, one battle ───────────────────
    // What a setup screen shows: Skirmish::catalog() plus "ok": true.
    Json skirmish_catalog(const std::string& data_dir);
    // {ok, cost, left, error, detail} for an army (the same JSON as start()) and a
    // budget. "error" is for the player and uses names ("Tarian at level 2 needs a
    // path: Far Shield or Baleful Paint."); "detail" says the same in ids, for logs.
    Json skirmish_check(const std::string& data_dir, const Json& army, int budget);
    // A ready-made army of `faction` (a catalogue faction id) for `budget` gold:
    // {ok, army, cost, left, error}. "army" is the JSON start() and skirmish_check
    // take: troop stacks {"id", "count"} first, then up to two level-1 characters
    // {"class", "level": 1, "branches": []}; it passes skirmish_check for that
    // budget, and less than its cheapest troop's price is left unspent. The same
    // seed gives the same army, another seed another one (which characters, which
    // troops, in what proportion). ok false ("army": [], the error says why): an
    // unknown faction, or a budget that buys no troop. The rule: Skirmish::suggest.
    Json skirmish_suggest(const std::string& data_dir, const std::string& faction, int budget, uint32_t seed);
    // Start the battle: `first` and `second` are armies as for start(); options:
    //   {"layout": <id, default "field">, "seed": <uint, optional>,
    //    "control": {"player": "human", "enemy": "human" | "ai"},
    //    "swap_sides": false,    true = the first army starts in the enemy zone
    //    "budget": 0}            above 0: both armies are checked against it first
    // The reply is start()'s. The snapshot's "skirmish" (null in other battles) is
    // {swap_sides, first_army: "player" | "enemy", second_army, budget, cost: {first, second}}.
    Json skirmish_start(const std::string& data_dir, const Json& first, const Json& second, const Json& options);
    // action: move | attack | strike | defend | retreat | ai.  "strike" attacks
    // the enemy on (q, r) after walking to the standing hex (fq, fr).
    // "attack" / "strike" on an obstacle's hex attack the obstacle (melee from
    // next to it, or a shot); the snapshot lists those hexes in "attackable"
    // and "attackable_obstacles", and every obstacle in "obstacles".
    // Deployment: deploy_done | place_unit (your stack on (fq, fr) to (q, r);
    // swaps with your own stack there) | place_barricade | place_stakes |
    // remove_fieldwork (on (q, r)).
    // A mad stack (rabies) refuses orders: the snapshot says "mad_turn" and
    // "player_turn": false, and the caller plays it with "ai".
    Json command(const std::string& action, int q = 0, int r = 0, int fq = 0, int fr = 0, const std::string& side = {});
    // Player-chosen route: walk `route` ([[q, r], ...], ending on the
    // destination), then for "strike" attack the enemy on (q, r).
    // "opening" (Tactics): `route` lists the hexes of the player's stacks that
    // act first, in order (empty = no orders); only before anyone has acted.
    Json command_route(const std::string& action, const Json& route, int q = 0, int r = 0, const std::string& side = {});
    // The active stack (the player's) uses its ability `id` on hex (q, r); self /
    // none abilities ignore the hex. Legal ones are in the snapshot:
    //   "active_abilities": [{id, name, description, kind: active|passive|aura,
    //       targeting: enemy|friend|empty_hex|obstacle|self|none, range, cooldown,
    //       cooldown_left, unengaged, ends_turn, radius (an aura's, or a status's area),
    //       aura (kind aura only): {attack, defense, speed, damage_pct, radius,
    //           affects: "friends" | "foes" | "both"} at the carrier's level,
    //       usable, reason, targets: [[q, r], ...]}]
    // and every unit carries "ability_list" (the same without usable / reason /
    // targets), "statuses": [{id, name, turns, attack, defense, speed, move, damage_pct}],
    // "sc_class", "style" and "aura_bonus" / "aura_attack" / "aura_speed" / "aura_damage_pct".
    // Events: "ability" {unit, ability, ability_name, cell, target, roll, success, slows},
    // then "status" {unit, ability, turns}, "shove" {unit, from, to, path, pull,
    // stopped_short}, "obstacle_placed" / "obstacle_cleared" {cell, kind, hp}.
    // (Binding Thread's use is still named "curse", and command("curse") still casts it.)
    Json use_ability(const std::string& id, int q = 0, int r = 0, const std::string& side = {});
    // The same with every hex an ability may need: {"target": [q, r], "from": [q, r]
    // (an attack ability's standing hex; default: the one the engine would pick),
    // "to": [q, r] (where a slide puts its stack: required for a slide)}.
    // Control (Ability.h; docs/special_characters.md) in the snapshot:
    //   "zones": [{id, kind, ability, ability_name, side, owner (unit key), cells: [[q, r]...],
    //              rounds_left (rounds after this one), on_enter, on_start, damage, conditions: [...]}]
    //   "free_steps": [{unit, distance, targets: [[q, r]...]}]: while not empty only
    //       command("free_step", q, r, fq, fr) (the stack on (fq, fr) to (q, r)) and
    //       command("end_free_steps") are taken (or "ai", which steps for that side)
    //   every unit: "conditions": ["slowed" | "immobilized" | "dazed" | "weakened"],
    //       "marked_by": unit key or "", "immobilized_once"; each "statuses" entry also
    //       has "condition" ("" | names | "marked"), "marker" (unit key or ""), "until_strike"
    //   every ability entry: "encounter", "spent", "attack" ("strike" | "shot" | ""); the
    //       active stack's also "strike_from": [{target, from: [[q, r]...]}] and
    //       "slide": [{target, to: [[q, r]...]}]
    // Events: "status" gains "condition" (and for "marked" its marker as "target");
    // "shove" gains "how" (push | pull | slide | swap | step_in); "attack" gains
    // "punish" (a marker's answer); "move" gains "free_step"; new "zone_placed",
    // "zone" (set off on "unit": damage, condition) and "zone_expired", each with
    // {zone, kind, ability, ability_name, cell, cells, turns, damage, condition}.
    Json use_ability_at(const std::string& id, const Json& where, const std::string& side = {});
    // The army JSON as an ArmySpec (throws on a malformed entry); battle_sim reads it too.
    static ArmySpec army_spec(const Json& input);
    // And back: an ArmySpec as the army JSON (bonuses and morale are not written).
    static Json army_json(const ArmySpec& spec);
    Json snapshot() const;
    bool acknowledge(int64_t ticket);

private:
    CombatArmy make_army(const Json& input, bool player) const;
    std::vector<HexCoord> legal_targets() const;
    Json next_round() const;
    // {result, losses: {player, enemy}, total_damage: {player, enemy}, max_hit, per_stack}
    Json battle() const;
    Json previews() const;
    Json ability_list(const CombatUnit& unit, bool active) const;
    Json obstacle_preview(HexCoord cell) const;   // {cell, ranged, damage_min/max, best, options[{from, path, reactions}]}
    Json reactions(HexCoord to) const;   // enemy shooters that would fire as the active stack walks to `to`
    Json movement_path(HexCoord from, HexCoord to, bool player, int index) const;
    Json response();
    Json begin(const std::string& data_dir, const Json& army, const Json& encounter, const Json& skirmish);
    // The data a setup screen asks about, loaded once per data dir.
    const ResourceManager* setup_resources(const std::string& data_dir, std::string& error);
    bool human(bool player) const { return player || hotseat_; }   // that side takes a human's orders
    // Why an order (or a deploy action) from `side` ("" = whoever's turn it is) is refused now; "" = it is not.
    std::string order_refusal(const std::string& side) const;
    std::string deploy_refusal(const std::string& side) const;
    bool auto_turn() const;   // the active stack is a human side's and reckless, and the battle is under way
    Json failure(const std::string& error) const;
    int fieldwork_stock() const { return barricades_ + stakes_; }
    std::unique_ptr<ResourceManager> resources_;
    std::unique_ptr<CombatEngine> engine_;
    std::string reward_;
    bool awaiting_animation_ = false;
    bool deploying_ = false;
    bool hotseat_ = false;            // the enemy side is a second human's
    bool deploying_player_ = true;    // hotseat: whose deployment it is
    bool auto_[2] = {false, false};   // auto-battle asked for: [0] player side, [1] enemy side
    std::vector<HexCoord> start_cells_[2];   // where each stack stood before deployment ([0] player, [1] enemy)
    Json skirmish_ = nullptr;         // how a skirmish was set up (null in other battles)
    std::unique_ptr<ResourceManager> setup_;
    std::string setup_dir_;
    int barricades_ = 0, stakes_ = 0;
    int opening_ = 0;   // Tactics rank: stacks the player may order first, until the orders are given
    int64_t ticket_ = 0;
    CombatTipWatch tips_;
    Json tip_ = nullptr;   // the tip due after the last action
    Json exchanges_ = Json::array();   // every tip due in the last reply, in order
};
