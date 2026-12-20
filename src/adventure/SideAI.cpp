// SideAI.cpp — the computer's turn on the adventure map. The rules are in SideAI.h.
#include "SideAI.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace {

using Stack = AdventureSession::Stack;

const Side& mine(const AdventureSession& s) { return s.side(s.activeSide()); }

// The rules the active side plays by (SideAI::Rules).
const SideAI::Rules& rulesFor(const AdventureSession& s) { return SideAI::rulesOf(s.activeSide()); }

bool ownSite(const AdventureSession& s, const HexCoord& c) { return s.owner(c) == mine(s).faction; }

// A neutral camp as the side remembers it (empty = none it knows of).
std::vector<Stack> campAt(const AdventureSession& s, const HexCoord& c) {
    std::vector<Stack> army;
    if (const std::string* seen = s.campSeen(c))
        for (const auto& st : Scenario::Json::parse(*seen)) army.push_back({st.value("id", ""), st.value("count", 0)});
    return army;
}

using Defence = AdventureSession::BattleSide;

// An army as a sighting recorded it on `day`, with no commander's gifts, grown by
// STALE_DAY of its numbers for every day since (none if seen today).
Defence asDefence(const AdventureSession& s, const std::vector<std::pair<std::string, int>>& seen, int day) {
    const double grown = rulesFor(s).stale ? 1.0 + SideAI::STALE_DAY * std::max(0, s.day() - day) : 1.0;
    Defence out;
    for (const auto& [id, count] : seen) out.army.push_back({id, static_cast<int>(std::ceil(count * grown - 1e-9))});
    return out;
}

// Another side's hero as the side last saw it.
Defence asDefence(const AdventureSession& s, const Side::Sighting& seen) { return asDefence(s, seen.army, seen.day); }

// A site of another side as the side last saw it: its defenders and their bonus.
Defence asDefence(const AdventureSession& s, const Side::SiteSighting& seen) {
    Defence out = asDefence(s, seen.army, seen.day);
    out.bonus = {seen.attack, seen.defense, seen.speed, seen.readiedShot};
    return out;
}

bool beatsGuards(const AdventureSession& s, const std::vector<Stack>& guards) {
    const auto odds = SideAI::judge(s, guards);
    return odds.wins == SideAI::TRIALS && odds.worst >= SideAI::GUARD_KEEP;
}

bool beatsSide(const AdventureSession& s, const Defence& defence) {
    const auto odds = SideAI::judge(s, defence);
    if (s.week() >= SideAI::BOLD_WEEK) return odds.wins * 2 > SideAI::TRIALS;
    return odds.wins == SideAI::TRIALS && odds.kept >= SideAI::SIDE_KEEP;
}

// Other sides' heroes on the map and in sight (a beaten hero is off the map:
// nobody stands where it fell, as the side sees).
std::vector<int> heroesInSight(const AdventureSession& s) {
    std::vector<int> out;
    for (int i = 0; i < s.sideCount(); ++i) {
        const Side& other = s.side(i);
        if (i != s.activeSide() && !other.defeated && !other.heroBeaten && s.isVisible(other.hero.pos)) out.push_back(i);
    }
    return out;
}

bool isTown(const AdventureSession& s, const HexCoord& c) {
    const MapObjectDef* obj = s.map().objectAt(c);
    return obj && obj->type == ObjType::Town;
}

// The town of its own that a stronger enemy hero in sight could reach in a day.
std::optional<HexCoord> threatenedTown(const AdventureSession& s) {
    for (const auto& obj : s.map().objects()) {
        if (obj.type != ObjType::Town || !ownSite(s, obj.pos)) continue;
        for (int foe = 0; foe < s.sideCount(); ++foe) {
            const Side::Sighting* seen = foe == s.activeSide() || s.sideDefeated(foe) ? nullptr : s.heroSeen(foe);
            if (!seen || s.day() - seen->day > SideAI::THREAT_DAYS || seen->army.empty()) continue;
            if (seen->pos.distanceTo(obj.pos) > SideAI::THREAT_RANGE) continue;
            if (SideAI::judge(s, asDefence(s, *seen)).wins * 2 < SideAI::TRIALS) return obj.pos;
        }
    }
    return std::nullopt;
}

// Where another side's hero it would lose to in most rehearsals was seen, today
// or yesterday (THREAT_DAYS), as last seen (Rules::wary; none without it).
std::vector<HexCoord> dangers(const AdventureSession& s) {
    std::vector<HexCoord> out;
    if (!rulesFor(s).wary) return out;
    for (int foe = 0; foe < s.sideCount(); ++foe) {
        const Side::Sighting* seen = foe == s.activeSide() || s.sideDefeated(foe) ? nullptr : s.heroSeen(foe);
        if (!seen || s.day() - seen->day > SideAI::THREAT_DAYS || seen->army.empty()) continue;
        if (SideAI::judge(s, asDefence(s, *seen)).wins * 2 < SideAI::TRIALS) out.push_back(seen->pos);
    }
    return out;
}

// A route the hero is willing to ride: the session's, unless it passes the zone
// of a camp it has seen and does not clearly outmatch, or (but to a town of its
// own) steps nearer a danger() and within its day's ride (THREAT_RANGE).
struct Way { std::vector<HexCoord> path; float cost = 0; };
std::optional<Way> wayTo(const AdventureSession& s, const HexCoord& to) {
    Way way;
    way.path = s.route(to);
    if (way.path.empty()) return std::nullopt;
    for (const auto& c : way.path) {
        const auto camp = s.knownGuardZoneAt(c);
        if (!camp || *camp == to) continue;                           // its goal, or no camp it knows of
        if (!beatsGuards(s, campAt(s, *camp))) return std::nullopt;
    }
    if (!(isTown(s, to) && ownSite(s, to)))
        for (const auto& foe : dangers(s)) {
            const int now = s.heroPos().distanceTo(foe);
            for (const auto& c : way.path)
                if (c.distanceTo(foe) <= SideAI::THREAT_RANGE && c.distanceTo(foe) < now) return std::nullopt;
        }
    way.cost = s.routeCost(way.path);
    return way;
}

