#include "LLMActionTranslator.hpp"
#ifdef ENABLE_NEURO

#include <nlohmann/json.hpp>
#include <map>
#include <cctype>

using json = nlohmann::json;

std::vector<int> LLMActionTranslator::translate(const std::string& llm_json,
                                                  std::string& out_thought)
{
    out_thought.clear();
    std::vector<int> fallback = {'s'}; // wait

    try {
        // Strip markdown code fences if present.
        std::string raw = llm_json;
        auto fence_start = raw.find("```");
        if (fence_start != std::string::npos) {
            auto json_start = raw.find('{', fence_start);
            auto json_end = raw.rfind('}');
            if (json_start != std::string::npos && json_end != std::string::npos) {
                raw = raw.substr(json_start, json_end - json_start + 1);
            }
        } else {
            // Find first { and last } to extract JSON from any surrounding text.
            auto json_start = raw.find('{');
            auto json_end = raw.rfind('}');
            if (json_start != std::string::npos && json_end != std::string::npos) {
                raw = raw.substr(json_start, json_end - json_start + 1);
            }
        }

        auto parsed = json::parse(raw);

        if (parsed.contains("thought")) {
            out_thought = parsed["thought"].get<std::string>();
        }

        if (!parsed.contains("action")) return fallback;

        std::string action = parsed["action"].get<std::string>();
        // Normalize action to lowercase.
        for (char& c : action) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

        if (action == "wait" || action == "search") return {'s'};
        if (action == "pickup" || action == "pick_up") return {','};
        if (action == "inventory") return {'i'};
        if (action == "eat") return {'e'};
        if (action == "chat") return {'C'};
        if (action == "cast") return {'z'};
        if (action == "pray") return {'_'};
        if (action == "rest") return {'5'};
        if (action == "save") return {'S'};
        if (action == "yes") return {'y'};
        if (action == "no") return {'n'};

        if (action == "stairs") {
            std::string dir = parsed.value("direction", "down");
            for (char& c : dir) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return {dir == "up" ? '<' : '>'};
        }

        if (action == "move") {
            std::string dir = parsed.value("direction", "");
            for (char& c : dir) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

            if (dir == "north" || dir == "n") return {'8'};
            if (dir == "south" || dir == "s") return {'2'};
            if (dir == "east"  || dir == "e") return {'6'};
            if (dir == "west"  || dir == "w") return {'4'};
            if (dir == "northeast" || dir == "ne") return {'9'};
            if (dir == "northwest" || dir == "nw") return {'7'};
            if (dir == "southeast" || dir == "se") return {'3'};
            if (dir == "southwest" || dir == "sw") return {'1'};
        }

    } catch (...) {
        // Any parse failure → wait.
    }
    return fallback;
}

#endif // ENABLE_NEURO
