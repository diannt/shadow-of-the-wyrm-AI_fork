// LoreIngestor — Phase 4 standalone tool
// Parses creature XML + localisation .ini, vectorizes via Ollama,
// upserts to Qdrant collection "sotw_lore".
//
// Build: premake4 gmake && make config=cursesdebug LoreIngestor

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>
#include <regex>
#include <chrono>
#include <ctime>

#include <curl/curl.h>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

// ---------- HTTP helpers (libcurl) ----------

static size_t write_cb(char* ptr, size_t sz, size_t nmemb, void* ud)
{
    static_cast<std::string*>(ud)->append(ptr, sz * nmemb);
    return sz * nmemb;
}

struct HttpResp { std::string body; long status = 0; };

HttpResp http(const std::string& url, const std::string& method,
              const std::string& body = "")
{
    HttpResp r;
    CURL* c = curl_easy_init();
    if (!c) return r;
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &r.body);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 60L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);

    struct curl_slist* hdrs = nullptr;
    hdrs = curl_slist_append(hdrs, "Content-Type: application/json");
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, hdrs);

    if (method == "PUT") {
        curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, "PUT");
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, body.c_str());
    } else if (method == "POST") {
        curl_easy_setopt(c, CURLOPT_POST, 1L);
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, body.c_str());
    } else {
        curl_easy_setopt(c, CURLOPT_HTTPGET, 1L);
    }

    curl_easy_perform(c);
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &r.status);
    curl_slist_free_all(hdrs);
    curl_easy_cleanup(c);
    return r;
}

// ---------- Ollama embed ----------

std::vector<float> embed(const std::string& ollama_url,
                          const std::string& model,
                          const std::string& text)
{
    json req = {{"model", model}, {"prompt", text}};
    auto r = http(ollama_url + "/api/embeddings", "POST", req.dump());
    std::vector<float> v;
    if (r.status != 200) return v;
    try {
        auto p = json::parse(r.body);
        for (auto& x : p["embedding"]) v.push_back(x.get<float>());
    } catch (...) {}
    return v;
}

// ---------- Parse .ini localisation ----------

std::map<std::string, std::string> load_ini(const std::string& path)
{
    std::map<std::string, std::string> m;
    std::ifstream f(path);
    std::string line;
    while (std::getline(f, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        m[line.substr(0, eq)] = line.substr(eq + 1);
    }
    return m;
}

// ---------- Parse creature XML (regex-based, no Xerces needed) ----------

struct CreatureEntry {
    std::string id;
    std::string name;         // from ShortDescriptionSID lookup
    std::string description;  // from DescriptionSID lookup
    std::string details;      // from TextDetailsSID lookup
};

std::vector<CreatureEntry> parse_creatures(const std::string& xml_path,
                                            const std::map<std::string, std::string>& ini)
{
    std::ifstream f(xml_path);
    if (!f.is_open()) { std::cerr << "Cannot open " << xml_path << "\n"; return {}; }
    std::ostringstream ss; ss << f.rdbuf();
    std::string xml = ss.str();

    std::vector<CreatureEntry> entries;
    // Match each <Creature id="...">...</Creature> block.
    // Use R"re(...)re" delimiter to avoid early termination on )" sequences.
    std::regex creature_re(R"re(<Creature\s+id\s*=\s*"([^"]+)"[^>]*>([\s\S]*?)</Creature>)re",
                            std::regex::ECMAScript);
    std::regex text_re(R"re(<TextDetailsSID>([\w]+)</TextDetailsSID>)re");

    for (auto it = std::sregex_iterator(xml.begin(), xml.end(), creature_re);
         it != std::sregex_iterator(); ++it)
    {
        CreatureEntry e;
        e.id = (*it)[1];
        std::string body = (*it)[2];

        // Extract short desc SID.
        std::smatch m;
        std::regex short_re(R"(<ShortDescriptionSID>([\w]+)</ShortDescriptionSID>)");
        if (std::regex_search(body, m, short_re)) {
            auto it2 = ini.find(m[1].str());
            if (it2 != ini.end()) e.name = it2->second;
        }
        std::regex desc_re(R"(<DescriptionSID>([\w]+)</DescriptionSID>)");
        if (std::regex_search(body, m, desc_re)) {
            auto it2 = ini.find(m[1].str());
            if (it2 != ini.end()) e.description = it2->second;
        }
        if (std::regex_search(body, m, text_re)) {
            auto it2 = ini.find(m[1].str());
            if (it2 != ini.end()) e.details = it2->second;
        }

        if (!e.name.empty()) entries.push_back(e);
    }
    return entries;
}

// ---------- Main ----------

int main()
{
    const std::string OLLAMA = "http://172.29.64.1:11434";
    const std::string EMBED_MODEL = "nomic-embed-text:latest";
    const std::string QDRANT = "http://localhost:6333";
    const std::string COLLECTION = "sotw_lore";

    std::cout << "[LoreIngestor] Starting...\n";

    // Load localisation.
    auto ini = load_ini("shadowofthewyrmtext_en.ini");
    std::cout << "[LoreIngestor] Loaded " << ini.size() << " locale strings.\n";

    // Parse creatures.
    auto creatures = parse_creatures("data/ShadowOfTheWyrm_Creatures.xml", ini);
    std::cout << "[LoreIngestor] Parsed " << creatures.size() << " creatures.\n";

    // Ensure Qdrant collection.
    std::string col_url = QDRANT + "/collections/" + COLLECTION;
    auto check = http(col_url, "GET");
    if (check.status != 200) {
        json schema = {{"vectors", {{"size", 768}, {"distance", "Cosine"}}}};
        auto cr = http(col_url, "PUT", schema.dump());
        if (cr.status != 200 && cr.status != 201) {
            std::cerr << "[LoreIngestor] Failed to create collection: " << cr.body << "\n";
            return 1;
        }
        std::cout << "[LoreIngestor] Created collection '" << COLLECTION << "'.\n";
    } else {
        std::cout << "[LoreIngestor] Collection '" << COLLECTION << "' already exists.\n";
    }

    // Vectorize and upsert in batches of 20.
    int upserted = 0;
    json points = json::array();
    int id_counter = 0;

    auto flush = [&]() {
        if (points.empty()) return;
        json body = {{"points", points}};
        auto r = http(QDRANT + "/collections/" + COLLECTION + "/points", "PUT", body.dump());
        if (r.status == 200) {
            upserted += static_cast<int>(points.size());
            std::cout << "[LoreIngestor] Upserted " << upserted << " points so far...\n";
        } else {
            std::cerr << "[LoreIngestor] Upsert failed: " << r.body << "\n";
        }
        points = json::array();
    };

    for (auto& c : creatures) {
        // Build lore text.
        std::string text = c.name + ": " + c.description;
        if (!c.details.empty()) text += ". " + c.details;

        auto vec = embed(OLLAMA, EMBED_MODEL, text);
        if (vec.empty()) {
            std::cerr << "[LoreIngestor] Embed failed for " << c.id << ", skipping.\n";
            continue;
        }

        json jvec = json::array();
        for (float v : vec) jvec.push_back(v);
        points.push_back({
            {"id", id_counter++},
            {"vector", jvec},
            {"payload", {{"text", text}, {"type", "creature"}, {"orig_id", c.id}}}
        });

        if (points.size() >= 20) flush();
    }
    flush();

    std::cout << "[LoreIngestor] Done! " << upserted << " points ingested into '" << COLLECTION << "'.\n";
    return 0;
}