// The nearest of the candidates by route, each route's cost divided by the
// cell's pull (at least 1: how many times nearer it counts; the first in the
// list on a tie).
struct Choice { HexCoord cell; Way way; };
template <typename Pull>
std::optional<Choice> nearestBy(const AdventureSession& s, std::vector<HexCoord> cells, Pull pull) {
    const HexCoord from = s.heroPos();
    std::stable_sort(cells.begin(), cells.end(), [&](const HexCoord& a, const HexCoord& b) {
        return a.distanceTo(from) / pull(a) < b.distanceTo(from) / pull(b);
    });
    std::optional<Choice> best;
    double bestScore = 0;
    for (const auto& c : cells) {
        if (c == from) continue;
        // Every step costs half a point at least (a road): farther cells cannot be nearer by route.
        if (best && c.distanceTo(from) * 0.5 / pull(c) > bestScore) break;
        auto way = wayTo(s, c);
        if (!way) continue;
        const double score = way->cost / pull(c);
        if (!best || score < bestScore) { best = Choice{c, std::move(*way)}; bestScore = score; }
    }
    return best;
}

std::optional<Choice> nearest(const AdventureSession& s, std::vector<HexCoord> cells) {
    return nearestBy(s, std::move(cells), [](const HexCoord&) { return 1.0; });
}

// The roster's buildings the AI wants for their own sake, in its order.
int buildClass(const BuildingDef& b) {
    if (b.income > 0) return 0;
    if (!b.unlocks.empty()) return 1;
    if (b.hiresSpecials) return 2;
    if (b.growth > 0) return 3;
    if (b.attackBonus > 0 || b.readiedShot) return 4;
    return -1;
}

// `id` and its requirements not yet standing in the town, requirements first.
void chainOf(const AdventureSession& s, const TownState& town, const std::string& id,
             std::vector<const BuildingDef*>& chain, int depth = 0) {
    const BuildingDef* b = s.resources().building(id);
    if (!b || town.buildings.count(id) || depth > 16) return;
    if (std::find(chain.begin(), chain.end(), b) != chain.end()) return;
    for (const auto& need : b->requires) chainOf(s, town, need, chain, depth + 1);
    chain.push_back(b);
}

// Everything on offer at the sites it holds that a hero could recruit there,
// paid for or not: its army in waiting.
double waiting(const AdventureSession& s) {
    double out = 0;
    for (const auto& c : sortedCells(s.control())) {
        if (!ownSite(s, c)) continue;
        if (const TownState* t = s.town(c))
            for (const auto& [id, n] : t->recruitPool)
                if (n > 0 && s.canRecruitHere(c, id)) out += s.power({{id, n}});
    }
    return out;
}

// The hero's army is weak while what waits at its sites is worth more.
bool armyWeak(const AdventureSession& s) { return waiting(s) > s.power(s.army()); }

// The next building's cost (the first town that has one, in map order), less
// the gold that comes in before tomorrow's build.
ResourcePool buildingReserve(const AdventureSession& s) {
    for (const auto& obj : s.map().objects()) {
        if (obj.type != ObjType::Town || !ownSite(s, obj.pos)) continue;
        const std::string next = SideAI::nextBuilding(s, obj.pos);
        const BuildingDef* b = s.resources().building(next);
        if (!b) continue;
        ResourcePool keep = b->cost;
        keep[Resource::Gold] = std::max(0, keep[Resource::Gold] - s.dailyIncome()[Resource::Gold]);
        return keep;
    }
    return {};
}

// WAGE_DAYS of the wages of the characters riding with it.
ResourcePool wageReserve(const AdventureSession& s) {
    ResourcePool keep;
    const ResourcePool day = s.wagesPerDay();
    for (int i = 0; i < RESOURCE_COUNT; ++i) keep.amounts[i] = day.amounts[i] * SideAI::WAGE_DAYS;
    return keep;
}

// What recruiting keeps back: the wage reserve; and unless the army is weak, the building reserve.
ResourcePool reserve(const AdventureSession& s) { return wageReserve(s) + (armyWeak(s) ? ResourcePool{} : buildingReserve(s)); }

// The gold the market asks for `want` of `r` (0 = it sells none).
int priceOf(Resource r, int want) {
    if (want <= 0) return 0;
    int hi = 1;
    while (AdventureSession::tradeQuote(Resource::Gold, r, hi) < want)
        if ((hi *= 2) > (1 << 28)) return 0;
    int lo = hi / 2 + 1;
    while (lo < hi) {
        const int mid = lo + (hi - lo) / 2;
        if (AdventureSession::tradeQuote(Resource::Gold, r, mid) >= want) hi = mid; else lo = mid + 1;
    }
    return hi;
}

// What `n` times `cost` (a unit's, a building's) takes from `purse`: the gold,
// with whatever wood, stone, obsidian or crystal the purse lacks bought at the
// market (if `market`). The purchases are (resource, gold paid). gold < 0: it
// cannot be had.
struct Bill { int gold = -1; std::vector<std::pair<Resource, int>> buys; };
Bill billFor(const ResourcePool& cost, int n, const ResourcePool& purse, bool market) {
    Bill out;
    out.gold = n * cost[Resource::Gold];
    for (int i = 0; i < RESOURCE_COUNT; ++i) {
        const int lack = n * cost.amounts[i] - purse.amounts[i];
        if (i == static_cast<int>(Resource::Gold) || lack <= 0) continue;
        const int price = market ? priceOf(static_cast<Resource>(i), lack) : 0;
        if (price <= 0) return {};
        out.gold += price;
        out.buys.emplace_back(static_cast<Resource>(i), price);
    }
    if (out.gold > purse[Resource::Gold]) return {};
    return out;
}

// Makes the purchases of a bill; false if the market refused one.
bool buy(AdventureSession& s, const Bill& bill) {
    for (const auto& [what, gold] : bill.buys)
        if (!s.trade(Resource::Gold, what, gold).error.empty()) return false;
    return true;
}

