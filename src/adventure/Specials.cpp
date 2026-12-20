// Specials.cpp — special characters for AdventureSession.
//
// SCs travel with the hero (earning XP from victories and granting their
// unlocked abilities) or govern an owned town (+100 gold per level per day,
// no XP). Upkeep rises with level; unpaid SCs sulk, then leave. Who they are
// (name, title, wage, what they say) comes from units.json; at most two ride.
// Class characters (sc_classes.json) are hired at a town's hall for a price and
// a daily wage instead, and go back to the hall when unpaid or fallen ("The hall").
#include "AdventureSession.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>

namespace {

// What a companion says when units.json gives no line for the moment ("join": silent).
const char* defaultLine(const std::string& moment) {
    if (moment == "unpaid")  return "Three days without pay. Do not expect my best until the treasury remembers me.";
    if (moment == "paid")    return "Paid at last. Very well, I am with you again.";
    if (moment == "leaves")  return "A week unpaid. I have served better paymasters. Farewell.";
    if (moment == "wounded") return "I will live. Give me three days before you ask me to hold a line again.";
    return "";
}

} // namespace

std::string AdventureSession::companionLine(const std::string& id, const std::string& moment) const {
    if (const UnitType* u = m_resources ? m_resources->unit(id) : nullptr)
        if (auto it = u->lines.find(moment); it != u->lines.end()) return it->second;
    return defaultLine(moment);
}

int AdventureSession::upkeepOf(const Special& sc) const {
    if (classOf(sc.id)) return wageOf(sc)[Resource::Gold];
    const UnitType* u = m_resources ? m_resources->unit(sc.id) : nullptr;
    const int base = u ? u->upkeep : 100;
    return upkeepFor(sc.level) * base / 100;
}

int AdventureSession::ridingCount() const {
    return static_cast<int>(std::count_if(cur().specials.begin(), cur().specials.end(),
                                          [](const Special& sc) { return !sc.stationed; }));
}

std::vector<AdventureSession::Ability> AdventureSession::abilitiesOf(const std::string& id) {
    if (id == "ushari") return {
        {1, "Drillmaster",   "+1 movement per day: the column never straggles."},
        {3, "Eagle Eye",     "+2 sight radius for the hero."},
        {5, "Warlord",       "Beaten guards pay 50% more gold."},
        {8, "Legend of the Sands", "+2 more movement per day."},
    };
    if (id == "kharim") return {
        {1, "Old Maps",      "+1 sight radius; he knows where to look."},
        {3, "Surveyor",      "+1 movement per day along forgotten paths."},
        {5, "Deep Reading",  "+2 sight radius."},
    };
    if (id == "maerwen") return {
        {1, "Heron's Patience", "In battle, strikes any enemy that steps out of her reach (once per round)."},
        {3, "Lowland Roads",    "+1 movement per day: she knows every Hale road."},
    };
    return {};
}

int AdventureSession::xpForLevel(int level) {
    // Fewer, weightier levels: the north takes a commander to about level 5,
    // the whole campaign to 10.
    static const int table[] = {0, 0, 100, 250, 450, 700, 1500, 2400, 3600, 5200, 7200};
    return level <= 10 ? table[std::max(level, 1)] : 7200 + (level - 10) * 2500;
}

int AdventureSession::companionXpForLevel(const std::string& id, int level) {
    // Ushari starts powerful; her levels should span several encounters.
    // Keep earned XP and existing saved levels, but slow future advancement.
    return xpForLevel(level) * (id == "ushari" ? 3 : 1);
}

int AdventureSession::upkeepFor(int level) {
    if (level >= 8) return 600;
    if (level >= 5) return 300;
    if (level >= 3) return 200;
    return 100;
}

