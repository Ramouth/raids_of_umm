#include "WorldMap.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>
#include <algorithm>
#include <stdexcept>

using json = nlohmann::json;

// ── Internal helpers ──────────────────────────────────────────────────────────

// Deterministic noise: returns float in [0, 1) for any (q, r).
static float pseudoNoise(int q, int r, uint32_t seed) noexcept {
    auto h = static_cast<uint32_t>(q * 374761393 + r * 668265263 + seed * 2246822519u);
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>(h & 0xFFFFu) / 65536.0f;
}

// ── Terrain / ObjType string tables ──────────────────────────────────────────

static const char* terrainToStr(Terrain t) noexcept {
    switch (t) {
        case Terrain::Sand:     return "sand";
        case Terrain::Dune:     return "dune";
        case Terrain::Rock:     return "rock";
        case Terrain::Oasis:    return "oasis";
        case Terrain::Ruins:    return "ruins";
        case Terrain::Obsidian: return "obsidian";
        case Terrain::Mountain: return "mountain";
        case Terrain::River:    return "river";
        case Terrain::Wall:     return "wall";
        case Terrain::Battle:   return "battle";
        case Terrain::Grass:         return "grass";
        case Terrain::Forest:        return "forest";
        case Terrain::Highland:      return "highland";
        case Terrain::GrassSandEdge:  return "grass_sand_edge";
        case Terrain::GrassSandEdge2: return "grass_sand_edge_2";
        case Terrain::Lake:           return "lake";
        case Terrain::Swamp:          return "swamp";
        case Terrain::Snow:           return "snow";
        default:                      return "sand";
    }
}

static Terrain terrainFromStr(const std::string& s) noexcept {
    if (s == "dune")     return Terrain::Dune;
    if (s == "rock")     return Terrain::Rock;
    if (s == "oasis")    return Terrain::Oasis;
    if (s == "ruins")    return Terrain::Ruins;
    if (s == "obsidian") return Terrain::Obsidian;
    if (s == "mountain") return Terrain::Mountain;
    if (s == "river")    return Terrain::River;
    if (s == "wall")     return Terrain::Wall;
    if (s == "battle")   return Terrain::Battle;
    if (s == "grass")           return Terrain::Grass;
    if (s == "forest")          return Terrain::Forest;
    if (s == "highland")        return Terrain::Highland;
    if (s == "lake")            return Terrain::Lake;
    if (s == "swamp")           return Terrain::Swamp;
    if (s == "snow")            return Terrain::Snow;
    if (s == "grass_sand_edge")   return Terrain::GrassSandEdge;
    if (s == "grass_sand_edge_2") return Terrain::GrassSandEdge2;
    return Terrain::Sand;
}

static const char* objTypeToStr(ObjType t) noexcept {
    switch (t) {
        case ObjType::Town:         return "town";
        case ObjType::Dungeon:      return "dungeon";
        case ObjType::GoldMine:     return "gold_mine";
        case ObjType::CrystalMine:  return "crystal_mine";
        case ObjType::Artifact:     return "artifact";
        case ObjType::Sawmill:      return "sawmill";
        case ObjType::Quarry:       return "quarry";
        case ObjType::ObsidianVent: return "obsidian_vent";
        case ObjType::OldMine:      return "old_mine";
        case ObjType::QuestGiver:   return "quest_giver";
        case ObjType::Guard:        return "guard";
        case ObjType::Pickup:       return "pickup";
        case ObjType::Mill:         return "mill";
        case ObjType::Watchtower:   return "watchtower";
        case ObjType::Stables:      return "stables";
        case ObjType::LearningStone:return "learning_stone";
        case ObjType::Dwelling:     return "dwelling";
        case ObjType::Obelisk:      return "obelisk";
        default:                    return "town";
    }
}