// What the hero could recruit at a site of its own with the treasury less `keep`
// (the market making up what the purse lacks of other resources, if it holds
// one), strongest tier first: the troops in recruit()'s order, and the purchases
// that pay for them. `spare`: slots counted free beyond the hero's own (a stack
// it would leave behind).
struct Hire { std::vector<Stack> troops; std::vector<std::pair<Resource, int>> buys; };
Hire hiring(const AdventureSession& s, const HexCoord& site, const ResourcePool& keep, int spare = 0) {
    Hire out;
    const TownState* town = s.town(site);
    if (!town || !ownSite(s, site)) return out;
    ResourcePool purse = s.treasury();
    for (int i = 0; i < RESOURCE_COUNT; ++i) purse.amounts[i] = std::max(0, purse.amounts[i] - keep.amounts[i]);
    const bool market = s.hasMarket();
    std::set<std::string> riding;
    for (const auto& st : s.army()) riding.insert(st.id);
    const auto& units = s.resources().unitsByTier();
    for (auto it = units.rbegin(); it != units.rend(); ++it) {
        const UnitType* u = *it;
        const auto pool = town->recruitPool.find(u->id);
        if (pool == town->recruitPool.end() || pool->second <= 0 || !s.canRecruitHere(site, u->id)) continue;
        if (!riding.count(u->id) && static_cast<int>(riding.size()) >= s.stackRoom() + spare) continue;
        int lo = 0, hi = pool->second;               // the most it can have: the bill grows with the count
        while (lo < hi) {
            const int mid = lo + (hi - lo + 1) / 2;
            if (billFor(u->cost, mid, purse, market).gold >= 0) lo = mid; else hi = mid - 1;
        }
        if (lo <= 0) continue;
        const Bill bill = billFor(u->cost, lo, purse, market);
        purse[Resource::Gold] -= bill.gold;
        for (int i = 0; i < RESOURCE_COUNT; ++i)
            if (i != static_cast<int>(Resource::Gold)) purse.amounts[i] = std::max(0, purse.amounts[i] - u->cost.amounts[i] * lo);
        out.buys.insert(out.buys.end(), bill.buys.begin(), bill.buys.end());
        riding.insert(u->id);
        out.troops.push_back({u->id, lo});
    }
    return out;
}

std::vector<Stack> recruits(const AdventureSession& s, const HexCoord& site, const ResourcePool& keep) {
    return hiring(s, site, keep).troops;
}

// Recruits as hiring() planned them: the purchases first, then the troops. True if any rode.
bool hire(AdventureSession& s, const HexCoord& site, const Hire& plan) {
    Bill bill;
    bill.buys = plan.buys;
    buy(s, bill);
    bool hired = false;
    for (const auto& st : plan.troops) hired |= !s.recruit(site, st.id, st.count);
    return hired;
}

// The nearest site of its own, MUSTER_DAYS' ride away at most, where recruits it
// can pay for wait, worth MUSTER_SHARE of its army or more (anything at all, and
// at any distance, and with the whole purse, if it has no troops). Weak or not,
// the ride is reckoned with the building reserve kept: the building bought on
// the way does not leave the recruits unpaid and turn the hero back.
std::optional<Choice> musterGoal(const AdventureSession& s) {
    const double own = s.power(s.army());
    const ResourcePool keep = own > 0 ? buildingReserve(s) : ResourcePool{};
    std::vector<HexCoord> musters;
    for (const auto& c : sortedCells(s.control())) {
        if (!ownSite(s, c) || c == s.heroPos()) continue;
        const double worth = s.power(recruits(s, c, keep));
        if (worth > 0 && worth >= SideAI::MUSTER_SHARE * own) musters.push_back(c);
    }
    auto pick = nearest(s, musters);
    if (pick && own > 0 && pick->way.cost > SideAI::MUSTER_DAYS * s.movesMax()) return std::nullopt;
    return pick;
}

// Where each other living side set out (the map tells every player).
std::vector<HexCoord> enemyStarts(const AdventureSession& s) {
    std::vector<HexCoord> out;
    const auto& sides = s.map().skirmishSides();
    for (int i = 0; i < s.sideCount() && i < static_cast<int>(sides.size()); ++i)
        if (i != s.activeSide() && !s.sideDefeated(i)) out.push_back(sides[i].start);
    return out;
}

int distanceToAny(const HexCoord& c, const std::vector<HexCoord>& cells) {
    int best = 1 << 20;
    for (const auto& to : cells) best = std::min(best, c.distanceTo(to));
    return best;
}

// Known ground that borders the unknown: passable explored cells next to an
// unexplored one, not a camp it remembers nor a fight in sight.
std::vector<HexCoord> edge(const AdventureSession& s) {
    std::vector<HexCoord> out;
    for (const auto& c : sortedCells(s.explored())) {
        if (!s.passable(c) || s.campSeen(c) || (s.isVisible(c) && s.isEncounter(c))) continue;
        for (int d = 0; d < 6; ++d)
            if (const HexCoord nb = c.neighbor(d); s.map().tileAt(nb) && !s.isExplored(nb)) { out.push_back(c); break; }
    }
    return out;
}

// The living sides of which it knows no town: their start explored (and, if
// that is a town, not seen held by them since), and no town seen held by them since.
std::vector<int> lostTrack(const AdventureSession& s) {
    std::vector<int> out;
    const auto& sides = s.map().skirmishSides();
    for (int foe = 0; foe < s.sideCount() && foe < static_cast<int>(sides.size()); ++foe) {
        if (foe == s.activeSide() || s.sideDefeated(foe)) continue;
        if (!s.isExplored(sides[foe].start)) continue;
        bool known = false;
        for (const auto& [c, seen] : mine(s).sitesSeen) known |= isTown(s, c) && seen.faction == s.side(foe).faction;
        if (!known) out.push_back(foe);
    }
    return out;
}