AdventureSession::Special* AdventureSession::addSpecial(const std::string& id) {
    for (const auto& sc : cur().specials) if (sc.id == id) return nullptr;
    auto returning = std::find_if(cur().departedSpecials.begin(), cur().departedSpecials.end(),
                                 [&](const Special& sc) { return sc.id == id; });
    if (returning != cur().departedSpecials.end()) {
        cur().specials.push_back(*returning);
        cur().specials.back().stationed.reset();
        cur().specials.back().waiting = false;
        cur().departedSpecials.erase(returning);
        return &cur().specials.back();
    }
    if (const SCClassDef* cls = classOf(id)) {   // a class character (the hall hires them; a save restores them)
        cur().specials.push_back({cls->id, cls->name, cls->unit.title, 1, 0, std::nullopt, 0});
        return &cur().specials.back();
    }
    // A companion is a unit of faction "companion" (name, title, upkeep, lines).
    const UnitType* unit = m_resources ? m_resources->unit(id) : nullptr;
    if (!unit || !unit->isCompanion()) return nullptr;
    cur().specials.push_back({unit->id, unit->name, unit->title, 1, 0, std::nullopt, 0});
    return &cur().specials.back();
}

void AdventureSession::joinSpecial(const std::string& id) {
    const bool others = !cur().specials.empty();
    Special* sc = addSpecial(id);
    if (!sc) return;
    const std::string name = sc->name;
    if (others)
        if (std::string line = companionLine(id, "join"); !line.empty()) report(name, line);
    if (ridingCount() > MAX_RIDING) askWhoStaysBehind(id);
    recomputeVisibility();
}

void AdventureSession::askWhoStaysBehind(const std::string& newcomer) {
    // The nearest town the player holds is where the one left behind will govern.
    std::string town;
    int best = 1 << 30;
    for (const auto& obj : m_map.objects())
        if (obj.type == ObjType::Town && owner(obj.pos) == cur().faction && obj.pos.distanceTo(cur().hero.pos) < best) {
            best = obj.pos.distanceTo(cur().hero.pos);
            town = obj.name;
        }
    Scenario::Json options = Scenario::Json::array();
    std::vector<const Special*> riders;
    for (const auto& sc : cur().specials) if (!sc.stationed && sc.id != newcomer) riders.push_back(&sc);
    for (const auto& sc : cur().specials) if (sc.id == newcomer) riders.push_back(&sc);   // the newcomer last
    for (const Special* sc : riders) {
        if (m_scenario.essential(sc->id)) continue;   // the story needs them with the hero
        options.push_back({{"id", sc->id}, {"label", sc->name + " stays behind"},
                           {"detail", town.empty() ? sc->name + " waits until you send word."
                                                   : sc->name + " goes to govern " + town + "."},
                           {"then", Scenario::Json::array({{{"stay_behind", sc->id}}})}});
    }
    if (options.empty()) {   // everyone is essential: nobody can be asked to stay
        std::cerr << "[AdventureSession] " << ridingCount() << " companions ride, all essential; none stays behind\n";
        return;
    }
    const std::string newName = cur().specials.back().id == newcomer ? cur().specials.back().name : newcomer;
    m_scenario.raiseChoice({{"id", "stay_behind"}, {"kind", "party"}, {"newcomer", newcomer},
                            {"title", "Who stays behind?"},
                            {"text", "Only " + std::to_string(MAX_RIDING) + " companions can ride with you. With "
                                     + newName + " there are " + std::to_string(ridingCount()) + ". One stays behind"
                                     + (town.empty() ? "." : ", in " + town + ".")},
                            {"options", options}});
}

bool AdventureSession::stayBehind(const std::string& id) {
    auto it = std::find_if(cur().specials.begin(), cur().specials.end(),
                           [&](const Special& sc) { return sc.id == id && !sc.stationed; });
    if (it == cur().specials.end()) return false;
    const MapObjectDef* town = nullptr;
    for (const auto& obj : m_map.objects())
        if (obj.type == ObjType::Town && owner(obj.pos) == cur().faction
            && (!town || obj.pos.distanceTo(cur().hero.pos) < town->pos.distanceTo(cur().hero.pos)))
            town = &obj;
    const std::string name = it->name;
    std::string text;
    if (town) {
        it->stationed = town->pos;
        text = name + " stays behind to govern " + town->name + ".";
    } else {
        cur().departedSpecials.push_back(*it);
        cur().departedSpecials.back().stationed.reset();
        cur().departedSpecials.back().waiting = true;
        cur().specials.erase(it);
        text = name + " stays behind and will wait for word from you.";
    }
    m_scenario.pushStory({{"kind", "party"}, {"id", id}, {"name", name},
                          {"where", town ? town->name : std::string{}}, {"text", text}});
    recomputeVisibility();
    return true;
}

