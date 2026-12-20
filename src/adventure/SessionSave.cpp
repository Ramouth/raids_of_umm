// SessionSave.cpp — save/load for AdventureSession.
//
// A save names the files the session started from (map, data, encounters,
// triggers, seed); loading replays start() and then applies what changed
// during play. Saves are only taken between actions, never mid-battle.
// Version 2 adds the story flags and the map's level cap and its stats;
// version 1 saves still load (no flags, cap 10). Later optional fields (older
// saves load without them): a stack's "bitten" (rabies) and "opened" tiles,
// "shown_tips", "campaign_map", a departed companion's "waiting". The story
// queue not yet shown travels inside "scenario" (older saves: only its scenes).
// The first side's state sits at the top level, as it always has; a session
// with more sides adds "sides" (the others, in order, in the same keys plus
// "faction" and "treasury", and their "roster") and "active_side"; a town a
// side settled there carries its "roster". A skirmish adds "versus": true (the
// load replays startSkirmish(), whose sides the map names); "active_side" is
// then the turn position within the day, and a side whose hero is off the map
// or which is out of the war carries "hero_beaten" / "defeated" (only when true),
// and every side its "played_by" ("human" | "ai"; a save without it loads with the
// start's default). A skirmish may be saved while one side's attack on another
// waits to be fought (the computer's on a human): "pending" names the cell and
// the attacker's strength as the battle was joined. No other battle is saved.
// A skirmish whose recruit pools defend capped carries its "pool_cap" ("week" |
// "week_t3" | "off"; without it: "none", all of the pool).
// The hall (optional, older saves have none): a class character's "branches"
// (riding or at the hall), a side's "hall" (characters back at it: "fell",
// "ready_on") and its "hall_ledger" (what the hall has cost and seen).
#include "AdventureSession.h"
#include <stdexcept>

using Json = Scenario::Json;

namespace {

Json cellJson(const HexCoord& c) { return Json::array({c.q, c.r}); }
HexCoord cellFrom(const Json& j) { return {j.at(0).get<int>(), j.at(1).get<int>()}; }

Json poolJson(const ResourcePool& p) { return Json(std::vector<int>(p.amounts.begin(), p.amounts.end())); }
ResourcePool poolFrom(const Json& j) {
    ResourcePool p;
    for (int i = 0; i < RESOURCE_COUNT && i < (int)j.size(); ++i) p.amounts[i] = j.at(i).get<int>();
    return p;
}

Json stacksJson(const std::vector<AdventureSession::Stack>& stacks) {
    Json out = Json::array();
    for (const auto& s : stacks) {
        out.push_back({{"id", s.id}, {"count", s.count}});
        if (s.bitten) out.back()["bitten"] = true;   // omitted when false
    }
    return out;
}
std::vector<AdventureSession::Stack> stacksFrom(const Json& j) {
    std::vector<AdventureSession::Stack> out;
    for (const auto& s : j) out.push_back({s.value("id", ""), s.value("count", 0), s.value("bitten", false)});
    return out;
}

} // namespace

