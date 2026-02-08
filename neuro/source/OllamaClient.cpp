#include "OllamaClient.hpp"
#ifdef ENABLE_NEURO

// httplib included ONLY here to avoid ODR violations.
#define CPPHTTPLIB_THREAD_POOL_COUNT 1
#include "httplib.h"
#include <nlohmann/json.hpp>

using json = nlohmann::json;

OllamaClient::OllamaClient(const std::string& host, int port,
                             const std::string& model)
    : host_(host), port_(port), model_(model)
{
}

OllamaResponse OllamaClient::chat(const std::vector<ChatMessage>& messages,
                                    int max_tokens)
{
    OllamaResponse resp;
    try {
        httplib::Client cli(host_, port_);
        cli.set_connection_timeout(5, 0);
        cli.set_read_timeout(60, 0);

        json msgs = json::array();
        for (const auto& m : messages) {
            msgs.push_back({{"role", m.role}, {"content", m.content}});
        }

        json body = {
            {"model", model_},
            {"messages", msgs},
            {"stream", false},
            {"options", {{"num_predict", max_tokens}}}
        };

        auto res = cli.Post("/api/chat", body.dump(), "application/json");
        if (!res || res->status != 200) {
            resp.error = res ? res->body : "connection failed";
            return resp;
        }

        auto parsed = json::parse(res->body);
        resp.content = parsed["message"]["content"].get<std::string>();
        resp.success = true;
    } catch (const std::exception& e) {
        resp.error = e.what();
    }
    return resp;
}

std::vector<float> OllamaClient::embed(const std::string& text,
                                         const std::string& embed_model)
{
    std::vector<float> result;
    try {
        httplib::Client cli(host_, port_);
        cli.set_connection_timeout(5, 0);
        cli.set_read_timeout(30, 0);

        json body = {{"model", embed_model}, {"prompt", text}};
        auto res = cli.Post("/api/embeddings", body.dump(), "application/json");
        if (!res || res->status != 200) return result;

        auto parsed = json::parse(res->body);
        for (auto& v : parsed["embedding"]) {
            result.push_back(v.get<float>());
        }
    } catch (...) {
        result.clear();
    }
    return result;
}

#endif // ENABLE_NEURO
