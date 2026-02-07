#pragma once
#ifdef ENABLE_NEURO

#include <memory>
#include <string>
#include <vector>
#include <deque>
#include <mutex>

#include "OllamaClient.hpp"
#include "QdrantClient.hpp"

class Creature;
class Map;
class LLMKeyboardController;

// Orchestrator singleton: serialize → RAG → LLM → enqueue keys.
class StreamerPersona
{
  public:
    static StreamerPersona& instance()
    {
        static StreamerPersona sp;
        return sp;
    }

    // Called once at startup with the controller to enqueue into.
    void init(std::shared_ptr<LLMKeyboardController> controller);

    // Returns the LLM controller (for late-binding into the player strategy).
    std::shared_ptr<LLMKeyboardController> get_controller() const { return controller_; }

    // True after init() has been called successfully.
    bool is_initialized() const { return initialized_; }

    // Called each player turn.  Blocks until LLM responds.
    void decide(std::shared_ptr<Creature> player,
                std::shared_ptr<Map> current_map,
                std::shared_ptr<Map> fov_map);

    // Recent LLM "thoughts" for the TUI panel.
    std::vector<std::string> get_chat_log() const;

  private:
    StreamerPersona();

    // Load system prompt from data/neuro_persona.txt.
    std::string load_system_prompt() const;

    // Retrieve lore from Qdrant for visible creature names.
    std::string query_lore(const std::vector<std::string>& creature_names);

    std::shared_ptr<LLMKeyboardController> controller_;
    std::unique_ptr<OllamaClient> ollama_;
    std::unique_ptr<QdrantClient> qdrant_;

    std::string system_prompt_;
    std::vector<ChatMessage> history_;

    mutable std::mutex log_mutex_;
    std::deque<std::string> chat_log_; // last 20 thoughts
    static constexpr size_t LOG_SIZE = 20;

    std::string collection_name_; // e.g. "wyrm_lore"
    bool initialized_ = false;

    // HP tracking for outcome feedback.
    int prev_hp_ = -1;

    // Repeat-action stall detection.
    int last_key_ = 0;
    int repeat_count_ = 0;
    static constexpr int MAX_REPEAT = 3;
};

#endif // ENABLE_NEURO
