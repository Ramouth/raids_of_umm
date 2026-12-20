#pragma once
#include "AdventureSession.h"
#include <map>
#include <optional>
#include <string>
#include <vector>

/*
 * SideAI — the computer plays one side of a skirmish (AdventureSession "Versus").
 *
 * It holds no state and has no privileges: every decision is read from the
 * session as its side sees it, and every move is one of the calls a human
 * makes (travel, build, recruit, trade, transfer, claimChest, choosePath,
 * autoResolve, cancelEncounter, endTurn). No extra income, no free troops, no
 * look under the fog: what it knows of a cell is the map's object there once
 * the cell is explored, and who holds it, who stands on it and how strong they
 * are only while the cell is visible; a neutral camp, another side's hero and
 * another side's site it remembers as it last saw them (AdventureSession::
 * campSeen(), heroSeen(), siteSeen(); a site it loses it hears of; a hero it
 * beats, or that it beats off, it knows beaten until it sees it again:
 * Side::Sighting::beaten). (The one thing it knows unseen is where the other
 * sides started: the map says so to every player. A route is the session's own
 * route(), as a human's click is: it steps around only what the side knows.)
 * The only dice are the session's (auto-battles), so one seed gives one war.
 *
 * step() does one thing and returns; runTurn() steps until the turn has ended
 * or a human must fight. In order, each step:
 *   0. a chest: take the gold. A path to choose (level 2): one by the seed;
 *      so is a class character's open choice (AdventureSession::openChoice()).
 *   1. a battle pending from its own march (one it rode for, or one it ran
 *      into in the fog): if it does not want it (judged as the attack below,
 *      or as a camp to clear), it is called off and the turn ends; against a
 *      human's side it waits (Status::Battle; the human plays the defence, then
 *      step again); any other is fought here (autoResolve()).
 *   2. hero in a town or dwelling of its own: take the garrison along, then
 *      recruit, strongest tier first, keeping the reserve (below; only its
 *      wage part if the town is threatened). With a marketplace, gold buys the wood, stone,
 *      obsidian or crystal a recruit lacks. Every slot taken and a recruit worth
 *      more than its weakest stack on offer: that stack stays in the garrison.
 *      Then the hall, if the town has one (AdventureSession "The hall"): a
 *      fallen character ready to come back is revived; else, unless its army is
 *      weak, the class with the most specialPower() per gold (its price and a
 *      week's wage, other resources at the market's price) is hired. Either only
 *      if the purse holds the price, HALL_WEEKS of every wage after it and the
 *      building reserve (the market buying what it lacks); with every troop slot
 *      taken, the weakest stack stays in the garrison if the character is stronger.
 *   3. build: in each town it holds (map order, one purse) the next building
 *      of the build order it can pay today (nextBuilding()).
 *   4. march one leg (at most LEG steps, all in sight, so it sees a camp
 *      before it reaches it, and no farther than a site of its own with
 *      recruits it can pay) toward the first goal that applies (plan()):
 *        attack   a visible enemy hero or a site of another side defended by a
 *                 garrison or its unhired recruits whose defence (the
 *                 session's defenceAt(): the stacks, their companions and
 *                 bonus) it beats in every rehearsal with SIDE_KEEP of its
 *                 strength left (from week BOLD_WEEK: beats in most, at any
 *                 cost), the nearest by route; a hero with no troops is ridden down
 *        defend   an enemy hero whose army it would lose to in most rehearsals
 *                 was seen, today or yesterday (THREAT_DAYS), within
 *                 THREAT_RANGE hexes of a town of its own: ride there (and
 *                 hold: the hero and the garrison fight together)
 *        supply   a mine it would capture (below) whose income it is short of
 *                 (shortfall()), a day's ride away at most
 *        muster   recruits it can pay for, worth MUSTER_SHARE of its army or
 *                 more, wait in a town or dwelling of its own at most
 *                 MUSTER_DAYS' ride away (anything at all, anywhere, if it has
 *                 no troops), paid from what the building reserve leaves even
 *                 while the army is weak (with no troops: the whole purse):
 *                 ride there (tomorrow's building does not empty the purse on
 *                 the way and turn the hero back)
 *        push     it beats every other living side's hero as last seen (a
 *                 hero never seen: no push) the way it beats a side: the
 *                 nearest town of another side it beats as last seen
 *        hunt     a living side whose start it has explored and of which it
 *                 knows no town: where that side's hero was seen today or
 *                 yesterday, if it beats it, else any ground that borders
 *                 the unknown
 *        capture  the nearest explored mine, dwelling or town that is not its
 *                 own and not seen to be defended (out of sight: as last seen,
 *                 undefended if never seen), or a pickup in sight; a mine whose
 *                 income it is short of counts NEED_PULL times nearer. Not a
 *                 site another side holds whose hero, stronger than its own
 *                 army, was seen near it lately (RETAKE_DAYS, a day's ride):
 *                 that hero would only take it back
 *        clear    the nearest guard camp or old mine it has seen and clearly
 *                 outmatches: every rehearsal won, GUARD_KEEP of its
 *                 strength left in the worst of them
 *        explore  short of a material it earns none of: first the ground within
 *                 half a day's ride of its start (a mine near home); then
 *                 the nearest explored cell that borders unexplored ground and
 *                 lies a day's ride from its start at most, on the way to an
 *                 enemy start (the two distances together at most
 *                 EXPLORE_DETOUR times the straight line), or within sight of
 *                 a site it knows and does not hold
 *        advance  toward another living side's start it has not explored yet
 *        search   any explored cell that borders unexplored ground
 *        home     the nearest town of its own
 *      No route is taken that passes the zone of a camp it remembers and
 *      does not clearly outmatch. Ground it has seen to the end (a dead end)
 *      borders nothing unexplored, so it is never a goal again.
 *   A fight is judged by rehearsal, not by power(): judge() plays the battle
 *   TRIALS times with the session's engine (trialBattle(): its own army,
 *   companions and bonus against the defence it sees) and counts the wins.
 *   An army out of sight is judged as last seen and grown by STALE_DAY of its
 *   numbers for every day since (another side recruits meanwhile).
 *   5. nothing left to do (or no movement for the next step): end the turn.
 *
 * The build order comes from the roster's buildings in the data, no ids here:
 * those that pay gold (smallest income first), then dwellings (lowest tier
 * first), then the hall (hiresSpecials), then growth (smallest first), then
 * army bonuses (cheapest first).
 * Anything else is built only as a requirement of one of those. A building
 * whose whole chain (itself and its missing requirements) needs wood, stone,
 * obsidian or crystal the side neither has nor earns is passed over (its
 * market buys nothing for a building: Rules::buildTrade, off, made wars longer
 * when measured), and so is a dwelling whose troops cost a material the side neither
 * earns nor can buy, unless it holds a week of them beyond the building. Short
 * of a material it earns none of (shortfall()), and with the gold for a
 * marketplace, for what it lacks and for the building it would buy otherwise,
 * the marketplace comes first.
 * The shortfall: what the recruits on offer at its sites and each town's next
 * building (paid or not) cost, beyond what it holds and a week's income.
 * The reserve kept while recruiting: WAGE_DAYS of its characters' wages (so
 * that none goes unpaid), and unless its army is weak (the recruits waiting at
 * its sites are worth more than the hero's army) the next building's cost, less
 * one day's gold income.
 */