void AdventureSession::leaveSpecial(const std::string& id) {
    auto it = std::find_if(cur().specials.begin(), cur().specials.end(), [&](const Special& sc) { return sc.id == id; });
    if (it == cur().specials.end()) return;
    cur().departedSpecials.push_back(*it);
    cur().departedSpecials.back().stationed.reset();
    cur().specials.erase(it);
    recomputeVisibility();
}

std::vector<AdventureSession::Companion> AdventureSession::battleCompanions() const {
    std::vector<Companion> out;
    for (const auto& sc : cur().specials) {
        if (sc.stationed || isWounded(sc) || (int)out.size() >= MAX_RIDING) continue;
        if (classOf(sc.id)) {                // unpaid, it still fights: with its morale cut
            if (const int level = fieldLevel(sc); level >= 1) out.push_back({sc.id, level, sc.branches, moraleCut(sc)});
        } else if (sc.unpaidDays < SULK_DAYS && m_resources->unit(sc.id)) {
            out.push_back({sc.id, sc.level});
        }
    }
    return out;
}

void AdventureSession::companionsFell(const std::vector<std::string>& fallen, bool battleLost) {
    for (const auto& id : fallen) {
        auto sc = std::find_if(cur().specials.begin(), cur().specials.end(), [&](const Special& s) { return s.id == id; });
        if (sc == cur().specials.end()) continue;
        if (classOf(id)) {                   // won or lost: carried back to the hall
            sendToHall(cur(), sc, true);
            continue;
        }
        if (battleLost && !m_scenario.essential(id)) {
            report("Commander", sc->name + " fell, and no one was left to carry " + sc->name
                   + " from the field. " + sc->name + " is gone.");
            cur().specials.erase(sc);
        } else {
            sc->woundedUntil = day() + WOUND_DAYS;
            report(sc->name, companionLine(sc->id, "wounded"));
        }
    }
    recomputeVisibility();
}

bool AdventureSession::hasAbility(const std::string& abilityName) const {
    for (const auto& sc : cur().specials) {
        if (sc.stationed || sc.unpaidDays >= SULK_DAYS || isWounded(sc)) continue;
        for (const auto& a : abilitiesOf(sc.id))
            if (a.name == abilityName && sc.level >= a.level) return true;
    }
    return false;
}

float AdventureSession::movesBonus() const {
    float bonus = 0;
    if (hasAbility("Drillmaster")) bonus += 1;
    if (hasAbility("Legend of the Sands")) bonus += 2;
    if (hasAbility("Surveyor")) bonus += 1;
    if (hasAbility("Lowland Roads")) bonus += 1;
    bonus += heroEffects().moves;
    if (cur().stablesWeek != 0 && cur().stablesWeek == week()) bonus += STABLES_BONUS;
    return bonus;
}

int AdventureSession::sightBonus() const {
    int bonus = 0;
    if (hasAbility("Eagle Eye")) bonus += 2;
    if (hasAbility("Old Maps")) bonus += 1;
    if (hasAbility("Deep Reading")) bonus += 2;
    return bonus + heroEffects().sight;
}

int AdventureSession::encounterXp(const HexCoord& c) const {
    if (const Rival* r = rivalAt(c)) return std::max(40, static_cast<int>(power(r->army) / 3));
    const int foe = enemyHeroAt(c);             // a garrison or a town's recruits, or another side's hero with troops
    if (hostileGarrison(c) || sideHeld(c) || (foe >= 0 && m_sides[foe].hero.armySize() > 0))
        return std::max(40, static_cast<int>(power(guardsOf(c)) / 3));
    if (!m_encounters.count(c)) return 0;
    return std::max(20, static_cast<int>(power(guardsOf(c)) / 3));
}