Json AdventureSession::saveState() const {
    if (!m_startArgs) return nullptr;
    Json control = Json::array();
    for (const auto& [c, ctrl] : m_control) control.push_back({c.q, c.r, ctrl.ownerFaction});
    Json towns = Json::array();
    for (const auto& [c, t] : m_towns) {
        Json pool = Json::object();
        for (const auto& [id, n] : t.recruitPool) pool[id] = n;
        Json built = Json::array();
        for (const auto& id : t.buildings) built.push_back(id);
        towns.push_back({{"cell", cellJson(c)}, {"pool", pool}, {"buildings", built}, {"built_on", t.builtOnDay}, {"last_built", t.lastBuilt}});
        if (!t.roster.empty()) towns.back()["roster"] = t.roster;   // settled by a side: only with several sides
    }
    Json encounters = Json::array();
    Json encounterArmies = Json::array();
    for (const auto& [c, e] : m_encounters) {
        encounters.push_back(cellJson(c));
        encounterArmies.push_back({{"cell", cellJson(c)}, {"army", Json::parse(e.guardsJson)}});
    }
    Json finds = Json::array();
    for (const auto& [c, f] : m_mineFinds) finds.push_back({c.q, c.r, static_cast<int>(f)});
    Json ruled = Json::array();
    for (const auto& c : m_ruledOut) ruled.push_back(cellJson(c));
    Json garrisons = Json::array();
    for (const auto& [c, g] : m_garrisons) if (!g.empty()) garrisons.push_back({{"cell", cellJson(c)}, {"army", stacksJson(g)}});
    Json rivals = Json::array();
    for (const auto& r : m_rivals)
        rivals.push_back({{"id", r.id}, {"name", r.name}, {"pos", cellJson(r.pos)}, {"home", cellJson(r.home)},
                          {"army", stacksJson(r.army)}, {"start_power", r.startPower}, {"alive", r.alive},
                          {"hunt", r.hunts}});
    Json pickups = Json::array();
    for (const auto& [c, p] : m_pickups) pickups.push_back(cellJson(c));
    Json siteWeeks = Json::array();
    for (const auto& [c, w] : m_siteWeek) siteWeeks.push_back({c.q, c.r, w});
    Json opened = Json::array();
    for (const auto& c : m_opened) opened.push_back(cellJson(c));
    Json out = {
        {"version", 2},
        {"flags", m_flags},
        {"shown_tips", Json(std::vector<std::string>(m_shownTips.begin(), m_shownTips.end()))},
        {"campaign_map", m_campaignMap},
        {"pickups", pickups}, {"site_weeks", siteWeeks},
        {"auto_battles", m_autoBattles},
        {"opened", opened},
        {"start", {{"map", m_startArgs->map}, {"data", m_startArgs->data}, {"encounters", m_startArgs->encounters},
                   {"triggers", m_startArgs->triggers}, {"seed", m_startArgs->seed}}},
        {"day", day()},
        {"rival_treasury", poolJson(m_turns.faction(Faction::AI).treasury)},
        {"control", control}, {"towns", towns},
        {"encounters", encounters}, {"encounter_armies", encounterArmies}, {"finds", finds},
        {"won", m_won}, {"lost", m_lost}, {"lost_reason", m_lostReason},
        {"ruled_out", ruled},
        {"garrisons", garrisons}, {"rivals", rivals},
        {"scenario", m_scenario.saveState()},
    };
    out.update(sideJson(m_sides.front()));   // the first side at the top level: the layout older saves have
    out.erase("faction");
    out["level_cap"]["cap"] = m_levelCap;
    if (sideCount() > 1) {
        Json others = Json::array();
        for (int i = 1; i < sideCount(); ++i) {
            others.push_back(sideJson(m_sides[i]));
            others.back()["roster"] = m_sides[i].roster;
        }
        out["sides"] = others;
        out["active_side"] = m_active;
    }
    if (m_versus) out["versus"] = true;
    if (m_poolCap != PoolCap::None) out["pool_cap"] = POOL_CAP_NAMES[static_cast<int>(m_poolCap)];
    if (m_versus && m_pending && pendingDefender() >= 0)
        out["pending"] = {{"cell", cellJson(*m_pending)}, {"attacker_power", m_pendingPower}};
    return out;
}