class SideAI {
public:
    static constexpr int    TRIALS        = 3;     // rehearsals per judgement (judge())
    static constexpr double GUARD_KEEP    = 0.5;   // guards: win every rehearsal and keep this share of its power() in each
    static constexpr double SIDE_KEEP     = 0.3;   // another side: win every rehearsal and keep this share
    static constexpr int    BOLD_WEEK     = 4;     // from this week a majority of rehearsals is enough against a side
    static constexpr double MUSTER_SHARE  = 0.3;
    static constexpr double MUSTER_DAYS   = 2;     // a muster at most this many days' ride away
    static constexpr double EXPLORE_DETOUR = 1.25; // ground on the way: at most this much longer than the straight line
    static constexpr int    THREAT_RANGE  = static_cast<int>(AdventureSession::DEFAULT_MOVES);   // a day's ride
    static constexpr int    THREAT_DAYS   = 1;     // a sighting counts today and the day after
    static constexpr int    LEG           = 3;     // below the hero's sight radius
    static constexpr double NEED_PULL     = 3;     // a mine of what it is short of: this many times nearer
    static constexpr double STALE_DAY     = 0.1;   // an army out of sight grows this share of its numbers a day
    static constexpr int    RETAKE_DAYS   = 3;     // a stronger hero seen near a site this lately keeps it from capture
    static constexpr int    WAGE_DAYS     = 2;     // recruiting keeps this many days of its characters' wages
    static constexpr int    HALL_WEEKS    = 1;     // a hire or revival leaves this many weeks of every wage in the purse