static ObjType objTypeFromStr(const std::string& s) noexcept {
    if (s == "dungeon")       return ObjType::Dungeon;
    if (s == "gold_mine")     return ObjType::GoldMine;
    if (s == "crystal_mine")  return ObjType::CrystalMine;
    if (s == "artifact")      return ObjType::Artifact;
    if (s == "sawmill")       return ObjType::Sawmill;
    if (s == "quarry")        return ObjType::Quarry;
    if (s == "obsidian_vent") return ObjType::ObsidianVent;
    if (s == "old_mine")      return ObjType::OldMine;
    if (s == "quest_giver")   return ObjType::QuestGiver;
    if (s == "guard")         return ObjType::Guard;
    if (s == "pickup")        return ObjType::Pickup;
    if (s == "mill")          return ObjType::Mill;
    if (s == "watchtower")    return ObjType::Watchtower;
    if (s == "stables")       return ObjType::Stables;
    if (s == "learning_stone")return ObjType::LearningStone;
    if (s == "dwelling")      return ObjType::Dwelling;
    if (s == "obelisk")       return ObjType::Obelisk;
    return ObjType::Town;
}

// ── WorldMap ──────────────────────────────────────────────────────────────────

WorldMap WorldMap::clone() const {
    WorldMap copy;
    copy.m_name   = m_name;
    copy.m_radius = m_radius;
    copy.m_start  = m_start;
    copy.m_skirmishSides = m_skirmishSides;
    copy.m_objects = m_objects;
    for (const auto& [coord, tile] : m_grid)
        copy.m_grid.set(coord, tile);
    return copy;
}

void WorldMap::clear(int radius) {
    m_grid   = HexGrid<MapTile>{};
    m_objects.clear();
    m_radius = radius;
    m_start.reset();
    m_skirmishSides.clear();

    // Fill with bare Sand tiles so the editor has a canvas.
    for (int q = -radius; q <= radius; ++q) {
        int r1 = std::max(-radius, -q - radius);
        int r2 = std::min( radius, -q + radius);
        for (int r = r1; r <= r2; ++r)
            m_grid.set({q, r}, makeTile(Terrain::Sand));
    }
}

void WorldMap::generateProcedural(int radius, uint32_t seed) {
    m_radius = radius;
    m_grid   = HexGrid<MapTile>{};
    m_objects.clear();
    m_start.reset();
    m_skirmishSides.clear();

    // ── Terrain generation ───────────────────────────────────────────────────
    for (int q = -radius; q <= radius; ++q) {
        int r1 = std::max(-radius, -q - radius);
        int r2 = std::min( radius, -q + radius);
        for (int r = r1; r <= r2; ++r) {
            HexCoord coord{q, r};
            float n    = pseudoNoise(q, r, seed);
            float dist = static_cast<float>(coord.length()) / static_cast<float>(radius);

            Terrain t;
            if      (n < 0.04f)                  t = Terrain::Oasis;
            else if (n < 0.12f)                  t = Terrain::Rock;
            else if (n < 0.18f)                  t = Terrain::Ruins;
            else if (n < 0.22f)                  t = Terrain::Obsidian;
            else if (n < 0.28f && dist > 0.25f) t = Terrain::Mountain;
            else if (n < 0.33f && dist < 0.75f) t = Terrain::River;
            else if (n < 0.53f && dist > 0.35f) t = Terrain::Dune;
            else                                 t = Terrain::Sand;

            m_grid.set(coord, makeTile(t));
        }
    }

    // ── Object placement ─────────────────────────────────────────────────────
    // Seeded positions so the same seed always gives the same layout.
    auto placed = [&](int q, int r, ObjType type, const char* name) {
        HexCoord pos{q, r};
        if (m_grid.has(pos))
            m_objects.push_back({pos, type, name});
    };

    placed(  0,  4, ObjType::Town,        "Umm'Natur"          );
    placed(  5, -3, ObjType::Dungeon,     "Tomb of Kha'Set"    );
    placed( -4,  6, ObjType::Dungeon,     "Buried Sanctum"     );
    placed(  3,  3, ObjType::GoldMine,    "Gold Vein"          );
    placed( -6, -2, ObjType::CrystalMine, "Crystal Seam"       );
    placed(  7, -6, ObjType::Artifact,    "Scarab of Eternity" );
    placed( -8,  4, ObjType::Artifact,    "Pharaoh's Eye"      );
    placed(  1, -7, ObjType::GoldMine,    "Sunken Treasury"    );

    ensureObjectTilesPassable();

    // Ensure hero spawn tile (origin) is always passable sand.
    m_grid.set({0, 0}, makeTile(Terrain::Sand));
}