void AdventureSession::grantXp(int xp) {
    if (xp <= 0) return;
    cur().heroProgress.xp += xp;
    while (cur().heroProgress.level < m_levelCap && cur().heroProgress.xp >= xpForLevel(cur().heroProgress.level + 1)) {
        LevelUp up{++cur().heroProgress.level, "", ""};
        for (const auto& p : m_paths)
            if (p.id == cur().path)
                for (const auto& n : p.nodes)
                    if (n.level == up.level) { cur().learned.push_back(n.id); up.skill = n.name; up.text = n.text; }
        cur().levelUps.push_back(up);
    }
    capXp();
    for (auto& sc : cur().specials) {
        if (sc.stationed || isWounded(sc) || sc.unpaidDays >= SULK_DAYS) continue;
        sc.xp += xp;
        const SCClassDef* cls = classOf(sc.id);
        while ((!cls || sc.level < cls->maxLevel) && sc.xp >= companionXpForLevel(sc.id, sc.level + 1)) {
            ++sc.level;
            std::string line = sc.name + " reaches level " + std::to_string(sc.level) + ".";
            for (const auto& a : abilitiesOf(sc.id))
                if (a.level == sc.level) line += " New ability: " + a.name + " — " + a.text;
            report("", line);   // the narrator says it; the companion does not announce herself
        }
    }
    recomputeVisibility();
}

void AdventureSession::capXp() {
    if (cur().heroProgress.level < m_levelCap) return;
    if (cur().capReachedDay < 0) cur().capReachedDay = day();
    int ceiling = xpForLevel(std::max(cur().heroProgress.level, m_levelCap));
    if (cur().heroProgress.xp > ceiling) {
        cur().xpLostToCap += cur().heroProgress.xp - ceiling;
        cur().heroProgress.xp = ceiling;
    }
}

int AdventureSession::upkeepPerDay() const {
    int total = 0;
    for (const auto& sc : cur().specials) total += upkeepOf(sc);
    return total;
}

void AdventureSession::payUpkeep() {
    ResourcePool& treasury = coffers();
    const ScHallRules& hall = m_resources->scHallRules();
    for (auto it = cur().specials.begin(); it != cur().specials.end();) {
        if (classOf(it->id)) {               // the hall's rule: in full or not at all, in hire order
            // Spoken only on a story map: the story queue is everyone's, and in a
            // skirmish each side reads its own characters' pay from its view.
            auto say = [&](const std::string& line) { if (!m_versus) report(it->name, line); };
            const ResourcePool wage = wageOf(*it);
            if (treasury.canAfford(wage)) {
                treasury -= wage;
                cur().hallLedger.wageCost += wage;
                if (it->unpaidDays > 0) say("Paid. My arm is yours again.");
                it->unpaidDays = 0;
            } else {
                ++it->unpaidDays;
                ++cur().hallLedger.unpaidDays;
                if (it->unpaidDays >= hall.leaveDays) {
                    say(std::to_string(it->unpaidDays) + " days unpaid. I go back to the hall.");
                    sendToHall(cur(), it, false);
                    continue;
                }
                say("No pay today. (Attack and defence -" + std::to_string(moraleCut(*it)) + "%.)");
            }
            ++it;
            continue;
        }
        int cost = upkeepOf(*it);
        if (cost == 0) { it->unpaidDays = 0; ++it; continue; }   // household: no wage, no sulk
        bool crystal = it->level >= 8 && dayOfWeek() == 7;  // legends also want a crystal a week
        bool paid = treasury[Resource::Gold] >= cost && (!crystal || treasury[Resource::Crystal] >= 1);
        if (paid) {
            treasury[Resource::Gold] -= cost;
            if (crystal) treasury[Resource::Crystal] -= 1;
            if (it->unpaidDays >= SULK_DAYS) report(it->name, companionLine(it->id, "paid"));
            it->unpaidDays = 0;
        } else {
            ++it->unpaidDays;
            if (it->unpaidDays == SULK_DAYS)
                report(it->name, companionLine(it->id, "unpaid"));
            if (it->unpaidDays >= LEAVE_DAYS && !m_scenario.essential(it->id)) {
                report(it->name, companionLine(it->id, "leaves"));
                it = cur().specials.erase(it);
                continue;
            }
        }
        ++it;
    }
}