Json AdventureSession::sideJson(const Side& side) const {
    const int index = static_cast<int>(&side - m_sides.data());
    Json explored = Json::array();
    for (const auto& c : side.explored) explored.push_back(cellJson(c));
    Json specials = Json::array();
    for (const auto& sc : side.specials) {
        specials.push_back({{"id", sc.id}, {"level", sc.level}, {"xp", sc.xp}, {"unpaid", sc.unpaidDays},
                            {"wounded_until", sc.woundedUntil},
                            {"stationed", sc.stationed ? cellJson(*sc.stationed) : Json(nullptr)}});
        if (!sc.branches.empty()) specials.back()["branches"] = sc.branches;
    }
    Json hall = Json::array();
    for (const auto& sc : side.hall)
        hall.push_back({{"id", sc.id}, {"level", sc.level}, {"xp", sc.xp}, {"branches", sc.branches},
                        {"fell", sc.fell}, {"ready_on", sc.readyOn}});
    const Side::HallLedger& books = side.hallLedger;
    const Json ledger = {{"hired", books.hired}, {"revived", books.revived}, {"fell", books.fell}, {"left", books.left},
                         {"unpaid_days", books.unpaidDays}, {"hire_cost", poolJson(books.hireCost)},
                         {"wage_cost", poolJson(books.wageCost)}, {"revive_cost", poolJson(books.reviveCost)}};
    Json departed = Json::array();
    for (const auto& sc : side.departedSpecials)
        departed.push_back({{"id", sc.id}, {"name", sc.name}, {"title", sc.title},
                           {"level", sc.level}, {"xp", sc.xp}, {"unpaid", sc.unpaidDays},
                           {"wounded_until", sc.woundedUntil}, {"waiting", sc.waiting}});
    Json visited = Json::array();
    for (const auto& c : side.visitedOnce) visited.push_back(cellJson(c));
    Json out = {
        {"faction", side.faction},
        {"treasury", poolJson(m_turns.faction(side.faction).treasury)},
        {"hero", cellJson(side.hero.pos)}, {"moves", side.moves},
        {"army", stacksJson(army(index))},
        {"explored", explored},
        {"items", Json(std::vector<std::string>(side.items.begin(), side.items.end()))},
        {"equipped", Json(side.equipped)},
        {"item_day", side.itemDay}, {"map_power", side.mapPower},
        {"specials", specials}, {"departed_specials", departed},
        {"level_cap", {{"reached_day", side.capReachedDay}, {"xp_lost", side.xpLostToCap}}},
        {"fieldwork_stock", side.fieldworkStock},
        {"visited_once", visited}, {"stables_week", side.stablesWeek},
        {"hero_progress", {side.heroProgress.level, side.heroProgress.xp}},
        {"path", side.path}, {"learned", Json(side.learned)},
    };
    if (!side.hall.empty()) out["hall"] = hall;
    if (books.hired || books.revived || books.fell || books.left || books.unpaidDays) out["hall_ledger"] = ledger;
    if (side.heroBeaten) out["hero_beaten"] = true;   // a skirmish only
    if (side.defeated)   out["defeated"] = true;
    if (m_versus)        out["played_by"] = side.ai ? "ai" : "human";
    if (m_versus) {
        Json camps = Json::array();
        for (const auto& c : sortedCells(side.campsSeen))
            camps.push_back({{"cell", cellJson(c)}, {"army", Json::parse(side.campsSeen.at(c))}});
        out["camps_seen"] = camps;
        Json heroes = Json::array();
        for (const auto& [who, seen] : side.heroesSeen)
        {
            Json army = Json::array();
            for (const auto& [id, count] : seen.army) army.push_back({{"id", id}, {"count", count}});
            heroes.push_back({{"side", who}, {"cell", cellJson(seen.pos)}, {"day", seen.day}, {"army", army}});
            if (seen.beaten) heroes.back()["beaten"] = true;
        }
        out["heroes_seen"] = heroes;
        Json sites = Json::array();
        for (const auto& c : sortedCells(side.sitesSeen)) {
            const auto& seen = side.sitesSeen.at(c);
            Json army = Json::array();
            for (const auto& [id, count] : seen.army) army.push_back({{"id", id}, {"count", count}});
            sites.push_back({{"cell", cellJson(c)}, {"day", seen.day}, {"faction", seen.faction}, {"army", army},
                             {"bonus", {seen.attack, seen.defense, seen.speed, seen.readiedShot}}});
        }
        out["sites_seen"] = sites;
    }
    return out;
}

