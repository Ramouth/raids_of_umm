#pragma once
#include "adventure/AdventureSession.h"
#include "adventure/SideAI.h"
#include <nlohmann/json.hpp>

// JSON facade over AdventureSession for the GDExtension (no Godot types here,
// so native tests can drive it too). Cells travel as [q, r] pairs.
class AdventureBridge {
public:
    using Json = nlohmann::json;
    Json start(const std::string& map_path, const std::string& data_dir,
               const std::string& encounters_path = "", uint32_t seed = 0,
               const std::string& triggers_path = "");
    // A skirmish: the map's "skirmish" sides play each other, turn about
    // (AdventureSession::startSkirmish). → snapshot + lines, or {ok: false, error}.
    // options: {"control": ["human" | "ai", ...]} by side index; a side left out (or
    // "") takes the map's "control", else the default: side 0 human, the others ai.
    Json start_skirmish(const std::string& map_path, const std::string& data_dir,
                        const std::string& encounters_path = "", uint32_t seed = 0,
                        const Json& options = Json::object());
    // The snapshot is one side's view (its hero, fog, treasury, army, towns): the
    // viewer's, "viewer_side". That is the active side while a human plays it; while
    // the computer moves it is the human it attacks, else the last human to have
    // moved (AdventureSession::viewSide()), so a client never sees the computer's map.
    // Sides: "versus" (a skirmish), "active_side" (whose turn it is), "side_count",
    // "winner" (side index, -1 = undecided or no skirmish; "won"/"lost" stay false
    // in a skirmish) and
    // "sides": [{index, faction, roster, control ("human" | "ai"), active, defeated,
    //            hero_beaten, towns (the viewer's own: all; another's: those in sight),
    //            hero: [q, r] | null (beaten, or not in the viewer's sight)}].
    // In a skirmish the fog hides what the viewer does not see now: "owners" gives
    // a site out of sight as neutral (0); "guarded", "defenders" and "encounter_xp"
    // list only cells in sight; a town or dwelling not the viewer's own carries no
    // pool, buildings, blockers, gold or growth, and out of sight its owner is 0 and
    // its roster the map's ("" if the map names none). A story map hides nothing.
    // "encounter" adds "attacker_side" (the active side) and "defender_side" (-1 =
    // neutral guards or a war-band); its type is "hero" or "garrison" for a side's.
    // In a skirmish it also carries both armies as the battle fields them:
    //   "attacker", "defender": {side (-1 = guards), hero (bool: its commander is
    //       there), army: [{id, count, bitten}], held_back: [stacks beyond the
    //       battle's room; they do not fight], companions: [{id, count: 1, level,
    //       companion: true}], bonus: {attack, defense, speed, readied_shot}}
    //   "defending": true when the viewer is the defender and the computer attacks:
    //       play "defender" against "attacker" and report with resolve_side_battle.
    Json snapshot() const;
    // The computer's turn (a skirmish side with control "ai" is active). ai_step()
    // does one thing (a march of a few hexes, a building, a round of recruiting, a
    // battle); ai_turn() steps until the side's turn is over or it needs a human.
    // → snapshot (the viewer's) + lines + "ai": {status, side (who acted),
    //   defender_side, action, path: [cells of the march the viewer could see]}.
    //   status "acted":  ai_step only; call again.
    //          "ended":  that side's turn is over; look at "active_side": if its
    //                    control is "ai" call again, else the human plays.
    //          "battle": the computer attacks human side defender_side: "encounter"
    //                    is that battle ("defending": true). Fight it, call
    //                    resolve_side_battle, then ai_step/ai_turn again.
    //          "over":   there is a winner.   "human": a human's turn; nothing done.
    // While the computer is active travel, recruit, build, transfer, set_army,
    // end_turn, end_day and resolve_encounter refuse ({ok: false} + snapshot).
    Json ai_step();
    Json ai_turn();
    // The result of a battle between two sides, whoever played it (the human as
    // defender against the computer, or as attacker instead of set_army +
    // companions_fell + resolve_encounter): survivors of the stacks that fought
    // ([{id, count}], held-back stacks left out), fallen: {"attacker": [companion
    // ids], "defender": [...]}, battle: the combat record (null = none).
    // → snapshot + lines + "battle" (the record with result as the viewer's:
    //   victory | defeat | retreat, and xp: what the viewer's commander gained) +
    //   "attacker_xp", "defender_xp". Refused when no side battle is pending.
    Json resolve_side_battle(bool attacker_won, const Json& attacker_survivors, const Json& defender_survivors,
                             const Json& fallen = nullptr, const Json& battle = nullptr);
    Json preview(int q, int r) const;
    Json travel(int q, int r);
    Json end_day();
    // The active side's turn ends; the next living side is active, and after the
    // last the day turns. → snapshot (the new active side's view) + lines + "event",
    // "new_day", "tended". Refused ({ok: false, error} + snapshot) while a battle or
    // a chest is pending, or once there is a winner. Outside a skirmish: end_day.
    Json end_turn();
    // battle: the combat snapshot's "battle" record (null = none). The reply adds
    //   "battle": that record with result (victory | defeat | retreat) and xp (what
    //   the commander gained, after the level cap), and
    //   "spoils": {resources: {name: n} (non-zero only), items: [{id, name, kind, text}]}.
    // The record's "tips" (ids the battle showed) are remembered for the campaign.
    // Refused ({ok: false}) while "encounter_awaits_choice" holds.
    Json resolve_encounter(bool victory, const Json& enemy_survivors = nullptr, const Json& battle = nullptr);
    Json tip_shown(const std::string& id);   // a combat tip was shown: never again this campaign
    Json set_army(const Json& stacks);
    Json build(int q, int r, const std::string& id);
    Json use_item(const std::string& id);
    Json equip(const std::string& id);       // commander's paper doll
    Json unequip(const std::string& slot);                              // one per town per day
    Json trade(const std::string& give, const std::string& get, int amount);     // marketplace
    Json trade_quote(const std::string& give, const std::string& get, int amount) const;
    // Companions who fell in the last battle: wounded, or gone if it was lost.
    Json companions_fell(const Json& fallen, bool lost);
    Json recruit(int q, int r, const std::string& unit_id, int count);
    Json accept_offer(const std::string& id);
    Json choose_story(const std::string& id);
    Json transfer(int q, int r, const std::string& unit_id, int count, bool to_garrison);
    Json station(const std::string& id, bool stay);
    // ── The hall: class characters (AdventureSession "The hall") ────────────
    // A pool is {resource name: amount}, non-zero only. An offer is
    //   {id, name, title, style, state: "available" | "riding" | "waiting" (fallen,
    //    healing) | "revive" (fallen, ready), level, price: pool (hire price, or the
    //    revive fee while waiting / revive), wage: pool (a day, at its level),
    //    days_left (waiting), unpaid (riding: days in a row), blocker ("" = the
    //    hero can take it now; else why not)}.
    // The snapshot: an own town with a hall carries "hall": [offer]; every special
    //   of class (hired) also has class: true, style, wage, morale_cut (percent off
    //   attack and defence), morale_pct (100 - cut), field_level (the level it fights
    //   at), max_level, branches, choice: [{id, name, description}] (open: choose
    //   with choose_sc_branch; empty = none); "unpaid" is its days unpaid in a row.
    //   "hall_waiting": [{id, name, title, level, fell, ready_on, days_left,
    //   revive_fee: pool}], "wages": pool (a day), "max_stacks": troop stacks the
    //   hero may carry now. battle_companions / encounter companions of a class
    //   carry "class", "branches" and "morale_cut" (pass them to CombatSession).
    // hall_offer(q, r) → {ok, hall: [offer]} (ok false: no hall of the viewer's there).
    // hire_sc / revive_sc (the hero stands in the town) → snapshot + lines, or
    //   {ok: false, error} + snapshot. choose_sc_branch → snapshot, or {ok: false, error}.
    Json hall_offer(int q, int r) const;
    Json hire_sc(int q, int r, const std::string& class_id);
    Json revive_sc(int q, int r, const std::string& class_id);
    Json choose_sc_branch(const std::string& sc_id, const std::string& branch_id);
    // Writes the session (+ caller extras, e.g. Godot inventory) to path.
    Json save(const std::string& path, const Json& extra);
    Json load(const std::string& path);   // snapshot + "extra"
    Json add_item(const std::string& id);
    Json buy_fieldwork(const std::string& kind);
    Json choose_path(const std::string& id);    // the commander's path, chosen once at level 2
    Json join_special(const std::string& id);   // a companion joins (tests, story tools)
    Json claim_chest(bool gold);          // snapshot + "found"

