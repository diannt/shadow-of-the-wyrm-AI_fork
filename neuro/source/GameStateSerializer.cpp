#include "GameStateSerializer.hpp"
#ifdef ENABLE_NEURO

#include <nlohmann/json.hpp>
#include "Creature.hpp"
#include "Map.hpp"
#include "Game.hpp"
#include "Quests.hpp"

using json = nlohmann::json;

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