// The active side as saved (the top level of a save, or one entry of "sides").
// Optional keys are the ones older saves lack.
void AdventureSession::loadSide(const Json& save) {
    coffers() = poolFrom(save.at("treasury"));
    cur().hero.pos = cellFrom(save.at("hero"));
    setArmy(stacksFrom(save.at("army")));
    cur().explored.clear();
    for (const auto& c : save.at("explored")) cur().explored.insert(cellFrom(c));
    cur().items.clear();
    for (const auto& id : save.at("items")) cur().items.insert(id.get<std::string>());
    cur().itemDay = save.value("item_day", -1);
    cur().mapPower = save.value("map_power", std::string{});
    cur().equipped.clear();
    if (save.contains("equipped"))
        for (const auto& [slot, id] : save.at("equipped").items()) cur().equipped[slot] = id.get<std::string>();
    // Pre-training saves can contain removed stat choices. Keep valid paths
    // and let the existing level-up UI request the new picks in order.
    auto restoreBranches = [&](Special& sc, const Json& saved) {
        const auto choices = saved.value("branches", std::vector<std::string>{});
        const auto* cls = classOf(sc.id);
        if (!cls || cls->baseDescriptions.empty()) { sc.branches = choices; return; }
        while (true) {
            const auto open = openChoice(sc);
            auto it = std::find_first_of(open.begin(), open.end(), choices.begin(), choices.end());
            if (it == open.end()) break;
            sc.branches.push_back(*it);
        }
    };
    cur().specials.clear();
    for (const auto& s : save.at("specials")) {
        Special* added = addSpecial(s.at("id").get<std::string>());   // as saved: no line, no limit
        if (!added) continue;                                          // no longer defined
        Special& sc = *added;
        sc.level = s.at("level").get<int>();
        sc.xp = s.at("xp").get<int>();
        sc.unpaidDays = s.at("unpaid").get<int>();
        sc.woundedUntil = s.value("wounded_until", 0);
        restoreBranches(sc, s);
        if (!s.at("stationed").is_null()) sc.stationed = cellFrom(s.at("stationed"));
    }
    cur().hall.clear();
    for (const auto& s : save.value("hall", Json::array())) {
        const SCClassDef* cls = classOf(s.at("id").get<std::string>());
        if (!cls) continue;                                            // no longer defined
        Special sc{cls->id, cls->name, cls->unit.title, s.at("level").get<int>(), s.at("xp").get<int>(), std::nullopt, 0};
        restoreBranches(sc, s);
        sc.fell = s.value("fell", false);
        sc.readyOn = s.value("ready_on", 0);
        cur().hall.push_back(sc);
    }
    cur().hallLedger = {};
    if (save.contains("hall_ledger")) {
        const Json& books = save.at("hall_ledger");
        Side::HallLedger& ledger = cur().hallLedger;
        ledger.hired = books.value("hired", 0);
        ledger.revived = books.value("revived", 0);
        ledger.fell = books.value("fell", 0);
        ledger.left = books.value("left", 0);
        ledger.unpaidDays = books.value("unpaid_days", 0);
        ledger.hireCost = poolFrom(books.value("hire_cost", Json::array()));
        ledger.wageCost = poolFrom(books.value("wage_cost", Json::array()));
        ledger.reviveCost = poolFrom(books.value("revive_cost", Json::array()));
    }
    cur().hero.stackRoom = stackRoom();          // the army was set before its characters were back
    cur().departedSpecials.clear();
    for (const auto& sc : save.value("departed_specials", Json::array())) {
        Special departed{sc.at("id"), sc.at("name"), sc.at("title"), sc.at("level"), sc.at("xp"),
                         std::nullopt, sc.value("unpaid", 0)};
        departed.woundedUntil = sc.value("wounded_until", 0);
        departed.waiting = sc.value("waiting", false);
        cur().departedSpecials.push_back(departed);
    }
    if (save.contains("visited_once")) {       // older saves predate sites
        for (const auto& c : save.at("visited_once")) cur().visitedOnce.insert(cellFrom(c));
        cur().stablesWeek = save.value("stables_week", 0);
    }
    if (save.contains("hero_progress")) {
        const Json& hp = save.at("hero_progress");
        cur().heroProgress = {hp.at(0).get<int>(), hp.at(1).get<int>()};
    }
    cur().fieldworkStock = save.value("fieldwork_stock", std::map<std::string, int>{});
    cur().path = save.value("path", std::string{});
    cur().learned = save.value("learned", std::vector<std::string>{});
    cur().levelUps.clear();
    const Json cap = save.value("level_cap", Json::object());
    cur().capReachedDay = cap.value("reached_day", -1);
    cur().xpLostToCap = cap.value("xp_lost", 0);
    cur().heroBeaten = save.value("hero_beaten", false);
    cur().defeated = save.value("defeated", false);
    if (save.contains("played_by")) cur().ai = save.at("played_by") == "ai";
    if (save.contains("camps_seen")) {         // else what the replayed start saw
        cur().campsSeen.clear();
        for (const auto& camp : save.at("camps_seen")) cur().campsSeen[cellFrom(camp.at("cell"))] = camp.at("army").dump();
        cur().heroesSeen.clear();
        for (const auto& seen : save.value("heroes_seen", Json::array())) {
            Side::Sighting sighting{cellFrom(seen.at("cell")), seen.at("day").get<int>(), {}, seen.value("beaten", false)};
            for (const auto& st : stacksFrom(seen.at("army"))) sighting.army.emplace_back(st.id, st.count);
            cur().heroesSeen[seen.at("side").get<int>()] = sighting;
        }
        cur().sitesSeen.clear();
        for (const auto& seen : save.value("sites_seen", Json::array())) {
            const Json bonus = seen.value("bonus", Json::array({0, 0, 0, false}));
            Side::SiteSighting sighting{seen.at("day").get<int>(), seen.at("faction").get<int>(), {},
                                        bonus.at(0).get<int>(), bonus.at(1).get<int>(), bonus.at(2).get<int>(), bonus.at(3).get<bool>()};
            for (const auto& st : stacksFrom(seen.at("army"))) sighting.army.emplace_back(st.id, st.count);
            cur().sitesSeen[cellFrom(seen.at("cell"))] = sighting;
        }
    }
}

