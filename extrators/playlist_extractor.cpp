#include "playlist_extractor.hpp"
#include "item_parser.hpp"
#include <nlohmann/json.hpp>

namespace lby {

using json = nlohmann::json;

// Finds the playlist object anywhere in the response. We look for the
// (playlistId, currentIndex, contents[]) tuple rather than a fixed path,
// because YouTube has shipped this under both
// contents.twoColumnWatchNextResults.playlist.playlist and
// contents.singleColumnWatchNextResults.playlist.playlist.
static const json* findPlaylistObject(const json& node, int depth = 0) {
    if (depth > 20) return nullptr;

    if (node.is_object()) {
        if (node.contains("playlistId") && node.contains("currentIndex") &&
            node.contains("contents") && node["contents"].is_array()) {
            return &node;
        }
        for (auto it = node.begin(); it != node.end(); ++it) {
            if (!it.value().is_object() && !it.value().is_array()) continue;
            if (const json* found = findPlaylistObject(it.value(), depth + 1)) return found;
        }
    } else if (node.is_array()) {
        for (const auto& v : node) {
            if (const json* found = findPlaylistObject(v, depth + 1)) return found;
        }
    }
    return nullptr;
}

MixPlaylistPage PlaylistExtractor::parseMix(const std::string& raw_json) {
    MixPlaylistPage result;
    json root;

    try {
        root = json::parse(raw_json);
    } catch (const std::exception& e) {
        result.error = std::string("JSON parse error: ") + e.what();
        return result;
    }

    const json* pl = findPlaylistObject(root);
    if (!pl) {
        result.error = "No playlist in response";
        return result;
    }

    result.ok = true;
    result.playlist_id = parser::safeStr(*pl, "playlistId");
    // Mix titles are sometimes a plain string ("Mix - …") and sometimes
    // {simpleText|runs}; titleText is the same value in object form.
    result.title = parser::safeStr(*pl, "title");
    if (result.title.empty() && pl->contains("title")) result.title = parser::textOf((*pl)["title"]);
    if (result.title.empty() && pl->contains("titleText")) result.title = parser::textOf((*pl)["titleText"]);
    result.owner_name = parser::safeStr(*pl, "ownerName");
    result.current_index = pl->contains("currentIndex") && (*pl)["currentIndex"].is_number()
                           ? (*pl)["currentIndex"].get<int>() : 0;
    result.is_infinite = pl->contains("isInfinite") && (*pl)["isInfinite"].is_boolean()
                         ? (*pl)["isInfinite"].get<bool>() : false;

    const auto& contents = (*pl)["contents"];
    std::string last_video_id, last_params;
    int last_index = -1;

    for (const auto& entry : contents) {
        if (!entry.is_object()) continue;

        if (entry.contains("playlistPanelVideoRenderer") &&
            entry["playlistPanelVideoRenderer"].is_object()) {
            const auto& pvr = entry["playlistPanelVideoRenderer"];
            parser::ParsedItem p;
            if (parser::parseVideoRenderer(pvr, p)) {
                BrowseItem bi;
                bi.id = p.id;
                bi.title = p.title;
                bi.type = "video";
                bi.channel_name = p.channel_name;
                bi.channel_id = p.channel_id;
                bi.duration_text = p.duration_text;
                bi.view_count_text = p.view_count_text;
                bi.thumbnails = p.thumbnails;
                bi.best_thumbnail_url = p.best_thumbnail_url;
                result.items.push_back(std::move(bi));
                if (result.current_video_id.empty() &&
                    pvr.contains("selected") && pvr["selected"].is_boolean() &&
                    pvr["selected"].get<bool>()) {
                    result.current_video_id = p.id;
                }
            }

            if (pvr.contains("navigationEndpoint") &&
                pvr["navigationEndpoint"].is_object() &&
                pvr["navigationEndpoint"].contains("watchEndpoint")) {
                const auto& we = pvr["navigationEndpoint"]["watchEndpoint"];
                last_video_id = parser::safeStr(we, "videoId");
                last_params = parser::safeStr(we, "params");
                if (we.contains("index") && we["index"].is_number()) {
                    last_index = we["index"].get<int>();
                }
            }
            continue;
        }

        // Some pages end the panel with a continuation item instead.
        if (entry.contains("continuationItemRenderer")) {
            std::string token = parser::findFirstKeyString(
                entry["continuationItemRenderer"], "token");
            if (!token.empty()) {
                result.has_next = true;
                result.next_params = token;
            }
        }
    }

    if (result.current_video_id.empty() && result.current_index >= 0 &&
        result.current_index < static_cast<int>(contents.size())) {
        const auto& cur = contents[result.current_index];
        if (cur.is_object() && cur.contains("playlistPanelVideoRenderer")) {
            result.current_video_id =
                parser::safeStr(cur["playlistPanelVideoRenderer"], "videoId");
        }
    }

    // Advance using the last item's watch endpoint (NewPipe's technique for
    // infinite mixes). index+1 is the next page's current index.
    if (!last_video_id.empty() && !result.next_params.empty() &&
        result.next_params.rfind("mix:", 0) == 0) {
        // already handled by continuation token above
    } else if (!last_video_id.empty()) {
        result.has_next = true;
        result.next_video_id = last_video_id;
        result.next_params = last_params;
        result.next_index = (last_index >= 0 ? last_index + 1 : result.items.size());
    }

    return result;
}

std::string MixPlaylistPage::toJsonString() const {
    json j;
    j["ok"] = ok;
    if (!error.empty()) j["error"] = error;

    j["playlistId"] = playlist_id;
    j["title"] = title;
    if (!owner_name.empty()) j["ownerName"] = owner_name;
    j["currentVideoId"] = current_video_id;
    j["currentIndex"] = current_index;
    j["isInfinite"] = is_infinite;

    json arr = json::array();
    for (const auto& it : items) {
        json item;
        item["id"] = it.id;
        item["title"] = it.title;
        item["type"] = it.type;
        item["channelName"] = it.channel_name;
        item["durationText"] = it.duration_text;
        item["thumbnail"] = it.best_thumbnail_url;
        arr.push_back(item);
    }
    j["data"] = arr;

    if (has_next) {
        json next;
        next["videoId"] = next_video_id;
        next["index"] = next_index;
        next["params"] = next_params;
        j["next"] = next;
    }
    return j.dump();
}

} // namespace lby
