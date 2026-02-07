#pragma once
#ifdef ENABLE_NEURO

#include <string>
#include <vector>

struct QdrantPoint {
    std::string id;
    std::vector<float> vector;
    std::string text;
    std::string type; // "creature", "quest", "item"
};

struct QdrantSearchResult {
    std::string text;
    float score;
};

class QdrantClient
{
  public:
    QdrantClient(const std::string& host, int port);

    // Ensure collection exists with correct vector config.
    bool ensure_collection(const std::string& collection,
                           int vector_size = 768);

    // Upsert a batch of points.
    bool upsert(const std::string& collection,
                const std::vector<QdrantPoint>& points);

    // Search top-k by cosine similarity.
    std::vector<QdrantSearchResult> search(const std::string& collection,
                                            const std::vector<float>& query_vec,
                                            int top_k = 3);

  private:
    std::string host_;
    int port_;
};

#endif // ENABLE_NEURO
