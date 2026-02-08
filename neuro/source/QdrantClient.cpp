#include "QdrantClient.hpp"
#ifdef ENABLE_NEURO

// Use libcurl to avoid ODR conflicts with httplib (which is included only in OllamaClient.cpp).
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <sstream>

using json = nlohmann::json;

namespace {
struct CurlResponse {
    std::string body;
    long status = 0;
};

static size_t write_cb(char* ptr, size_t size, size_t nmemb, void* userdata)
{
    auto* s = static_cast<std::string*>(userdata);
    s->append(ptr, size * nmemb);
    return size * nmemb;
}

CurlResponse curl_request(const std::string& url,
                            const std::string& method,
                            const std::string& body = "")
{
    CurlResponse resp;
    CURL* curl = curl_easy_init();
    if (!curl) return resp;

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &resp.body);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);

    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);

    if (method == "PUT") {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "PUT");
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
    } else if (method == "POST") {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
    } else if (method == "GET") {
        curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
    }

    curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &resp.status);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return resp;
}

std::string base_url(const std::string& host, int port)
{
    return "http://" + host + ":" + std::to_string(port);
}
} // anonymous namespace

QdrantClient::QdrantClient(const std::string& host, int port)
    : host_(host), port_(port)
{
}

bool QdrantClient::ensure_collection(const std::string& collection, int vector_size)
{
    try {
        std::string url = base_url(host_, port_) + "/collections/" + collection;
        auto res = curl_request(url, "GET");
        if (res.status == 200) return true;

        json body = {
            {"vectors", {
                {"size", vector_size},
                {"distance", "Cosine"}
            }}
        };
        auto cres = curl_request(url, "PUT", body.dump());
        return cres.status == 200 || cres.status == 201;
    } catch (...) {
        return false;
    }
}

bool QdrantClient::upsert(const std::string& collection,
                            const std::vector<QdrantPoint>& points)
{
    if (points.empty()) return true;
    try {
        json jpoints = json::array();
        for (size_t i = 0; i < points.size(); ++i) {
            json vec = json::array();
            for (float v : points[i].vector) vec.push_back(v);
            jpoints.push_back({
                {"id", static_cast<int>(i)},
                {"vector", vec},
                {"payload", {{"text", points[i].text}, {"type", points[i].type}, {"orig_id", points[i].id}}}
            });
        }
        json body = {{"points", jpoints}};

        std::string url = base_url(host_, port_) + "/collections/" + collection + "/points";
        auto res = curl_request(url, "PUT", body.dump());
        return res.status == 200;
    } catch (...) {
        return false;
    }
}

std::vector<QdrantSearchResult> QdrantClient::search(const std::string& collection,
                                                       const std::vector<float>& query_vec,
                                                       int top_k)
{
    std::vector<QdrantSearchResult> results;
    try {
        json qvec = json::array();
        for (float v : query_vec) qvec.push_back(v);
        json body = {{"vector", qvec}, {"limit", top_k}, {"with_payload", true}};

        std::string url = base_url(host_, port_) + "/collections/" + collection + "/points/search";
        auto res = curl_request(url, "POST", body.dump());
        if (res.status != 200) return results;

        auto parsed = json::parse(res.body);
        for (auto& hit : parsed["result"]) {
            QdrantSearchResult r;
            r.text = hit["payload"]["text"].get<std::string>();
            r.score = hit["score"].get<float>();
            results.push_back(r);
        }
    } catch (...) {
        results.clear();
    }
    return results;
}

#endif // ENABLE_NEURO
