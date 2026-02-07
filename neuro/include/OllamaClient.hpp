#pragma once
#ifdef ENABLE_NEURO

#include <string>
#include <vector>

struct ChatMessage {
    std::string role;    // "system", "user", "assistant"
    std::string content;
};

struct OllamaResponse {
    bool success = false;
    std::string content;
    std::string error;
};

class OllamaClient
{
  public:
    OllamaClient(const std::string& host, int port, const std::string& model);

    // Blocking chat completion. Returns assistant reply.
    OllamaResponse chat(const std::vector<ChatMessage>& messages,
                        int max_tokens = 256);

    // Single embedding call. Returns 768-dim vector (nomic-embed-text).
    std::vector<float> embed(const std::string& text,
                             const std::string& embed_model = "nomic-embed-text:latest");

  private:
    std::string host_;
    int port_;
    std::string model_;
};

#endif // ENABLE_NEURO
