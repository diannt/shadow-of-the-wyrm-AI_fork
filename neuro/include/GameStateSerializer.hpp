#pragma once
#ifdef ENABLE_NEURO

#include <memory>
#include <string>
#include <vector>

class Creature;
class Map;

class GameStateSerializer
{
  public:
    // Dump current player/map/quest state to a compact JSON string.
    // recent_messages: last N game messages from MessageObserver.
    static std::string to_json(std::shared_ptr<Creature> player,
                               std::shared_ptr<Map> current_map,
                               std::shared_ptr<Map> fov_map,
                               const std::vector<std::string>& recent_messages);
};

#endif // ENABLE_NEURO