    // Switches for the balance bench (skirmish_sim --without, --side0/--side1), which
    // measures what each rule is worth by playing without it, or one side's rules
    // against another's. The game never changes them.
    struct Rules {
        bool needs = true;        // supply goal, need-weighted capture, the search near home
        bool market = true;       // the marketplace first when short of a material
        bool buildTrade = false;  // the market also buys the materials of a building
        bool dwellings = true;    // no dwelling whose troops it cannot pay in material
        bool stale = true;        // sightings grow with their age
        bool retake = true;       // no capture of a site a stronger hero waits near
        bool wary = false;        // no step nearer a stronger hero seen lately, within its day's ride
    };
    static Rules rules;                         // every side's, unless sideRules names the side
    static std::map<int, Rules> sideRules;      // by side index: that side's own
    static const Rules& rulesOf(int side);      // the rules side `side` plays by
    // A named policy (skirmish_sim): "today" (Rules{}), "noneeds", "base" (every
    // rule above off: the computer before them), then ",-rule" / ",+rule" toggles
    // (needs, market, build_trade, dwellings, stale, retake, wary). nullopt: unknown.
    static std::optional<Rules> policyNamed(const std::string& name);

    enum class Status {
        Acted,       // did one thing; step again
        TurnEnded,   // the side's turn is over (the next side is active, or the day turned)
        Battle,      // its attack on a human's side waits: Result::defender plays the defence
        Over,        // the war has a winner
        Human,       // the active side is a human's: nothing done
    };
    struct Result {
        Status      status = Status::Acted;
        int         side = -1;        // the side that acted (the active side as step() began)
        int         defender = -1;    // Battle: the human side attacked
        std::string action;           // "build <id>" | "recruit" | "garrison" | "hire <class>" | "revive <class>" | "move <goal>" | "battle" | "chest" | "path" | "branch" | "end"
        std::vector<HexCoord> path;   // cells the hero walked this step
    };
    static Result step(AdventureSession& s);
    static Result runTurn(AdventureSession& s, std::vector<Result>* steps = nullptr);   // steps: each step's result, in order

    // What the active side's hero would march for now, and where ("hold": nowhere).
    struct Plan { std::string goal = "hold"; std::optional<HexCoord> target; };
    static Plan plan(const AdventureSession& s);
    // How the active side's army (with its companions and bonus) would fare
    // attacking those stacks: TRIALS rehearsals (AdventureSession::trialBattle),
    // the number won and, averaged over all of them, the share of its power()
    // left after a win. No dice of the war are drawn, and the same armies and
    // seed always give the same answer. The stacks alone have no bonus (neutral guards).
    struct Odds { int wins = 0; double kept = 0, worst = 0; };   // worst: the least share kept in any rehearsal (0 if one is lost)
    static Odds judge(const AdventureSession& s, const std::vector<AdventureSession::Stack>& defenders);
    // The same against a defence with its companions and bonus (a side's hero,
    // garrison or town: AdventureSession::defenceAt(), or as last seen).
    static Odds judge(const AdventureSession& s, const AdventureSession::BattleSide& defence);
    // A roster's buildings in the order the AI wants them (see above).
    static std::vector<std::string> buildOrder(const AdventureSession& s, const std::string& roster);
    // The building the AI works toward in a town the active side holds ("" = none it can ever pay).
    static std::string nextBuilding(const AdventureSession& s, const HexCoord& town);
    // What the active side is short of (see above): wanted less held less a week's income, at least 0.
    static ResourcePool shortfall(const AdventureSession& s);
};
