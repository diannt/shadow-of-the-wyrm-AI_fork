#include "StreamerPersona.hpp"
#ifdef ENABLE_NEURO

#include <fstream>
#include <sstream>
#include <stdexcept>
#include <nlohmann/json.hpp>

#include "NeuroConfig.hpp"
#include "MessageObserver.hpp"
#include "GameStateSerializer.hpp"
#include "LLMActionTranslator.hpp"
#include "LLMKeyboardController.hpp"
#include "Map.hpp"
#include "Creature.hpp"

using json = nlohmann::json;

StreamerPersona::StreamerPersona() = default;

void StreamerPersona::init(std::shared_ptr<LLMKeyboardController> controller)
{
    controller_ = controller;

    NeuroConfig cfg;
    ollama_ = std::make_unique<OllamaClient>(cfg.ollama_host, cfg.ollama_port, cfg.llm_model);
    qdrant_ = std::make_unique<QdrantClient>(cfg.qdrant_host, cfg.qdrant_port);
    collection_name_ = cfg.collection;

    system_prompt_ = load_system_prompt();
    initialized_ = true;
}

std::string StreamerPersona::load_system_prompt() const
{
    std::ifstream f("data/neuro_persona.txt");
    if (!f.is_open()) {
        return "You are Aldric, a human fighter. Each turn output ONLY a JSON action.";
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

std::string StreamerPersona::query_lore(const std::vector<std::string>& creature_names)
{
    if (creature_names.empty()) return {};
    try {
        std::string query = "How do I fight or survive against " + creature_names[0] + "?";
        auto vec = ollama_->embed(query);
        if (vec.empty()) return {};

        auto results = qdrant_->search(collection_name_, vec, 3);
        std::string lore;
        for (auto& r : results) {
            lore += r.text + "\n";
        }
        return lore;
    } catch (...) {
        return {};
    }
}

void StreamerPersona::decide(std::shared_ptr<Creature> player,
                               std::shared_ptr<Map> current_map,
                               std::shared_ptr<Map> fov_map)
{
    if (!initialized_) return;

    // Gather recent messages.
    auto recent = MessageObserver::instance().get_recent(15);

    // Serialize world state.
    std::string state_json = GameStateSerializer::to_json(player, current_map, fov_map, recent);

    // Extract visible creature names for RAG.
    std::vector<std::string> visible_names;
    try {
        if (fov_map) {
            for (auto& [id, c] : fov_map->get_creatures()) {
                if (c && !c->get_is_player()) {
                    visible_names.push_back(c->get_name());
                }
            }
        }
    } catch (...) {}

    std::string lore = query_lore(visible_names);

    // Build prompt messages.
    std::vector<ChatMessage> messages;
    messages.push_back({"system", system_prompt_});

    // Include history (last 6 turns to stay within context).
    size_t hist_start = history_.size() > 6 ? history_.size() - 6 : 0;
    for (size_t i = hist_start; i < history_.size(); ++i) {
        messages.push_back(history_[i]);
    }

    // Poll user chat file for viewer messages.
    {
        std::ifstream chat_f("data/user_chat.txt");
        if (chat_f.is_open()) {
            std::ostringstream cs; cs << chat_f.rdbuf();
            std::string chat_text = cs.str();
            chat_f.close();
            if (!chat_text.empty()) {
                history_.push_back({"user", "[VIEWER]: " + chat_text});
                // Truncate file after reading.
                std::ofstream clear_f("data/user_chat.txt", std::ios::trunc);
            }
        }
    }

    // Build current turn user message.
    std::string user_content = "GAME STATE:\n" + state_json;
    if (!lore.empty()) {
        user_content += "\n\nRELEVANT LORE:\n" + lore;
    }
    user_content += "\n\nRespond with a single JSON action object.";
    messages.push_back({"user", user_content});

    // Call LLM.
    OllamaResponse resp = ollama_->chat(messages, 128);

    std::string thought;
    std::vector<int> keys;
    if (resp.success) {
        keys = LLMActionTranslator::translate(resp.content, thought);
        // Store assistant reply in history.
        history_.push_back({"assistant", resp.content});
    } else {
        // Fallback: wait.
        keys = {'s'};
        thought = "[LLM error: " + resp.error + "]";
    }

    // Update chat log for TUI panel.
    {
        std::lock_guard<std::mutex> lk(log_mutex_);
        chat_log_.push_back(thought);
        if (chat_log_.size() > LOG_SIZE) chat_log_.pop_front();
    }

    // Enqueue key codes.
    if (controller_) {
        controller_->enqueue_sequence(keys);
    }
}

std::vector<std::string> StreamerPersona::get_chat_log() const
{
    std::lock_guard<std::mutex> lk(log_mutex_);
    return std::vector<std::string>(chat_log_.begin(), chat_log_.end());
}

#endif // ENABLE_NEURO