std::optional<std::string> AdventureSession::station(const std::string& id, bool stay) {
    auto sc = std::find_if(cur().specials.begin(), cur().specials.end(), [&](const Special& s) { return s.id == id; });
    if (sc == cur().specials.end()) return "No such companion.";
    if (stay && classOf(id)) return sc->name + " was hired to ride with you, not to govern.";
    if (stay && m_scenario.essential(id)) return sc->name + " must stay with the expedition until the search is settled.";
    if (stay) {
        const MapObjectDef* here = m_map.objectAt(cur().hero.pos);
        if (!here || here->type != ObjType::Town || owner(cur().hero.pos) != cur().faction)
            return "Companions can only govern a town you hold.";
        sc->stationed = cur().hero.pos;
    } else {
        if (!sc->stationed) return "Already travelling with you.";
        if (cur().hero.pos != *sc->stationed) return "Go to the town where they govern to recall them.";
        if (ridingCount() >= MAX_RIDING)
            return "Two companions already ride with you. Leave one here before " + sc->name + " can come.";
        sc->stationed.reset();
    }
    recomputeVisibility();
    return std::nullopt;
}

// ── The hall ─────────────────────────────────────────────────────────────────

const SCClassDef* AdventureSession::classOf(const std::string& id) const {
    return m_resources ? m_resources->scClass(id) : nullptr;
}

bool AdventureSession::isClassCharacter(const std::string& id) const { return classOf(id) != nullptr; }

const char* AdventureSession::hallStateName(HallOffer::State state) {
    switch (state) {
        case HallOffer::State::Riding:  return "riding";
        case HallOffer::State::Waiting: return "waiting";
        case HallOffer::State::Ready:   return "revive";
        default:                        return "available";
    }
}

ResourcePool AdventureSession::wageOf(const Special& sc) const {
    ResourcePool out;
    const SCClassDef* cls = classOf(sc.id);
    if (!cls) { out[Resource::Gold] = upkeepOf(sc); return out; }
    const int scale = upkeepFor(sc.level);   // the standard wage table: 100 at levels 1-2
    if (cls->wage) {
        for (int i = 0; i < RESOURCE_COUNT; ++i) out.amounts[i] = cls->wage->amounts[i] * scale / 100;
    } else {
        out[Resource::Gold] = scale * cls->unit.upkeep / 100;
    }
    return out;
}

ResourcePool AdventureSession::wagesPerDay() const {
    ResourcePool out;
    for (const auto& sc : cur().specials)
        if (classOf(sc.id)) out += wageOf(sc);
    return out;
}

ResourcePool AdventureSession::reviveFee(const std::string& classId, int level) const {
    ResourcePool out;
    const SCClassDef* cls = classOf(classId);
    if (!cls) return out;
    level = std::max(1, level);
    if (cls->revivePerLevel) {
        for (int i = 0; i < RESOURCE_COUNT; ++i) out.amounts[i] = cls->revivePerLevel->amounts[i] * level;
    } else {
        out[Resource::Gold] = cls->unit.cost[Resource::Gold] * m_resources->scHallRules().reviveFeePct / 100 * level;
    }
    return out;
}

int AdventureSession::moraleCut(const Special& sc) const {
    return classOf(sc.id) ? m_resources->scHallRules().cutFor(sc.unpaidDays) : 0;
}

std::vector<std::string> AdventureSession::openChoice(const Special& sc) const {
    const SCClassDef* cls = classOf(sc.id);
    if (!cls) return {};
    std::vector<const SCClassDef::Node*> nodes;
    for (const auto& node : cls->tree) if (node.level <= sc.level) nodes.push_back(&node);
    std::stable_sort(nodes.begin(), nodes.end(), [](const auto* a, const auto* b) { return a->level < b->level; });
    auto chosen = [&](const std::string& id) { return std::find(sc.branches.begin(), sc.branches.end(), id) != sc.branches.end(); };
    for (const auto* node : nodes) {
        if (node->choice.empty() || (!node->needsBranch.empty() && !chosen(node->needsBranch))) continue;
        if (!chosen(node->choice[0].id) && !chosen(node->choice[1].id)) return {node->choice[0].id, node->choice[1].id};
    }
    return {};
}

