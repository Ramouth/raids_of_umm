#include "adventure_bridge.h"
#include "combat_session.h"
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>

namespace godot {
class UmmCombat : public RefCounted {
    GDCLASS(UmmCombat, RefCounted)
    CombatSession session_;
    static String encode(const CombatSession::Json& value) { return String::utf8(value.dump().c_str()); }
    template <typename F>
    static String guarded(F&& call) {
        try { return encode(call()); }
        catch (const std::exception& error) { return encode({{"ok", false}, {"error", error.what()}}); }
    }
    static std::string text(const String& value) { return value.utf8().get_data(); }
protected:
    static void _bind_methods() {
        // `side` ("" | "player" | "enemy"): who gives the order, for hotseat battles (combat_session.h).
        ClassDB::bind_method(D_METHOD("begin_battle", "data_dir", "army_json", "encounter_json"), &UmmCombat::begin_battle);
        ClassDB::bind_method(D_METHOD("act", "action", "q", "r", "side"), &UmmCombat::act, DEFVAL(""));
        ClassDB::bind_method(D_METHOD("strike", "q", "r", "from_q", "from_r", "side"), &UmmCombat::strike, DEFVAL(""));
        ClassDB::bind_method(D_METHOD("route", "action", "route_json", "q", "r", "side"), &UmmCombat::route, DEFVAL(""));
        ClassDB::bind_method(D_METHOD("place_unit", "q", "r", "from_q", "from_r", "side"), &UmmCombat::place_unit, DEFVAL(""));
        ClassDB::bind_method(D_METHOD("acknowledge", "ticket"), &UmmCombat::acknowledge);
        ClassDB::bind_method(D_METHOD("use_ability", "id", "q", "r", "side"), &UmmCombat::use_ability, DEFVAL(""));
        ClassDB::bind_method(D_METHOD("use_ability_at", "id", "where_json", "side"), &UmmCombat::use_ability_at, DEFVAL(""));
        ClassDB::bind_method(D_METHOD("set_auto", "side", "enabled"), &UmmCombat::set_auto);
        ClassDB::bind_method(D_METHOD("skirmish_catalog", "data_dir"), &UmmCombat::skirmish_catalog);
        ClassDB::bind_method(D_METHOD("skirmish_check", "data_dir", "army_json", "budget"), &UmmCombat::skirmish_check);
        ClassDB::bind_method(D_METHOD("skirmish_suggest", "data_dir", "faction", "budget", "seed"), &UmmCombat::skirmish_suggest);
        ClassDB::bind_method(D_METHOD("skirmish_start", "data_dir", "first_army_json", "second_army_json", "options_json"), &UmmCombat::skirmish_start);
    }
public:
    String begin_battle(const String& dir, const String& army, const String& encounter) {
        return guarded([&] { return session_.start(text(dir), CombatSession::Json::parse(text(army)),
                                                   CombatSession::Json::parse(text(encounter))); });
    }
    String act(const String& action, int q, int r, const String& side) {
        return guarded([&] { return session_.command(text(action), q, r, 0, 0, text(side)); });
    }
    // Move-and-attack: walk to (from_q, from_r), then strike the enemy on (q, r).
    String strike(int q, int r, int from_q, int from_r, const String& side) {
        return guarded([&] { return session_.command("strike", q, r, from_q, from_r, text(side)); });
    }
    // Deployment: move the deploying side's stack standing on (from_q, from_r) to (q, r) (own stack there = swap).
    String place_unit(int q, int r, int from_q, int from_r, const String& side) {
        return guarded([&] { return session_.command("place_unit", q, r, from_q, from_r, text(side)); });
    }
    // Player-chosen route (waypoints): "move" along it, or "strike" the enemy on (q, r) from its end.
    String route(const String& action, const String& route_json, int q, int r, const String& side) {
        return guarded([&] { return session_.command_route(text(action), CombatSession::Json::parse(text(route_json)), q, r, text(side)); });
    }
    // The active stack uses ability `id` on hex (q, r): see the snapshot's "active_abilities".
    String use_ability(const String& id, int q, int r, const String& side) {
        return guarded([&] { return session_.use_ability(text(id), q, r, text(side)); });
    }
    // The same with {"target": [q, r], "from": [q, r], "to": [q, r]}: an attack ability's standing hex, a slide's destination.
    String use_ability_at(const String& id, const String& where, const String& side) {
        return guarded([&] { return session_.use_ability_at(text(id), CombatSession::Json::parse(text(where)), text(side)); });
    }
    bool acknowledge(int64_t ticket) { return session_.acknowledge(ticket); }
    // Auto-battle for "player" or "enemy" (hotseat: "ai" then plays only that side's turns).
    String set_auto(const String& side, bool enabled) { return guarded([&] { return session_.set_auto(text(side), enabled); }); }
    // Battle skirmish: the setup screen's catalogue, the army check and the start (combat_session.h).
    String skirmish_catalog(const String& dir) { return guarded([&] { return session_.skirmish_catalog(text(dir)); }); }
    String skirmish_check(const String& dir, const String& army, int budget) {
        return guarded([&] { return session_.skirmish_check(text(dir), CombatSession::Json::parse(text(army)), budget); });
    }
    // The army the computer brings for that gold; another seed, another army.
    String skirmish_suggest(const String& dir, const String& faction, int budget, int64_t seed) {
        return guarded([&] { return session_.skirmish_suggest(text(dir), text(faction), budget, static_cast<uint32_t>(seed)); });
    }
    String skirmish_start(const String& dir, const String& first, const String& second, const String& options) {
        return guarded([&] { return session_.skirmish_start(text(dir), CombatSession::Json::parse(text(first)),
                                                            CombatSession::Json::parse(text(second)),
                                                            CombatSession::Json::parse(text(options))); });
    }
};

class UmmAdventure : public RefCounted {
    GDCLASS(UmmAdventure, RefCounted)
    AdventureBridge bridge_;
    template <typename F>
    static String guarded(F&& call) {
        try { return String::utf8(call().dump().c_str()); }
        catch (const std::exception& error) {
            return String::utf8(AdventureBridge::Json({{"ok", false}, {"error", error.what()}}).dump().c_str());
        }
    }
protected:
    static void _bind_methods() {
        ClassDB::bind_method(D_METHOD("start", "map_path", "data_dir", "encounters_path", "seed", "triggers_path"), &UmmAdventure::start);
        ClassDB::bind_method(D_METHOD("accept_offer", "id"), &UmmAdventure::accept_offer);
        ClassDB::bind_method(D_METHOD("choose_story", "id"), &UmmAdventure::choose_story);
        ClassDB::bind_method(D_METHOD("transfer", "q", "r", "unit_id", "count", "to_garrison"), &UmmAdventure::transfer);
        ClassDB::bind_method(D_METHOD("station", "id", "stay"), &UmmAdventure::station);
        ClassDB::bind_method(D_METHOD("hall_offer", "q", "r"), &UmmAdventure::hall_offer);
        ClassDB::bind_method(D_METHOD("hire_sc", "q", "r", "class_id"), &UmmAdventure::hire_sc);
        ClassDB::bind_method(D_METHOD("revive_sc", "q", "r", "class_id"), &UmmAdventure::revive_sc);
        ClassDB::bind_method(D_METHOD("choose_sc_branch", "sc_id", "branch_id"), &UmmAdventure::choose_sc_branch);
        ClassDB::bind_method(D_METHOD("save_game", "path", "extra_json"), &UmmAdventure::save_game);
        ClassDB::bind_method(D_METHOD("load_game", "path"), &UmmAdventure::load_game);
        ClassDB::bind_method(D_METHOD("add_item", "id"), &UmmAdventure::add_item);
        ClassDB::bind_method(D_METHOD("buy_fieldwork", "kind"), &UmmAdventure::buy_fieldwork);
        ClassDB::bind_method(D_METHOD("choose_path", "id"), &UmmAdventure::choose_path);
        ClassDB::bind_method(D_METHOD("join_special", "id"), &UmmAdventure::join_special);
        ClassDB::bind_method(D_METHOD("tip_shown", "id"), &UmmAdventure::tip_shown);
        ClassDB::bind_method(D_METHOD("claim_chest", "gold"), &UmmAdventure::claim_chest);
        ClassDB::bind_method(D_METHOD("world_info"), &UmmAdventure::world_info);
        ClassDB::bind_method(D_METHOD("regalia_holders"), &UmmAdventure::regalia_holders);
        ClassDB::bind_method(D_METHOD("resolve_encounter", "victory", "enemy_survivors", "battle_json"), &UmmAdventure::resolve_encounter, DEFVAL("null"), DEFVAL("null"));
        ClassDB::bind_method(D_METHOD("set_army", "stacks_json"), &UmmAdventure::set_army);
        ClassDB::bind_method(D_METHOD("build", "q", "r", "id"), &UmmAdventure::build);
        ClassDB::bind_method(D_METHOD("use_item", "id"), &UmmAdventure::use_item);
        ClassDB::bind_method(D_METHOD("equip", "id"), &UmmAdventure::equip);
        ClassDB::bind_method(D_METHOD("unequip", "slot"), &UmmAdventure::unequip);
        ClassDB::bind_method(D_METHOD("trade", "give", "get", "amount"), &UmmAdventure::trade);
        ClassDB::bind_method(D_METHOD("trade_quote", "give", "get", "amount"), &UmmAdventure::trade_quote);
        ClassDB::bind_method(D_METHOD("companions_fell", "fallen_json", "lost"), &UmmAdventure::companions_fell);
        ClassDB::bind_method(D_METHOD("recruit", "q", "r", "unit_id", "count"), &UmmAdventure::recruit);
        ClassDB::bind_method(D_METHOD("snapshot"), &UmmAdventure::snapshot);
        ClassDB::bind_method(D_METHOD("preview", "q", "r"), &UmmAdventure::preview);
        ClassDB::bind_method(D_METHOD("travel", "q", "r"), &UmmAdventure::travel);
        ClassDB::bind_method(D_METHOD("end_day"), &UmmAdventure::end_day);
        ClassDB::bind_method(D_METHOD("start_skirmish", "map_path", "data_dir", "encounters_path", "seed", "options_json"), &UmmAdventure::start_skirmish, DEFVAL(""), DEFVAL(0), DEFVAL("{}"));
        ClassDB::bind_method(D_METHOD("ai_step"), &UmmAdventure::ai_step);
        ClassDB::bind_method(D_METHOD("ai_turn"), &UmmAdventure::ai_turn);
        ClassDB::bind_method(D_METHOD("resolve_side_battle", "attacker_won", "attacker_survivors_json", "defender_survivors_json", "fallen_json", "battle_json"), &UmmAdventure::resolve_side_battle, DEFVAL("null"), DEFVAL("null"));
        ClassDB::bind_method(D_METHOD("end_turn"), &UmmAdventure::end_turn);
        // Campaign flow (see adventure_bridge.h for what each returns).
        ClassDB::bind_method(D_METHOD("campaign_load", "path", "data_dir"), &UmmAdventure::campaign_load, DEFVAL(""));
        ClassDB::bind_method(D_METHOD("campaign_current"), &UmmAdventure::campaign_current);
        ClassDB::bind_method(D_METHOD("campaign_start_map", "seed"), &UmmAdventure::campaign_start_map, DEFVAL(0));
        ClassDB::bind_method(D_METHOD("campaign_advance", "next_map"), &UmmAdventure::campaign_advance, DEFVAL(""));
        ClassDB::bind_method(D_METHOD("campaign_save", "path"), &UmmAdventure::campaign_save);
        ClassDB::bind_method(D_METHOD("campaign_load_save", "path"), &UmmAdventure::campaign_load_save);
    }
public:
    String start(const String& map, const String& dir, const String& encounters, int64_t seed, const String& triggers) {
        return guarded([&] { return bridge_.start(map.utf8().get_data(), dir.utf8().get_data(),
                                                  encounters.utf8().get_data(), static_cast<uint32_t>(seed),
                                                  triggers.utf8().get_data()); });
    }
    String accept_offer(const String& id) { return guarded([&] { return bridge_.accept_offer(id.utf8().get_data()); }); }
    String save_game(const String& path, const String& extra) {
        return guarded([&] { return bridge_.save(path.utf8().get_data(), AdventureBridge::Json::parse(extra.utf8().get_data())); });
    }
    String load_game(const String& path) { return guarded([&] { return bridge_.load(path.utf8().get_data()); }); }
    String station(const String& id, bool stay) { return guarded([&] { return bridge_.station(id.utf8().get_data(), stay); }); }
    String hall_offer(int q, int r) { return guarded([&] { return bridge_.hall_offer(q, r); }); }
    String hire_sc(int q, int r, const String& id) { return guarded([&] { return bridge_.hire_sc(q, r, id.utf8().get_data()); }); }
    String revive_sc(int q, int r, const String& id) { return guarded([&] { return bridge_.revive_sc(q, r, id.utf8().get_data()); }); }
    String choose_sc_branch(const String& sc, const String& branch) {
        return guarded([&] { return bridge_.choose_sc_branch(sc.utf8().get_data(), branch.utf8().get_data()); });
    }
    String transfer(int q, int r, const String& id, int count, bool to_garrison) {
        return guarded([&] { return bridge_.transfer(q, r, id.utf8().get_data(), count, to_garrison); });
    }
    String add_item(const String& id) { return guarded([&] { return bridge_.add_item(id.utf8().get_data()); }); }
    String choose_story(const String& id) { return guarded([&] { return bridge_.choose_story(id.utf8().get_data()); }); }
    String buy_fieldwork(const String& kind) { return guarded([&] { return bridge_.buy_fieldwork(kind.utf8().get_data()); }); }
    String choose_path(const String& id) { return guarded([&] { return bridge_.choose_path(id.utf8().get_data()); }); }
    String join_special(const String& id) { return guarded([&] { return bridge_.join_special(id.utf8().get_data()); }); }
    String tip_shown(const String& id) { return guarded([&] { return bridge_.tip_shown(id.utf8().get_data()); }); }
    String claim_chest(bool gold) { return guarded([&] { return bridge_.claim_chest(gold); }); }
    String world_info() { return guarded([&] { return bridge_.world_info(); }); }
    String regalia_holders() { return guarded([&] { return bridge_.regalia_holders(); }); }
    String resolve_encounter(bool victory, const String& survivors, const String& battle) {
        return guarded([&] { return bridge_.resolve_encounter(victory, AdventureBridge::Json::parse(survivors.utf8().get_data()),
                                                              AdventureBridge::Json::parse(battle.utf8().get_data())); });
    }
    String use_item(const String& id) { return guarded([&] { return bridge_.use_item(id.utf8().get_data()); }); }
    String equip(const String& id) { return guarded([&] { return bridge_.equip(id.utf8().get_data()); }); }
    String unequip(const String& slot) { return guarded([&] { return bridge_.unequip(slot.utf8().get_data()); }); }
    String build(int q, int r, const String& id) { return guarded([&] { return bridge_.build(q, r, id.utf8().get_data()); }); }
    String trade(const String& give, const String& get, int amount) {
        return guarded([&] { return bridge_.trade(give.utf8().get_data(), get.utf8().get_data(), amount); });
    }
    String trade_quote(const String& give, const String& get, int amount) {
        return guarded([&] { return bridge_.trade_quote(give.utf8().get_data(), get.utf8().get_data(), amount); });
    }
    String companions_fell(const String& fallen, bool lost) {
        return guarded([&] { return bridge_.companions_fell(AdventureBridge::Json::parse(fallen.utf8().get_data()), lost); });
    }
    String set_army(const String& stacks) {
        return guarded([&] { return bridge_.set_army(AdventureBridge::Json::parse(stacks.utf8().get_data())); });
    }
    String recruit(int q, int r, const String& id, int count) {
        return guarded([&] { return bridge_.recruit(q, r, id.utf8().get_data(), count); });
    }
    String snapshot() { return guarded([&] { return bridge_.snapshot(); }); }
    String preview(int q, int r) { return guarded([&] { return bridge_.preview(q, r); }); }
    String travel(int q, int r) { return guarded([&] { return bridge_.travel(q, r); }); }
    String end_day() { return guarded([&] { return bridge_.end_day(); }); }
    String start_skirmish(const String& map, const String& dir, const String& encounters, int64_t seed, const String& options) {
        return guarded([&] { return bridge_.start_skirmish(map.utf8().get_data(), dir.utf8().get_data(),
                                                           encounters.utf8().get_data(), static_cast<uint32_t>(seed),
                                                           AdventureBridge::Json::parse(options.utf8().get_data())); });
    }
    String ai_step() { return guarded([&] { return bridge_.ai_step(); }); }
    String ai_turn() { return guarded([&] { return bridge_.ai_turn(); }); }
    String resolve_side_battle(bool attacker_won, const String& attackers, const String& defenders, const String& fallen, const String& battle) {
        return guarded([&] { return bridge_.resolve_side_battle(attacker_won, AdventureBridge::Json::parse(attackers.utf8().get_data()),
                                                                AdventureBridge::Json::parse(defenders.utf8().get_data()),
                                                                AdventureBridge::Json::parse(fallen.utf8().get_data()),
                                                                AdventureBridge::Json::parse(battle.utf8().get_data())); });
    }
    String end_turn() { return guarded([&] { return bridge_.end_turn(); }); }
    String campaign_load(const String& path, const String& dir) {
        return guarded([&] { return bridge_.campaign_load(path.utf8().get_data(), dir.utf8().get_data()); });
    }
    String campaign_current() { return guarded([&] { return bridge_.campaign_current(); }); }
    String campaign_start_map(int64_t seed) { return guarded([&] { return bridge_.campaign_start_map(static_cast<uint32_t>(seed)); }); }
    String campaign_advance(const String& next) { return guarded([&] { return bridge_.campaign_advance(next.utf8().get_data()); }); }
    String campaign_save(const String& path) { return guarded([&] { return bridge_.campaign_save(path.utf8().get_data()); }); }
    String campaign_load_save(const String& path) { return guarded([&] { return bridge_.campaign_load_save(path.utf8().get_data()); }); }
};

void initialize_umm(ModuleInitializationLevel level) {
    if (level != MODULE_INITIALIZATION_LEVEL_SCENE) return;
    ClassDB::register_class<UmmCombat>();
    ClassDB::register_class<UmmAdventure>();
}
void uninitialize_umm(ModuleInitializationLevel) {}
}

extern "C" GDExtensionBool GDE_EXPORT umm_combat_init(GDExtensionInterfaceGetProcAddress address,
    GDExtensionClassLibraryPtr library, GDExtensionInitialization* initialization) {
    godot::GDExtensionBinding::InitObject init(address, library, initialization);
    init.register_initializer(godot::initialize_umm);
    init.register_terminator(godot::uninitialize_umm);
    init.set_minimum_library_initialization_level(godot::MODULE_INITIALIZATION_LEVEL_SCENE);
    return init.init();
}
