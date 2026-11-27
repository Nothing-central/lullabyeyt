#pragma once
#include <string>
#include <vector>
#include "search_extractor.hpp" // for Thumbnail

namespace lby {

struct BrowseItem {
    std::string id;
    std::string title;
    std::string type; // "video", "short", "playlist", "channel"
    std::string channel_name;
    std::string channel_id;
    std::string duration_text;
    std::string view_count_text;
    std::string publish_time_text;
    std::vector<Thumbnail> thumbnails;
    std::string best_thumbnail_url;
    bool is_short = false;
};

struct BrowseResult {
    bool ok = false;
    std::string error;
    std::string title;
    std::string description;
    std::string header_avatar_url;
    std::string continuation_token;
    std::vector<BrowseItem> items;

    std::string toJsonString() const;
};

class BrowseExtractor {
public:
    static BrowseResult parse(const std::string& raw_json);
};

} // namespace lby
