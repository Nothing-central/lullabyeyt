#include "browse_extractor.hpp"
#include "item_parser.hpp"
#include <nlohmann/json.hpp>
#include <set>

namespace lby {

using json = nlohmann::json;

BrowseResult BrowseExtractor::parse(const std::string& raw_json) {
    BrowseResult result;
    json root;

    try {
        root = json::parse(raw_json);
    } catch (const std::exception& e) {
        result.ok = false;
        result.error = std::string("JSON parse error: ") + e.what();
        return result;
    }

    result.ok = true;

    // Home, trending, channel tabs, shorts shelves, playlist pages and
    // search-tab responses all nest items differently. Walk the tree.
    std::vector<parser::ParsedItem> parsed;
    parser::collectItems(root, parsed);

    std::set<std::string> seen;
    for (auto& p : parsed) {
        if (!seen.insert(p.id).second) continue;

        BrowseItem bi;
        bi.id = p.id;
        bi.title = p.title;
        bi.type = p.type;
        bi.channel_name = p.channel_name;
        bi.channel_id = p.channel_id;
        bi.duration_text = p.duration_text;
        bi.view_count_text = p.view_count_text;
        bi.publish_time_text = p.publish_time_text;
        bi.thumbnails = p.thumbnails;
        bi.best_thumbnail_url = p.best_thumbnail_url;
        bi.is_short = p.is_short;
        result.items.push_back(std::move(bi));
    }

    result.title = parser::headerTitle(root);
    result.description = parser::headerDescription(root);
    result.header_avatar_url = parser::headerAvatar(root);
    parser::collectContinuation(root, result.continuation_token);

    return result;
}

std::string BrowseResult::toJsonString() const {
    json j;
    j["ok"] = ok;
    if (!error.empty()) j["error"] = error;
    if (!title.empty()) j["title"] = title;
    if (!description.empty()) j["description"] = description;
    if (!header_avatar_url.empty()) j["headerAvatarUrl"] = header_avatar_url;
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
        if (!it.publish_time_text.empty()) item_obj["publishTimeText"] = it.publish_time_text;
        item_obj["thumbnail"] = it.best_thumbnail_url;
        item_obj["isShort"] = it.is_short;
        items_arr.push_back(item_obj);
    }
    j["data"] = items_arr;
    return j.dump();
}

} // namespace lby