int AdventureSession::fieldLevel(const Special& sc) const {
    const SCClassDef* cls = classOf(sc.id);
    if (!cls) return sc.level;
    const int level = std::min(sc.level, cls->maxLevel);
    if (openChoice(sc).empty()) return level;
    Special below = sc;                       // the level below the first open choice
    while (below.level > 0 && !openChoice(below).empty()) --below.level;
    return below.level;
}

std::optional<std::string> AdventureSession::chooseBranch(const std::string& specialId, const std::string& branchId) {
    auto sc = std::find_if(cur().specials.begin(), cur().specials.end(), [&](const Special& s) { return s.id == specialId; });
    if (sc == cur().specials.end()) return "No such character.";
    const auto open = openChoice(*sc);
    if (open.empty()) return sc->name + " has no path to choose now.";
    if (std::find(open.begin(), open.end(), branchId) == open.end()) return "That is not one of " + sc->name + "'s paths.";
    sc->branches.push_back(branchId);
    return std::nullopt;
}

double AdventureSession::specialPower(const std::string& classId, int level) const {
    const SCClassDef* cls = classOf(classId);
    if (!cls) return 0;
    const UnitType& u = cls->unit;
    const int n = std::max(0, level - 1);
    const double hp = u.hitPoints + u.levelGrowth.hitPoints * n;
    const double fight = u.attack + u.levelGrowth.attack * n + u.defense + u.levelGrowth.defense * n + 5;
    const double hits = (u.minDamage + u.maxDamage) * 0.5 + u.levelGrowth.damage * n + 1.0;   // as power() weighs a stack of one
    return hp * fight * hits * (u.shots > 0 ? 1.3 : 1.0) / 100.0;
}

int AdventureSession::stackRoom() const {
    return m_versus ? ArmyRule::stackRoom(std::min(ridingCount(), static_cast<int>(MAX_RIDING))) : Hero::STORY_STACKS;
}

bool AdventureSession::hasHall(const HexCoord& c) const {
    const TownState* t = town(c);
    if (!t || !m_resources || owner(c) != cur().faction) return false;
    for (const auto& id : t->buildings)
        if (const BuildingDef* b = m_resources->building(id); b && b->hiresSpecials) return true;
    return false;
}

// Why the active side cannot hire (or revive) this class at this town now ("" = it can).
std::string AdventureSession::hallBlocker(const HexCoord& c, const SCClassDef& cls, bool revive) const {
    if (!hasHall(c)) return "There is no hall of yours here.";
    if (cls.faction != townRoster(c)) return "This hall does not hire " + cls.name + ".";
    for (const auto& sc : cur().specials) if (sc.id == cls.id) return cls.name + " already rides with you.";
    const auto back = std::find_if(cur().hall.begin(), cur().hall.end(), [&](const Special& sc) { return sc.id == cls.id; });
    if (cls.retired && back == cur().hall.end()) return "This character is no longer recruited.";
    const bool fell = back != cur().hall.end() && back->fell;
    if (revive && !fell) return cls.name + " has not fallen.";
    if (!revive && fell) return cls.name + " fell in battle: revive, do not hire.";
    if (fell && day() < back->readyOn) return cls.name + " is still healing.";
    if (cur().heroBeaten || cur().hero.pos != c) return "Your hero must be in the town.";
    if (ridingCount() >= MAX_RIDING)
        return "At most " + std::to_string(MAX_RIDING) + " special characters ride with an army.";
    if (m_versus && cur().hero.armySize() > ArmyRule::stackRoom(ridingCount() + 1))
        return ArmyRule::problem(cur().hero.armySize(), ridingCount() + 1) + " Leave a stack in the garrison.";
    const ResourcePool price = revive ? reviveFee(cls.id, back->level) : cls.unit.cost;
    if (!treasury().canAfford(price)) return "Not enough resources.";
    return "";
}