void AdventureSession::loadSideMoves(const Json& save) {
    cur().movesMax = DEFAULT_MOVES + movesBonus();
    if (itemUsedToday() && cur().mapPower == "item_march") cur().movesMax += 2;
    cur().moves = save.at("moves").get<float>();
    recomputeVisibility();
}

std::optional<std::string> AdventureSession::loadState(const Json& save) {
    bool replayed = false;   // past this point a failure leaves a half-loaded session
    try {
        int version = save.value("version", 0);
        if (version != 1 && version != 2) return "Unsupported save version.";
        const Json& st = save.at("start");
        // The replay sees the saved flags, lore and cap, so flag-gated start triggers match.
        CampaignState replay;
        replay.flags = save.value("flags", Json::object());
        if (save.contains("scenario"))               // and the codex, so lore-gated ones do too
            for (const auto& l : save["scenario"].value("lore", Json::array()))
                replay.lore.emplace_back(l.at(0).get<std::string>(), l.at(1).get<std::string>());
        const Json cap = save.value("level_cap", Json::object());
        replay.levelCap = cap.value("cap", MAX_HERO_LEVEL);
        const bool versus = save.value("versus", false);
        SkirmishOptions options;
        if (save.contains("pool_cap")) {
            const auto cap = poolCapNamed(save.at("pool_cap").get<std::string>());
            if (!cap) throw std::runtime_error("no such pool cap");
            options.poolCap = *cap;
        }
        if (auto err = versus
                ? startSkirmish(st.at("map").get<std::string>(), st.at("data").get<std::string>(),
                                st.at("encounters").get<std::string>(), st.at("seed").get<uint32_t>(), options)
                : start(st.at("map").get<std::string>(), st.at("data").get<std::string>(),
                        st.at("encounters").get<std::string>(), st.at("seed").get<uint32_t>(),
                        st.at("triggers").get<std::string>(), replay))
            return err;
        replayed = true;
        m_scenario.drainStory();                       // the replayed intro is not news
        m_turns.setDay(save.at("day").get<int>());
        m_turns.faction(Faction::AI).treasury     = poolFrom(save.at("rival_treasury"));
        for (const auto& c : save.at("control")) {
            HexCoord cell{c.at(0).get<int>(), c.at(1).get<int>()};
            if (auto it = m_control.find(cell); it != m_control.end()) it->second.ownerFaction = c.at(2).get<int>();
        }
        for (auto& [c, t] : m_towns) t.recruitPool.clear();
        for (const auto& t : save.at("towns")) {
            TownState& town = m_towns[cellFrom(t.at("cell"))];
            for (const auto& [id, n] : t.at("pool").items()) town.recruitPool[id] = n.get<int>();
            if (t.contains("buildings")) {       // older saves keep the starting set
                town.buildings.clear();
                for (const auto& id : t.at("buildings")) town.buildings.insert(id.get<std::string>());
            }
            town.builtOnDay = t.value("built_on", 0);
            town.lastBuilt = t.value("last_built", std::string{});
            town.roster = t.value("roster", std::string{});
        }
        std::unordered_set<HexCoord> standing;
        for (const auto& c : save.at("encounters")) standing.insert(cellFrom(c));
        for (auto it = m_encounters.begin(); it != m_encounters.end();)
            it = standing.count(it->first) ? std::next(it) : m_encounters.erase(it);
        for (const auto& e : save.value("encounter_armies", Json::array()))
            if (auto it = m_encounters.find(cellFrom(e.at("cell"))); it != m_encounters.end())
                it->second.guardsJson = e.at("army").dump();
        m_mineFinds.clear();
        for (const auto& f : save.at("finds"))
            m_mineFinds[{f.at(0).get<int>(), f.at(1).get<int>()}] = static_cast<MineFind>(f.at(2).get<int>());
        m_won = save.at("won").get<bool>();
        m_lost = save.at("lost").get<bool>();
        m_lostReason = save.at("lost_reason").get<std::string>();
        m_ruledOut.clear();
        for (const auto& c : save.at("ruled_out")) m_ruledOut.insert(cellFrom(c));
        m_garrisons.clear();
        for (const auto& g : save.at("garrisons")) m_garrisons[cellFrom(g.at("cell"))] = stacksFrom(g.at("army"));
        m_rivals.clear();
        for (const auto& r : save.at("rivals"))
            m_rivals.push_back({r.at("id").get<int>(), r.at("name").get<std::string>(), cellFrom(r.at("pos")),
                                cellFrom(r.at("home")), stacksFrom(r.at("army")), r.at("start_power").get<double>(),
                                r.at("alive").get<bool>(), "", r.value("hunt", false)});
        if (save.contains("pickups")) {            // older saves predate sites
            std::unordered_set<HexCoord> left;
            for (const auto& c : save.at("pickups")) left.insert(cellFrom(c));
            for (auto it = m_pickups.begin(); it != m_pickups.end();)
                it = left.count(it->first) ? std::next(it) : m_pickups.erase(it);
            for (const auto& w : save.at("site_weeks")) m_siteWeek[{w.at(0).get<int>(), w.at(1).get<int>()}] = w.at(2).get<int>();
        }
        if (save.contains("opened")) {            // older saves keep what the replayed start opened
            m_opened.clear();
            for (const auto& c : save.at("opened")) m_opened.insert(cellFrom(c));
        }
        loadSide(save);   // the first side: the top level
        m_flags = save.value("flags", Json::object());
        seedRegalia();   // a save from before the regalia ledger
        const auto tips = save.value("shown_tips", std::vector<std::string>{});
        m_shownTips = {tips.begin(), tips.end()};
        m_campaignMap = save.value("campaign_map", std::string{});
        m_autoBattles = save.value("auto_battles", 0u);
        m_scenario.loadState(save.at("scenario"));   // with the story queue as it stood (not yet shown)
        m_pending.reset();
        m_pendingAmbush = false;
        loadSideMoves(save);
        int saved = 0;
        for (const auto& other : save.value("sides", Json::array())) {   // further sides, in their order
            ++saved;                                                      // a skirmish's stand already: the map names them
            const int index = versus ? (saved < sideCount() ? saved : -1)
                                     : addSide(cellFrom(other.at("hero")), other.value("roster", std::string(Side::DEFAULT_ROSTER)));
            if (index < 0 || m_sides[index].faction != other.at("faction").get<int>())
                throw std::runtime_error("a side does not fit the map");
            m_active = index;
            loadSide(other);
            loadSideMoves(other);
        }
        if (versus && saved + 1 != sideCount()) throw std::runtime_error("the save and the map disagree on the sides");
        const int active = save.value("active_side", 0);
        if (active < 0 || active >= sideCount()) throw std::runtime_error("no such active side");
        m_active = active;
        if (versus && save.contains("pending")) {      // one side's attack on another, not yet fought
            const HexCoord cell = cellFrom(save["pending"].at("cell"));
            if (enemyHeroAt(cell) < 0 && !sideHeld(cell)) throw std::runtime_error("the pending battle has no defender");
            m_pending = cell;
            m_pendingPower = save["pending"].value("attacker_power", 0.0);
        }
        return std::nullopt;
    } catch (const std::exception& e) {
        if (replayed) m_started = false;
        return std::string("Save file is damaged: ") + e.what();
    }
}
