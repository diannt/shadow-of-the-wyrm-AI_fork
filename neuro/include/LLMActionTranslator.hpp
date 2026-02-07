#pragma once
#ifdef ENABLE_NEURO

#include <string>
#include <vector>

class LLMActionTranslator
{
  public:
    // Parse LLM JSON response → ordered list of key codes to enqueue.
    // On parse failure returns {'s'} (wait/search).
    // Also extracts the "thought" field into out_thought.
    static std::vector<int> translate(const std::string& llm_json,
                                       std::string& out_thought);
};

#endif // ENABLE_NEURO