std::vector<AdventureSession::HallOffer> AdventureSession::hallOffer(const HexCoord& c) const {
    std::vector<HallOffer> out;
    if (!hasHall(c)) return out;
    for (const auto& [id, cls] : m_resources->scClasses()) {
        if (cls.faction != townRoster(c)) continue;
        HallOffer offer;
        offer.id = id;
        offer.name = cls.name;
        offer.title = cls.unit.title;
        offer.style = cls.style;
        offer.price = cls.unit.cost;
        Special as{id, cls.name, cls.unit.title, 1, 0, std::nullopt, 0};
        bool revive = false;
        if (auto riding = std::find_if(cur().specials.begin(), cur().specials.end(), [&](const Special& s) { return s.id == id; });
            riding != cur().specials.end()) {
            as = *riding;
            offer.state = HallOffer::State::Riding;
            offer.unpaidDays = riding->unpaidDays;
        } else if (auto back = std::find_if(cur().hall.begin(), cur().hall.end(), [&](const Special& s) { return s.id == id; });
                   back != cur().hall.end()) {
            as = *back;
            if (back->fell) {
                revive = true;
                offer.price = reviveFee(id, back->level);
                offer.daysLeft = std::max(0, back->readyOn - day());
                offer.state = offer.daysLeft > 0 ? HallOffer::State::Waiting : HallOffer::State::Ready;
            }
        }
        if (cls.retired && offer.state == HallOffer::State::Available &&
            std::none_of(cur().hall.begin(), cur().hall.end(), [&](const Special& s) { return s.id == id; })) continue;
        offer.level = as.level;
        offer.wage = wageOf(as);
        offer.blocker = hallBlocker(c, cls, revive);
        out.push_back(std::move(offer));
    }
    return out;
}

std::optional<std::string> AdventureSession::hireSpecial(const HexCoord& c, const std::string& classId) {
    const SCClassDef* cls = classOf(classId);
    if (!cls) return "No such special character.";
    if (const std::string why = hallBlocker(c, *cls, false); !why.empty()) return why;
    coffers() -= cls->unit.cost;
    cur().hallLedger.hireCost += cls->unit.cost;
    ++cur().hallLedger.hired;
    auto back = std::find_if(cur().hall.begin(), cur().hall.end(), [&](const Special& s) { return s.id == classId; });
    if (back != cur().hall.end()) {          // left unpaid: back with its level and its choices
        cur().specials.push_back(*back);
        cur().hall.erase(back);
    } else {
        cur().specials.push_back({cls->id, cls->name, cls->unit.title, 1, 0, std::nullopt, 0});
    }
    Special& sc = cur().specials.back();
    sc.unpaidDays = 0;
    sc.fell = false;
    sc.readyOn = 0;
    cur().hero.stackRoom = stackRoom();
    return std::nullopt;
}

std::optional<std::string> AdventureSession::reviveSpecial(const HexCoord& c, const std::string& classId) {
    const SCClassDef* cls = classOf(classId);
    if (!cls) return "No such special character.";
    if (const std::string why = hallBlocker(c, *cls, true); !why.empty()) return why;
    auto back = std::find_if(cur().hall.begin(), cur().hall.end(), [&](const Special& s) { return s.id == classId; });
    const ResourcePool fee = reviveFee(classId, back->level);
    coffers() -= fee;
    cur().hallLedger.reviveCost += fee;
    ++cur().hallLedger.revived;
    cur().specials.push_back(*back);
    cur().hall.erase(back);
    Special& sc = cur().specials.back();
    sc.unpaidDays = 0;
    sc.fell = false;
    sc.readyOn = 0;
    cur().hero.stackRoom = stackRoom();
    return std::nullopt;
}

void AdventureSession::sendToHall(Side& side, std::vector<Special>::iterator it, bool fell) {
    Special back = *it;
    side.specials.erase(it);
    back.stationed.reset();
    back.unpaidDays = 0;
    back.woundedUntil = 0;
    back.fell = fell;
    back.readyOn = fell ? day() + m_resources->scHallRules().reviveDays : 0;
    // Gear: a character carries none on the map yet. When it does, it is lost here.
    side.hall.erase(std::remove_if(side.hall.begin(), side.hall.end(), [&](const Special& s) { return s.id == back.id; }),
                    side.hall.end());
    side.hall.push_back(back);
    ++(fell ? side.hallLedger.fell : side.hallLedger.left);
    side.hero.stackRoom = m_versus ? ArmyRule::stackRoom(static_cast<int>(std::count_if(side.specials.begin(), side.specials.end(),
                                         [](const Special& sc) { return !sc.stationed; })))
                                   : Hero::STORY_STACKS;
}

