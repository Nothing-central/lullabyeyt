#pragma once
#include <string>
#include <vector>

namespace lby {

struct Thumbnail {
    std::string url;
    int width  = 0;
    int height = 0;
};

struct SearchItem {
    std::string id;
    std::string title;
    std::string type; // "video" or "playlist"
    std::string channel_name;
    std::string channel_id;
    std::string duration_text;
    std::string view_count_text;
    std::vector<Thumbnail> thumbnails;
    std::string best_thumbnail_url;
};

struct SearchResult {
    bool ok = false;
    std::string error;
    std::string estimated_results;
    std::string continuation_token;
    std::vector<SearchItem> items;

    std::string toJsonString() const;
};

class SearchExtractor {
public:
    static SearchResult parse(const std::string& raw_json);
};

} // namespace lby