// The finishing push: the towns of another side it remembers and beats as last
// seen (defenders and their bonus), if it also beats every other living side's hero as last seen (a hero
// it beat and has not seen since counts as beaten; one never seen leaves the push off).
std::vector<HexCoord> pushTargets(const AdventureSession& s) {
    for (int foe = 0; foe < s.sideCount(); ++foe) {
        if (foe == s.activeSide() || s.sideDefeated(foe)) continue;
        const Side::Sighting* seen = s.heroSeen(foe);
        if (seen && seen->beaten) continue;
        if (!seen || !beatsSide(s, asDefence(s, *seen))) return {};
    }
    std::vector<HexCoord> out;
    for (const auto& c : sortedCells(mine(s).sitesSeen)) {
        const Side::SiteSighting& seen = mine(s).sitesSeen.at(c);
        const int holder = s.sideOf(seen.faction);
        if (!isTown(s, c) || holder < 0 || s.sideDefeated(holder)) continue;
        if (beatsSide(s, asDefence(s, seen))) out.push_back(c);
    }
    return out;
}

// The stack to leave in the garrison here so that a recruit can ride: when every
// slot is taken, the weakest stack it carries, if the first recruit that would
// need a slot of its own (hiring()'s order) is worth more than it.
std::optional<Stack> makeRoom(const AdventureSession& s, const HexCoord& site, const ResourcePool& keep) {
    const auto army = s.army();
    if (static_cast<int>(army.size()) < s.stackRoom()) return std::nullopt;
    std::set<std::string> riding;
    for (const auto& st : army) riding.insert(st.id);
    const Stack* weakest = &army.front();
    for (const auto& st : army)
        if (s.power({st}) < s.power({*weakest})) weakest = &st;
    for (const auto& st : hiring(s, site, keep, 1).troops)
        if (!riding.count(st.id)) return s.power({st}) > s.power({*weakest}) ? std::optional<Stack>(*weakest) : std::nullopt;
    return std::nullopt;
}

// The first building of the order still to stand in a town of its own, with its
// missing requirements: their cost, payable or not.
ResourcePool wantedBuilding(const AdventureSession& s, const HexCoord& c) {
    ResourcePool total;
    const TownState* t = s.town(c);
    if (!t) return total;
    for (const auto& id : SideAI::buildOrder(s, s.townRoster(c))) {
        std::vector<const BuildingDef*> chain;
        chainOf(s, *t, id, chain);
        if (chain.empty()) continue;
        for (const BuildingDef* b : chain) total += b->cost;
        break;
    }
    return total;
}

// A material (not gold) it is short of and earns none of.
bool unearnedLack(const AdventureSession& s, const ResourcePool& lack) {
    const ResourcePool income = s.dailyIncome();
    for (int i = 0; i < RESOURCE_COUNT; ++i)
        if (i != static_cast<int>(Resource::Gold) && lack.amounts[i] > 0 && income.amounts[i] <= 0) return true;
    return false;
}

// How many times nearer a site counts as a goal: NEED_PULL for a mine whose
// income the side is short of, else 1.
double pullOf(const AdventureSession& s, const HexCoord& c, const ResourcePool& lack) {
    const auto ctrl = s.control().find(c);
    if (!rulesFor(s).needs || ctrl == s.control().end() || ctrl->second.objType == ObjType::Town) return 1.0;
    const ResourcePool yields = s.resources().mineIncome(ctrl->second.objType);
    for (int i = 0; i < RESOURCE_COUNT; ++i)
        if (yields.amounts[i] > 0 && lack.amounts[i] > 0) return SideAI::NEED_PULL;
    return 1.0;
}

// A site another side holds (as far as the side knows) whose hero it does not
// beat was seen within a day's ride of it in the last RETAKE_DAYS: taken, it
// would be taken back.
bool heldByStronger(const AdventureSession& s, const HexCoord& c) {
    if (!rulesFor(s).retake) return false;
    const Side::SiteSighting* known = s.isVisible(c) ? nullptr : s.siteSeen(c);
    const int holder = s.sideOf(s.isVisible(c) ? s.owner(c) : known ? known->faction : -1);
    if (holder < 0 || holder == s.activeSide() || s.sideDefeated(holder)) return false;
    const Side::Sighting* seen = s.heroSeen(holder);
    if (!seen || seen->beaten || s.day() - seen->day > SideAI::RETAKE_DAYS || seen->army.empty()) return false;
    if (seen->pos.distanceTo(c) > s.movesMax()) return false;
    return !beatsSide(s, asDefence(s, *seen));
}

// Mines, dwellings and towns not its own and not seen to be defended (out of
// sight: as last seen), nor held by another side whose stronger hero waits
// near; pickups in sight.
std::vector<HexCoord> prizes(const AdventureSession& s) {
    const int faction = mine(s).faction;
    std::vector<HexCoord> out;
    for (const auto& c : sortedCells(s.control())) {
        if (!s.isExplored(c)) continue;
        if (s.isVisible(c) && (s.owner(c) == faction || s.isEncounter(c))) continue;
        if (!s.isVisible(c) && s.siteSeen(c) && !s.siteSeen(c)->army.empty()) continue;   // last seen defended
        if (heldByStronger(s, c)) continue;
        out.push_back(c);
    }
    for (const auto& obj : s.map().objects())
        if ((obj.type == ObjType::Pickup || obj.type == ObjType::Artifact) && s.isVisible(obj.pos) && s.pickupAt(obj.pos))
            out.push_back(obj.pos);
    return out;
}

// What a pool is worth in gold: its gold, and the rest at the market's price
// (a resource the market does not sell: priceless, 1 << 28).
int goldWorth(const ResourcePool& pool) {
    int out = pool[Resource::Gold];
    for (int i = 0; i < RESOURCE_COUNT; ++i) {
        if (i == static_cast<int>(Resource::Gold) || pool.amounts[i] <= 0) continue;
        const int price = priceOf(static_cast<Resource>(i), pool.amounts[i]);
        out += price > 0 ? price : 1 << 28;
    }
    return out;
}