// ── Commander's paths ────────────────────────────────────────────────────────

void AdventureSession::loadHeroTree(const std::string& path) {
    m_paths.clear();
    m_wildcard = TreePath{};
    std::ifstream f(path);
    if (!f.is_open()) return;
    const auto root = nlohmann::json::parse(f, nullptr, false);
    if (root.is_discarded()) return;
    auto parsePath = [](const nlohmann::json& p) {
        TreePath out{p.value("id", ""), p.value("name", ""), p.value("text", ""), {}};
        for (const auto& n : p.value("nodes", nlohmann::json::array())) {
            TreeNode node;
            node.level = n.value("level", 0);
            node.id    = n.value("id", "");
            node.name  = n.value("name", "");
            node.text  = n.value("text", "");
            if (n.contains("effect")) {
                const auto& e = n["effect"];
                node.live = true;
                node.effect.fieldworks = e.value("fieldworks", 0);
                node.effect.tactics     = e.value("tactics", 0);
                node.effect.attack      = e.value("attack", 0);
                node.effect.defense     = e.value("defense", 0);
                node.effect.moves       = e.value("moves", 0);
                node.effect.sight       = e.value("sight", 0);
                node.effect.gold        = e.value("gold", 0);
                node.effect.growth      = e.value("growth", 0.0);
                node.effect.readiedShot = e.value("readied_shot", false);
            }
            out.nodes.push_back(node);
        }
        return out;
    };
    for (const auto& p : root.value("paths", nlohmann::json::array())) m_paths.push_back(parsePath(p));
    if (root.contains("wildcard")) m_wildcard = parsePath(root["wildcard"]);
}

std::optional<std::string> AdventureSession::choosePath(const std::string& pathId) {
    if (cur().heroProgress.level < 2) return "Your path opens at level 2.";
    if (!cur().path.empty())          return "Your path is already chosen.";
    for (const auto& p : m_paths) {
        if (p.id != pathId) continue;
        cur().path = pathId;
        for (const auto& n : p.nodes)                 // every skill up to the current level
            if (n.level <= cur().heroProgress.level) cur().learned.push_back(n.id);
        return std::nullopt;
    }
    return "No such path.";
}

std::optional<std::string> AdventureSession::buyFieldwork(const std::string& kind) {
    if (won() || lost() || m_scenario.blocksAdventure()) return "Finish the current story first.";
    if (kind != "barricade" && kind != "stakes") return "Unknown fieldwork.";
    if (fieldworkCapacity() == 0 || (kind == "stakes" && fieldworkCapacity() < 2))
        return "Learn the required Siegemaster skill first.";
    int owned = 0;
    for (const auto& [id, count] : cur().fieldworkStock) owned += count;
    if (owned >= fieldworkCapacity()) return "Your fieldwork wagons are full.";
    ResourcePool cost;
    cost[Resource::Gold] = kind == "barricade" ? 250 : 150;
    cost[Resource::Wood] = kind == "barricade" ? 3 : 2;
    auto& treasury = coffers();
    if (!treasury.canAfford(cost)) return "Not enough gold or wood.";
    treasury -= cost;
    ++cur().fieldworkStock[kind];
    return std::nullopt;
}

bool AdventureSession::learned(const std::string& nodeId) const {
    return std::find(cur().learned.begin(), cur().learned.end(), nodeId) != cur().learned.end();
}

AdventureSession::HeroEffects AdventureSession::heroEffects() const {
    HeroEffects total;
    for (const auto& p : m_paths)
        for (const auto& n : p.nodes) {
            if (!n.live || !learned(n.id)) continue;
            total.fieldworks += n.effect.fieldworks;
            total.tactics += n.effect.tactics;
            total.attack  += n.effect.attack;
            total.defense += n.effect.defense;
            total.moves   += n.effect.moves;
            total.sight   += n.effect.sight;
            total.gold    += n.effect.gold;
            total.growth  += n.effect.growth;
            total.readiedShot = total.readiedShot || n.effect.readiedShot;
        }
    return total;
}

std::vector<AdventureSession::LevelUp> AdventureSession::drainLevelUps() {
    std::vector<LevelUp> out;
    out.swap(cur().levelUps);
    return out;
}