void WorldMap::ensureObjectTilesPassable() {
    for (const auto& obj : m_objects) {
        MapTile* t = m_grid.get(obj.pos);
        if (!t) continue;
        if (!t->passable) {
            // Demote Obsidian to Ruins so the tile is accessible.
            t->terrain  = (t->terrain == Terrain::Obsidian) ? Terrain::Ruins : t->terrain;
            t->passable = true;
            t->moveCost = terrainDefaultMoveCost(t->terrain);
        }
    }
}

// ── Serialisation ─────────────────────────────────────────────────────────────

std::optional<std::string> WorldMap::saveJson(const std::string& path) const {
    try {
        json j;
        j["version"] = 1;
        j["name"]    = m_name;
        j["radius"]  = m_radius;

        json tiles = json::array();
        for (const auto& [coord, tile] : m_grid) {
            json t = {
                {"q",        coord.q},
                {"r",        coord.r},
                {"terrain",  terrainToStr(tile.terrain)},
                {"passable", tile.passable},
                {"moveCost", tile.moveCost},
                {"variant",  (int)tile.variant}
            };
            if (tile.rotation) t["rotation"] = (int)tile.rotation;  // omit when 0
            if (tile.road) t["road"] = true;  // omit key when false to keep maps compact
            tiles.push_back(std::move(t));
        }
        j["tiles"] = std::move(tiles);

        json objs = json::array();
        for (const auto& obj : m_objects) {
            objs.push_back({
                {"q",    obj.pos.q},
                {"r",    obj.pos.r},
                {"type", objTypeToStr(obj.type)},
                {"name", obj.name}
            });
            if (obj.factionId) objs.back()["factionId"] = obj.factionId;
            if (!obj.kind.empty()) objs.back()["kind"] = obj.kind;
        }
        j["objects"] = std::move(objs);
        if (m_start) j["start"] = {{"q", m_start->q}, {"r", m_start->r}};
        if (!m_skirmishSides.empty()) {   // omit the key on a story map
            json sides = json::array();
            for (const auto& side : m_skirmishSides) {
                sides.push_back({{"start", {side.start.q, side.start.r}}, {"roster", side.roster}});
                if (!side.control.empty()) sides.back()["control"] = side.control;   // omitted: the default
            }
            j["skirmish"] = {{"sides", std::move(sides)}};
        }

        std::ofstream f(path);
        if (!f.is_open())
            return "Cannot open file for writing: " + path;

        f << j.dump(2);
        return std::nullopt;   // success

    } catch (const std::exception& e) {
        return std::string("saveJson exception: ") + e.what();
    }
}