// The hall (SideAI.h): at a hall of its own its hero stands in, revive a fallen
// character that is ready, else hire the class with the most strength per gold
// (its price and a week's wage), if its army is not weak. Either only if the purse
// (the market making up what it lacks) holds the price, HALL_WEEKS of every wage
// after it and the building reserve. With every troop slot taken, the weakest
// stack stays in the garrison if the character is stronger. "" = nothing done.
std::string hallStep(AdventureSession& s, const HexCoord& here) {
    if (!s.hasHall(here)) return "";
    using Offer = AdventureSession::HallOffer;
    const Offer* pick = nullptr;
    double best = 0;
    const bool weak = armyWeak(s);
    const ResourcePool wages = s.wagesPerDay();
    const std::vector<Offer> offers = s.hallOffer(here);
    for (const Offer& o : offers) {
        const bool revive = o.state == Offer::State::Ready;
        if (!revive && (o.state != Offer::State::Available || weak)) continue;
        if (s.ridingCount() >= AdventureSession::MAX_RIDING) continue;
        ResourcePool need = o.price + buildingReserve(s);
        for (int i = 0; i < RESOURCE_COUNT; ++i) need.amounts[i] += 7 * SideAI::HALL_WEEKS * (wages.amounts[i] + o.wage.amounts[i]);
        if (billFor(need, 1, s.treasury(), s.hasMarket()).gold < 0) continue;
        const double score = (revive ? 1e9 : 0)       // a fallen one ready comes back first
                           + s.specialPower(o.id, o.level) / std::max(1, goldWorth(o.price) + 7 * goldWorth(o.wage));
        if (!pick || score > best) { pick = &o; best = score; }
    }
    if (!pick) return "";
    const Offer offer = *pick;
    const bool revive = offer.state == Offer::State::Ready;
    std::optional<Stack> left;
    const auto army = s.army();
    if (static_cast<int>(army.size()) > ArmyRule::stackRoom(s.ridingCount() + 1)) {   // no slot free: the weakest stays here
        const Stack* weakest = &army.front();
        for (const auto& st : army) if (s.power({st}) < s.power({*weakest})) weakest = &st;
        if (s.power({*weakest}) >= s.specialPower(offer.id, offer.level) || s.transfer(here, weakest->id, weakest->count, true))
            return "";
        left = *weakest;
    }
    const Bill bill = billFor(offer.price, 1, s.treasury(), s.hasMarket());
    if (bill.gold >= 0 && buy(s, bill) && !(revive ? s.reviveSpecial(here, offer.id) : s.hireSpecial(here, offer.id)))
        return (revive ? "revive " : "hire ") + offer.id;
    if (left) s.transfer(here, left->id, left->count, false);
    return "";
}

SideAI::Result ended(AdventureSession& s, SideAI::Result out) {
    const auto turn = s.endTurn();
    out.action = "end";
    out.status = turn.error.empty() ? SideAI::Status::TurnEnded
               : s.winner() >= 0   ? SideAI::Status::Over : SideAI::Status::TurnEnded;
    return out;
}

} // namespace

SideAI::Rules SideAI::rules;
std::map<int, SideAI::Rules> SideAI::sideRules;

const SideAI::Rules& SideAI::rulesOf(int side) {
    const auto it = sideRules.find(side);
    return it == sideRules.end() ? rules : it->second;
}

std::optional<SideAI::Rules> SideAI::policyNamed(const std::string& name) {
    std::vector<std::string> parts;
    for (size_t at = 0; at <= name.size();) {
        const size_t comma = std::min(name.find(',', at), name.size());
        parts.push_back(name.substr(at, comma - at));
        at = comma + 1;
    }
    Rules out;
    if (parts[0] == "noneeds") out.needs = false;
    else if (parts[0] == "base") out = {false, false, false, false, false, false, false};
    else if (parts[0] != "today") return std::nullopt;
    for (size_t i = 1; i < parts.size(); ++i) {
        const std::string& p = parts[i];
        if (p.size() < 2 || (p[0] != '-' && p[0] != '+')) return std::nullopt;
        const bool on = p[0] == '+';
        const std::string rule = p.substr(1);
        if (rule == "needs") out.needs = on;
        else if (rule == "market") out.market = on;
        else if (rule == "build_trade") out.buildTrade = on;
        else if (rule == "dwellings") out.dwellings = on;
        else if (rule == "stale") out.stale = on;
        else if (rule == "retake") out.retake = on;
        else if (rule == "wary") out.wary = on;
        else return std::nullopt;
    }
    return out;
}

SideAI::Odds SideAI::judge(const AdventureSession& s, const std::vector<Stack>& defenders) {
    AdventureSession::BattleSide guards;
    guards.army = defenders;
    return judge(s, guards);
}

