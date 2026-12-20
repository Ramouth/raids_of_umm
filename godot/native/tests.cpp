#include "combat_session.h"
#include "adventure_bridge.h"
#include <map>
#include <set>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <sys/wait.h>
using Json = CombatSession::Json;
static void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
int main(int argc, char** argv) {
    try {
        check(argc == 2 || argc == 3, "Pass the data directory (and demo_bot)");
        AdventureBridge adventure;
        const std::string data = argv[1];
        const std::string production = data + "/maps/ch1_1_1_varenhold";   // a map of the current campaign
        check(adventure.start(production + ".json", data, production + ".encounters.json", 1,
                              production + ".triggers.json").at("ok"), "Production adventure starts");
        {   // The world and the King's regalia (data/world.json), read-only; the ledger follows the items.
            check(!AdventureBridge().world_info().at("ok") && !AdventureBridge().regalia_holders().at("ok"),
                  "World info needs a started session");
            AdventureBridge world;
            check(!world.start(production + ".json", data, "", 1, data + "/no_such.triggers.json").at("ok")
                  && !world.world_info().at("ok"), "World info refuses after a failed start");
            check(world.start(production + ".json", data, "", 1).at("ok"), "World session starts");
            auto info = world.world_info();
            check(info.at("ok") && info["realms"].size() == 5 && info["regalia"].size() == 4 && !info["history"].empty(),
                  "world_info lists five realms, four pieces and the history");
            check(info["king"]["mark"] == "red_hand" && info["carried"] == 0, "The King's mark; the hero carries no piece");
            bool sword = false;
            for (const auto& p : info["regalia"])
                sword |= p["id"] == "sword" && p["item"] == "red_hand_sword" && p["holder"] == "marches" && p["held_by"] == "marches";
            check(sword, "The sword begins with the Marches");
            auto gained = world.add_item("red_hand_sword");
            check(gained["flags"]["holder.sword"] == "hero", "A gained piece is the hero's in the snapshot flags");
            auto holders = world.regalia_holders();
            check(holders.at("ok") && holders["holders"]["sword"] == "hero" && holders["holders"]["crown"] == "ummnatur"
                  && holders["carried"] == 1, "regalia_holders reads the ledger");
        }
        {   // A town's roster is the map's ("kind") when it names one: the town screen gets that roster's buildings.
            const std::string dir = (std::filesystem::temp_directory_path() / "umm_bridge_rosters").string();
            std::filesystem::create_directories(dir);
            ResourceManager rm;
            check(!rm.load(data), "Data loads for the roster fixture");
            const std::string own = Side::DEFAULT_ROSTER;
            std::string other;                   // a shipped roster that is not the first side's
            for (const UnitType* u : rm.unitsByTier())
                if (!u->faction.empty() && u->faction != own) { other = u->faction; break; }
            check(!other.empty(), "The data has a second roster");
            WorldMap towns;
            towns.clear(4);
            towns.placeObject({{-2, 0}, ObjType::Town, "Home", 1});
            towns.placeObject({{2, 0}, ObjType::Town, "Camp", 1, other});
            check(!towns.saveJson(dir + "/towns.json"), "Roster fixture map written");
            AdventureBridge adv;
            auto snap = adv.start(dir + "/towns.json", data, "", 1);
            check(snap.at("ok"), "Roster fixture starts");
            std::map<std::string, std::string> factionOf;
            for (const auto& def : snap["building_defs"]) factionOf[def["id"]] = def["faction"];
            int seen = 0;
            for (const auto& town : snap["towns"]) {
                const std::string want = town["name"] == "Camp" ? other : own;
                check(town["roster"] == want, "A town's snapshot names its roster");
                for (const auto& [id, why] : town["blockers"].items())
                    check(factionOf[id] == want, "A town offers only its own roster's buildings");
                for (const auto& id : town["buildings"])
                    check(rm.building(id)->faction == want, "A town stands with its own roster's buildings");
                for (const auto& [id, n] : town["pool"].items())
                    check(n == 0 || rm.unit(id)->faction == want, "A town musters its own roster's troops");
                ++seen;
            }
            check(seen == 2, "Both towns are in the snapshot");
            bool ownDefs = false;
            for (const auto& [id, faction] : factionOf) ownDefs |= faction == own;
            check(ownDefs, "building_defs still lists the first side's buildings");
        }
        {   // A skirmish through the bridge only: two sides take turns, one storms the other's town and wins.
            const std::string dir = (std::filesystem::temp_directory_path() / "umm_bridge_versus").string();
            std::filesystem::create_directories(dir);
            ResourceManager rm;
            check(!rm.load(data), "Data loads for the skirmish fixture");
            const std::string own = Side::DEFAULT_ROSTER;
            std::string other;
            for (const UnitType* u : rm.unitsByTier())
                if (!rm.buildingsFor(u->faction).empty() && u->faction != own) { other = u->faction; break; }
            check(!other.empty(), "The data has a second roster with buildings");
            const Json west = Json::array({-4, 0}), east = Json::array({4, 0});
            WorldMap field;
            field.clear(5);
            field.placeObject({{-4, 0}, ObjType::Town, "West Hold", 1});
            field.placeObject({{4, 0}, ObjType::Town, "East Hold", 3});
            check(!field.saveJson(dir + "/story.json"), "A map without sides written");
            field.setSkirmishSides({{{-4, 0}, own}, {{4, 0}, other}});
            check(!field.saveJson(dir + "/versus.json"), "Skirmish fixture map written");

            auto campaign = adventure.snapshot();    // the story session above: one side, no skirmish
            check(campaign["versus"] == false && campaign["side_count"] == 1 && campaign["active_side"] == 0
                  && campaign["winner"] == -1 && campaign["sides"].size() == 1, "A story snapshot has one side and no winner");
            AdventureBridge war;
            check(!war.start_skirmish(dir + "/story.json", data, "", 5).at("ok"), "A map without sides is no skirmish");
            const Json hotseat = {{"control", {"human", "human"}}};   // two humans at one screen
            check(!war.start_skirmish(dir + "/versus.json", data, "", 5, {{"control", {"human", "robot"}}}).at("ok"),
                  "An unknown control is refused");
            auto snap = war.start_skirmish(dir + "/versus.json", data, "", 5, hotseat);
            check(snap["sides"][0]["control"] == "human" && snap["sides"][1]["control"] == "human" && snap["viewer_side"] == 0,
                  "The start's options say who plays each side");
            check(snap.at("ok") && snap["versus"] == true && snap["side_count"] == 2 && snap["active_side"] == 0
                  && snap["winner"] == -1 && snap["day"] == 1, "The skirmish starts with the first side active");
            check(snap["sides"].size() == 2 && snap["sides"][0]["roster"] == own && snap["sides"][1]["roster"] == other
                  && snap["sides"][0]["active"] == true && snap["sides"][1]["active"] == false, "Each side has its roster");
            check(snap["hero"] == west && snap["sides"][0]["hero"] == west && snap["sides"][1]["hero"].is_null(),
                  "The other side's hero is hidden in the fog");
            check(snap["rivals"].empty() && snap["specials"].empty() && snap["quests"].empty() && snap["story"].empty(),
                  "A skirmish has no war-bands, companions or story");
            check(!snap["army"].empty(), "The first side starts with an army");
            const Json westArmy = snap["army"], purse = snap["treasury"];

            auto handed = war.end_turn();
            check(handed.at("ok") && handed["active_side"] == 1 && handed["new_day"] == false && handed["day"] == 1,
                  "end_turn hands over within the day");
            check(handed["hero"] == east && handed["treasury"] == purse && !handed["army"].empty() && handed["army"] != westArmy,
                  "The snapshot is the second side's view: its hero, an equal purse, its own army");
            check(handed["sides"][0]["hero"].is_null() && handed["sides"][1]["hero"] == east, "Its fog hides the first side");
            bool eastTown = false;
            for (const auto& town : handed["towns"])
                if (town["cell"] == east) eastTown = town["roster"] == other && !town["blockers"].empty();
            check(eastTown, "The second side's town offers its roster's buildings");
            check(war.save(dir + "/mid.json", Json::object()).at("ok"), "A skirmish saves in the middle of a day");
            AdventureBridge resumed;
            auto loaded = resumed.load(dir + "/mid.json");
            check(loaded.at("ok") && loaded["versus"] == true && loaded["active_side"] == 1 && loaded["day"] == 1
                  && loaded["hero"] == east && loaded["treasury"] == purse, "The save resumes with the second side");

            auto dawn = war.end_turn();
            check(dawn.at("ok") && dawn["active_side"] == 0 && dawn["new_day"] == true && dawn["day"] == 2,
                  "The day turns after the last side");
            check(dawn["treasury"]["Gold"].get<int>() == purse["Gold"].get<int>() + snap["income"]["Gold"].get<int>(),
                  "A day's income came once");
            Json host = westArmy;
            for (auto& stack : host) stack["count"] = stack["count"].get<int>() * 10;
            war.set_army(host);
            auto march = war.travel(4, 0);
            check(!march["encounter"].is_null() && march["encounter"]["cell"] == east && march["encounter"]["type"] == "hero"
                  && march["encounter"]["attacker_side"] == 0 && march["encounter"]["defender_side"] == 1,
                  "Riding at the enemy hero is a pending battle between the two sides");
            check(march["encounter"]["guards"].size() == handed["army"].size() && march["encounter"]["xp"].get<int>() > 0,
                  "The battle is against the second side's hero and army");
            check(march["sides"][1]["hero"] == east, "The enemy hero is seen at its gates");
            auto refused = war.end_turn();
            check(!refused.at("ok") && refused["active_side"] == 0 && refused["day"] == 2 && !refused["encounter"].is_null(),
                  "No turn ends while the battle is pending");
            auto won = war.resolve_encounter(true, Json::array());
            check(won.at("ok") && won["encounter"].is_null() && won["hero"] == east && won["battle"]["result"] == "victory"
                  && won["battle"]["xp"].get<int>() > 0, "The battle is settled through resolve_encounter");
            check(won["winner"] == 0 && won["sides"][1]["defeated"] == true && won["sides"][1]["hero_beaten"] == true
                  && won["sides"][1]["hero"].is_null() && won["sides"][1]["towns"] == 0 && won["sides"][0]["defeated"] == false
                  && won["sides"][0]["towns"] == 2, "The last side standing is the winner");
            check(won["won"] == false && won["lost"] == false, "The story's won and lost stay out of a skirmish");
            check(!war.end_turn().at("ok"), "No turn after the war is over");
        }
        {   // A skirmish against the computer through the bridge: the fog, the computer's turn, and a defence the human plays.
            const std::string dir = (std::filesystem::temp_directory_path() / "umm_bridge_side_ai").string();
            std::filesystem::create_directories(dir);
            const Json west = Json::array({-4, 0}), east = Json::array({4, 0}), farMine = Json::array({4, -2});
            WorldMap field;
            field.clear(5);
            field.placeObject({{-4, 0}, ObjType::Town, "West Hold", 1, ""});
            field.placeObject({{4, 0}, ObjType::Town, "East Hold", 3, ""});
            field.placeObject({{-4, 2}, ObjType::GoldMine, "Near Mine", 1, ""});
            field.placeObject({{4, -2}, ObjType::GoldMine, "Far Mine", 3, ""});
            field.setSkirmishSides({{{-4, 0}, "cruths"}, {{4, 0}, "symmachy"}});
            check(!field.saveJson(dir + "/versus.json"), "Computer skirmish map written");

            AdventureBridge war;
            auto snap = war.start_skirmish(dir + "/versus.json", data, "", 9);
            check(snap.at("ok") && snap["sides"][0]["control"] == "human" && snap["sides"][1]["control"] == "ai"
                  && snap["active_side"] == 0 && snap["viewer_side"] == 0, "By default the first side is a human's, the second the computer's");
            auto owner_of = [](const Json& view, const Json& at) {
                for (const auto& o : view["owners"]) if (o[0] == at[0] && o[1] == at[1]) return o[2].get<int>();
                return -99;
            };
            auto town_at = [](const Json& view, const Json& at) {
                for (const auto& t : view["towns"]) if (t["cell"] == at) return t;
                return Json(nullptr);
            };
            // The fog: the far side's town and mine are theirs in truth, and unknown to this viewer.
            check(owner_of(snap, west) == 1 && owner_of(snap, Json::array({-4, 2})) == 1, "The viewer's own sites are its own");
            check(owner_of(snap, east) == 0 && owner_of(snap, farMine) == 0, "A site out of sight shows no owner");
            const Json mine = town_at(snap, west), theirs = town_at(snap, east);
            check(!mine["buildings"].empty() && !mine["pool"].empty() && !mine["blockers"].empty() && mine["owner"] == 1
                  && mine["gold"].get<int>() > 0, "The viewer's own town in full");
            check(theirs["buildings"].empty() && theirs["pool"].empty() && theirs["blockers"].empty() && theirs["owner"] == 0
                  && theirs["gold"] == 0 && theirs["roster"] == "" && theirs["name"] == "East Hold", "An enemy town out of sight: its name and nothing else");
            check(snap["sides"][0]["towns"] == 1 && snap["sides"][1]["towns"] == 0 && snap["sides"][1]["hero"].is_null(),
                  "The enemy's towns and hero are counted only where seen");
            for (const auto& c : snap["guarded"]) {
                bool inSight = false;
                for (const auto& v : snap["visible"]) inSight |= v == c;
                check(inSight, "Only what is in sight is listed as guarded");
            }
            const Json purse = snap["treasury"];

            // The human's turn ends; the computer's begins, and the snapshot stays the human's.
            Json weak = snap["army"];
            weak = Json::array({weak[0]});
            weak[0]["count"] = 1;
            war.set_army(weak);
            auto handed = war.end_turn();
            check(handed.at("ok") && handed["active_side"] == 1 && handed["viewer_side"] == 0 && handed["hero"] == west
                  && handed["treasury"] == purse && handed["army"] == war.snapshot()["army"] && handed["sides"][1]["active"] == true,
                  "While the computer moves the snapshot is still the human's view");
            check(owner_of(handed, east) == 0 && town_at(handed, east)["buildings"].empty(), "And still fogged");
            check(!war.travel(-3, 0).at("ok") && !war.end_turn().at("ok") && !war.recruit(-4, 0, "woad_runner", 1).at("ok")
                  && !war.build(-4, 0, "town_hall").at("ok") && war.snapshot()["hero"] == west && war.snapshot()["treasury"] == purse,
                  "The human cannot act in the computer's turn");

            // The computer plays: step by step, then turn by turn, until it attacks the human's weak hero.
            auto step = war.ai_step();
            check(step.at("ok") && step["ai"]["side"] == 1 && step["ai"]["status"] == "acted" && step["viewer_side"] == 0
                  && step["hero"] == west, "ai_step does one thing and reports it");
            Json reply;
            int days = 0;
            for (int n = 0; n < 60; ++n) {
                reply = war.ai_turn();
                check(reply.at("ok") && reply["viewer_side"] == 0 && reply["hero"] == west, "Every reply of the computer's turn is the human's view");
                for (const auto& c : reply["ai"]["path"]) {
                    bool inSight = false;
                    for (const auto& v : reply["visible"]) inSight |= v == c;
                    check(inSight, "The march is reported only where the human could see it");
                }
                const std::string status = reply["ai"]["status"];
                if (status == "battle" || status == "over") break;
                check(status == "ended" && reply["active_side"] == 0, "A finished computer turn hands the day back to the human");
                check(war.ai_turn()["ai"]["status"] == "human", "The computer does nothing in the human's turn");
                check(war.end_turn().at("ok"), "The human passes");
                ++days;
            }
            check(reply["ai"]["status"] == "battle" && reply["ai"]["defender_side"] == 0 && days < 30, "The computer attacks the weak human hero");
            const Json fight = reply["encounter"];
            check(!fight.is_null() && fight["defending"] == true && fight["attacker_side"] == 1 && fight["defender_side"] == 0
                  && fight["type"] == "hero" && fight["cell"] == west && reply["active_side"] == 1, "The human is told it defends");
            check(fight["attacker"]["side"] == 1 && !fight["attacker"]["army"].empty() && fight["attacker"]["hero"] == true
                  && fight["attacker"]["bonus"].contains("attack") && fight["attacker"]["companions"].is_array(), "The attacker's army is given in full");
            Json expected = Json::object();               // the hero's lone soldier and the town's unhired troops, by id
            expected[weak[0]["id"].get<std::string>()] = 1;
            for (const auto& town : reply["towns"])
                if (town["cell"] == west)
                    for (const auto& [id, n] : town["pool"].items())
                        if (n.get<int>() > 0) expected[id] = expected.value(id, 0) + n.get<int>();
            bool asExpected = fight["defender"]["army"].size() == expected.size();
            for (const auto& st : fight["defender"]["army"]) asExpected &= expected.value(st["id"].get<std::string>(), -1) == st["count"];
            check(fight["defender"]["side"] == 0 && asExpected && fight["defender"]["held_back"].empty()
                  && fight["guards"].size() == expected.size(), "The defender's army is the human's own, with its town's recruits");
            check(reply["army"] == war.snapshot()["army"] && reply["army"][0]["count"] == 1, "The snapshot's army is still the human's");
            check(reply["sides"][1]["hero"].is_array(), "The attacker stands in sight");
            check(!war.resolve_encounter(false).at("ok") && !war.snapshot()["encounter"].is_null(), "resolve_encounter is not the defender's call");
            check(war.ai_turn()["ai"]["status"] == "battle", "The computer waits for the battle");

            check(war.save(dir + "/defence.json", Json::object()).at("ok"), "The game saves while the defence waits");
            AdventureBridge resumed;
            auto loaded = resumed.load(dir + "/defence.json");
            check(loaded.at("ok") && loaded["encounter"] == fight && loaded["active_side"] == 1 && loaded["viewer_side"] == 0
                  && loaded["sides"][1]["control"] == "ai" && loaded["hero"] == west, "The save resumes in the same pending defence");

            // The human holds (the test says so): the attacker's hero is gone, the defender's commander learns, the turn goes on.
            const int xp = reply["hero_progress"]["xp"];
            check(!war.resolve_side_battle(false, Json::array(), Json("nonsense")).at("ok"), "Survivors must be lists");
            auto held = war.resolve_side_battle(false, Json::array(), fight["defender"]["army"],
                                                {{"attacker", Json::array()}, {"defender", Json::array()}}, Json::object());
            check(held.at("ok") && held["encounter"].is_null() && held["battle"]["result"] == "victory"
                  && held["defender_xp"].get<int>() > 0 && held["battle"]["xp"] == held["defender_xp"] && held["attacker_xp"] == 0
                  && held["hero_progress"]["xp"].get<int>() == xp + held["defender_xp"].get<int>(), "A defence won pays the defender experience");
            check(held["sides"][1]["hero_beaten"] == true && held["army"][0]["count"] == 1 && held["viewer_side"] == 0
                  && held["active_side"] == 1, "The attacker's hero is beaten and its turn is not over yet");
            check(!war.resolve_side_battle(false, Json::array(), Json::array()).at("ok"), "No second result for the same battle");
            auto after = war.ai_turn();
            check(after["ai"]["status"] == "ended" && after["active_side"] == 0 && after["viewer_side"] == 0, "The computer's turn resumes and ends");

            // In the loaded game the human loses: its hero falls and the computer takes the town it stood in.
            auto lost = resumed.resolve_side_battle(true, fight["attacker"]["army"], Json::array());
            check(lost.at("ok") && lost["battle"]["result"] == "defeat" && lost["battle"]["xp"] == 0 && lost["attacker_xp"].get<int>() > 0
                  && lost["sides"][0]["hero_beaten"] == true && lost["viewer_side"] == 0, "A defence lost is the human's defeat");
            check(owner_of(lost, west) != 1, "The town it stood in is no longer its own");
        }
        {   // A town's unhired troops defend it: the battle screen gets them as the defender's army, the map as guards.
            const std::string dir = (std::filesystem::temp_directory_path() / "umm_bridge_pool").string();
            std::filesystem::create_directories(dir);
            const Json east = Json::array({4, 0});
            WorldMap field;
            field.clear(5);
            field.placeObject({{-4, 0}, ObjType::Town, "West Hold", 1, ""});
            field.placeObject({{4, 0}, ObjType::Town, "East Hold", 3, ""});
            field.setSkirmishSides({{{1, 0}, "cruths"}, {{-4, 4}, "symmachy"}});   // the second hero far from its town
            check(!field.saveJson(dir + "/versus.json"), "Recruit-defence map written");
            AdventureBridge war;
            auto snap = war.start_skirmish(dir + "/versus.json", data, "", 5, {{"control", {"human", "human"}}});
            check(snap.at("ok"), "The recruit-defence skirmish starts");
            auto handed = war.end_turn();                 // the second side's own view of its town
            Json offered = Json::array();
            for (const auto& town : handed["towns"])
                if (town["cell"] == east)
                    for (const auto& [id, n] : town["pool"].items())
                        if (n.get<int>() > 0) offered.push_back({{"id", id}, {"count", n}});
            check(!offered.empty(), "Its town has recruits on offer");
            auto same = [&](const Json& army) {           // the same stacks, by id and count
                if (army.size() != offered.size()) return false;
                for (const auto& st : offered) {
                    bool found = false;
                    for (const auto& a : army) found |= a["id"] == st["id"] && a["count"] == st["count"];
                    if (!found) return false;
                }
                return true;
            };
            auto dawn = war.end_turn();
            bool guarded = false, listed = false;
            for (const auto& c : dawn["guarded"]) guarded |= c == east;
            for (const auto& d : dawn["defenders"]) if (d["cell"] == east) listed = same(d["army"]);
            check(guarded && listed, "An enemy town in sight lists its recruits as its defenders");
            Json host = dawn["army"];
            for (auto& stack : host) stack["count"] = stack["count"].get<int>() * 10;
            war.set_army(host);
            auto march = war.travel(4, 0);
            const Json fight = march["encounter"];
            check(!fight.is_null() && fight["cell"] == east && march["hero"] != east && fight["type"] == "garrison"
                  && fight["defender_side"] == 1, "Riding at a town with recruits is a battle, not a walk-in");
            check(fight["defender"]["side"] == 1 && fight["defender"]["hero"] == false && same(fight["defender"]["army"])
                  && fight["defender"]["companions"].empty() && fight["defender"]["held_back"].empty() && same(fight["guards"]),
                  "The defender's army is the town's recruits");
            auto won = war.resolve_encounter(true, Json::array());
            bool empty = false;
            for (const auto& town : won["towns"])
                if (town["cell"] == east) {
                    empty = true;
                    for (const auto& [id, n] : town["pool"].items()) empty &= n.get<int>() == 0;
                }
            check(won.at("ok") && won["hero"] == east && empty, "The recruits fell with the town: none on offer for its captor");
        }
        {   // Campaign flow: load, start a map, decide, end it, advance, carry, save the campaign.
            const std::string dir = (std::filesystem::temp_directory_path() / "umm_bridge_campaign").string();
            std::filesystem::create_directories(dir);
            WorldMap fixture;
            fixture.clear(4);
            fixture.placeObject({{-2, 0}, ObjType::Town, "Home", 1});
            check(!fixture.saveJson(dir + "/a.json"), "Campaign fixture map written");
            std::ofstream(dir + "/a.triggers.json") << R"({"triggers": [
                {"id": "oath", "when": {"event": "start"}, "do": [{"choice": {"id": "oath", "title": "Oath", "options": [
                    {"id": "spare", "label": "Spare", "then": [{"flag": {"mercy": true}}, {"lore": ["The Oath", "Kept."]}, {"ending": {"id": "e", "next": "2.0"}}]},
                    {"id": "burn", "label": "Burn", "requires_flag": "torch", "then": []},
                    {"id": "secret", "label": "Secret", "if": {"flag": "never"}, "then": []},
                    {"id": "pay", "label": "Pay", "requires": {"resource": "Gold", ">=": 999999}, "then": []}]}}]}]})";
            std::ofstream(dir + "/b.triggers.json") << R"({"triggers": [
                {"id": "remember", "when": {"event": "start", "flag": {"choice.oath": "spare"}},
                 "do": [{"say": [["Ushari", "You spared them."]]}]}]})";
            std::ofstream(dir + "/campaign.json") << Json{{"chapters", {
                {{"id", "one"}, {"title", "One"}, {"maps", {
                    {{"id", "1.0"}, {"title", "A"}, {"map", dir + "/a.json"}, {"triggers", dir + "/a.triggers.json"}, {"max_level", 2}},
                    {{"id", "1.1"}, {"title", "skipped"}, {"map", dir + "/a.json"}}}}},
                {{"id", "two"}, {"title", "Two"}, {"maps", {
                    {{"id", "2.0"}, {"title", "B"}, {"map", dir + "/a.json"}, {"triggers", dir + "/b.triggers.json"}}}}}}}}.dump();
            AdventureBridge camp;
            check(!camp.campaign_start_map(1).at("ok"), "No campaign map before a campaign is loaded");
            auto loaded = camp.campaign_load(dir + "/campaign.json", data);
            check(loaded.at("ok") && loaded["campaign"]["map"]["id"] == "1.0", "Campaign loads at its first map");
            check(loaded["chapters"].size() == 2, "Campaign lists its chapters");
            auto map = camp.campaign_start_map(1);
            check(map.at("ok") && map["level_cap"] == 2 && map["hero_progress"]["cap"] == 2, "Map starts with its level cap");
            check(map["map_start_army"] == false && map["treasury"]["Gold"] == 2000 && map["treasury"]["Wood"] == 5,
                  "A map without start_army / start_resources: the client's army, the default purse");
            check(map["story_choice"]["options"][1]["locked"] == true, "requires_flag option is shown locked");
            check(map["story_choice"]["options"].size() == 3 && map["story_choice"]["options"][2]["id"] == "pay"
                  && map["story_choice"]["options"][2]["locked"] == true && map["story_choice"]["options"][0]["locked"] == false,
                  "An option whose if fails is left out; one whose requires fails is shown locked");
            check(!camp.choose_story("secret").at("ok") && !camp.choose_story("pay").at("ok"), "Hidden and locked options refused");
            check(!camp.campaign_advance().at("ok"), "Cannot advance before the map ends");
            check(!camp.choose_story("burn").at("ok"), "Locked option refused");
            auto chosen = camp.choose_story("spare");
            check(chosen["flags"]["choice.oath"] == "spare" && chosen["flags"]["mercy"] == true, "Choice and flag action recorded");
            check(chosen["won"] == true && chosen["next_map"] == "2.0", "Ending names the next map");
            auto step = camp.campaign_advance();
            check(step.at("ok") && step["new_chapter"] == true && step["campaign"]["map"]["id"] == "2.0",
                  "Advance follows the ending's next map into the next chapter");
            check(step["campaign"]["state"]["history"].size() == 1, "Finished map's stats are recorded");
            check(camp.campaign_save(dir + "/campaign.save.json").at("ok"), "Campaign saves");
            AdventureBridge resumed;
            auto back = resumed.campaign_load_save(dir + "/campaign.save.json");
            check(back.at("ok") && back["campaign"]["map"]["id"] == "2.0", "Campaign save reloads its position");
            auto second = resumed.campaign_start_map(1);
            bool remembered = false;
            for (const auto& line : second["lines"]) remembered |= line["text"] == "You spared them.";
            check(second.at("ok") && remembered, "Flag from map 1.0 gates a trigger on map 2.0");
            check(second["level_cap"] == 10, "No max_level: the global cap");
            check(second["flags"]["choice.oath"] == "spare", "Flags carried into the next map");
            check(second["lore"].size() == 1 && second["lore"][0]["title"] == "The Oath",
                  "Lore read on map 1.0 is in map 2.0's snapshot (through the campaign save)");
            auto last = resumed.campaign_current();
            check(last["campaign"]["chapter"]["id"] == "two", "Current chapter reported");
        }
        {   // A campaign's first map: its start cell, start_army and Aldren reach the snapshot;
            // a choice at engage can withdraw the pack.
            const std::string dir = (std::filesystem::temp_directory_path() / "umm_bridge_chapter").string();
            std::filesystem::create_directories(dir);
            WorldMap field;
            field.clear(4);
            field.placeObject({{-3, 0}, ObjType::Town, "Home", 1});
            field.placeObject({{2, 0}, ObjType::Guard, "Ford Wolves", 0});
            field.setStart(HexCoord{0, 0});
            check(!field.saveJson(dir + "/field.json"), "Chapter fixture map written");
            std::ofstream(dir + "/field.triggers.json") << R"({"start_companions": ["aldren"],
                "start_army": [{"id": "woad_runner", "count": 10}, {"id": "cruth_slinger", "count": 4}],
                "start_resources": {"Gold": 300, "Wood": 2},
                "triggers": [{"id": "meet", "when": {"event": "engage", "name": "Ford Wolves"},
                  "do": [{"choice": {"id": "pack", "options": [{"id": "spare", "then": [{"withdraw": "Ford Wolves"}]}]}}]}]})";
            std::ofstream(dir + "/campaign.json") << Json{{"chapters", {{{"id", "one"}, {"title", "One"}, {"maps", {
                {{"id", "1.0"}, {"title", "A"}, {"map", dir + "/field.json"}, {"triggers", dir + "/field.triggers.json"}}}}}}}}.dump();
            AdventureBridge camp;
            check(camp.campaign_load(dir + "/campaign.json", data).at("ok"), "Chapter fixture campaign loads");
            auto map = camp.campaign_start_map(1);
            check(map.at("ok") && map["hero"] == Json::array({0, 0}), "Hero starts on the map's start cell, not the town");
            check(map["army"].size() == 2 && map["army"][0]["id"] == "woad_runner" && map["army"][0]["count"] == 10,
                  "A fresh campaign start fields the map's start_army");
            check(map["map_start_army"] == true, "The client is told the map names its own army");
            check(map["treasury"]["Gold"] == 300 && map["treasury"]["Wood"] == 2 && map["treasury"]["Stone"] == 0,
                  "A fresh campaign start holds exactly the map's start_resources");
            check(map["specials"].size() == 1 && map["specials"][0]["id"] == "aldren"
                  && map["battle_companions"].size() == 1, "Aldren rides and fights as a companion");
            auto met = camp.travel(2, 0);
            check(met["encounter"].is_object() && met["story_choice"]["id"] == "pack", "Engage raises the choice with the fight pending");
            auto spared = camp.choose_story("spare");
            check(spared.at("ok") && spared["encounter"].is_null(), "Withdraw calls the pending fight off");
        }
        {   // A scene action mid-map: the reply that clears the pack carries its frames once; the map goes on.
            const std::string dir = (std::filesystem::temp_directory_path() / "umm_bridge_scene").string();
            std::filesystem::create_directories(dir);
            WorldMap field;
            field.clear(4);
            field.placeObject({{-3, 0}, ObjType::Town, "Home", 1});
            field.placeObject({{2, 0}, ObjType::Guard, "Rabid Dogs", 0});
            field.setStart(HexCoord{0, 0});
            check(!field.saveJson(dir + "/field.json"), "Scene fixture map written");
            std::ofstream(dir + "/field.triggers.json") << R"({"start_companions": [],
                "start_army": [{"id": "woad_runner", "count": 10}],
                "triggers": [{"id": "tag", "when": {"event": "cleared", "names": ["Rabid Dogs"]},
                  "do": [{"scene": {"frames": [{"scene": "dog_tag", "text": "A tag in a northern script."}]}}]}]})";
            AdventureBridge adv;
            auto first = adv.start(dir + "/field.json", data, "", 1, dir + "/field.triggers.json");
            check(first.at("ok"), "Scene fixture starts");
            check(first["map_start_army"] == true && first["treasury"]["Gold"] == 2000,
                  "start_army without start_resources: the default purse");
            auto met = adv.travel(2, 0);
            check(met["scenes"].is_array() && met["scenes"].empty(), "No scene before the pack is beaten");
            auto won = adv.resolve_encounter(true);
            check(won["scenes"].size() == 1 && won["scenes"][0]["frames"][0]["scene"] == "dog_tag"
                  && won["scenes"][0]["frames"][0]["text"] == "A tag in a northern script.", "The scene's frames reach the client");
            check(won["won"] == false && won["lost"] == false, "A scene does not end the map");
            auto next = adv.end_day();
            check(next["scenes"].empty(), "The scene is delivered once");
        }
        {   // Result screens: the combat's battle record and the encounter's spoils reach the
            // client; keepsakes are listed and never worn; a requires_item option appears only
            // while the item is carried, and handing it over ends the encounter without a fight.
            namespace fs = std::filesystem;
            const fs::path dir = fs::temp_directory_path() / "umm_bridge_spoils";
            fs::create_directories(dir / "data");
            for (const auto& entry : fs::directory_iterator(data))
                if (entry.is_regular_file())
                    fs::copy_file(entry.path(), dir / "data" / entry.path().filename(), fs::copy_options::overwrite_existing);
            Json items = Json::parse(std::ifstream(data + "/items.json"));
            items["items"].push_back({{"id", "test_dog_tag"}, {"name", "Dog Tag"}, {"kind", "keepsake"},
                                      {"text", "Bran. A good boy."}});
            std::ofstream(dir / "data" / "items.json") << items.dump();
            const std::string fixtureData = (dir / "data").string();
            WorldMap field;
            field.clear(4);
            field.placeObject({{-3, 0}, ObjType::Town, "Home", 1});
            field.placeObject({{2, 0}, ObjType::Guard, "Hill Dogs", 0});
            field.placeObject({{0, 3}, ObjType::Guard, "Northern Warrior", 0});
            field.setStart(HexCoord{0, 0});
            check(!field.saveJson((dir / "field.json").string()), "Spoils fixture map written");
            std::ofstream(dir / "field.encounters.json") << R"({"objects": {
                "Hill Dogs": {"guards": [{"id": "grey_wolf", "count": 2}], "reward": {"Gold": 150, "items": ["test_dog_tag"]}},
                "Northern Warrior": {"guards": [{"id": "grey_wolf", "count": 6}], "reward": {"Gold": 400}}}})";
            std::ofstream(dir / "field.triggers.json") << R"({"start_companions": [],
                "start_army": [{"id": "woad_runner", "count": 12}],
                "triggers": [{"id": "warrior", "when": {"event": "engage", "name": "Northern Warrior"},
                  "do": [{"choice": {"id": "warrior", "presentation": "conversation", "options": [
                    {"id": "fight", "label": "Fight", "then": []},
                    {"id": "give_tag", "label": "Hand him the dog tag", "requires_item": "test_dog_tag",
                     "then": [{"take_item": "test_dog_tag"}, {"withdraw": "Northern Warrior"}]}]}}]}]})";
            auto begin = [&](AdventureBridge& adv) {
                return adv.start((dir / "field.json").string(), fixtureData, (dir / "field.encounters.json").string(), 1,
                                 (dir / "field.triggers.json").string());
            };
            // Plays the pending fight with the AI on both sides ("retreat": the player runs at once).
            auto fight = [&](const Json& snap, bool retreat) {
                CombatSession combat;
                auto reply = combat.start(fixtureData, snap["army"], {{"guards", snap["encounter"]["guards"]}, {"seed", 5}});
                check(reply.at("ok"), "Spoils fixture battle starts");
                int hp[2] = {0, 0};
                for (const auto& u : reply["state"]["units"]) hp[u["player"].get<bool>() ? 0 : 1] += u["hp"].get<int>();
                for (int turn = 0; turn < 300 && reply["state"]["result"] == "ongoing"; ++turn) {
                    combat.acknowledge(reply["ticket"]);
                    reply = combat.command(retreat ? "retreat" : "ai");
                    check(reply.at("ok"), "Spoils fixture battle command accepted");
                }
                const Json state = reply["state"];
                int left[2] = {0, 0};
                for (const auto& u : state["units"]) left[u["player"].get<bool>() ? 0 : 1] += u["hp"].get<int>();
                const Json& b = state["battle"];
                check(b["total_damage"]["player"] == hp[1] - left[1] && b["total_damage"]["enemy"] == hp[0] - left[0],
                      "Battle totals match the hit points each side lost");
                int biggest = 0;
                for (const auto& row : b["per_stack"]) biggest = std::max(biggest, row["biggest_hit"].get<int>());
                check(b["max_hit"]["amount"] == biggest, "The max hit is the biggest blow any stack landed");
                return state;
            };

            AdventureBridge adv;
            check(begin(adv).at("ok"), "Spoils fixture starts");
            auto met = adv.travel(2, 0);
            check(met["encounter"].is_object() && met["encounter"]["items"] == Json::array({"test_dog_tag"}),
                  "The pending encounter lists its reward items");
            const int xp = met["encounter"]["xp"];
            const Json state = fight(met, false);
            check(state["result"] == "victory" && state["battle"]["max_hit"]["side"] == "player"
                  && state["battle"]["max_hit"]["unit"] == "woad_runner", "The expedition wins and lands the biggest blow");
            auto won = adv.resolve_encounter(true, state["enemy_survivors"], state["battle"]);
            check(won["battle"]["result"] == "victory" && won["battle"]["xp"] == xp
                  && won["battle"]["total_damage"] == state["battle"]["total_damage"]
                  && won["battle"]["losses"]["enemy"][0]["id"] == "grey_wolf" && won["battle"]["losses"]["enemy"][0]["count"] == 2,
                  "The reply carries the battle record, its XP and the losses");
            check(won["spoils"]["resources"] == Json{{"Gold", 150}} && won["spoils"]["items"].size() == 1
                  && won["spoils"]["items"][0] == Json{{"id", "test_dog_tag"}, {"name", "Dog Tag"}, {"kind", "keepsake"},
                                                       {"text", "Bran. A good boy."}}, "Spoils list the gold and the keepsake");
            check(won["keepsakes"] == Json::array({Json{{"id", "test_dog_tag"}, {"name", "Dog Tag"}, {"text", "Bran. A good boy."}}})
                  && won["backpack"].empty() && !adv.equip("test_dog_tag").at("ok"), "A keepsake is listed, never worn");
            auto warrior = adv.travel(1, 2);
            check(warrior["story_choice"]["options"].size() == 2, "Carrying the tag offers it");
            auto spared = adv.choose_story("give_tag");
            check(spared.at("ok") && spared["encounter"].is_null() && spared["keepsakes"].empty()
                  && spared["hero_progress"]["xp"] == won["hero_progress"]["xp"], "Handing it over: no fight, no XP, the tag is gone");

            AdventureBridge ran;
            check(begin(ran).at("ok"), "Spoils fixture restarts");
            auto toWarrior = ran.travel(1, 2);
            check(toWarrior["story_choice"]["options"].size() == 1, "Without the tag the option is not offered");
            check(!ran.choose_story("give_tag").at("ok"), "The hidden option is refused");
            auto fought = ran.choose_story("fight");
            check(fought["encounter"].is_object(), "Fight keeps the battle pending");
            const Json fled = fight(fought, true);
            check(fled["result"] == "retreat", "The expedition retreats");
            auto back = ran.resolve_encounter(false, fled["enemy_survivors"], fled["battle"]);
            check(back["battle"]["result"] == "retreat" && back["battle"]["xp"] == 0
                  && back["battle"]["losses"] == fled["battle"]["losses"]
                  && back["spoils"]["resources"].empty() && back["spoils"]["items"].empty(),
                  "A retreat carries its losses and no spoils");
            // A real defeat: the hero walks back to the warrior (a fight pending, its choice
            // answered), loses with no record passed; nothing is paid and the camp stands.
            auto again = ran.travel(0, 3);
            if (again["story_choice"].is_object() && !again["story_choice"].empty()) again = ran.choose_story("fight");
            check(again["encounter"].is_object() && again["encounter"]["name"] == "Northern Warrior"
                  && again["encounter_awaits_choice"] == false, "The warrior's fight is pending again");
            const Json goldBefore = again["treasury"]["Gold"];
            auto defeat = ran.resolve_encounter(false);   // no record passed: a bare defeat
            check(defeat.at("ok") && defeat["battle"]["result"] == "defeat" && defeat["battle"]["xp"] == 0
                  && defeat["spoils"]["resources"].empty() && defeat["spoils"]["items"].empty()
                  && defeat["treasury"]["Gold"] == goldBefore, "A defeat pays nothing");
            check(defeat["encounter"].is_null() && defeat["guarded"].size() == again["guarded"].size(),
                  "After a defeat the camp still stands");

            // The engage choice holds its fight: the bridge refuses to resolve it until answered.
            AdventureBridge held;
            check(begin(held).at("ok"), "Spoils fixture restarts for the held fight");
            auto asked = held.travel(1, 2);
            check(asked["encounter"].is_object() && asked["encounter_awaits_choice"] == true,
                  "The snapshot says the pending fight awaits the story choice");
            auto early = held.resolve_encounter(true);
            check(!early.at("ok") && early["encounter"].is_object() && early["guarded"].size() == asked["guarded"].size(),
                  "resolve_encounter refuses while the engage choice is open");
            auto answered = held.choose_story("fight");
            check(answered["encounter_awaits_choice"] == false, "Answered: the fight may be fought");
        }
        {   // take_item on a commander item: the snapshot's items, backpack and paper doll all lose it.
            const std::string dir = (std::filesystem::temp_directory_path() / "umm_bridge_take").string();
            std::filesystem::create_directories(dir);
            WorldMap field;
            field.clear(4);
            field.placeObject({{-3, 0}, ObjType::Town, "Home", 1});
            field.placeObject({{2, 0}, ObjType::QuestGiver, "Smith", 0});
            field.setStart(HexCoord{0, 0});
            check(!field.saveJson(dir + "/field.json"), "Take fixture map written");
            std::ofstream(dir + "/field.triggers.json") << R"({"start_companions": [],
                "start_army": [{"id": "woad_runner", "count": 10}],
                "triggers": [{"id": "smith", "when": {"event": "visit", "name": "Smith"},
                  "do": [{"take_item": "red_hand_sword"}, {"take_item": "hermits_seed"}]}]})";
            AdventureBridge adv;
            check(adv.start(dir + "/field.json", data, "", 1, dir + "/field.triggers.json").at("ok"), "Take fixture starts");
            adv.add_item("red_hand_sword");
            auto gained = adv.add_item("hermits_seed");
            bool listed = false;
            for (const auto& e : gained["story"]) listed |= e["kind"] == "item" && e["id"] == "hermits_seed";
            check(listed, "An item gained is a story event");
            auto worn = adv.equip("red_hand_sword");
            check(worn.at("ok"), "The sword is worn");
            auto taken = adv.travel(2, 0);
            bool slotEmpty = true;
            for (const auto& [slot, id] : taken["equipped"].items()) slotEmpty &= id != "red_hand_sword";
            bool inItems = false;
            for (const auto& id : taken["items"]) inItems |= id == "red_hand_sword" || id == "hermits_seed";
            bool inPack = false;
            for (const auto& id : taken["backpack"]) inPack |= id == "red_hand_sword" || id == "hermits_seed";
            int lost = 0;
            for (const auto& e : taken["story"]) lost += e["kind"] == "item_lost";
            check(slotEmpty && !inItems && !inPack && lost == 2, "Handed over: gone from items, backpack and the paper doll");
            check(!adv.equip("red_hand_sword").at("ok"), "A handed-over item cannot be worn again");
        }
        {   // One ordered story queue: a trigger that says, then shows a scene, then says again
            // reaches the client in that order; lines and scenes stay for older callers; a
            // pending queue survives a save.
            const std::string dir = (std::filesystem::temp_directory_path() / "umm_bridge_story").string();
            std::filesystem::create_directories(dir);
            WorldMap field;
            field.clear(4);
            field.placeObject({{-3, 0}, ObjType::Town, "Home", 1});
            field.placeObject({{2, 0}, ObjType::QuestGiver, "Cairn", 0});
            field.setStart(HexCoord{0, 0});
            check(!field.saveJson(dir + "/field.json"), "Story fixture map written");
            std::ofstream(dir + "/field.triggers.json") << R"({"start_companions": [],
                "start_army": [{"id": "woad_runner", "count": 10}],
                "triggers": [{"id": "cairn", "when": {"event": "visit", "name": "Cairn"}, "do": [
                  {"say": [["Drest", "Read it."]]},
                  {"scene": {"frames": [{"scene": "cairn", "text": "Names cut in the stone."}]}},
                  {"say": [["Drest", "Your grandfather's."]]},
                  {"lore": ["The cairn", "Names of the fallen."]}]}]})";
            AdventureBridge adv;
            check(adv.start(dir + "/field.json", data, "", 1, dir + "/field.triggers.json").at("ok"), "Story fixture starts");
            auto at = adv.travel(2, 0);
            std::vector<std::string> kinds;
            for (const auto& e : at["story"]) kinds.push_back(e["kind"]);
            check(kinds == std::vector<std::string>{"line", "scene", "line", "lore"}, "Story events arrive in action order");
            check(at["story"][0]["text"] == "Read it." && at["story"][1]["frames"][0]["text"] == "Names cut in the stone."
                  && at["story"][2]["speaker"] == "Drest", "Each story event carries its own words");
            check(at["lines"].size() == 2 && at["scenes"].size() == 1, "lines and scenes are the same events, filtered");
            check(adv.end_day()["story"].empty(), "The queue is delivered once");

            AdventureSession raw;                 // a save taken before the client drained it keeps it
            check(!raw.start(dir + "/field.json", data, "", 1, dir + "/field.triggers.json"), "Raw story session starts");
            raw.travel({2, 0});
            const std::string save = dir + "/pending.json";
            std::ofstream(save) << raw.saveState().dump();
            AdventureBridge resumed;
            auto back = resumed.load(save);
            check(back.at("ok") && back["story"].size() == 4 && back["story"][1]["kind"] == "scene",
                  "A pending story queue survives save and load, in order");
        }
        {   // Party limits through the bridge: two ride, a third raises "Who stays behind?".
            const std::string dir = (std::filesystem::temp_directory_path() / "umm_bridge_party").string();
            std::filesystem::create_directories(dir);
            WorldMap field;
            field.clear(4);
            field.placeObject({{-3, 0}, ObjType::Town, "Home", 1});
            field.setStart(HexCoord{0, 0});
            check(!field.saveJson(dir + "/field.json"), "Party fixture map written");
            std::ofstream(dir + "/field.triggers.json") << R"({"start_companions": ["drest", "aldren"],
                "essential_companions": ["drest"], "start_army": [{"id": "woad_runner", "count": 10}], "triggers": []})";
            AdventureBridge adv;
            auto first = adv.start(dir + "/field.json", data, "", 1, dir + "/field.triggers.json");
            check(first.at("ok") && first["max_riding"] == 2 && first["max_stacks"] == 5, "The snapshot names the limits");
            auto joined = adv.join_special("kharim");
            const Json& choice = joined["story_choice"];
            check(choice["id"] == "stay_behind" && choice["kind"] == "party" && choice["options"].size() == 2
                  && choice["options"][0]["id"] == "aldren" && choice["options"][1]["id"] == "kharim",
                  "A third companion raises Who stays behind? without the essential one");
            check(joined["battle_companions"].size() == 2, "Battles field two companions");
            auto stayed = adv.choose_story("aldren");
            bool told = false;
            for (const auto& e : stayed["story"])
                told |= e["kind"] == "party" && e["id"] == "aldren" && e["where"] == "Home";
            check(stayed.at("ok") && told && stayed["story_choice"].empty(), "The one who stays behind is a party story event");
            CombatSession combat;
            Json three = Json::array({{{"id", "woad_runner"}, {"count", 5}},
                                      {{"id", "drest"}, {"level", 1}, {"companion", true}},
                                      {{"id", "aldren"}, {"level", 1}, {"companion", true}},
                                      {{"id", "kharim"}, {"level", 1}, {"companion", true}}});
            check(!combat.start(data, three, {{"guards", {{{"id", "grey_wolf"}, {"count", 2}}}}}).at("ok"),
                  "A battle refuses a third companion");
        }
        {   // Combat tips are decided in C++: the snapshot carries the due tip once; a battle
            // without the speaker (wounded, absent) says nothing; resolve_encounter remembers
            // the shown ids for the campaign (tip_context.shown).
            Json army = Json::array({{{"id", "woad_runner"}, {"count", 30}}, {{"id", "drest"}, {"level", 1}, {"companion", true}}});
            Json guards = Json::array({{{"id", "grey_wolf"}, {"count", 2}}});
            auto play = [&](const Json& side, const Json& tips) {
                CombatSession combat;
                auto reply = combat.start(data, side, {{"guards", guards}, {"seed", 4}, {"tips", tips}});
                check(reply.at("ok"), "Tip battle starts");
                std::vector<std::string> seen;
                for (int turn = 0; turn < 300; ++turn) {
                    if (reply["state"]["tip"].is_object()) seen.push_back(reply["state"]["tip"]["id"]);
                    if (reply["state"]["result"] != "ongoing") break;
                    combat.acknowledge(reply["ticket"]);
                    reply = combat.command("ai");
                }
                return std::make_pair(seen, reply["state"]);
            };
            auto [heard, end] = play(army, {{"map", "1.0"}, {"shown", Json::array()}});
            check(!heard.empty() && heard[0] == "drest_battle_start", "Drest's first tip opens the battle");
            check(end["battle"]["tips"] == Json(heard), "The battle record lists the tips shown");
            std::set<std::string> unique(heard.begin(), heard.end());
            check(unique.size() == heard.size(), "No tip twice");
            Json alone = Json::array({{{"id", "woad_runner"}, {"count", 30}}});
            check(play(alone, {{"map", "1.0"}, {"shown", Json::array()}}).first.empty(),
                  "A companion who is not in the battle (wounded, absent) never speaks");
            check(play(army, {{"map", "1.0"}, {"shown", Json::array({"drest_battle_start"})}}).first.front() != "drest_battle_start",
                  "A tip shown before in the campaign is not shown again");
            check(play(army, Json::object()).first.empty(), "No tip_context: no tips");

            const std::string dir = (std::filesystem::temp_directory_path() / "umm_bridge_tips").string();
            std::filesystem::create_directories(dir);
            WorldMap field;
            field.clear(4);
            field.placeObject({{-3, 0}, ObjType::Town, "Home", 1});
            field.placeObject({{2, 0}, ObjType::Guard, "Ford Dogs", 0});
            field.setStart(HexCoord{0, 0});
            check(!field.saveJson(dir + "/field.json"), "Tips fixture map written");
            std::ofstream(dir + "/field.encounters.json") << R"({"objects": {"Ford Dogs": {"guards": [{"id": "grey_wolf", "count": 2}]}}})";
            std::ofstream(dir + "/field.triggers.json") << R"({"start_companions": ["drest"],
                "start_army": [{"id": "woad_runner", "count": 30}], "triggers": []})";
            std::ofstream(dir + "/campaign.json") << Json{{"chapters", {{{"id", "one"}, {"title", "One"}, {"maps", {
                {{"id", "1.0"}, {"title", "A"}, {"map", dir + "/field.json"}, {"encounters", dir + "/field.encounters.json"},
                 {"triggers", dir + "/field.triggers.json"}}}}}}}}.dump();
            AdventureBridge camp;
            check(camp.campaign_load(dir + "/campaign.json", data).at("ok"), "Tips campaign loads");
            auto map = camp.campaign_start_map(1);
            check(map["tip_context"]["map"] == "1.0" && map["tip_context"]["shown"].empty(), "The snapshot gives the tip context");
            auto met = camp.travel(2, 0);
            CombatSession combat;
            auto reply = combat.start(data, Json::array({{{"id", "woad_runner"}, {"count", 30}},
                                                         {{"id", "drest"}, {"level", 1}, {"companion", true}}}),
                                      {{"guards", met["encounter"]["guards"]}, {"seed", 4}, {"tips", met["tip_context"]}});
            for (int turn = 0; turn < 300 && reply["state"]["result"] == "ongoing"; ++turn) {
                combat.acknowledge(reply["ticket"]);
                reply = combat.command("ai");
            }
            auto won = camp.resolve_encounter(reply["state"]["result"] == "victory", reply["state"]["enemy_survivors"],
                                              reply["state"]["battle"]);
            check(!reply["state"]["battle"]["tips"].empty() && won["tip_context"]["shown"] == reply["state"]["battle"]["tips"],
                  "resolve_encounter remembers the battle's tips");
            bool marked = false;
            const Json afterMark = camp.tip_shown("test_tip");
            for (const auto& id : afterMark["tip_context"]["shown"]) marked |= id == "test_tip";
            check(marked, "tip_shown marks a tip shown");
            const std::string save = dir + "/tips.save.json";
            check(camp.save(save, Json::object()).at("ok"), "Tips session saves");
            AdventureBridge reloaded;
            check(reloaded.load(save)["tip_context"] == camp.snapshot()["tip_context"], "Shown tips and the map survive a save");
        }
        {   // Banter and reckless companions: a units.json "reckless" stack (Aldren) is played by the
            // session itself on its turns, in the reply of the action before (events "auto": true),
            // while the player still places him; "exchanges" carries the tip and its reply in order.
            const std::filesystem::path dir = std::filesystem::temp_directory_path() / "umm_bridge_reckless";
            std::filesystem::create_directories(dir);
            for (const auto& entry : std::filesystem::directory_iterator(data))
                if (entry.is_regular_file())
                    std::filesystem::copy_file(entry.path(), dir / entry.path().filename(), std::filesystem::copy_options::overwrite_existing);
            Json units = Json::parse(std::ifstream(dir / "units.json"));
            for (auto& u : units["units"]) if (u["id"] == "aldren") u["abilities"].push_back("reckless");
            std::ofstream(dir / "units.json") << units.dump();
            std::ofstream(dir / "combat_tips.json") << R"({"tips": [
                {"id": "b_rush", "when": "rushes", "actor": "aldren", "repeat": "battle", "speaker": "Drest",
                 "text": "Stay back behind the lines!", "maps": ["1.0"],
                 "reply": [{"speaker": "Aldren", "text": "Then keep up, old man."}, {"speaker": "Kharim", "text": "Absent."}]}]})";
            CombatSession combat;
            auto reply = combat.start(dir.string(), Json::array({{{"id", "woad_runner"}, {"count", 20}},
                                          {{"id", "drest"}, {"level", 1}, {"companion", true}},
                                          {{"id", "aldren"}, {"level", 1}, {"companion", true}}}),
                                      {{"guards", {{{"id", "levy_spearman"}, {"count", 6}}}}, {"seed", 4},
                                       {"tips", {{"map", "1.0"}, {"shown", Json::array()}}}});
            check(reply.at("ok"), "Reckless battle starts");
            std::string aldren;
            Json at;
            for (const auto& u : reply["state"]["units"])
                if (u["id"] == "aldren") { aldren = u["key"]; at = u["cell"]; check(u["reckless"] == true, "Aldren is reckless"); }
                else check(u["reckless"] == false, "Other stacks are not reckless");
            // Deployment: the player still places him.
            Json free = nullptr;
            for (const auto& cell : reply["state"]["deploy_zone"]) {
                bool taken = false;
                for (const auto& u : reply["state"]["units"]) taken |= u["cell"] == cell;
                if (!taken) { free = cell; break; }
            }
            check(!free.is_null(), "A free deployment hex");
            combat.acknowledge(reply["ticket"]);
            reply = combat.command("place_unit", free[0], free[1], at[0], at[1]);
            bool placed = false;
            for (const auto& u : reply["state"]["units"]) placed |= u["key"] == aldren && u["cell"] == free;
            check(reply.at("ok") && placed, "A reckless companion is placed like any stack");
            combat.acknowledge(reply["ticket"]);
            reply = combat.command("deploy_done");
            int charges = 0, rushes = 0;
            for (int turn = 0; turn < 300; ++turn) {
                check(reply.at("ok"), "Every order of the reckless battle is accepted");
                const Json& state = reply["state"];
                for (const auto& e : reply["events"])
                    if (e["unit"] == aldren && (e["type"] == "move" || e["type"] == "obstacle_attack"
                        || (e["type"] == "attack" && !e["retaliation"] && !e["reaction"] && !e["opportunity"]))) {
                        check(e["auto"] == true, "Aldren's own moves and blows are the session's, never the player's");
                        ++charges;
                    }
                for (const auto& x : state["exchanges"])
                    if (x["id"] == "b_rush") {
                        ++rushes;
                        check(x["lines"].size() == 2 && x["lines"][0]["speaker"] == "Drest"
                              && x["lines"][1] == Json({{"speaker", "Aldren"}, {"text", "Then keep up, old man."}})
                              && x["reply"].size() == 1 && x["after_event"].get<size_t>() <= reply["events"].size(),
                              "The exchange: Drest, then Aldren; the absent Kharim's reply is dropped");
                    }
                if (state["result"] != "ongoing") break;
                check(!(state["active"] == aldren && state["player_turn"] == true), "Aldren never waits for the player's orders");
                combat.acknowledge(reply["ticket"]);
                reply = combat.command(state["player_turn"] == true ? "defend" : "ai");   // the player holds everyone back
            }
            check(charges > 0, "Aldren charged on his own while the player held the line");
            check(rushes == 1, "Drest shouts once in the battle when Aldren rushes ahead (repeat: battle)");
            check(reply["state"]["tip"].is_null() || reply["state"]["tip"].is_object(), "tip stays the first exchange");
            // Hotseat: a reckless stack of the enemy human's is the session's too, never that human's.
            CombatSession hot;
            reply = hot.start(dir.string(), Json::array({{{"id", "levy_spearman"}, {"count", 30}}}),
                              {{"guards", {{{"id", "woad_runner"}, {"count", 5}}, {{"id", "aldren"}, {"level", 1}, {"companion", true}}}},
                               {"seed", 4}, {"control", {{"player", "human"}, {"enemy", "human"}}}});
            check(reply.at("ok"), "Hotseat reckless battle starts");
            for (const auto& u : reply["state"]["units"]) if (u["id"] == "aldren") aldren = u["key"];
            check(aldren[0] == 'e', "Aldren stands with the enemy side");
            hot.acknowledge(reply["ticket"]);
            reply = hot.command("deploy_done");
            hot.acknowledge(reply["ticket"]);
            reply = hot.command("deploy_done");
            charges = 0;
            for (int turn = 0; turn < 300; ++turn) {
                check(reply.at("ok"), "Every order of the hotseat reckless battle is accepted");
                const Json& state = reply["state"];
                for (const auto& e : reply["events"])
                    if (e["unit"] == aldren && (e["type"] == "move"
                        || (e["type"] == "attack" && !e["retaliation"] && !e["reaction"] && !e["opportunity"]))) {
                        check(e["auto"] == true, "The enemy human's reckless stack moves and strikes on its own");
                        ++charges;
                    }
                if (state["result"] != "ongoing") break;
                check(!(state["active"] == aldren && state["human_turn"] == true), "A reckless stack never waits for its human");
                hot.acknowledge(reply["ticket"]);
                reply = hot.command("defend", 0, 0, 0, 0, state["active_side"].get<std::string>());
            }
            check(charges > 0, "The enemy side's reckless stack charged while both humans held");
        }
        if (argc == 3) {   // demo_bot's campaign mode plays a fixture campaign from its story data alone
            const std::string dir = (std::filesystem::temp_directory_path() / "umm_bot_campaign").string();
            std::filesystem::create_directories(dir);
            WorldMap hunt;
            hunt.clear(6);
            hunt.placeObject({{-5, 0}, ObjType::Town, "Home", 1, ""});
            hunt.placeObject({{2, 0}, ObjType::Guard, "Ford Wolves", 0, ""});
            hunt.placeObject({{-4, 4}, ObjType::Pickup, "Old Journal", 0, "tome"});
            check(!hunt.saveJson(dir + "/hunt.json"), "Bot fixture map 1 written");
            WorldMap shrine;
            shrine.clear(6);
            shrine.placeObject({{-5, 0}, ObjType::Town, "Home", 1, ""});
            shrine.placeObject({{3, -1}, ObjType::QuestGiver, "Shrine", 0, ""});
            shrine.placeObject({{-1, 4}, ObjType::QuestGiver, "Altar", 0, ""});
            check(!shrine.saveJson(dir + "/shrine.json"), "Bot fixture map 2 written");
            std::ofstream(dir + "/hunt.encounters.json") << R"({"objects": {"Ford Wolves": {"guards": [{"id": "grey_wolf", "count": 4}]}}})";
            // The first option is locked, so the default policy takes "spare"; the wolves
            // are named only by the encounter_won trigger, never by the bot.
            std::ofstream(dir + "/hunt.triggers.json") << R"({"start_companions": [],
                "quests": [{"id": "hunt", "title": "The hunt", "text": "Drive off the wolves.", "main": true}],
                "triggers": [
                {"id": "intro", "when": {"event": "start"}, "do": [{"quest": "hunt"},
                    {"troops": [{"id": "woad_runner", "count": 30}]},
                    {"choice": {"id": "oath", "title": "Oath", "options": [
                        {"id": "burn", "label": "Burn", "requires_flag": "torch", "then": []},
                        {"id": "spare", "label": "Spare", "then": [{"flag": {"mercy": true}}]},
                        {"id": "hunt", "label": "Hunt", "then": []}]}}]},
                {"id": "won", "when": {"event": "encounter_won", "name": "Ford Wolves", "after": "intro"},
                 "do": [{"quest_done": "hunt"}, {"xp": 300}, {"ending": {"id": "ford", "heading": "The ford is clear"}}]}]})";
            // Only the flag set by map 1's choice arms one of the two endings.
            std::ofstream(dir + "/shrine.triggers.json") << R"({"start_companions": [], "triggers": [
                {"id": "shrine", "when": {"event": "visit", "name": "Shrine", "flag": {"choice.oath": "spare"}},
                 "do": [{"say": [["Priest", "The shrine remembers mercy."]]}, {"ending": {"id": "s", "heading": "Mercy"}}]},
                {"id": "altar", "when": {"event": "visit", "name": "Altar", "flag": {"choice.oath": "hunt"}},
                 "do": [{"say": [["Hunter", "Blood for the altar."]]}, {"ending": {"id": "a", "heading": "Blood"}}]}]})";
            std::ofstream(dir + "/campaign.json") << Json{{"chapters", {{{"id", "one"}, {"title", "One"}, {"maps", {
                {{"id", "1.0"}, {"title", "The hunt"}, {"map", dir + "/hunt.json"}, {"encounters", dir + "/hunt.encounters.json"},
                 {"triggers", dir + "/hunt.triggers.json"}, {"max_level", 2}},
                {{"id", "1.1"}, {"title", "The shrine"}, {"map", dir + "/shrine.json"}, {"triggers", dir + "/shrine.triggers.json"}}}}}}}}.dump();
            auto bot = [&](const std::string& args, std::string& out) {
                const std::string cmd = "\"" + std::string(argv[2]) + "\" \"" + data + "/..\" campaign \"" + dir + "/campaign.json\" " + args + " 2>/dev/null";
                FILE* pipe = popen(cmd.c_str(), "r");
                check(pipe, "demo_bot runs");
                char buf[512];
                while (fgets(buf, sizeof buf, pipe)) out += buf;
                const int status = pclose(pipe);
                return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
            };
            auto has = [](const std::string& out, const std::string& text) { return out.find(text) != std::string::npos; };
            std::string hasty;
            check(bot("hasty 1", hasty) == 0, "Hasty campaign route exits 0");
            check(has(hasty, "MAP 1.0 The hunt\n") && has(hasty, "MAP 1.1 The shrine\n"), "Each map announced");
            check(has(hasty, "CHOICE oath=spare"), "Default policy takes the first unlocked option");
            check(has(hasty, "CAP map=1.0 cap=2 reached_day=1 map_days=1 xp_lost="), "Map 1's cap reported");
            check(has(hasty, "trivial=yes\nMAP 1.1"), "Reaching the cap on day 1 is trivial");
            check(has(hasty, "CAP map=1.1 cap=10 reached_day=never map_days="), "No cap reached on map 2");
            check(has(hasty, "CAMPAIGN result=FINISHED map=1.1 day="), "Campaign finished");
            check(!has(hasty, "Old Journal"), "Hasty skips side pickups");
            std::string thorough;
            check(bot("thorough 1 --transcript --choose oath=hunt", thorough) == 0, "Thorough campaign route exits 0");
            check(has(thorough, "MAP 1.0 The hunt\n") && has(thorough, "MAP 1.1 The shrine\n"), "Transcript carries the title cards");
            check(has(thorough, "VISIT Old Journal"), "Thorough takes the pickup");
            check(has(thorough, "CHOSE Hunt"), "--choose overrides the default");
            check(has(thorough, "SAY Hunter: Blood for the altar.") && !has(thorough, "Priest"),
                  "Map 2's flag-gated trigger follows map 1's choice");
            check(!has(thorough, "CAP ") && !has(thorough, "GOAL "), "Transcript holds only player-visible lines");

            // A conversation at the engage: the bot answers before it fights. The first
            // option sends the warrior away (no battle); a forced "fight" fights after it.
            WorldMap ridge;
            ridge.clear(6);
            ridge.placeObject({{-5, 0}, ObjType::Town, "Home", 1, ""});
            ridge.placeObject({{2, 0}, ObjType::Guard, "Northern Warrior", 0, ""});
            check(!ridge.saveJson(dir + "/ridge.json"), "Bot engage fixture map written");
            std::ofstream(dir + "/ridge.encounters.json") << R"({"objects": {"Northern Warrior": {"guards": [{"id": "grey_wolf", "count": 2}]}}})";
            std::ofstream(dir + "/ridge.triggers.json") << R"({"start_companions": [],
                "start_army": [{"id": "woad_runner", "count": 30}],
                "triggers": [
                {"id": "warrior", "when": {"event": "engage", "name": "Northern Warrior"},
                 "do": [{"choice": {"id": "warrior", "presentation": "conversation", "options": [
                    {"id": "give_tag", "label": "Hand him the tag", "then": [{"withdraw": "Northern Warrior"}]},
                    {"id": "fight", "label": "Fight", "then": []}]}}]},
                {"id": "past", "when": {"event": "cleared", "names": ["Northern Warrior"]},
                 "do": [{"ending": {"id": "ridge", "heading": "The way north"}}]}]})";
            std::ofstream(dir + "/ridge_campaign.json") << Json{{"chapters", {{{"id", "one"}, {"title", "One"}, {"maps", {
                {{"id", "1.2"}, {"title", "The ridge"}, {"map", dir + "/ridge.json"}, {"encounters", dir + "/ridge.encounters.json"},
                 {"triggers", dir + "/ridge.triggers.json"}}}}}}}}.dump();
            auto ridgeBot = [&](const std::string& args, std::string& out) {
                const std::string cmd = "\"" + std::string(argv[2]) + "\" \"" + data + "/..\" campaign \"" + dir + "/ridge_campaign.json\" " + args + " 2>/dev/null";
                FILE* pipe = popen(cmd.c_str(), "r");
                check(pipe, "demo_bot runs");
                char buf[512];
                while (fgets(buf, sizeof buf, pipe)) out += buf;
                const int status = pclose(pipe);
                return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
            };
            std::string spared;
            check(ridgeBot("hasty 1 --transcript", spared) == 0, "Engage fixture campaign exits 0");
            check(has(spared, "CHOSE Hand him the tag"), "The default answer at the engage is the first option");
            check(!has(spared, "BATTLE"), "Answered first, the warrior leaves without a fight");
            std::string fought;
            check(ridgeBot("hasty 1 --transcript --choose warrior=fight", fought) == 0, "Forced-fight campaign exits 0");
            const auto chose = fought.find("CHOSE Fight"), battle = fought.find("BATTLE Northern Warrior -> victory");
            check(chose != std::string::npos && battle != std::string::npos && chose < battle,
                  "With 'fight' chosen the bot answers, then fights");

            // One seed, one run: two processes play the production campaign and print
            // the same log, battle for battle (whatever its result; that is balance).
            auto realCampaign = [&](const std::string& args, std::string& out) {
                const std::string cmd = "\"" + std::string(argv[2]) + "\" \"" + data + "/..\" campaign \"" + data + "/campaign.json\" " + args + " 2>/dev/null";
                FILE* pipe = popen(cmd.c_str(), "r");
                check(pipe, "demo_bot runs");
                char buf[512];
                while (fgets(buf, sizeof buf, pipe)) out += buf;
                pclose(pipe);
            };
            for (const char* style : {"hasty 1", "thorough 1"}) {
                std::string first, again;
                realCampaign(style, first);
                realCampaign(style, again);
                check(has(first, "RESULT ") && has(first, "CAMPAIGN result="), "The production campaign run fights and reports");
                check(first == again, "The same seed gives the same campaign log in two processes");
            }
        }
        check(adventure.resolve_encounter(false, Json::parse(R"([{"id":"grey_wolf","count":3.0}])")).at("ok"),
              "Godot integral JSON floats are accepted for enemy survivors");
        for (const char* invalid : {R"([{"id":"grey_wolf","count":1.5}])", R"([{"id":"grey_wolf","count":-1}])",
                                   R"([{"id":"grey_wolf","count":1e20}])", R"([{"id":"grey_wolf","count":"3"}])"})
            check(!adventure.resolve_encounter(false, Json::parse(invalid)).at("ok"), "Malformed survivor counts are rejected");
        const Json guards = {{"guards", {{{"id", "skeleton_warrior"}, {"count", 12}},
            {{"id", "sand_scorpion"}, {"count", 4}}}}, {"reward", "scarab_amulet"}};
        const Json army = {{{"id", "desert_archer"}, {"count", 10}}, {{"id", "mummy"}, {"count", 3}}};
        // The Godot bridge must pass the seed before rolling initial initiative.
        bool runnerFirst = false, wolfFirst = false;
        int tiesSeen = 0, tiesToPlayer = 0;
        for (unsigned seed = 0; seed < 96; ++seed) {
            CombatSession rolled, replay;
            Json troops = {{{"id", "woad_runner"}, {"count", 10}}};
            Json foes = {{"guards", {{{"id", "grey_wolf"}, {"count", 10}}}}, {"seed", seed}};
            auto a = rolled.start(argv[1], troops, foes);
            auto b = replay.start(argv[1], troops, foes);
            check(a.at("ok") && b.at("ok"), "Seeded initiative battles start");
            check(a["state"] == b["state"], "The same seed reproduces initial rolls and queue");
            const auto& state = a["state"];
            runnerFirst |= state["active"] == "p0";
            wolfFirst |= state["active"] == "e0";
            for (const auto& unit : state["units"]) {
                const int roll = unit["initiative_roll"];
                check(roll >= 1 && roll <= 6, "Every stack rolls d6");
                check(unit["initiative_score"].get<int>() == unit["speed"].get<int>() + roll,
                      "Displayed initiative equals speed plus roll");
            }
            // The same rolls order the next round; a tie between the sides changes hands (the tie coin).
            const bool tied = state["units"][0]["initiative_score"] == state["units"][1]["initiative_score"];
            check((state["next_round"][0] == state["active"]) != tied, "Round preview uses the same battle rolls");
            tiesSeen += tied;
            tiesToPlayer += tied && state["active"] == "p0";
        }
        check(tiesSeen > 0 && tiesToPlayer > 0 && tiesToPlayer < tiesSeen, "Initiative ties go to either side by the seed, never always one");
        check(runnerFirst && wolfFirst, "Wolves do not always start ahead of runners");
        CombatSession steady, shaken;
        Json withCompanion = army;
        withCompanion.push_back({{"id", "ushari"}, {"level", 3}, {"companion", true}});
        auto normal = steady.start(argv[1], withCompanion, guards);
        withCompanion.back()["morale"] = -2;
        auto troubled = shaken.start(argv[1], withCompanion, guards);
        check(normal.at("ok") && troubled.at("ok"), "Companion morale battles start");
        check(normal["state"]["units"][2]["attack"].get<int>() - 2 ==
              troubled["state"]["units"][2]["attack"].get<int>(), "Shaken Ushari actually loses two attack");
        check(normal["state"]["units"][0]["attack"] == troubled["state"]["units"][0]["attack"],
              "Ushari's morale does not penalize troops");
        CombatSession session;
        auto reply = session.start(argv[1], army, guards);
        check(reply.at("ok"), "Registry and original armies load");
        check(!session.command("defend").at("ok"), "Commands blocked before presentation acknowledgement");
        check(!session.acknowledge(reply.at("ticket").get<int>() + 1), "Wrong acknowledgement rejected");
        check(session.acknowledge(reply.at("ticket")), "Correct acknowledgement accepted");
        check(!session.acknowledge(reply.at("ticket")), "Duplicate acknowledgement rejected");
        check(!session.command("move", 100, 100).at("ok"), "Out-of-bounds move rejected");
        check(!session.command("attack", 0, 0).at("ok"), "Empty target rejected");
        const auto friendly_cell = reply["state"]["units"][1]["cell"];
        check(!session.command("move", friendly_cell[0], friendly_cell[1]).at("ok"), "Occupied friendly hex rejected");
        check(!session.command("attack", friendly_cell[0], friendly_cell[1]).at("ok"), "Friendly fire rejected");
        check(!session.start(argv[1], army, guards).at("ok"), "Cannot reset a running battle");
        for (int actions = 0; actions < 500 && session.snapshot()["result"] == "ongoing"; ++actions) {
            reply = session.command("ai");
            check(reply.at("ok"), "AI action accepted");
            check(!reply["events"].empty(), "Actions produce animation events");
            for (const auto& event : reply["events"]) {
                if (event["type"] != "move") continue;
                HexCoord previous{event["from"][0], event["from"][1]};
                check(!event["path"].empty(), "Movement has animation steps");
                for (const auto& step : event["path"]) {
                    HexCoord cell{step[0], step[1]};
                    check(CombatMap().inBounds(cell) && previous.distanceTo(cell) == 1,
                        "Animation path stays on adjacent board hexes");
                    for (const auto& unit : reply["state"]["units"])
                        if (unit["key"] != event["unit"] && unit["count"].get<int>() > 0)
                            check(unit["cell"] != step, "Animation never crosses an occupied hex");
                    previous = cell;
                }
                check(event["path"].back() == event["to"], "Animation ends on the native destination");
            }
            if (!reply["state"]["player_turn"].get<bool>() && reply["state"]["result"] == "ongoing") {
                check(session.acknowledge(reply["ticket"]), "AI acknowledgement accepted");
                check(!session.command("defend").at("ok"), "Player cannot act during enemy turn");
            } else check(session.acknowledge(reply["ticket"]), "Action acknowledged");
        }
        check(session.snapshot()["result"] != "ongoing", "Auto-battle terminates");
        check(!session.command("defend").at("ok"), "Finished combat rejects orders");
        auto state = session.snapshot();
        check((state["result"] == "victory") == !state["rewards"].empty(), "Only victory awards loot");
        if (state["result"] == "defeat") check(state["survivors"].empty(), "Defeat has no survivors");

        CombatSession melee;
        reply = melee.start(argv[1], {{{"id", "djinn"}, {"count", 1}}}, guards);
        check(melee.acknowledge(reply["ticket"]), "Melee setup acknowledged");
        const auto enemy_cell = reply["state"]["units"][1]["cell"];
        check(!melee.command("attack", enemy_cell[0], enemy_cell[1]).at("ok"), "Distant melee attack rejected");
        reply = melee.command("retreat");
        check(reply["state"]["result"] == "retreat", "Retreat ends combat");
        check(!reply["state"]["enemy_survivors"].empty(), "Retreat exports the surviving enemy army for adventure persistence");
        check(reply["state"]["survivors"][0]["count"] == 1 && reply["state"]["rewards"].empty(), "Retreat preserves survivors without loot");

        // Tactics: opening orders come before any other command, once.
        CombatSession tactics;
        Json planned = guards;
        planned["tactics"] = 1;
        reply = tactics.start(argv[1], army, planned);
        check(reply["state"]["opening"] == 1, "Tactics rank is reported as opening orders");
        check(tactics.acknowledge(reply["ticket"]), "Tactics setup acknowledged");
        check(!tactics.command("ai").at("ok"), "No action before the opening orders");
        const auto mummies = reply["state"]["units"][1]["cell"];
        const auto archers = reply["state"]["units"][0]["cell"];
        check(!tactics.command_route("opening", Json::array({archers, mummies})).at("ok"), "Rank 1 orders one stack");
        check(!tactics.command_route("opening", Json::array({reply["state"]["units"][2]["cell"]})).at("ok"),
              "Opening orders name your own stacks");
        reply = tactics.command_route("opening", Json::array({mummies}));
        check(reply.at("ok") && reply["state"]["opening"] == 0, "Opening orders accepted");
        check(reply["state"]["active"] == "p1", "The chosen stack acts first");
        check(tactics.acknowledge(reply["ticket"]), "Opening acknowledged");
        check(!tactics.command_route("opening", Json::array()).at("ok"), "Orders are given once");

        CombatSession fieldworks;
        Json prepared = guards;
        prepared["fieldworks"] = {{"barricade", 1}, {"stakes", 1}};
        prepared["tactics"] = 1;
        reply = fieldworks.start(argv[1], army, prepared);
        check(reply["state"]["deploying"], "Purchased fieldworks open deployment");
        fieldworks.acknowledge(reply["ticket"]);
        check(!fieldworks.command("ai")["ok"], "AI cannot act during deployment");
        check(!fieldworks.command_route("opening", Json::array())["ok"], "Tactics waits until fieldworks are placed");
        check(!fieldworks.command("place_barricade", 9, -2)["ok"], "Cannot build in enemy deployment zone");
        reply = fieldworks.command("place_barricade", 2, 1);
        check(reply["ok"] && reply["state"]["fieldworks"].size() == 1, "Barricade placed");
        fieldworks.acknowledge(reply["ticket"]);
        check(!fieldworks.command("place_barricade", 3, 0)["ok"], "Cannot place more equipment than owned");
        check(!fieldworks.command("place_stakes", 2, 1)["ok"], "Cannot overlap fieldworks");
        reply = fieldworks.command("remove_fieldwork", 2, 1);
        fieldworks.acknowledge(reply["ticket"]);
        reply = fieldworks.command("place_barricade", 2, 1);
        check(reply["ok"], "Recovered equipment can be repositioned");
        fieldworks.acknowledge(reply["ticket"]);
        reply = fieldworks.command("deploy_done");
        check(reply["ok"] && !reply["state"]["deploying"].get<bool>() && reply["state"]["opening"] == 1,
              "Deployment ends before opening orders");
        fieldworks.acknowledge(reply["ticket"]);
        reply = fieldworks.command_route("opening", Json::array());
        fieldworks.acknowledge(reply["ticket"]);
        check(!fieldworks.command("place_stakes", 3, 0)["ok"], "No construction once battle starts");
        check(!fieldworks.command("remove_fieldwork", 2, 1)["ok"], "No removal once battle starts");

        {   // Rabies: a bitten fighter shows its mark, may go mad (refuses orders; "ai" plays it)
            // and leaves the battle still bitten.
            bool sawMad = false, sawSurvivor = false;
            for (unsigned seed = 0; seed < 300 && !(sawMad && sawSurvivor); ++seed) {
                CombatSession rabid;
                const Json fighters = {{{"id", "woad_runner"}, {"count", 30}, {"bitten", true}},
                                       {{"id", "cruth_slinger"}, {"count", 5}}};
                auto turn = rabid.start(argv[1], fighters, {{"guards", {{{"id", "grey_wolf"}, {"count", 4}}}}, {"seed", seed}});
                check(turn.at("ok"), "A bitten army starts a battle");
                check(turn["state"]["units"][0]["bitten"] == true && turn["state"]["units"][1]["bitten"] == false
                      && turn["state"]["units"][0]["mad"].is_boolean(), "Units report bitten and mad");
                for (int n = 0; n < 300 && turn["state"]["result"] == "ongoing"; ++n) {
                    rabid.acknowledge(turn["ticket"]);
                    const auto& state = turn["state"];
                    if (state["mad_turn"] == true) {
                        sawMad = true;
                        check(state["active"] == "p0" && state["player_turn"] == false, "A mad turn is not the player's");
                        bool announced = false;
                        for (const auto& event : turn["events"]) announced |= event["type"] == "madness" && event["unit"] == "p0";
                        check(announced, "The madness event names the stack");
                        for (const auto& unit : state["units"]) if (unit["key"] == "p0") check(unit["mad"] == true, "The mad unit is marked");
                        check(!rabid.command("defend").at("ok"), "A mad stack refuses orders");
                        check(!rabid.command_route("move", Json::array({Json::array({1, 1})})).at("ok"), "A mad stack refuses a route");
                    }
                    turn = rabid.command("ai");
                    check(turn.at("ok"), "The AI plays every turn, mad or not");
                }
                if (turn["state"]["result"] == "victory")
                    for (const auto& s : turn["state"]["survivors"])
                        if (s["id"] == "woad_runner") { sawSurvivor = true; check(s["bitten"] == true, "Survivors keep the bite"); }
                        else check(s["bitten"] == false, "Clean survivors stay clean");
            }
            check(sawMad && sawSurvivor, "Madness seen and a bitten stack survived");

            const std::string dir = (std::filesystem::temp_directory_path() / "umm_bridge_rabies").string();
            std::filesystem::create_directories(dir);
            WorldMap field;
            field.clear(3);
            field.placeObject({{-2, 0}, ObjType::Town, "Home", 1, ""});
            check(!field.saveJson(dir + "/home.json"), "Rabies fixture map written");
            AdventureBridge home;
            check(home.start(dir + "/home.json", data).at("ok"), "Rabies fixture starts in the player's town");
            auto snap = home.set_army(Json::parse(R"([{"id": "woad_runner", "count": 5, "bitten": true}])"));
            check(snap["army"][0]["bitten"] == true && snap["opened"].is_array(), "set_army takes the bite; the snapshot shows it");
            auto night = home.end_day();
            check(night["tended"] == "Home" && night["army"][0]["bitten"] == false
                  && night["event"].get<std::string>().find("The bitten are tended in Home.") != std::string::npos,
                  "A night in your own town tends the bitten");
        }

        {   // Deployment is always open at the start: units move inside the zone, then any order begins the battle.
            CombatSession deploy;
            const Json party = {{{"id", "woad_runner"}, {"count", 10}}, {{"id", "painted_blade"}, {"count", 4}},
                                {{"id", "ushari"}, {"level", 1}, {"companion", true}}};
            reply = deploy.start(argv[1], party, guards);
            check(reply.at("ok"), "A plain battle starts");
            auto state = reply["state"];
            check(state["deploying"] == true && state["unit_placement"] == true, "Every battle opens with deployment");
            check(state["layout"] == "field" && state["width"] == 11 && state["height"] == 5, "Default layout is the 11 x 5 field");
            check(state["deploy_zone"].size() == 10 && state["fieldwork_zone"].size() == 15, "Field zones: cols 0-1, fieldworks cols 2-4");
            check(state["obstacles"].empty() && state["first_move"] == "normal" && state["enemy_first"] == false, "The field is open; initiative decides");
            check(state["units"][2]["cell"] == Json::array({0, 2}), "Ushari still starts at the back, centre");
            deploy.acknowledge(reply["ticket"]);
            const auto runner = state["units"][0]["cell"];
            check(!deploy.command("place_unit", 2, 2, runner[0], runner[1]).at("ok"), "Cannot place a unit outside the deployment zone");
            check(!deploy.command("place_unit", 0, 0, 5, 5).at("ok"), "place_unit names one of your stacks");
            reply = deploy.command("place_unit", 0, 0, runner[0], runner[1]);
            check(reply.at("ok") && reply["state"]["units"][0]["cell"] == Json::array({0, 0}), "A unit moves inside the zone");
            deploy.acknowledge(reply["ticket"]);
            const auto blade = reply["state"]["units"][1]["cell"];
            reply = deploy.command("place_unit", blade[0], blade[1], 0, 0);
            check(reply.at("ok") && reply["state"]["units"][0]["cell"] == blade
                  && reply["state"]["units"][1]["cell"] == Json::array({0, 0}), "Placing onto your own stack swaps the two");
            deploy.acknowledge(reply["ticket"]);
            check(!deploy.command("move", 100, 100).at("ok") && deploy.snapshot()["deploying"] == true,
                  "A refused order leaves the deployment open");
            reply = deploy.command("ai");
            check(reply.at("ok") && reply["state"]["deploying"] == false && reply["state"]["unit_placement"] == false,
                  "With nothing to build, any order accepts the placement");
            deploy.acknowledge(reply["ticket"]);
            check(!deploy.command("place_unit", 0, 1, 0, 0).at("ok"), "No placement once the battle has begun");
        }
        {   // Layouts from data: the corridor ambush (the proposed tests/fixtures file in a copy of the data dir).
            const auto dir = std::filesystem::temp_directory_path() / "umm_bridge_layouts";
            std::filesystem::remove_all(dir);
            std::filesystem::create_directories(dir);
            for (const auto& entry : std::filesystem::directory_iterator(argv[1]))
                if (entry.is_regular_file() && entry.path().extension() == ".json")
                    std::filesystem::copy_file(entry.path(), dir / entry.path().filename());
            std::filesystem::copy_file(std::filesystem::path(argv[1]) / ".." / "tests" / "fixtures" / "combat_layouts.json",
                                       dir / "combat_layouts.json", std::filesystem::copy_options::overwrite_existing);
            CombatSession unknown;
            Json nowhere = guards;
            nowhere["layout"] = "nowhere";
            check(!unknown.start(dir.string(), army, nowhere).at("ok"), "An unknown layout is refused");
            CombatSession ambush;
            Json thicket = {{"guards", {{{"id", "feral_dog"}, {"count", 3}}, {{"id", "feral_dog"}, {"count", 3}}}},
                            {"layout", "corridor_ambush"}, {"seed", 4}};
            const Json party = {{{"id", "painted_blade"}, {"count", 12}}, {{"id", "woad_runner"}, {"count", 10}},
                                {{"id", "drest"}, {"level", 1}, {"companion", true}}};
            reply = ambush.start(dir.string(), party, thicket);
            check(reply.at("ok"), "The corridor ambush starts");
            auto state = reply["state"];
            check(state["layout"] == "corridor_ambush" && state["width"] == 13 && state["height"] == 9, "Corridor size");
            check(state["enemy_first"] == true && state["first_move"] == "enemy_first", "The dogs act first");
            check(state["active"].get<std::string>()[0] == 'e', "An enemy stack opens the battle");
            check(!state["obstacles"].empty(), "Trees stand in the corridor");
            for (const auto& o : state["obstacles"])
                check(o["kind"] == "tree" && o["hp"] == o["max_hp"] && o["hp"].get<int>() > 0 && o["cell"].is_array(), "Obstacles report kind and hit points");
            for (const auto& u : state["units"])
                if (u["player"] == true) {
                    bool inZone = false;
                    for (const auto& c : state["deploy_zone"]) inZone |= c == u["cell"];
                    check(inZone, "The party deploys in the lane");
                }
            ambush.acknowledge(reply["ticket"]);
            // Play the dogs' opening, then break a tree with our first stack that can.
            bool broke = false;
            for (int n = 0; n < 60 && !broke && ambush.snapshot()["result"] == "ongoing"; ++n) {
                const auto now = ambush.snapshot();
                if (now["player_turn"] == true && !now["attackable_obstacles"].empty()) {
                    const auto tree = now["attackable_obstacles"][0];
                    bool listed = false;
                    for (const auto& c : now["attackable"]) listed |= c == tree;
                    check(listed, "Breakable obstacles are listed in attackable");
                    const auto& preview = now["obstacle_previews"][0];
                    check(preview["cell"] == tree && !preview["options"].empty() && preview["best"].is_array()
                          && preview["damage_max"].get<int>() >= preview["damage_min"].get<int>(), "Obstacle previews list standing hexes and damage");
                    int before = 0;
                    for (const auto& o : now["obstacles"]) if (o["cell"] == tree) before = o["hp"];
                    reply = ambush.command("attack", tree[0], tree[1]);
                    check(reply.at("ok"), "Attack on an obstacle accepted");
                    bool struck = false, hurt = false;
                    for (const auto& event : reply["events"]) {
                        struck |= event["type"] == "obstacle_attack" && event["cell"] == tree;
                        hurt |= event["type"] == "obstacle_damage" && event["cell"] == tree && event["damage"].get<int>() > 0;
                    }
                    check(struck && hurt, "Obstacle attack events name the hex");
                    int after = 0;
                    for (const auto& o : reply["state"]["obstacles"]) if (o["cell"] == tree) after = o["hp"];
                    check(after < before, "The obstacle loses hit points (0 = gone)");
                    broke = true;
                } else reply = ambush.command(now["player_turn"] == true ? "defend" : "ai");
                check(reply.at("ok"), "Ambush actions accepted");
                ambush.acknowledge(reply["ticket"]);
            }
            check(broke, "A player stack could break a tree in the ambush");
        }

        {   // Special-character classes and their abilities, for both sides (schema: src/combat/Ability.h).
            // The data dir is the game's own plus the test fixture's abilities, classes and 13 x 7 layout.
            namespace fs = std::filesystem;
            const fs::path fixtures = fs::path(data) / ".." / "tests" / "fixtures";
            const fs::path dir = fs::temp_directory_path() / "umm_bridge_classes";
            fs::remove_all(dir);
            fs::create_directories(dir);
            for (const auto& entry : fs::directory_iterator(data))
                if (entry.is_regular_file()) fs::copy_file(entry.path(), dir / entry.path().filename());
            fs::copy_file(fixtures / "abilities.json", dir / "abilities.json", fs::copy_options::overwrite_existing);
            fs::copy_file(fixtures / "sc_classes.json", dir / "sc_classes.json", fs::copy_options::overwrite_existing);
            fs::copy_file(fixtures / "skirmish_layouts.json", dir / "combat_layouts.json", fs::copy_options::overwrite_existing);
            const std::string classData = dir.string();
            const Json mine = {{{"id", "woad_runner"}, {"count", 20}}, {{"id", "cruth_slinger"}, {"count", 10}},
                               {{"class", "fx_defender"}, {"level", 2}, {"branches", {"rallier"}}},
                               {{"class", "fx_displacer"}, {"level", 1}}};
            const Json theirs = {{{"id", "levy_spearman"}, {"count", 20}}, {{"id", "armoured_warrior"}, {"count", 6}},
                                 {{"class", "fx_booster"}, {"level", 2}, {"branches", {"inciter"}}},
                                 {{"class", "fx_changer"}, {"level", 1}}};
            bool rallied = false, enemyUsed = false;
            for (int seed = 1; seed <= 8 && !(rallied && enemyUsed); ++seed) {
                CombatSession fight;
                auto reply = fight.start(classData, mine, {{"guards", theirs}, {"seed", seed}, {"layout", "skirmish_13x7"}});
                check(reply.at("ok"), "A battle with class characters on both sides starts");
                fight.acknowledge(reply["ticket"]);
                const auto opening = fight.snapshot();
                check(opening["width"] == 13 && opening["height"] == 7 && opening["deploy_zone"].size() == 14,
                      "The snapshot carries the 13 x 7 layout");
                int classUnits = 0;
                for (const auto& unit : opening["units"]) {
                    const int col = unit["cell"][0].get<int>();
                    check(col >= 0 && col < 13, "Every stack starts on the wide field");
                    if (unit["sc_class"] == "") { check(unit["style"] == "", "A troop stack has no style"); continue; }
                    ++classUnits;
                    check(unit["companion"] == true && unit["count"] == 1, "A class character fights as one figure");
                    check(!unit["ability_list"].empty() && unit["statuses"].is_array(), "A class character lists its abilities");
                    if (unit["sc_class"] == "fx_booster") {
                        check(unit["player"] == false && unit["style"] == "booster" && unit["level"] == 2, "The enemy's War Singer is on the field");
                        check(unit["ability_list"].size() == 2 && unit["ability_list"][0]["id"] == "war_drum"
                              && unit["ability_list"][0]["kind"] == "aura" && unit["ability_list"][1]["id"] == "incite"
                              && unit["ability_list"][1]["targeting"] == "friend" && unit["ability_list"][1]["range"] == 2
                              && unit["ability_list"][1]["cooldown"] == 2 && unit["ability_list"][1]["cooldown_left"] == 0,
                              "Her abilities come from her class tree and branch");
                    }
                }
                check(classUnits == 4, "Two class characters a side");
                for (int n = 0; n < 3000 && fight.snapshot()["result"] == "ongoing"; ++n) {
                    const auto now = fight.snapshot();
                    Json rally = nullptr;
                    for (const auto& ability : now["active_abilities"])
                        if (ability["id"] == "rally") rally = ability;
                    if (now["player_turn"] == true && !rallied && rally.is_object()) {
                        check(rally["usable"] == true && rally["reason"] == "" && rally["targets"].size() == 1
                              && rally["ends_turn"] == false && rally["kind"] == "active" && rally["targeting"] == "none",
                              "Rally is offered to its bearer with its targets");
                        bool shoveListed = false;
                        for (const auto& ability : now["active_abilities"]) shoveListed |= ability["id"] == "shove";
                        check(!shoveListed, "Another character's abilities are not offered");
                        check(!fight.use_ability("shove", 0, 0).at("ok"), "An ability the active stack lacks is refused");
                        reply = fight.use_ability("rally", rally["targets"][0][0], rally["targets"][0][1]);
                        check(reply.at("ok"), "use_ability accepted");
                        bool used = false, landed = false;
                        for (const auto& event : reply["events"]) {
                            used |= event["type"] == "ability" && event["ability"] == "rally" && event["ability_name"] == "Rally"
                                    && event["unit"] == now["active"] && event["success"] == true;
                            landed |= event["type"] == "status" && event["ability"] == "rally" && event["turns"] == 1;
                        }
                        check(used && landed, "The reply carries the ability and its status events");
                        check(reply["state"]["active"] == now["active"] && reply["state"]["player_turn"] == true,
                              "An ability that does not end the turn leaves the stack active");
                        bool hurried = false, cooling = false;
                        for (const auto& unit : reply["state"]["units"])
                            if (unit["key"] == now["active"])
                                hurried = unit["statuses"].size() == 1 && unit["statuses"][0]["id"] == "rally"
                                          && unit["statuses"][0]["speed"] == 1 && unit["statuses"][0]["name"] == "Rally";
                        for (const auto& ability : reply["state"]["active_abilities"])
                            if (ability["id"] == "rally")
                                cooling = ability["usable"] == false && ability["cooldown_left"].get<int>() > 0
                                          && ability["reason"].get<std::string>().find("ready again") != std::string::npos;
                        check(hurried && cooling, "The snapshot shows the status and the cooldown");
                        fight.acknowledge(reply["ticket"]);
                        check(!fight.use_ability("rally", 0, 0).at("ok"), "An ability on cooldown is refused");
                        rallied = true;
                        continue;
                    }
                    if (now["player_turn"] == false && now["mad_turn"] == false)
                        check(!fight.use_ability("rally", 0, 0).at("ok"), "No orders on the enemy's turn");
                    reply = fight.command("ai");
                    check(reply.at("ok"), "The AI plays a battle with abilities");
                    for (const auto& event : reply["events"])
                        enemyUsed |= event["type"] == "ability" && event["unit"].get<std::string>()[0] == 'e';
                    fight.acknowledge(reply["ticket"]);
                }
                check(fight.snapshot()["result"] != "ongoing", "The battle with abilities ends");
            }
            check(rallied, "The player used a class ability through the session");
            check(enemyUsed, "The enemy's class characters used their abilities");

            {   // Control (Ability.h, docs/special_characters.md): a zone, an attack with riders, a mark,
                // through use_ability_at and the snapshot's zones / marks / conditions.
                const fs::path ctl = fs::temp_directory_path() / "umm_bridge_control";
                fs::remove_all(ctl);
                fs::create_directories(ctl);
                for (const auto& entry : fs::directory_iterator(data))
                    if (entry.is_regular_file()) fs::copy_file(entry.path(), ctl / entry.path().filename());
                std::ofstream(ctl / "abilities.json") << R"json({"abilities": [
                  {"id": "challenge", "name": "Challenge", "kind": "active", "targeting": "enemy", "attack": "strike",
                   "effects": [{"type": "mark"}, {"type": "condition", "condition": "slowed"}]},
                  {"id": "fire_pots", "name": "Fire Pots", "kind": "active", "targeting": "hex", "encounter": true,
                   "effects": [{"type": "zone", "zone": "fire", "rounds": 3, "on_start": true, "on_enter": true, "damage": 5}]}]})json";
                std::ofstream(ctl / "sc_classes.json") << R"json({"classes": [{"id": "ctl_marker", "faction": "cruths",
                   "style": "defender", "name": "Marker",
                   "stats": {"attack": 6, "defense": 6, "minDamage": 4, "maxDamage": 6, "hitPoints": 80, "speed": 9, "moveRange": 4},
                   "tree": [{"level": 1, "abilities": ["challenge", "fire_pots"]}]}]})json";
                CombatSession fight;
                const Json mine = {{{"id", "woad_runner"}, {"count", 10}}, {{"class", "ctl_marker"}, {"level", 1}}};
                auto reply = fight.start(ctl.string(), mine, {{"guards", {{{"id", "levy_spearman"}, {"count", 12}}}}, {"seed", 3}});
                check(reply.at("ok"), "A battle with control abilities starts");
                fight.acknowledge(reply["ticket"]);
                check(fight.snapshot()["zones"].is_array() && fight.snapshot()["free_steps"].is_array(), "The snapshot lists zones and free steps");
                bool zoned = false, marked = false, setOff = false;
                for (int n = 0; n < 600 && fight.snapshot()["result"] == "ongoing" && !(zoned && marked && setOff); ++n) {
                    const auto now = fight.snapshot();
                    Json pots = nullptr, challenge = nullptr;
                    for (const auto& ability : now["active_abilities"]) {
                        if (ability["id"] == "fire_pots") pots = ability;
                        if (ability["id"] == "challenge") challenge = ability;
                    }
                    if (now["player_turn"] == true && pots.is_object() && !zoned && pots["usable"] == true) {
                        check(pots["encounter"] == true && pots["spent"] == false && pots["targeting"] == "hex",
                              "An encounter power is listed as one, not yet spent");
                        Json cell = nullptr;
                        for (const auto& unit : now["units"]) if (unit["player"] == false && unit["count"].get<int>() > 0) cell = unit["cell"];
                        reply = fight.use_ability_at("fire_pots", {{"target", cell}});
                        check(reply.at("ok"), "A zone is laid through use_ability_at");
                        bool placed = false;
                        for (const auto& event : reply["events"])
                            placed |= event["type"] == "zone_placed" && event["kind"] == "fire" && event["cells"].size() == 1
                                      && event["ability_name"] == "Fire Pots";
                        check(placed, "The reply carries the zone_placed event");
                        const auto& zones = reply["state"]["zones"];
                        check(zones.size() == 1 && zones[0]["cells"][0] == cell && zones[0]["side"] == "player"
                              && zones[0]["owner"] == now["active"] && zones[0]["rounds_left"] == 3 && zones[0]["damage"] == 5
                              && zones[0]["on_start"] == true, "The snapshot draws the zone: its hexes, owner, rounds and damage");
                        for (const auto& unit : reply["state"]["units"])
                            if (unit["key"] == now["active"])
                                for (const auto& ability : unit["ability_list"])
                                    if (ability["id"] == "fire_pots") check(ability["spent"] == true, "Spent for the battle");
                        zoned = true;
                        fight.acknowledge(reply["ticket"]);
                        check(!fight.use_ability_at("fire_pots", {{"target", cell}}).at("ok"), "Not twice");
                        continue;
                    }
                    if (now["player_turn"] == true && challenge.is_object() && zoned && !marked && challenge["usable"] == true) {
                        check(challenge["attack"] == "strike" && !challenge["strike_from"].empty(), "An attack ability lists where it strikes from");
                        const Json first = challenge["strike_from"][0];
                        reply = fight.use_ability_at("challenge", {{"target", first["target"]}, {"from", first["from"][0]}});
                        check(reply.at("ok"), "An attack with riders through use_ability_at, from a chosen hex");
                        bool mark = false, slowed = false, struck = false;
                        for (const auto& event : reply["events"]) {
                            mark |= event["type"] == "status" && event["condition"] == "marked" && event["target"] == now["active"];
                            slowed |= event["type"] == "status" && event["condition"] == "slowed";
                            struck |= event["type"] == "attack" && event["unit"] == now["active"];
                        }
                        check(struck && mark && slowed, "The blow, then its riders: a mark (its marker named) and slowed");
                        for (const auto& unit : reply["state"]["units"])
                            if (unit["cell"] == first["target"] && unit["count"].get<int>() > 0) {
                                bool listed = false;
                                for (const auto& c : unit["conditions"]) listed |= c == "slowed";
                                check(listed && unit["marked_by"] == now["active"], "The snapshot shows its conditions and its marker");
                            }
                        marked = true;
                        fight.acknowledge(reply["ticket"]);
                        continue;
                    }
                    reply = fight.command("ai");
                    check(reply.at("ok"), "The AI plays a battle with control abilities");
                    for (const auto& event : reply["events"])
                        setOff |= event["type"] == "zone" && event["kind"] == "fire" && event["unit"].get<std::string>()[0] == 'e'
                                  && event["damage"] == 5;
                    fight.acknowledge(reply["ticket"]);
                }
                check(zoned && marked && setOff, "A zone set off on the enemy, and a mark landed, through the session");
            }

            // The army rule (ArmyRule): seven slots, two of them for a character or a stack.
            auto fits = [&](int stacks, int specials) {
                Json army = Json::array();
                for (int i = 0; i < stacks; ++i) army.push_back({{"id", "woad_runner"}, {"count", 5}});
                const Json who[] = {{{"class", "fx_defender"}, {"level", 1}}, {{"id", "drest"}, {"level", 1}, {"companion", true}},
                                    {{"class", "fx_booster"}, {"level", 1}}};
                for (int i = 0; i < specials; ++i) army.push_back(who[i]);
                // As the player's army, and as the guards.
                const bool asPlayer = CombatSession().start(classData, army, {{"guards", {{{"id", "grey_wolf"}, {"count", 1}}}}}).at("ok");
                const bool asGuards = CombatSession().start(classData, {{{"id", "woad_runner"}, {"count", 5}}}, {{"guards", army}}).at("ok");
                check(asPlayer == asGuards, "Both sides follow the same army rule");
                return asPlayer;
            };
            check(fits(7, 0) && fits(6, 1) && fits(5, 2), "7+0, 6+1 and 5+2 are legal armies");
            check(!fits(6, 2) && !fits(8, 0) && !fits(5, 3), "6+2, 8+0 and 5+3 are refused");
            CombatSession errors;
            auto refused = errors.start(classData, {{{"id", "woad_runner"}, {"count", 5}}, {{"class", "fx_defender"}, {"level", 2}}},
                                        {{"guards", {{{"id", "grey_wolf"}, {"count", 1}}}}});
            check(!refused.at("ok") && refused["error"] == "Shieldbearer at level 2 needs a path: Bulwark or Rallier.",
                  "A class character without its branch is refused, and the error says which, in names");
            refused = errors.start(argv[1], {{{"id", "woad_runner"}, {"count", 5}}, {{"class", "no_such_class"}, {"level", 1}}},
                                   {{"guards", {{{"id", "grey_wolf"}, {"count", 1}}}}});
            check(!refused.at("ok") && refused["error"].get<std::string>().find("Unknown special character class") != std::string::npos,
                  "An unknown class is refused");

            // ── Hotseat: two humans, one machine (encounter "control") ───────────────────────────
            auto distance = [](const Json& a, const Json& b) {
                const int dq = a[0].get<int>() - b[0].get<int>(), dr = a[1].get<int>() - b[1].get<int>();
                return (std::abs(dq) + std::abs(dr) + std::abs(dq + dr)) / 2;
            };
            auto unitByKey = [](const Json& state, const std::string& key) -> Json {
                for (const auto& u : state["units"]) if (u["key"] == key) return u;
                throw std::runtime_error("No unit with key " + key);
            };
            auto freeIn = [](const Json& state, const Json& zone, const Json& truth) -> Json {
                // A zone hex no unit really stands on (`truth`: a snapshot that shows every unit where it is).
                for (auto it = zone.rbegin(); it != zone.rend(); ++it) {
                    bool taken = false;
                    for (const auto& u : truth["units"]) taken |= u["cell"] == *it;
                    for (const auto& u : state["units"]) taken |= u["cell"] == *it;
                    if (!taken) return *it;
                }
                throw std::runtime_error("No free deployment hex");
            };
            const Json band = {{{"id", "woad_runner"}, {"count", 20}}, {{"id", "cruth_slinger"}, {"count", 10}},
                               {{"class", "fx_displacer"}, {"level", 2}, {"branches", {"grappler"}}}};
            {   // Default control: exactly the battle there always was.
                CombatSession plain;
                auto reply = plain.start(classData, band, {{"guards", band}, {"seed", 3}, {"layout", "skirmish_13x7"}});
                check(reply.at("ok"), "A battle without \"control\" starts");
                const Json first = reply["state"];
                check(first["hotseat"] == false && first["control"] == Json({{"player", "human"}, {"enemy", "ai"}})
                      && first["deploying_side"] == "player" && first["skirmish"].is_null(), "Default control: the enemy is the AI's");
                for (const auto& u : first["units"]) check(u["hidden"] == false, "Nothing is hidden against the AI");
                check(!first["reachable"].empty(), "The opening snapshot shows the first stack's reach, as before");
                plain.acknowledge(reply["ticket"]);
                check(plain.command("defend", 0, 0, 0, 0, "enemy")["error"] == "The enemy is commanded by the AI.",
                      "Against the AI nobody orders the enemy side");
                check(!plain.set_auto("enemy", true).at("ok") && plain.set_auto("player", true).at("ok"), "Only the human side has an auto-battle");
                plain.set_auto("player", false);
                bool refusedOnEnemyTurn = false, aiOnPlayerTurn = false;
                for (int turn = 0; turn < 40 && plain.snapshot()["result"] == "ongoing"; ++turn) {
                    const Json state = plain.snapshot();
                    if (state["active_side"] == "enemy" && state["mad_turn"] == false) {
                        check(state["player_turn"] == false && state["human_turn"] == false && state["ai_turn"] == true,
                              "An AI side's turn is the caller's to play with \"ai\"");
                        check(plain.command("defend")["error"] == "It is the enemy's turn.", "Orders on the enemy's turn are refused as before");
                        refusedOnEnemyTurn = true;
                    } else aiOnPlayerTurn = true;
                    reply = plain.command("ai");   // accepted on anyone's turn (the client's own auto-battle), deployment included
                    check(reply.at("ok"), "\"ai\" plays any turn against the AI, as it always did");
                    plain.acknowledge(reply["ticket"]);
                }
                check(refusedOnEnemyTurn && aiOnPlayerTurn, "Both sides' turns came up in the default battle");
            }
            {
                CombatSession hot;
                const Json humans = {{"player", "human"}, {"enemy", "human"}};
                check(!hot.start(classData, band, {{"guards", band}, {"control", {{"player", "ai"}}}}).at("ok")
                      && !hot.start(classData, band, {{"guards", band}, {"control", {{"enemy", "robot"}}}}).at("ok"),
                      "Control is human for the player side, human or ai for the enemy side");
                auto reply = hot.start(classData, band, {{"guards", band}, {"seed", 3}, {"layout", "skirmish_13x7"}, {"control", humans}});
                check(reply.at("ok"), "A hotseat battle starts");
                const Json opening = reply["state"];   // nobody has deployed: every unit is where it starts
                check(opening["hotseat"] == true && opening["control"] == humans && opening["deploying"] == true
                      && opening["deploying_side"] == "player", "Hotseat: the player side deploys first");
                for (const auto& u : opening["units"])
                    check(u["hidden"] == (u["side"] == "enemy"), "While the player side deploys, the enemy side is veiled");
                check(opening["reachable"].empty() && opening["attackable"].empty() && opening["previews"].empty()
                      && opening["active_abilities"].empty(), "A veiled deployment shows no reach, targets or forecasts");
                hot.acknowledge(reply["ticket"]);
                check(!hot.command("defend").at("ok") && !hot.command("ai").at("ok") && !hot.use_ability("shove", 0, 0).at("ok")
                      && !hot.command_route("move", Json::array({{1, 1}})).at("ok") && hot.snapshot()["deploying"] == true,
                      "No battle order before both sides have deployed");
                const Json e0 = unitByKey(opening, "e0")["cell"], p0 = unitByKey(opening, "p0")["cell"];
                const Json enemyZone = [&] {   // the enemy zone is the player zone's mirror image (13 wide)
                    Json zone = Json::array();
                    for (const auto& cell : opening["deploy_zone"]) {
                        const int q = cell[0].get<int>(), row = cell[1].get<int>() + (q - (q & 1)) / 2, col = 12 - q;
                        zone.push_back({col, row - (col - (col & 1)) / 2});
                    }
                    return zone;
                }();
                const Json enemySpot = freeIn(opening, enemyZone, opening);
                check(hot.command("place_unit", enemySpot[0], enemySpot[1], e0[0], e0[1], "enemy")["error"] == "It is the player's deployment.",
                      "The enemy side cannot deploy during the player's deployment");
                check(!hot.command("place_unit", enemySpot[0], enemySpot[1], e0[0], e0[1]).at("ok"),
                      "The deploying side cannot move the other side's stacks");
                const Json playerSpot = freeIn(opening, opening["deploy_zone"], opening);
                reply = hot.command("place_unit", playerSpot[0], playerSpot[1], p0[0], p0[1], "player");
                check(reply.at("ok") && unitByKey(reply["state"], "p0")["cell"] == playerSpot, "The player side places a stack in its zone");
                hot.acknowledge(reply["ticket"]);
                reply = hot.command("deploy_done", 0, 0, 0, 0, "player");
                check(reply.at("ok") && reply["state"]["deploying"] == true && reply["state"]["deploying_side"] == "enemy"
                      && reply["state"]["deploy_zone"] != opening["deploy_zone"], "Then the enemy side deploys, in its own zone");
                for (const auto& cell : reply["state"]["deploy_zone"])
                    check(std::find(enemyZone.begin(), enemyZone.end(), cell) != enemyZone.end(), "The enemy's deploy zone is the enemy zone");
                const Json veiled = unitByKey(reply["state"], "p0");
                check(veiled["hidden"] == true && veiled["cell"] == p0 && veiled["cell"] != playerSpot,
                      "The enemy's deployment does not show where the player side put its stacks");
                check(unitByKey(reply["state"], "e0")["hidden"] == false && reply["state"]["reachable"].empty()
                      && reply["state"]["previews"].empty(), "The deploying side sees its own stacks, and still no forecasts");
                hot.acknowledge(reply["ticket"]);
                check(hot.command("place_unit", p0[0], p0[1], playerSpot[0], playerSpot[1], "player")["error"] == "It is the enemy's deployment.",
                      "The player side cannot deploy during the enemy's deployment");
                check(hot.command("place_barricade", 3, 0)["error"] == "Only the player side builds fieldworks.",
                      "Fieldworks are the player side's");
                check(!hot.command("place_unit", playerSpot[0], playerSpot[1], e0[0], e0[1], "enemy").at("ok"),
                      "The enemy side deploys only in its own zone");
                reply = hot.command("place_unit", enemySpot[0], enemySpot[1], e0[0], e0[1], "enemy");
                check(reply.at("ok") && unitByKey(reply["state"], "e0")["cell"] == enemySpot, "The enemy side places a stack in its zone");
                hot.acknowledge(reply["ticket"]);
                reply = hot.command("deploy_done", 0, 0, 0, 0, "enemy");
                check(reply.at("ok") && reply["state"]["deploying"] == false && reply["state"]["deploying_side"] == "", "Both deployed: the battle begins");
                for (const auto& u : reply["state"]["units"]) check(u["hidden"] == false, "Nothing is hidden once the battle begins");
                check(unitByKey(reply["state"], "p0")["cell"] == playerSpot && unitByKey(reply["state"], "e0")["cell"] == enemySpot,
                      "Both deployments stand");
                hot.acknowledge(reply["ticket"]);
                check(!hot.command("place_unit", p0[0], p0[1], playerSpot[0], playerSpot[1]).at("ok"), "No placement once the battle has begun");

                // Each side orders its own stacks on its own turns; the script walks at the
                // nearest foe, strikes what it can, and uses an ability when one is usable.
                int orders[2] = {0, 0}, abilities[2] = {0, 0}, refusals[2] = {0, 0};
                bool autoOn = false;
                for (int turn = 0; turn < 600; ++turn) {
                    const Json state = hot.snapshot();
                    if (state["result"] != "ongoing") break;
                    const std::string side = state["active_side"], other = side == "player" ? "enemy" : "player";
                    const int who = side == "player" ? 0 : 1;
                    check(state["actions_side"] == side && state["active"].get<std::string>()[0] == side[0],
                          "The snapshot says whose turn and whose actions");
                    check(state["player_turn"] == (side == "player" && state["human_turn"] == true), "player_turn keeps its meaning");
                    if (autoOn && side == "enemy") {
                        check(state["ai_turn"] == true, "A side on auto-battle is played with \"ai\"");
                        reply = hot.command("ai");
                        check(reply.at("ok"), "\"ai\" plays the side that asked for auto-battle");
                        hot.acknowledge(reply["ticket"]);
                        continue;
                    }
                    check(state["human_turn"] == true && state["ai_turn"] == false, "A human side's turn waits for its human");
                    check(hot.command("defend", 0, 0, 0, 0, other)["error"] == "It is the " + side + "'s turn.",
                          "An order from the side whose turn it is not is refused");
                    check(!hot.use_ability("shove", 0, 0, other).at("ok") && !hot.command_route("move", Json::array({{0, 0}}), 0, 0, other).at("ok"),
                          "So are its abilities and routes");
                    check(hot.command("ai")["error"] == "It is the " + side + "'s turn, and auto-battle is off for that side.",
                          "\"ai\" does not play a human's turn unasked");
                    ++refusals[who];
                    Json usable = nullptr;
                    for (const auto& a : state["active_abilities"]) {
                        check(a["side"] == side, "Every listed ability is the active side's");
                        if (a["usable"] == true && abilities[who] < 2) usable = a;
                    }
                    for (const auto& p : state["previews"]) check(p["side"] == side, "Every forecast is the active side's");
                    if (!usable.is_null()) {
                        reply = hot.use_ability(usable["id"], usable["targets"][0][0], usable["targets"][0][1], side);
                        abilities[who] += reply.at("ok").get<bool>();
                    } else if (!state["attackable"].empty()) {
                        reply = hot.command("attack", state["attackable"][0][0], state["attackable"][0][1], 0, 0, side);
                    } else if (!state["reachable"].empty()) {
                        Json best = state["reachable"][0];
                        int bestDistance = 1000;
                        for (const auto& cell : state["reachable"])
                            for (const auto& u : state["units"])
                                if (u["side"] == other && u["count"].get<int>() > 0 && distance(cell, u["cell"]) < bestDistance) {
                                    bestDistance = distance(cell, u["cell"]);
                                    best = cell;
                                }
                        reply = hot.command("move", best[0], best[1], 0, 0, side);
                    } else reply = hot.command("defend", 0, 0, 0, 0, side);
                    check(reply.at("ok"), "A side's own order on its own turn is accepted");
                    ++orders[who];
                    hot.acknowledge(reply["ticket"]);
                    if (!autoOn && orders[0] >= 6 && orders[1] >= 6 && abilities[0] > 0 && abilities[1] > 0) {
                        // The enemy's human asks for auto-battle: only that side's turns become the AI's.
                        const Json asked = hot.set_auto("enemy", true);
                        check(asked.at("ok") && asked["state"]["auto"] == Json({{"player", false}, {"enemy", true}}), "Auto-battle is asked for per side");
                        autoOn = true;
                    }
                }
                const Json done = hot.snapshot();
                check(done["result"] == "victory" || done["result"] == "defeat", "The scripted hotseat battle is fought to a result");
                check(orders[0] >= 6 && orders[1] >= 6 && refusals[0] > 0 && refusals[1] > 0, "Both humans gave orders on their own turns");
                check(abilities[0] > 0 && abilities[1] > 0, "Both sides used an ability through use_ability");
                check(autoOn, "The enemy side went to auto-battle part way");
                // The result screen's numbers, per side.
                const std::string winner = done["result"] == "victory" ? "player" : "enemy", loser = winner == "player" ? "enemy" : "player";
                const Json& sides = done["battle"]["sides"];
                check(done["battle"]["winner"] == winner, "The battle names its winner");
                for (const char* name : {"player", "enemy"})
                    check(sides[name]["stacks"] == 2 && sides[name]["characters"] == 1 && sides[name]["troops"] == 30, "Each side brought two stacks and a character");
                check(sides[loser]["stacks_lost"] == 2 && sides[loser]["characters_fallen"] == 1 && sides[loser]["troops_lost"] == 30
                      && sides[loser]["fallen"].size() == 1, "The loser lost everything");
                check(sides[winner]["stacks_lost"].get<int>() + sides[winner]["characters_fallen"].get<int>() < 3, "The winner kept something");
                int dead = 0;
                for (const auto& u : done["units"]) dead += u["side"] == winner && u["count"].get<int>() <= 0;
                check(dead == sides[winner]["stacks_lost"].get<int>() + sides[winner]["characters_fallen"].get<int>(),
                      "Stacks lost and characters fallen count the dead");

                // Giving up: the player side retreats; the enemy side concedes.
                CombatSession quit;
                reply = quit.start(classData, band, {{"guards", band}, {"seed", 3}, {"control", humans}});
                quit.acknowledge(reply["ticket"]);
                reply = quit.command("retreat", 0, 0, 0, 0, "enemy");
                check(reply.at("ok") && reply["state"]["result"] == "victory" && reply["state"]["conceded"] == "enemy"
                      && reply["state"]["battle"]["winner"] == "player", "The enemy human concedes: the player side wins");
            }

            // ── Battle skirmish: catalogue, army check, start ────────────────────────────────────
            {
                CombatSession setup;
                const Json cat = setup.skirmish_catalog(classData);
                // Prices are the data's, read from the files and never written here: units.json is the game's own.
                const Json unitFile = Json::parse(std::ifstream(classData + "/units.json"));
                auto unitGold = [&unitFile](const std::string& id) -> int {
                    for (const auto& unit : unitFile["units"]) if (unit["id"] == id) return unit.value("skirmishGold", unit["cost"]["Gold"].get<int>());
                    throw std::runtime_error("No unit " + id + " in units.json");
                };
                check(cat.at("ok") && cat["rule"]["slots"] == 7 && cat["rule"]["max_specials"] == 2, "The catalogue carries the army rule");
                bool cruths = false, symmachy = false, wide = false, field = false;
                for (const auto& faction : cat["factions"]) {
                    check(faction["id"] != "companion" && faction["id"] != "" && !faction["units"].empty(), "Only factions with troops are offered");
                    if (faction["id"] == "cruths") {
                        cruths = true;
                        bool defender = false;
                        for (const auto& cls : faction["classes"])
                            defender |= cls["id"] == "fx_defender" && cls["cost_gold_by_level"] == Json({600, 660, 720, 780, 840})
                                        && cls["tree"][1]["choice"].size() == 2 && !cls["tree"][0]["abilities"][0]["name"].get<std::string>().empty();
                        check(defender, "A class lists its price per level and what its tree gives");
                        check(faction["units"][0]["id"] == "woad_runner" && faction["units"][0]["cost_gold"] == unitGold("woad_runner"), "Troops come with their gold price");
                    }
                    symmachy |= faction["id"] == "symmachy";
                }
                for (const auto& layout : cat["layouts"]) {
                    wide |= layout["id"] == "skirmish_13x7" && layout["width"] == 13 && layout["height"] == 7 && layout["symmetric"] == true;
                    field |= layout["id"] == "field" && layout["symmetric"] == true;
                }
                check(cruths && symmachy && wide && field && !cat["budgets"].empty(), "Cruths and Symmachy, the layouts and the budgets are listed");
                check(!setup.skirmish_catalog(classData + "/nowhere").at("ok"), "A missing data dir is an error, not a crash");

                // What scripts/run_godot.sh stages for Godot (godot/content/data) is enough for the catalogue,
                // and the game's own abilities, classes and layouts load from there.
                const fs::path content = fs::temp_directory_path() / "umm_bridge_content";
                fs::remove_all(content);
                fs::create_directories(content);
                for (const char* name : {"units", "spells", "buildings", "items", "hero_tree", "campaign", "combat_tips",
                                         "combat_layouts", "world", "abilities", "sc_classes"})
                    if (fs::exists(fs::path(data) / (std::string(name) + ".json")))
                        fs::copy_file(fs::path(data) / (std::string(name) + ".json"), content / (std::string(name) + ".json"));
                const Json shipped = setup.skirmish_catalog(content.string());
                if (!shipped.at("ok")) throw std::runtime_error("The shipped data does not load for the skirmish catalogue: " + shipped.value("error", std::string{}));
                size_t shippedClasses = 0;
                for (const auto& faction : shipped["factions"]) shippedClasses += faction["classes"].size();
                check(!fs::exists(content / "sc_classes.json") || shippedClasses > 0, "The game's classes reach the catalogue from the Godot content dir");
                fs::remove_all(content);

                const Json first = {{{"id", "woad_runner"}, {"count", 20}}, {{"id", "cruth_slinger"}, {"count", 10}},
                                    {{"class", "fx_defender"}, {"level", 2}, {"branches", {"bulwark"}}}};
                const Json second = {{{"id", "levy_spearman"}, {"count", 20}}, {{"id", "desert_archer"}, {"count", 10}}};
                const int cost = 20 * unitGold("woad_runner") + 10 * unitGold("cruth_slinger") + 660;   // 660: the fixture's defender at level 2
                const int costSecond = 20 * unitGold("levy_spearman") + 10 * unitGold("desert_archer");
                const int purse = std::max(cost, costSecond) + 100;   // pays for either army, whatever the troops cost
                Json verdict = setup.skirmish_check(classData, first, purse);
                check(verdict == Json({{"ok", true}, {"cost", cost}, {"left", purse - cost}, {"error", ""}, {"detail", ""}}), "skirmish_check prices an army");
                Json open = first;
                open[2].erase("branches");
                verdict = setup.skirmish_check(classData, open, purse);
                check(verdict["ok"] == false && verdict["error"] == "Shieldbearer at level 2 needs a path: Bulwark or Rallier."
                      && verdict["detail"] == "class 'fx_defender': level 2 needs a branch: bulwark or rallier",
                      "A refusal reads in names for the player and keeps the ids in \"detail\"");

                // skirmish_suggest: the computer's army comes from the engine, passes the check, and varies with the seed.
                std::set<std::string> suggested;
                for (int seed = 1; seed <= 12; ++seed) {
                    const Json made = setup.skirmish_suggest(classData, "symmachy", 3500, static_cast<uint32_t>(seed));
                    check(made.at("ok") && made["error"] == "" && !made["army"].empty(), "A suggested army is offered");
                    const Json judged = setup.skirmish_check(classData, made["army"], 3500);
                    int cheapest = 0;
                    for (const auto& entry : made["army"])
                        if (!entry.contains("class")) {
                            const int gold = unitGold(entry["id"].get<std::string>());
                            cheapest = cheapest ? std::min(cheapest, gold) : gold;
                        }
                    check(judged.at("ok") && judged["cost"] == made["cost"] && judged["left"] == made["left"] && made["left"].get<int>() >= 0
                          && made["left"].get<int>() < cheapest, "The suggested army passes skirmish_check and spends the gold");
                    int characters = 0;
                    for (const auto& entry : made["army"]) {
                        if (entry.contains("class")) { ++characters; check(entry["level"] >= 1 && entry["branches"].is_array(), "Suggested characters include a path"); }
                        else check(entry["count"].get<int>() >= 1 && !entry["id"].get<std::string>().empty(), "Suggested stacks are {id, count}");
                    }
                    check(characters <= 2 && made["army"].size() <= 7, "The suggested army keeps the army rule");
                    check(made == setup.skirmish_suggest(classData, "symmachy", 3500, static_cast<uint32_t>(seed)), "The same seed gives the same army");
                    suggested.insert(made["army"].dump());
                }
                check(suggested.size() >= 6, "Another seed, another army");
                const Json nobody = setup.skirmish_suggest(classData, "no_such_faction", 3500, 1);
                check(nobody["ok"] == false && nobody["army"].empty() && !nobody["error"].get<std::string>().empty(), "An unknown faction gets no army, and a reason");
                check(!setup.skirmish_suggest(classData + "/nowhere", "cruths", 3500, 1).at("ok"), "A missing data dir is an error for skirmish_suggest too");
                {   // A suggested army fights: the AI's opponent can be started as it is.
                    CombatSession made;
                    const Json a = setup.skirmish_suggest(classData, "cruths", 3500, 3)["army"], b = setup.skirmish_suggest(classData, "symmachy", 3500, 4)["army"];
                    check(made.skirmish_start(classData, a, b, {{"layout", "skirmish_13x7"}, {"seed", 2}, {"budget", 3500}}).at("ok"), "Two suggested armies start a skirmish");
                }
                verdict = setup.skirmish_check(classData, first, cost - 100);
                check(verdict["ok"] == false && verdict["cost"] == cost && verdict["left"] == -100 && !verdict["error"].get<std::string>().empty(),
                      "An army over the budget is refused, with its cost");
                verdict = setup.skirmish_check(classData, Json::array(), purse);
                check(verdict["ok"] == false && verdict["left"] == purse && !verdict["error"].get<std::string>().empty(), "No army is not an army");
                Json crowd = first;
                crowd.push_back({{"class", "fx_booster"}, {"level", 1}});
                crowd.push_back({{"class", "fx_displacer"}, {"level", 1}});
                check(setup.skirmish_check(classData, crowd, 99999)["error"] == "An army has at most 2 special characters.", "The army rule speaks through the check");
                check(setup.skirmish_check(classData, Json::array({{{"id", "woad_runner"}, {"count", 5}}, {{"id", "ushari"}, {"level", 1}, {"companion", true}}}), 99999)
                          ["error"].get<std::string>().find("not for hire") != std::string::npos, "Campaign companions are not for hire");

                CombatSession battle;
                // One gold short of the dearer army: the other one still fits, so the refusal names the right army.
                const Json& dear = cost >= costSecond ? first : second;
                const Json& cheap = cost >= costSecond ? second : first;
                const int short1 = std::max(cost, costSecond) - 1;
                auto reply = battle.skirmish_start(classData, dear, cheap, {{"layout", "skirmish_13x7"}, {"seed", 5}, {"budget", short1}});
                check(!reply.at("ok") && reply["error"].get<std::string>().rfind("First army: ", 0) == 0, "A skirmish refuses an army over its budget");
                reply = battle.skirmish_start(classData, cheap, dear, {{"budget", short1}});
                check(!reply.at("ok") && reply["error"].get<std::string>().rfind("Second army: ", 0) == 0, "…and says which army");
                check(!battle.skirmish_start(classData, first, second, {{"layout", "nowhere"}}).at("ok"), "An unknown layout is refused");
                reply = battle.skirmish_start(classData, first, second, {{"layout", "skirmish_13x7"}, {"seed", 5}, {"budget", purse}});
                check(reply.at("ok") && reply["state"]["layout"] == "skirmish_13x7" && reply["state"]["hotseat"] == false, "A skirmish against the AI starts");
                check(reply["state"]["skirmish"] == Json({{"swap_sides", false}, {"first_army", "player"}, {"second_army", "enemy"}, {"budget", purse},
                                                          {"cost", {{"first", cost}, {"second", costSecond}}}}),
                      "The snapshot says how the skirmish was set up");
                check(unitByKey(reply["state"], "p0")["id"] == "woad_runner" && unitByKey(reply["state"], "e0")["id"] == "levy_spearman",
                      "The first army starts in the player zone");
                {   // An aura in a unit's ability list says what it gives and whom.
                    Json guard = Json::object();
                    const Json bearer = unitByKey(reply["state"], "p2");
                    for (const auto& ability : bearer["ability_list"]) {
                        if (ability["id"] == "guard_aura") guard = ability;
                        else check(ability["kind"] == "aura" || !ability.contains("aura"), "Only auras carry aura details");
                    }
                    check(guard.value("kind", "") == "aura" && guard["aura"] == Json({{"attack", 0}, {"defense", 2}, {"speed", 0}, {"damage_pct", 0},
                                                                                     {"radius", 1}, {"affects", "friends"}}),
                          "An aura's entry carries {attack, defense, speed, damage_pct, radius, affects}");
                }
                // Ties between the armies: the snapshot says whose they are this round and next, and they change hands.
                Json ties = reply["state"]["ties"];
                check((ties["this_round"] == "player" || ties["this_round"] == "enemy") && ties["next_round"] != ties["this_round"]
                      && (ties["next_round"] == "player" || ties["next_round"] == "enemy"), "The snapshot says which side holds ties this round and next");
                bool handed = false;
                for (int turn = 0; turn < 600 && reply["state"]["result"] == "ongoing"; ++turn) {
                    battle.acknowledge(reply["ticket"]);
                    const int round = reply["state"]["round"].get<int>();
                    reply = battle.command("ai");
                    check(reply.at("ok"), "The skirmish plays");
                    if (reply["state"]["round"].get<int>() == round + 1) {
                        check(reply["state"]["ties"]["this_round"] == ties["next_round"] && reply["state"]["ties"]["next_round"] == ties["this_round"],
                              "Ties change hands every round, as the snapshot said they would");
                        handed = true;
                    }
                    ties = reply["state"]["ties"];
                }
                check(handed, "The skirmish lasted into a second round");
                const Json& ended = reply["state"];
                check(ended["result"] == "victory" || ended["result"] == "defeat", "The skirmish ends");
                const std::string lost = ended["result"] == "victory" ? "enemy" : "player";
                const Json& tally = ended["battle"]["sides"];
                check(tally["player"]["stacks"] == 2 && tally["player"]["characters"] == 1 && tally["enemy"]["stacks"] == 2 && tally["enemy"]["characters"] == 0
                      && tally[lost]["stacks_lost"] == tally[lost]["stacks"] && tally[lost]["characters_fallen"] == tally[lost]["characters"],
                      "The result reports stacks lost and characters fallen per side");
                battle.acknowledge(reply["ticket"]);
                // swap_sides: the first army in the enemy zone; control passes through.
                reply = battle.skirmish_start(classData, first, second, {{"layout", "skirmish_13x7"}, {"seed", 5}, {"swap_sides", true},
                                                                         {"control", {{"player", "human"}, {"enemy", "human"}}}});
                check(reply.at("ok") && reply["state"]["skirmish"]["first_army"] == "enemy" && reply["state"]["skirmish"]["second_army"] == "player"
                      && unitByKey(reply["state"], "e0")["id"] == "woad_runner" && unitByKey(reply["state"], "p0")["id"] == "levy_spearman"
                      && unitByKey(reply["state"], "e2")["sc_class"] == "fx_defender", "swap_sides puts the first army in the enemy zone");
                check(reply["state"]["hotseat"] == true && reply["state"]["deploying_side"] == "player", "A hotseat skirmish opens with the player side's deployment");
            }
            {   // The game's own classes through the bridge, the AI ordering both sides: the army the Godot
                // skirmish smoke fields (a Tarian on the Shield Leap path, a Coedwr) uses its active abilities:
                // the Tarian's at-will Challenge, about once a battle or more.
                // Nothing here is a price: the purse is the smallest of the catalogue's budgets that leaves
                // at least 40% of itself for troops beside the two characters, and the troops are what it buys.
                CombatSession setup;
                const Json shippedCat = setup.skirmish_catalog(data);
                if (!shippedCat.at("ok")) throw std::runtime_error("The shipped catalogue does not load: " + shippedCat.value("error", std::string{}));
                auto shippedPrice = [&shippedCat](const std::string& id, int level) -> int {   // level 0: a troop
                    for (const auto& faction : shippedCat["factions"]) {
                        for (const auto& unit : faction["units"]) if (level == 0 && unit["id"] == id) return unit["cost_gold"].get<int>();
                        for (const auto& cls : faction["classes"]) if (level > 0 && cls["id"] == id) return cls["cost_gold_by_level"].at(level - 1).get<int>();
                    }
                    throw std::runtime_error("The shipped catalogue has no price for " + id);
                };
                const int characters = shippedPrice("cruth_defender", 2) + shippedPrice("cruth_booster", 1);
                int purse = 0;
                for (const auto& gold : shippedCat["budgets"])
                    if (characters * 10 <= gold.get<int>() * 6 && (purse == 0 || gold.get<int>() < purse)) purse = gold.get<int>();
                if (purse == 0) throw std::runtime_error("No catalogue budget pays for a Tarian at level 2, a Coedwr and troops (" + std::to_string(characters) + " gold of characters)");
                const int runners = (purse - characters) * 6 / 10 / shippedPrice("woad_runner", 0);
                const int slingers = (purse - characters - runners * shippedPrice("woad_runner", 0)) / shippedPrice("cruth_slinger", 0);
                check(runners >= 1 && slingers >= 1, "The purse buys both kinds of troops beside the characters");
                const Json mineShipped = {{{"id", "woad_runner"}, {"count", runners}}, {{"id", "cruth_slinger"}, {"count", slingers}},
                                          {{"class", "cruth_defender"}, {"level", 2}, {"branches", {"shield_leap"}}},
                                          {{"class", "cruth_booster"}, {"level", 1}}};
                const Json priced = setup.skirmish_check(data, mineShipped, purse);
                if (!priced.at("ok")) throw std::runtime_error("The shipped army is refused: " + priced.value("detail", std::string{}));
                int challenges = 0, leaps = 0, battles = 0;
                for (int seed = 1; seed <= 4; ++seed) {
                    const Json foe = setup.skirmish_suggest(data, "cruths", purse, static_cast<uint32_t>(seed));
                    check(foe.at("ok"), "The shipped data suggests an army");
                    CombatSession fight;
                    auto reply = fight.skirmish_start(data, mineShipped, foe["army"], {{"layout", "skirmish_13x7"}, {"seed", seed}, {"budget", purse}});
                    if (!reply.at("ok")) throw std::runtime_error("A skirmish with the game's own classes does not start: " + reply.value("error", std::string{}));
                    for (int turn = 0; turn < 600 && reply["state"]["result"] == "ongoing"; ++turn) {
                        fight.acknowledge(reply["ticket"]);
                        reply = fight.command("ai");
                        for (const auto& event : reply["events"]) {
                            if (event["type"] != "ability") continue;
                            challenges += event.value("ability", std::string{}) == "challenge";
                            leaps += event.value("ability", std::string{}) == "shield_leap";
                        }
                    }
                    ++battles;
                }
                std::cerr << "  Tarian through the bridge: " << challenges << " challenges, " << leaps << " shield leaps in " << battles << " battles\n";
                check(challenges >= battles, "Through the bridge, the AI uses the Tarian's Challenge in skirmish battles (about once a battle or more)");
                // Not checked: the combat AI casts no once-a-battle power with a swap or a zone yet
                // (0 Shield Leaps and 0 Bramble Rings in these 4 battles on 2026-11-17); the line above reports it.
            }
            fs::remove_all(dir);
        }

        {   // The hall: hire a class character at a town, its wage and morale in the snapshot, into battle, saved.
            namespace fs = std::filesystem;
            const std::string dir = (fs::temp_directory_path() / "umm_bridge_hall").string();
            fs::create_directories(dir);
            for (const auto& entry : fs::directory_iterator(argv[1]))
                if (entry.is_regular_file()) fs::copy_file(entry.path(), dir / entry.path().filename(), fs::copy_options::overwrite_existing);
            Json buildings = Json::parse(std::ifstream(std::string(argv[1]) + "/buildings.json"));
            for (auto& b : buildings["buildings"])
                if (b.value("id", "") == "champions_hearth") {   // the Cruths' hall, free and standing alone here
                    b["hiresSpecials"] = true;
                    b["cost"] = Json::object();
                    b["requires"] = Json::array();
                }
            std::ofstream(dir + "/buildings.json") << buildings.dump();
            WorldMap field;
            field.clear(5);
            field.placeObject({{-4, 0}, ObjType::Town, "West Hold", 1, ""});
            field.placeObject({{4, 0}, ObjType::Town, "East Hold", 3, ""});
            field.setSkirmishSides({{{-4, 0}, "cruths"}, {{4, 0}, "symmachy"}});
            check(!field.saveJson(dir + "/versus.json"), "Hall map written");
            AdventureBridge war;
            auto snap = war.start_skirmish(dir + "/versus.json", dir, "", 5, {{"control", {"human", "human"}}});
            check(snap.at("ok"), "The hall skirmish starts");
            check(!war.hall_offer(-4, 0).at("ok"), "No hall before it is built");
            check(snap["max_stacks"] == ArmyRule::SLOTS, "A skirmish hero carries seven troop stacks with no character");
            auto built = war.build(-4, 0, "champions_hearth");
            Json hall;
            for (const auto& town : built["towns"]) if (town["cell"] == Json::array({-4, 0})) hall = town.value("hall", Json());
            check(hall.is_array() && hall.size() == 2, "The town with a hall lists its two classes");
            auto offer = war.hall_offer(-4, 0);
            bool listed = false;
            for (const auto& o : offer["hall"])
                listed |= o["id"] == "cruth_defender" && o["state"] == "available" && o["price"]["Gold"].get<int>() > 0
                          && o["wage"]["Gold"].get<int>() > 0 && o["blocker"] == "";
            check(offer.at("ok") && listed, "hall_offer gives the price, the wage and the state");
            check(!war.revive_sc(-4, 0, "cruth_defender").at("ok"), "Nothing to revive");
            auto hired = war.hire_sc(-4, 0, "cruth_defender");
            check(hired.at("ok"), "hire_sc hires at the hall");
            bool shown = false;
            for (const auto& sc : hired["specials"])
                shown |= sc["id"] == "cruth_defender" && sc["class"] == true && sc["morale_pct"] == 100 && sc["unpaid"] == 0
                         && sc["wage"]["Gold"].get<int>() > 0 && sc["field_level"] == 1;
            check(shown && hired["max_stacks"] == ArmyRule::SLOTS - 1, "The snapshot shows the character's wage and morale; a slot is taken");
            check(!war.hire_sc(-4, 0, "cruth_defender").at("ok"), "One of each class");
            Json fighters = hired["army"];
            for (const auto& c : hired["battle_companions"]) fighters.push_back(c);
            check(hired["battle_companions"].size() == 1 && hired["battle_companions"][0]["class"] == "cruth_defender"
                  && hired["battle_companions"][0].contains("morale_cut"), "The battle companion is a class character");
            CombatSession fight;
            check(fight.start(dir, fighters, {{"guards", {{{"id", "grey_wolf"}, {"count", 2}}}}}).at("ok"),
                  "CombatSession takes the hired character as the bridge gives it");
            check(war.save(dir + "/hall.save.json", Json::object()).at("ok"), "The hall skirmish saves");
            AdventureBridge again;
            auto loaded = again.load(dir + "/hall.save.json");
            bool kept = false;
            for (const auto& sc : loaded["specials"]) kept |= sc["id"] == "cruth_defender" && sc["class"] == true;
            check(loaded.at("ok") && kept && loaded["max_stacks"] == ArmyRule::SLOTS - 1, "The hired character survives save and load");
            fs::remove_all(dir);
        }

        CombatSession invalid;
        check(!invalid.start(argv[1], {{{"id", "not_a_unit"}, {"count", 1}}}, guards).at("ok"), "Invalid registry references rejected");
        check(!invalid.start(argv[1], Json::array(), guards).at("ok"), "Empty army rejected");
        std::cout << "Combat bridge tests: PASS\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Combat bridge tests: FAIL: " << error.what() << '\n';
        return 1;
    }
}
