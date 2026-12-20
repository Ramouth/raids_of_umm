#pragma once
#include "hero/Hero.h"
#include "hex/HexCoord.h"
#include "world/Faction.h"
#include "world/Resources.h"
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

/*
 * Side — what one player of an adventure map owns, apart from the map itself.
 *
 * AdventureSession holds one Side per player and an active index; its player
 * accessors and actions (heroPos(), travel(), recruit(), ...) mean the active
 * side. A story map has exactly one side.
 *
 * `roster` is the faction of data/units.json, buildings.json and sc_classes.json
 * this side plays ("cruths", "symmachy"): what a town it is first to hold builds
 * and recruits (AdventureSession::townRoster()).
 *
 * Not here, because the session keys it by `faction`: the treasury
 * (TurnManager's Faction), and who holds which town, mine and garrison (the
 * control map). The map's own state (encounters, pickups, towns' buildings
 * and recruits) and the story (flags, scenario, level cap) are the session's.
 */
struct Side {
    static constexpr float DEFAULT_MOVES = 10.0f;
    static constexpr const char* DEFAULT_ROSTER = "cruths";   // the first side's, and the story's

    // A special character in this side's company (see AdventureSession, Specials.cpp):
    // a story companion (units.json) or a class character hired at a hall (sc_classes.json).
    struct Special {
        std::string             id, name, title;
        int                     level = 1;
        int                     xp = 0;
        std::optional<HexCoord> stationed;   // governing an owned town
        int                     unpaidDays = 0;     // in a row
        int                     woundedUntil = 0;   // wounded (no battles, no abilities) while day() < this
        bool                    waiting = false;    // departed: stayed behind for want of room (not left)
        std::vector<std::string> branches;          // a class character's choices, in level order
        // At the hall (Side::hall): fell in battle, and may be revived from day `readyOn`.
        // false = left unpaid: hired again at the full price, at once.
        bool                    fell = false;
        int                     readyOn = 0;
    };
    // What a side's hall has cost and seen (skirmish_sim reads it; saved).
    struct HallLedger {
        int hired = 0, revived = 0, fell = 0, left = 0, unpaidDays = 0;
        ResourcePool hireCost, wageCost, reviveCost;
    };
    struct HeroProgress { int level = 1; int xp = 0; };
    struct LevelUp { int level = 0; std::string skill, text; };

    int                              faction = Faction::Player;   // owner id in the control map; its treasury in TurnManager
    std::string                      roster = DEFAULT_ROSTER;     // data faction id (units, buildings, classes)
    Hero                             hero;         // position and troop stacks
    float                            moves    = DEFAULT_MOVES;
    float                            movesMax = DEFAULT_MOVES;
    std::unordered_set<HexCoord>     visible;
    std::unordered_set<HexCoord>     explored;
    std::unordered_set<std::string>  items;        // commander items and keepsakes
    std::map<std::string, std::string> equipped;   // slot → item id
    int                              itemDay = -1;
    std::string                      mapPower;
    std::set<std::string>            bitten;       // rabies, by unit id in the hero's army
    std::string                      tendedIn;     // town where the bitten were tended last endDay()
    std::map<std::string, int>       fieldworkStock;
    std::vector<Special>             specials;
    std::vector<Special>             departedSpecials;
    std::vector<Special>             hall;         // class characters back at their hall: fallen, or left unpaid
    HallLedger                       hallLedger;
    HeroProgress                     heroProgress;
    int                              capReachedDay = -1;   // first day at the map's level cap, -1 = not yet
    int                              xpLostToCap = 0;
    std::string                      path;         // chosen at level 2 ("" = not yet)
    std::vector<std::string>         learned;      // path skills granted, in order
    std::vector<LevelUp>             levelUps;     // for the pop-up
    std::unordered_set<HexCoord>     visitedOnce;  // one-time sites this side has used
    int                              stablesWeek = 0;
    bool                             heroBeaten = false;   // versus: the hero fell and is off the map (see endTurn())
    bool                             defeated   = false;   // versus: no town and no hero; out of the turn order for good
    // Another side's hero as this side last saw it (versus; saved): where, when, and with what troops.
    // beaten: this side beat it there (or beat off its attack), and has not seen it since.
    struct Sighting { HexCoord pos; int day = 0; std::vector<std::pair<std::string, int>> army; bool beaten = false; };
    std::map<int, Sighting>          heroesSeen;   // by side index
    std::unordered_map<HexCoord, std::string> campsSeen;   // neutral camps as this side last saw them: cell → guards JSON (saved)
    // A site (town, mine, dwelling) another side held when this side last saw it
    // (versus; saved): when, whose (faction), and who stood to defend it, with their bonus.
    struct SiteSighting {
        int day = 0, faction = 0;
        std::vector<std::pair<std::string, int>> army;
        int attack = 0, defense = 0, speed = 0;
        bool readiedShot = false;
    };
    std::unordered_map<HexCoord, SiteSighting> sitesSeen;
    bool                             ai         = false;   // versus: the computer plays this side (SideAI.h drives it; the session never moves it itself)
};