SideAI::Odds SideAI::judge(const AdventureSession& s, const AdventureSession::BattleSide& defence) {
    AdventureSession::BattleSide mineSide, theirs;
    mineSide.army = s.army();
    mineSide.companions = s.battleCompanions();
    mineSide.bonus = s.armyBonus();
    theirs.army = defence.army;
    theirs.companions = defence.companions;
    theirs.bonus = defence.bonus;
    const auto& defenders = theirs.army;
    const double before = s.power(mineSide.army);
    if (mineSide.army.empty() || before <= 0) return {};
    if (defenders.empty() && theirs.companions.empty()) return {TRIALS, 1.0, 1.0};
    // The answer depends on the two armies and the seed alone, so it is kept
    // between calls: one march asks about the same camp many times.
    auto bonusKey = [](const ArmyBonus& b) {
        std::string items;
        for (const auto& id : b.itemPowers) items += "," + id;
        return std::to_string(b.attack) + "," + std::to_string(b.defense) + "," + std::to_string(b.speed) + "," + std::to_string(b.readiedShot) + items;
    };
    auto companionKey = [](const AdventureSession::Companion& c) {
        std::string k = "|" + c.id + "^" + std::to_string(c.level) + "%" + std::to_string(c.moraleCut);
        for (const auto& b : c.branches) k += "+" + b;
        return k;
    };
    std::string key = std::to_string(s.seed()) + "|" + bonusKey(mineSide.bonus);
    for (const auto& c : mineSide.companions) key += companionKey(c);
    for (const auto& st : mineSide.army) key += "|" + st.id + "*" + std::to_string(st.count);
    key += "|vs|" + bonusKey(theirs.bonus);
    for (const auto& c : theirs.companions) key += companionKey(c);
    for (const auto& st : defenders) key += "|" + st.id + "*" + std::to_string(st.count);
    for (const std::vector<Stack>* army : {static_cast<const std::vector<Stack>*>(&mineSide.army), &defenders})   // and what those ids mean in this session's data
        for (const auto& st : *army)
            if (const UnitType* u = s.resources().unit(st.id))
                key += "|" + std::to_string(u->hitPoints) + "/" + std::to_string(u->attack) + "/" + std::to_string(u->defense)
                     + "/" + std::to_string(u->minDamage) + "/" + std::to_string(u->maxDamage) + "/" + std::to_string(u->speed);
    static std::map<std::string, Odds> known;
    if (const auto it = known.find(key); it != known.end()) return it->second;
    uint32_t salt = 2166136261u;
    for (const char ch : key) salt = (salt ^ static_cast<unsigned char>(ch)) * 16777619u;
    Odds out;
    out.worst = 1.0;
    for (int i = 0; i < TRIALS; ++i) {
        const auto fight = s.trialBattle(mineSide, theirs, salt + static_cast<uint32_t>(i));
        const double kept = fight.attackerWon ? s.power(fight.attacker) / before : 0.0;
        out.worst = std::min(out.worst, kept);
        if (!fight.attackerWon) continue;
        ++out.wins;
        out.kept += kept / TRIALS;
    }
    if (known.size() > 20000) known.clear();
    known[key] = out;
    return out;
}

std::vector<std::string> SideAI::buildOrder(const AdventureSession& s, const std::string& roster) {
    std::vector<const BuildingDef*> wanted;
    for (const BuildingDef* b : s.resources().buildingsFor(roster))
        if (buildClass(*b) >= 0) wanted.push_back(b);
    auto key = [&](const BuildingDef* b) {
        switch (buildClass(*b)) {
            case 0:  return static_cast<double>(b->income);
            case 1:  { const UnitType* u = s.resources().unit(b->unlocks); return u ? static_cast<double>(u->tier) : 99.0; }
            case 3:  return b->growth;
            default: return static_cast<double>(b->cost[Resource::Gold]);
        }
    };
    std::stable_sort(wanted.begin(), wanted.end(), [&](const BuildingDef* a, const BuildingDef* b) {
        if (buildClass(*a) != buildClass(*b)) return buildClass(*a) < buildClass(*b);
        if (key(a) != key(b)) return key(a) < key(b);
        return a->id < b->id;
    });
    std::vector<std::string> out;
    for (const BuildingDef* b : wanted) out.push_back(b->id);
    return out;
}

std::string SideAI::nextBuilding(const AdventureSession& s, const HexCoord& town) {
    const TownState* t = s.town(town);
    if (!t || !isTown(s, town) || !ownSite(s, town)) return "";
    const ResourcePool income = s.dailyIncome();
    const ResourcePool& purse = s.treasury();
    const bool market = s.hasMarket();
    const int gold = static_cast<int>(Resource::Gold);
    std::string ordinary;
    for (const auto& id : buildOrder(s, s.townRoster(town))) {
        std::vector<const BuildingDef*> chain;
        chainOf(s, *t, id, chain);
        if (chain.empty()) continue;                 // stands already
        ResourcePool total;
        for (const BuildingDef* b : chain) total += b->cost;
        bool payable = true;                         // gold always comes; the rest must be held or earned (or bought)
        for (int i = 0; i < RESOURCE_COUNT; ++i)
            if (i != gold && total.amounts[i] > purse.amounts[i] && income.amounts[i] <= 0 && !(market && rulesFor(s).buildTrade))
                payable = false;
        // A dwelling whose troops cost a material it neither earns nor can buy: not
        // unless a week of them is paid beyond the building.
        for (const BuildingDef* b : chain) {
            const UnitType* u = rulesFor(s).dwellings && !market ? s.resources().unit(b->unlocks) : nullptr;
            for (int i = 0; u && i < RESOURCE_COUNT; ++i)
                if (i != gold && u->cost.amounts[i] > 0 && income.amounts[i] <= 0
                    && purse.amounts[i] - total.amounts[i] < u->cost.amounts[i] * u->weeklyGrowth)
                    payable = false;
        }
        if (payable) { ordinary = chain.front()->id; break; }   // the first of the chain: its own requirements stand
    }
    // Short of a material it earns none of: the marketplace first, if the purse
    // holds its materials, and the gold for it, for what it lacks and for the
    // building it would buy otherwise.
    if (rulesFor(s).market && !market) {
        const ResourcePool lack = shortfall(s);
        if (unearnedLack(s, lack)) {
            int price = 0;
            for (int i = 0; i < RESOURCE_COUNT; ++i)
                if (i != gold && lack.amounts[i] > 0 && income.amounts[i] <= 0) price += priceOf(static_cast<Resource>(i), lack.amounts[i]);
            if (const BuildingDef* next = s.resources().building(ordinary)) price += next->cost[Resource::Gold];
            for (const BuildingDef* b : s.resources().buildingsFor(s.townRoster(town))) {
                if (!b->market) continue;
                std::vector<const BuildingDef*> chain;
                chainOf(s, *t, b->id, chain);
                if (chain.empty()) break;
                ResourcePool total;
                for (const BuildingDef* c : chain) total += c->cost;
                bool held = total[Resource::Gold] + price <= purse[Resource::Gold];
                for (int i = 0; i < RESOURCE_COUNT; ++i) held &= i == gold || total.amounts[i] <= purse.amounts[i];
                if (held) return chain.front()->id;
                break;
            }
        }
    }
    return ordinary;
}

