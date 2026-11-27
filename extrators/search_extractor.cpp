#include "search_extractor.hpp"
#include "item_parser.hpp"
#include <nlohmann/json.hpp>
#include <set>

namespace lby {

using json = nlohmann::json;

SearchResult SearchExtractor::parse(const std::string& raw_json) {
    SearchResult result;
    json root;

    try {
        root = json::parse(raw_json);
    } catch (const std::exception& e) {
        result.ok = false;
        result.error = std::string("JSON parse error: ") + e.what();
        return result;
    }

    result.ok = true;
    result.estimated_results = parser::safeStr(root, "estimatedResults");

    // Search results come in two shapes depending on the surface:
    //   /search          → twoColumnSearchResultsRenderer → sectionListRenderer
    //   channel search   → twoColumnBrowseResultsRenderer → tabs → sectionList
    // Both are handled by walking the whole tree for known renderers.
    std::vector<parser::ParsedItem> parsed;
    parser::collectItems(root, parsed);

    std::set<std::string> seen;
    for (auto& p : parsed) {
        if (!seen.insert(p.id).second) continue;

        SearchItem si;
        si.id = p.id;
        si.title = p.title;
        si.type = p.type;
        si.channel_name = p.channel_name;
        si.channel_id = p.channel_id;
        si.duration_text = p.duration_text;
        si.view_count_text = p.view_count_text;
        si.thumbnails = p.thumbnails;
        si.best_thumbnail_url = p.best_thumbnail_url;
        result.items.push_back(std::move(si));
    }

    parser::collectContinuation(root, result.continuation_token);

    return result;
}

std::string SearchResult::toJsonString() const {
    json j;
    j["ok"] = ok;
    if (!error.empty()) j["error"] = error;
    j["estimatedResults"] = estimated_results;
    if (!continuation_token.empty()) j["continuationToken"] = continuation_token;

    json items_arr = json::array();
    for (const auto& it : items) {
        json item_obj;
        item_obj["id"] = it.id;
        item_obj["title"] = it.title;
        item_obj["type"] = it.type;
        item_obj["channelName"] = it.channel_name;
        item_obj["channelId"] = it.channel_id;
        item_obj["durationText"] = it.duration_text;
        item_obj["viewCountText"] = it.view_count_text;
        item_obj["thumbnail"] = it.best_thumbnail_url;
        items_arr.push_back(item_obj);
    }
    j["data"] = items_arr;
    return j.dump();
}

} // namespace lby