std::optional<std::string> WorldMap::loadJson(const std::string& path) {
    try {
        std::ifstream f(path);
        if (!f.is_open())
            return "Cannot open file for reading: " + path;

        json j = json::parse(f);

        int version = j.value("version", 0);
        if (version != 1)
            return "Unsupported map version: " + std::to_string(version);

        m_grid = HexGrid<MapTile>{};
        m_objects.clear();

        m_name   = j.value("name",   "Untitled Map");
        m_radius = j.value("radius", 0);
        m_start.reset();
        if (j.contains("start"))
            m_start = HexCoord{ j["start"].at("q").get<int>(), j["start"].at("r").get<int>() };
        m_skirmishSides.clear();
        if (j.contains("skirmish"))
            for (const auto& side : j["skirmish"].at("sides"))
                m_skirmishSides.push_back({ HexCoord{ side.at("start").at(0).get<int>(), side.at("start").at(1).get<int>() },
                                            side.at("roster").get<std::string>(), side.value("control", std::string{}) });

        for (const auto& t : j.at("tiles")) {
            HexCoord coord{ t.at("q").get<int>(), t.at("r").get<int>() };
            MapTile  tile;
            tile.terrain  = terrainFromStr(t.value("terrain",  "sand"));
            tile.passable = t.value("passable", true);
            tile.moveCost = t.value("moveCost", 1.0f);
            tile.variant  = static_cast<uint8_t>(t.value("variant",  0));
            tile.rotation = static_cast<uint8_t>(t.value("rotation", 0));
            tile.road     = t.value("road", false);
            if (tile.road) tile.moveCost = std::min(tile.moveCost, 0.5f);
            m_grid.set(coord, tile);
        }

        for (const auto& o : j.at("objects")) {
            MapObjectDef obj;
            obj.pos  = { o.at("q").get<int>(), o.at("r").get<int>() };
            obj.type     = objTypeFromStr(o.value("type", "town"));
            obj.name     = o.value("name", "");
            obj.factionId = o.value("factionId", 0);
            obj.kind      = o.value("kind", "");
            m_objects.push_back(std::move(obj));
        }

        return std::nullopt;   // success

    } catch (const std::exception& e) {
        return std::string("loadJson exception: ") + e.what();
    }
}

// ── Tile access ───────────────────────────────────────────────────────────────

const MapTile* WorldMap::tileAt(const HexCoord& c) const { return m_grid.get(c); }
MapTile*       WorldMap::tileAt(const HexCoord& c)       { return m_grid.get(c); }
bool           WorldMap::hasTile(const HexCoord& c) const { return m_grid.has(c); }
void           WorldMap::setTile(const HexCoord& c, MapTile tile) { m_grid.set(c, std::move(tile)); }
void           WorldMap::removeTile(const HexCoord& c) { m_grid.remove(c); }
size_t         WorldMap::tileCount() const { return m_grid.cellCount(); }

// ── Object access ─────────────────────────────────────────────────────────────

const MapObjectDef* WorldMap::objectAt(const HexCoord& c) const {
    for (const auto& obj : m_objects)
        if (obj.pos == c) return &obj;
    return nullptr;
}

void WorldMap::placeObject(MapObjectDef obj) {
    // Enforce one object per tile: replace any existing object at that position.
    removeObjectAt(obj.pos);
    m_objects.push_back(std::move(obj));
}

bool WorldMap::removeObjectAt(const HexCoord& c) {
    auto it = std::find_if(m_objects.begin(), m_objects.end(),
                           [&c](const MapObjectDef& o){ return o.pos == c; });
    if (it == m_objects.end()) return false;
    m_objects.erase(it);
    return true;
}

// ── Pathfinding ───────────────────────────────────────────────────────────────

std::vector<HexCoord> WorldMap::findPath(const HexCoord& from,
                                         const HexCoord& to) const {
    return m_grid.findPath(from, to,
        [](const HexCoord&, const MapTile& t) { return t.passable; });
}

std::vector<HexCoord> WorldMap::findPathWeighted(const HexCoord& from,
                                                  const HexCoord& to,
                                                  const std::function<bool(const HexCoord&)>& blocked,
                                                  const std::function<bool(const HexCoord&)>& opened) const {
    // A* needs an estimate that never overshoots: a road step (0.5) is the
    // cheapest there is, so distance is scaled by the cheapest tile on the map.
    float cheapest = 1.0f;
    auto open = [&](const HexCoord& c, const MapTile& t) { return t.passable || (opened && opened(c)); };
    for (const auto& [c, t] : m_grid)
        if (open(c, t) && t.moveCost > 0.0f) cheapest = std::min(cheapest, t.moveCost);
    return m_grid.findPath(
        from, to,
        [&](const HexCoord& c, const MapTile& t) { return open(c, t) && !(blocked && blocked(c)); },
        [this](const HexCoord& /*from*/, const HexCoord& to) {
            const MapTile* t = m_grid.get(to);
            return t ? t->moveCost : 1.0f;
        },
        cheapest);
}