ResourcePool SideAI::shortfall(const AdventureSession& s) {
    ResourcePool want;
    for (const auto& c : sortedCells(s.control())) {
        if (!ownSite(s, c)) continue;
        if (const TownState* t = s.town(c))
            for (const auto& [id, n] : t->recruitPool)
                if (const UnitType* u = s.resources().unit(id); u && n > 0 && s.canRecruitHere(c, id))
                    for (int i = 0; i < RESOURCE_COUNT; ++i) want.amounts[i] += u->cost.amounts[i] * n;
        if (isTown(s, c)) want += wantedBuilding(s, c);
    }
    const ResourcePool income = s.dailyIncome();
    ResourcePool out;
    for (int i = 0; i < RESOURCE_COUNT; ++i)
        out.amounts[i] = std::max(0, want.amounts[i] - s.treasury().amounts[i] - 7 * income.amounts[i]);
    return out;
}

SideAI::Plan SideAI::plan(const AdventureSession& s) {
    if (!s.versus() || s.winner() >= 0 || mine(s).heroBeaten) return {};
    const HexCoord here = s.heroPos();
    const int faction = mine(s).faction;

    // attack: another side's army in sight that it outmatches; a hero with no troops is ridden down
    std::vector<HexCoord> prey;
    for (const int foe : heroesInSight(s)) {
        const HexCoord at = s.side(foe).hero.pos;
        if (!s.isEncounter(at) || beatsSide(s, s.defenceAt(at))) prey.push_back(at);
    }
    for (const auto& c : sortedCells(s.control())) {
        if (!s.isVisible(c) || s.owner(c) == faction || s.sideOf(s.owner(c)) < 0 || !s.isEncounter(c)) continue;
        if (beatsSide(s, s.defenceAt(c))) prey.push_back(c);
    }
    if (auto pick = nearest(s, prey)) return {"attack", pick->cell};

    // defend: a stronger enemy within a day of a town of its own
    if (const auto town = threatenedTown(s)) {
        if (*town == here) return {"hold", town};
        if (wayTo(s, *town)) return {"defend", town};
    }

    // supply: a mine of what it is short of, a day's ride away at most
    const ResourcePool lack = shortfall(s);
    const std::vector<HexCoord> open = prizes(s);
    auto pull = [&](const HexCoord& c) { return pullOf(s, c, lack); };
    if (rulesFor(s).needs) {
        std::vector<HexCoord> needed;
        for (const auto& c : open)
            if (pull(c) > 1.0) needed.push_back(c);
        if (auto pick = nearest(s, needed); pick && pick->way.cost <= s.movesMax()) return {"supply", pick->cell};
    }

    // muster: recruits worth the ride wait at a site of its own, near enough
    if (auto pick = musterGoal(s)) return {"muster", pick->cell};

    // push: clearly stronger than what it has seen of the enemy: for its town
    if (auto pick = nearest(s, pushTargets(s))) return {"push", pick->cell};

    // hunt: a living side none of whose towns it knows (no start unseen, none seen
    // held since) may hold one anywhere: any ground that borders the unknown
    // (where its hero was seen today or yesterday first, if it beats that army and the place is out of sight)
    const std::vector<HexCoord> frontier = edge(s);
    if (const auto lost = lostTrack(s); !lost.empty()) {
        std::vector<HexCoord> trail;
        for (const int foe : lost)
            if (const Side::Sighting* seen = s.heroSeen(foe); seen && !seen->beaten && s.day() - seen->day <= THREAT_DAYS && !s.isVisible(seen->pos)
                                                              && beatsSide(s, asDefence(s, *seen)))
                trail.push_back(seen->pos);
        if (auto pick = nearest(s, trail)) return {"hunt", pick->cell};
        if (auto pick = nearest(s, frontier)) return {"hunt", pick->cell};
    }

    // capture: mines, dwellings and towns not its own and not seen to be defended
    // (a mine of what it is short of counts nearer); pickups in sight
    if (auto pick = nearestBy(s, open, pull)) return {"capture", pick->cell};

    // clear: a camp it has seen and clearly outmatches
    std::vector<HexCoord> camps;
    for (const auto& c : sortedCells(mine(s).campsSeen))
        if (beatsGuards(s, campAt(s, c))) camps.push_back(c);
    if (auto pick = nearest(s, camps)) return {"clear", pick->cell};

    // explore: known ground that borders the unknown, a day's ride from its start
    // at most, on the way to an enemy start (at most EXPLORE_DETOUR longer than the
    // straight line), or within sight of a site it knows and does not hold
    const std::vector<HexCoord> starts = enemyStarts(s);
    const HexCoord home = static_cast<size_t>(s.activeSide()) < s.map().skirmishSides().size()
                        ? s.map().skirmishSides()[s.activeSide()].start : here;
    std::vector<HexCoord> sites;
    for (const auto& c : sortedCells(s.control()))
        if (s.isExplored(c) && s.owner(c) != faction) sites.push_back(c);
    auto worthSeeing = [&](const HexCoord& c) {
        if (c.distanceTo(home) <= s.movesMax()) return true;
        for (const auto& to : starts) {
            if (c.distanceTo(home) + c.distanceTo(to) <= home.distanceTo(to) * EXPLORE_DETOUR) return true;
        }
        return distanceToAny(c, sites) <= AdventureSession::SIGHT_RADIUS;
    };
    std::vector<HexCoord> ahead, nearHome;
    for (const auto& c : frontier) {
        if (worthSeeing(c)) ahead.push_back(c);
        if (c.distanceTo(home) <= s.movesMax() / 2) nearHome.push_back(c);
    }
    if (rulesFor(s).needs && unearnedLack(s, lack))       // short of a material it earns none of: a mine near home first
        if (auto pick = nearest(s, nearHome)) return {"explore", pick->cell};
    if (auto pick = nearest(s, ahead)) return {"explore", pick->cell};

    // advance: where another side set out, if it has never seen the place
    std::vector<HexCoord> unseen;
    for (const auto& c : starts)
        if (!s.isExplored(c)) unseen.push_back(c);
    if (auto pick = nearest(s, unseen)) return {"advance", pick->cell};

    // search: any ground that borders the unknown
    if (auto pick = nearest(s, frontier)) return {"search", pick->cell};

    // home
    std::vector<HexCoord> towns;
    for (const auto& obj : s.map().objects())
        if (obj.type == ObjType::Town && ownSite(s, obj.pos)) {
            if (obj.pos == here) return {};
            towns.push_back(obj.pos);
        }
    if (auto pick = nearest(s, towns)) return {"home", pick->cell};
    return {};
}

