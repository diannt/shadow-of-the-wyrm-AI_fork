#include "GameStateSerializer.hpp"
#ifdef ENABLE_NEURO

#include <map>
#include <algorithm>
#include <nlohmann/json.hpp>
#include "Creature.hpp"
#include "Map.hpp"
#include "Tile.hpp"
#include "tiles.hpp"
#include "Game.hpp"
#include "Quests.hpp"

using json = nlohmann::json;

// Map a tile to a single display character for the LLM.
static char tile_char(std::shared_ptr<Tile> tile)
{
    if (!tile) return '#';
    TileSuperType st = tile->get_tile_super_type();
    if (st == TileSuperType::TILE_SUPER_TYPE_WATER) return '~';
    switch (tile->get_tile_type()) {
        case TileType::TILE_TYPE_ROCK:
        case TileType::TILE_TYPE_MOUNTAINS:      return '^';
        case TileType::TILE_TYPE_TREE:
        case TileType::TILE_TYPE_FOREST:
        case TileType::TILE_TYPE_FRUIT_TREE:
        case TileType::TILE_TYPE_EVERGREEN_TREE: return 'T';
        case TileType::TILE_TYPE_UP_STAIRCASE:   return '<';
        case TileType::TILE_TYPE_DOWN_STAIRCASE: return '>';
        case TileType::TILE_TYPE_DUNGEON:
        case TileType::TILE_TYPE_CAVERN:         return '.';
        case TileType::TILE_TYPE_ROAD:           return '=';
        case TileType::TILE_TYPE_VILLAGE:        return 'V';
        default:                                 return ',';
    }
}

std::string GameStateSerializer::to_json(std::shared_ptr<Creature> player,
                                          std::shared_ptr<Map> current_map,
                                          std::shared_ptr<Map> fov_map,
                                          const std::vector<std::string>& recent_messages)
{
    json state;

    // Player stats.
    if (player) {
        json p;
        p["name"] = player->get_name();
        p["race"] = player->get_race_id();
        p["class"] = player->get_class_id();
        p["level"] = player->get_level().get_current();
        p["hp_current"] = player->get_health().get_current();
        p["hp_base"] = player->get_health().get_base();
        p["experience"] = static_cast<int>(player->get_experience_points());
        state["player"] = p;
    }

    // Player position and 7x7 nearby tile grid.
    Coordinate player_pos = {0, 0};
    if (player && current_map) {
        try { player_pos = current_map->get_location(player->get_id()); }
        catch (...) {}
    }
    state["player_pos"] = {{"row", player_pos.first}, {"col", player_pos.second}};

    // Build creature-position lookup from fov_map.
    std::map<Coordinate, char> creature_at;
    if (fov_map) {
        try {
            for (auto& [cid, loc_c] : fov_map->get_locations_with_creatures()) {
                auto& [coord, c] = loc_c;
                if (c && !c->get_is_player()) creature_at[coord] = 'E';
            }
        } catch (...) {}
    }

    // Build 7x7 grid centred on player (@).
    const int RADIUS = 3;
    std::string nearby;
    for (int dr = -RADIUS; dr <= RADIUS; ++dr) {
        for (int dc = -RADIUS; dc <= RADIUS; ++dc) {
            if (dr == 0 && dc == 0) { nearby += '@'; continue; }
            Coordinate co = {player_pos.first + dr, player_pos.second + dc};
            if (creature_at.count(co)) { nearby += creature_at[co]; continue; }
            char ch = '#';
            if (current_map) {
                auto tile = current_map->at(co);
                ch = tile_char(tile);
            }
            nearby += ch;
        }
        if (dr < RADIUS) nearby += '\n';
    }
    state["nearby_map"] = nearby;

    // Visible creatures from FOV map.
    json visible = json::array();
    if (fov_map) {
        auto creatures = fov_map->get_creatures();
        for (auto& [id, c] : creatures) {
            if (c && !c->get_is_player()) {
                visible.push_back(c->get_name());
            }
        }
    }
    state["visible_creatures"] = visible;

    // Quest summary.
    try {
        Game& game = Game::instance();
        Quests& quests = game.get_quests_ref();
        json qlist = json::array();
        for (auto& [qid, q] : quests.get_in_progress_quests()) {
            qlist.push_back(qid);
        }
        state["active_quests"] = qlist;
    } catch (...) {
        state["active_quests"] = json::array();
    }

    // Recent game messages.
    json msgs = json::array();
    for (const auto& m : recent_messages) {
        msgs.push_back(m);
    }
    state["recent_messages"] = msgs;

    return state.dump();
}

#endif // ENABLE_NEURO