    // ── The world and the King's regalia (data/world.json; read-only) ───────
    // world_info()       → {ok, king: {title, mark, seat}, realms: [{id, name, land,
    //                      magic, piece}], regalia: [{id, name, item, holder (where it
    //                      began), held_by (the ledger now)}], history: [line], carried}
    // regalia_holders()  → {ok, holders: {piece: holder}, carried}: the ledger, the same
    //                      as the snapshot's flags "holder.<piece>"; carried = pieces the
    //                      hero has. Both need a started session ({ok: false} before).
    Json world_info() const;
    Json regalia_holders() const;

    // ── Campaign: a sequence of chapters of small maps (CampaignState.h) ────
    // Every reply carries "ok" (and "error" when false). "campaign" is
    //   {finished, chapter: {id, title}, map: {id, title, max_level, map,
    //    encounters, triggers} (paths resolved against the data dir; null once
    //    finished), state: CampaignState JSON (flags, carried commander, history)}.
    // campaign_load(path, data_dir)   load a campaign file and stand at its first
    //                                 map with a fresh state; data_dir "" = the
    //                                 file's directory. → {ok, campaign, chapters}
    // campaign_current()              → {ok, campaign}
    // campaign_start_map(seed)        start the current map with the carried state
    //                                 (flags, level cap; commander, army, items,
    //                                 companions, treasury once carried).
    //                                 → snapshot + lines + campaign
    // campaign_advance(next_map)      after the map's ending: carry the session out,
    //                                 record its stats, and move on to next_map, else
    //                                 the ending's "next", else the next in order.
    //                                 → {ok, finished, new_chapter, campaign}
    // campaign_save(path)             the campaign's own small file (not the map save)
    // campaign_load_save(path)        → {ok, campaign}; then campaign_start_map, or
    //                                 load(...) the map save taken during that map
    Json campaign_load(const std::string& path, const std::string& data_dir = "");
    Json campaign_current() const;
    Json campaign_start_map(uint32_t seed = 0);
    Json campaign_advance(const std::string& next_map = "");
    Json campaign_save(const std::string& path) const;
    Json campaign_load_save(const std::string& path);

private:
    // Attaches what the last action produced for the UI: "story" (every event in
    // order, see Scenario::drainStory: line | scene | lore | item | item_lost | party),
    // "lines" and "scenes" (the same events filtered, for older callers), "level_ups".
    Json with_lines(Json out);
    void attach_story(Json& out);   // drains the story queue into story / lines / scenes
    Json campaign_json() const;
    Json pending_json(int viewer) const;         // snapshot "encounter" (null = none)
    Json view(Json pending, int turn) const;     // the snapshot, called with the viewer active
    Json ai_reply(const SideAI::Result& result);
    bool computers_turn() const;                 // a skirmish, and the active side is the computer's
    Json not_your_turn() const;
    AdventureSession session_;
    Campaign         campaign_;
};