SideAI::Result SideAI::step(AdventureSession& s) {
    Result out;
    out.side = s.activeSide();
    if (!s.versus() || s.winner() >= 0) { out.status = Status::Over; return out; }
    if (!s.sideIsAI(out.side)) { out.status = Status::Human; return out; }

    if (s.pendingChest()) {
        s.claimChest(true);
        out.action = "chest";
        return out;
    }
    if (s.needsPath() && !s.heroPaths().empty()) {
        const auto& paths = s.heroPaths();
        if (!s.choosePath(paths[(s.seed() + static_cast<uint32_t>(out.side)) % paths.size()].id)) {
            out.action = "path";
            return out;
        }
    }

    for (const auto& sc : s.specials()) {          // a character's path: one by the seed
        const auto open = s.openChoice(sc);
        if (open.empty()) continue;
        const uint32_t salt = s.seed() + static_cast<uint32_t>(out.side) + static_cast<uint32_t>(sc.level);
        if (!s.chooseBranch(sc.id, open[salt % open.size()])) {
            out.action = "branch";
            return out;
        }
    }

    // A battle its march raised: the one it rode for, or one it ran into in the
    // fog (the fight is in sight now). One it does not want it calls off.
    if (const auto battle = s.pendingBattle()) {
        const bool wanted = battle->defender.side >= 0 ? beatsSide(s, battle->defender)
                                                       : beatsGuards(s, battle->defender.army);
        if (wanted && battle->defender.side >= 0 && !s.sideIsAI(battle->defender.side)) {
            out.status = Status::Battle;
            out.defender = battle->defender.side;
            out.action = "battle";
            return out;
        }
        if (!wanted || !s.autoResolve()) {           // not the fight it rode for: break off, and no further today
            s.cancelEncounter();
            return ended(s, out);
        }
        out.action = "battle";
        if (s.winner() >= 0) out.status = Status::Over;
        else if (s.activeSide() != out.side) out.status = Status::TurnEnded;   // beaten with no town left: the turn passed on
        return out;
    }

    // In a town or dwelling of its own: the garrison rides along, then recruits
    // (before any building: the reserve says what the buildings may keep).
    const Side& me = mine(s);
    const HexCoord here = s.heroPos();
    if (!me.heroBeaten && ownSite(s, here)) {
        if (const auto* held = s.garrison(here)) {
            bool moved = false;
            for (const auto& st : std::vector<Stack>(*held)) moved |= !s.transfer(here, st.id, st.count, false);
            if (moved) { out.action = "garrison"; return out; }
        }
        const ResourcePool keep = threatenedTown(s) ? wageReserve(s) : reserve(s);
        if (hire(s, here, hiring(s, here, keep))) { out.action = "recruit"; return out; }
        if (const auto weakest = makeRoom(s, here, keep)) {
            if (!s.transfer(here, weakest->id, weakest->count, true)) {     // left behind, so that the stronger ride
                if (hire(s, here, hiring(s, here, keep))) { out.action = "recruit"; return out; }
                s.transfer(here, weakest->id, weakest->count, false);
            }
        }
        if (const std::string act = hallStep(s, here); !act.empty()) { out.action = act; return out; }
    }

    // Build.
    for (const auto& obj : s.map().objects()) {
        if (obj.type != ObjType::Town || !ownSite(s, obj.pos)) continue;
        const std::string next = nextBuilding(s, obj.pos);
        if (next.empty()) continue;
        if (!s.buildBlocker(obj.pos, next).empty()) {   // Rules::buildTrade: the market makes up the materials
            const TownState* t = s.town(obj.pos);
            if (!rulesFor(s).buildTrade || !s.hasMarket() || !t || t->builtOnDay == s.day()) continue;
            const Bill bill = billFor(s.resources().building(next)->cost, 1, s.treasury(), true);
            if (bill.gold < 0 || bill.buys.empty() || !buy(s, bill)) continue;
        }
        if (!s.build(obj.pos, next)) {
            out.action = "build " + next;
            return out;
        }
    }

    if (!me.heroBeaten) {
        // March one leg toward the goal.
        const Plan goal = plan(s);
        if (goal.target && *goal.target != here) {
            const auto path = s.route(*goal.target);
            size_t leg = 0;
            const ResourcePool keep = reserve(s);    // it stops at a site of its own with recruits it can pay
            while (leg < path.size() && leg < static_cast<size_t>(LEG) && s.isVisible(path[leg])) {
                const bool muster = ownSite(s, path[leg]) && !recruits(s, path[leg], keep).empty();
                ++leg;
                if (muster) break;
            }
            if (leg == 0 && !path.empty()) leg = 1;
            if (leg > 0 && s.affordableSteps(path) > 0) {
                for (const auto& st : s.travel(path[leg - 1])) out.path.push_back(st.cell);
                if (!out.path.empty() || s.pendingEncounter() || s.pendingChest()) {
                    out.action = "move " + goal.goal;
                    if (s.winner() >= 0) out.status = Status::Over;
                    return out;
                }
            }
        }
    }
    return ended(s, out);
}

SideAI::Result SideAI::runTurn(AdventureSession& s, std::vector<Result>* steps) {
    Result last;
    std::vector<HexCoord> walked;
    for (int n = 0; n < 400; ++n) {
        last = step(s);
        if (steps) steps->push_back(last);
        walked.insert(walked.end(), last.path.begin(), last.path.end());
        if (last.status != Status::Acted) { last.path = walked; return last; }
    }
    // Never expected: every step spends movement, gold, recruits or a pending choice.
    s.cancelEncounter();
    last = ended(s, last);
    last.path = walked;
    return last;
}
