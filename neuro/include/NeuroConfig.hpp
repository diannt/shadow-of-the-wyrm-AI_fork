#pragma once
// Phase 1 stub — full implementation in Phase 2+
#ifdef ENABLE_NEURO

#include <string>

struct NeuroConfig {
    std::string ollama_host  = "172.29.64.1";
    int         ollama_port  = 11434;
    std::string llm_model    = "PetrosStav/gemma3-tools:4b";
    std::string embed_model  = "nomic-embed-text:latest";
    std::string qdrant_host  = "localhost";
    int         qdrant_port  = 6333;
    std::string collection   = "sotw_lore";
    std::string persona_file = "data/neuro_persona.txt";
    bool        enabled      = false;
};

#endif // ENABLE_NEURO
