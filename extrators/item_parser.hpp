#pragma once
#include <string>
#include <vector>
#include <nlohmann/json.hpp>
#include "search_extractor.hpp" // Thumbnail

// ─────────────────────────────────────────────────────────────
// LullabyeYT — Shared renderer parser
//
// YouTube renders the same content with many different renderers
// depending on the surface (search, home, channel tabs, playlist
// pages, shorts shelves, watch-next panels):
//
//   lockupViewModel            ← the modern desktop renderer
//   videoRenderer              ← classic search / watch-next
//   gridVideoRenderer          ← channel grid tabs
//   playlistVideoRenderer      ← legacy playlist pages
//   playlistPanelVideoRenderer ← mix / radio playlists
//   compactVideoRenderer       ← watch-next sidebar
//   reelItemRenderer           ← shorts shelves
//   shortsLockupViewModel      ← shorts shelves (newer)
//   playlistRenderer / channelRenderer
//
// Instead of hard-coding nesting paths, we walk the response tree
// and pull out every renderer we recognise, plus the first sensible
// continuation token. This is how NewPipe survives YouTube layout
// churn and it keeps home / channel / shorts parsing in one place.
// ─────────────────────────────────────────────────────────────

namespace lby {
namespace parser {

using json = nlohmann::json;

struct ParsedItem {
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

inline std::string safeStr(const json& j, const std::string& key) {
    if (j.is_object() && j.contains(key) && j[key].is_string()) {
        return j[key].get<std::string>();
    }
    return "";
}

// simpleText / runs[] / content — the three text shapes YouTube uses
inline std::string textOf(const json& node) {
    if (!node.is_object()) return "";
    if (node.contains("simpleText") && node["simpleText"].is_string()) {
        return node["simpleText"].get<std::string>();
    }
    if (node.contains("content") && node["content"].is_string()) {
        return node["content"].get<std::string>();
    }
    if (node.contains("runs") && node["runs"].is_array()) {
        std::string out;
        for (const auto& r : node["runs"]) out += safeStr(r, "text");
        return out;
    }
    return "";
}

// First string value stored under `key` anywhere in the subtree.
inline bool findFirstKeyStringImpl(const json& node, const std::string& key,
                                   std::string& out, int depth) {
    if (depth > 14) return false;
    if (node.is_object()) {
        if (node.contains(key) && node[key].is_string()) {
            out = node[key].get<std::string>();
            return true;
        }
        for (auto it = node.begin(); it != node.end(); ++it) {
            if (!it.value().is_object() && !it.value().is_array()) continue;
            if (findFirstKeyStringImpl(it.value(), key, out, depth + 1)) return true;
        }
    } else if (node.is_array()) {
        for (const auto& v : node) {
            if (findFirstKeyStringImpl(v, key, out, depth + 1)) return true;
        }
    }
    return false;
}

inline std::string findFirstKeyString(const json& node, const std::string& key) {
    std::string out;
    findFirstKeyStringImpl(node, key, out, 0);
    return out;
}

inline void addThumbSource(const json& src, ParsedItem& item) {
    if (!src.is_object()) return;
    Thumbnail t;
    t.url = safeStr(src, "url");
    if (t.url.empty() || t.url.rfind("http", 0) != 0) return;
    if (src.contains("width") && src["width"].is_number())  t.width  = src["width"].get<int>();
    if (src.contains("height") && src["height"].is_number()) t.height = src["height"].get<int>();
    item.thumbnails.push_back(t);
    item.best_thumbnail_url = t.url;
}

inline void parseThumbnails(const json& sources, ParsedItem& item) {
    if (!sources.is_array()) return;
    for (const auto& s : sources) addThumbSource(s, item);
}

// Finds the first thumbnail source array under a renderer:
//   contentImage.thumbnailViewModel.image.sources
//   thumbnail.thumbnails
//   thumbnailViewModel.image.sources
inline void parseAnyThumbnails(const json& node, ParsedItem& item, int depth = 0) {
    if (!node.is_object() || depth > 6 || !item.thumbnails.empty()) return;

    if (node.contains("thumbnailViewModel") && node["thumbnailViewModel"].is_object() &&
        node["thumbnailViewModel"].contains("image")) {
        const auto& img = node["thumbnailViewModel"]["image"];
        if (img.contains("sources")) parseThumbnails(img["sources"], item);
    }
    if (node.contains("thumbnail") && node["thumbnail"].is_object()) {
        const auto& th = node["thumbnail"];
        if (th.contains("thumbnails")) parseThumbnails(th["thumbnails"], item);
        if (th.contains("sources"))     parseThumbnails(th["sources"], item);
    }
    if (node.contains("image") && node["image"].is_object() &&
        node["image"].contains("sources")) {
        parseThumbnails(node["image"]["sources"], item);
    }

    for (auto it = node.begin(); it != node.end() && item.thumbnails.empty(); ++it) {
        if (it.value().is_object() || it.value().is_array()) {
            parseAnyThumbnails(it.value(), item, depth + 1);
        }
    }
}

inline std::string findBadgeText(const json& node, int depth = 0) {
    if (depth > 10) return "";
    if (node.is_object()) {
        if (node.contains("thumbnailBadgeViewModel") &&
            node["thumbnailBadgeViewModel"].is_object()) {
            return safeStr(node["thumbnailBadgeViewModel"], "text");
        }
        for (auto it = node.begin(); it != node.end(); ++it) {
            if (!it.value().is_object() && !it.value().is_array()) continue;
            std::string t = findBadgeText(it.value(), depth + 1);
            if (!t.empty()) return t;
        }
    } else if (node.is_array()) {
        for (const auto& v : node) {
            std::string t = findBadgeText(v, depth + 1);
            if (!t.empty()) return t;
        }
    }
    return "";
}

inline void collectMetadataRowTexts(const json& rows, ParsedItem& item) {
    if (!rows.is_array()) return;
    for (const auto& row : rows) {
        if (!row.is_object() || !row.contains("metadataParts")) continue;
        for (const auto& part : row["metadataParts"]) {
            if (!part.is_object() || !part.contains("text")) continue;
            std::string txt = textOf(part["text"]);
            if (txt.empty()) continue;
            if (item.channel_name.empty()) item.channel_name = txt;
            else if (item.view_count_text.empty()) item.view_count_text = txt;
        }
    }
}

// ── Individual renderers ─────────────────────────────────────

inline bool parseLockup(const json& lvm, ParsedItem& out) {
    if (!lvm.is_object()) return false;
    out.id = safeStr(lvm, "contentId");
    if (out.id.empty()) return false;

    std::string ctype = safeStr(lvm, "contentType");
    out.type = (ctype == "LOCKUP_CONTENT_TYPE_PLAYLIST") ? "playlist"
             : (ctype == "LOCKUP_CONTENT_TYPE_CHANNEL"  ? "channel" : "video");

    if (lvm.contains("metadata") && lvm["metadata"].is_object() &&
        lvm["metadata"].contains("lockupMetadataViewModel")) {
        const auto& md = lvm["metadata"]["lockupMetadataViewModel"];
        if (md.contains("title")) out.title = textOf(md["title"]);
        if (md.contains("metadataRows")) collectMetadataRowTexts(md["metadataRows"], out);
    }

    if (lvm.contains("contentImage")) parseAnyThumbnails(lvm["contentImage"], out);
    if (out.thumbnails.empty()) parseAnyThumbnails(lvm, out);

    out.duration_text = findBadgeText(lvm);
    if (out.channel_name.empty()) {
        std::string a11y = findFirstKeyString(lvm, "a11yLabel");
        const std::string prefix = "Go to channel ";
        if (a11y.rfind(prefix, 0) == 0) out.channel_name = a11y.substr(prefix.size());
    }
    return true;
}

inline bool parseVideoRenderer(const json& vr, ParsedItem& out) {
    out.id = safeStr(vr, "videoId");
    if (out.id.empty()) return false;
    out.type = "video";
    if (vr.contains("title")) out.title = textOf(vr["title"]);
    if (vr.contains("lengthText")) out.duration_text = textOf(vr["lengthText"]);
    if (vr.contains("viewCountText")) out.view_count_text = textOf(vr["viewCountText"]);
    if (vr.contains("publishedTimeText")) out.publish_time_text = textOf(vr["publishedTimeText"]);
    if (vr.contains("ownerText")) out.channel_name = textOf(vr["ownerText"]);
    else if (vr.contains("shortBylineText")) out.channel_name = textOf(vr["shortBylineText"]);
    parseAnyThumbnails(vr, out);
    return true;
}

inline bool parseReel(const json& reel, ParsedItem& out) {
    out.id = safeStr(reel, "videoId");
    if (out.id.empty()) return false;
    out.type = "short";
    out.is_short = true;
    if (reel.contains("headline")) out.title = textOf(reel["headline"]);
    if (reel.contains("viewCountText")) out.view_count_text = textOf(reel["viewCountText"]);
    parseAnyThumbnails(reel, out);
    out.duration_text = findBadgeText(reel);
    return true;
}

inline bool parseShortsLockup(const json& slv, ParsedItem& out) {
    out.type = "short";
    out.is_short = true;

    // videoId usually hides in onTap → innertubeCommand → reelWatchEndpoint
    std::string vid = findFirstKeyString(slv, "videoId");
    if (vid.empty()) {
        std::string entity = safeStr(slv, "entityId");
        const std::string prefix = "shorts-shelf-item-";
        if (entity.rfind(prefix, 0) == 0) vid = entity.substr(prefix.size());
    }
    out.id = vid;
    if (out.id.empty()) return false;

    if (slv.contains("overlayMetadata") && slv["overlayMetadata"].is_object()) {
        const auto& om = slv["overlayMetadata"];
        if (om.contains("primaryText")) out.title = textOf(om["primaryText"]);
    }
    parseAnyThumbnails(slv, out);
    return true;
}

inline bool parseChannelRenderer(const json& cr, ParsedItem& out) {
    out.id = safeStr(cr, "channelId");
    if (out.id.empty()) return false;
    out.type = "channel";
    if (cr.contains("title")) out.title = textOf(cr["title"]);
    if (cr.contains("videoCountText")) out.view_count_text = textOf(cr["videoCountText"]);
    if (cr.contains("subscriberCountText")) out.publish_time_text = textOf(cr["subscriberCountText"]);
    parseAnyThumbnails(cr, out);
    return true;
}

inline bool parsePlaylistRenderer(const json& pr, ParsedItem& out) {
    out.id = safeStr(pr, "playlistId");
    if (out.id.empty()) return false;
    out.type = "playlist";
    if (pr.contains("title")) out.title = textOf(pr["title"]);
    if (pr.contains("videoCountText")) out.view_count_text = textOf(pr["videoCountText"]);
    parseAnyThumbnails(pr, out);
    return true;
}

// ── Tree walking ─────────────────────────────────────────────

inline bool isHiddenSurface(const std::string& key) {
    // Continuations inside these are unrelated to the listing we want.
    return key == "engagementPanelSectionListRenderer" ||
           key == "engagementPanels" ||
           key == "commentsEntryPointHeaderRenderer" ||
           key == "alerts" ||
           key == "header";
}

// Walks an arbitrary response tree and appends every recognised item.
inline void collectItems(const json& node, std::vector<ParsedItem>& out,
                         int depth = 0) {
    if (depth > 60) return;

    if (node.is_object()) {
        // Renderers that directly describe one item
        static const char* single_keys[] = {
            "lockupViewModel", "videoRenderer", "gridVideoRenderer",
            "playlistVideoRenderer", "playlistPanelVideoRenderer",
            "compactVideoRenderer", "reelItemRenderer", "shortsLockupViewModel",
            "playlistRenderer", "channelRenderer"
        };

        for (const char* key : single_keys) {
            if (!node.contains(key) || !node[key].is_object()) continue;
            const json& r = node[key];
            ParsedItem item;
            bool ok = false;
            std::string k(key);
            if      (k == "lockupViewModel")              ok = parseLockup(r, item);
            else if (k == "reelItemRenderer")            ok = parseReel(r, item);
            else if (k == "shortsLockupViewModel")       ok = parseShortsLockup(r, item);
            else if (k == "playlistRenderer")            ok = parsePlaylistRenderer(r, item);
            else if (k == "channelRenderer")             ok = parseChannelRenderer(r, item);
            else                                         ok = parseVideoRenderer(r, item);

            if (ok && !item.id.empty()) out.push_back(std::move(item));
            return; // don't descend into an item renderer
        }

        for (auto it = node.begin(); it != node.end(); ++it) {
            if (!it.value().is_object() && !it.value().is_array()) continue;
            collectItems(it.value(), out, depth + 1);
        }
    } else if (node.is_array()) {
        for (const auto& v : node) collectItems(v, out, depth + 1);
    }
}

// Returns the next-page token. Newer YouTube uses
// continuationItemViewModel → continuationCommand → innertubeCommand →
// continuationCommand → token, older pages use continuationItemRenderer.
inline void collectContinuation(const json& node, std::string& token,
                                int depth = 0) {
    if (depth > 60 || !token.empty()) return;

    if (node.is_object()) {
        if (node.contains("continuationItemRenderer")) {
            const auto& cir = node["continuationItemRenderer"];
            std::string t = findFirstKeyString(cir, "token");
            if (!t.empty()) { token = t; return; }
        }
        if (node.contains("continuationItemViewModel")) {
            const auto& civm = node["continuationItemViewModel"];
            std::string t = findFirstKeyString(civm, "token");
            if (!t.empty()) { token = t; return; }
        }
        for (auto it = node.begin(); it != node.end(); ++it) {
            if (!it.value().is_object() && !it.value().is_array()) continue;
            if (isHiddenSurface(it.key())) continue;
            collectContinuation(it.value(), token, depth + 1);
            if (!token.empty()) return;
        }
    } else if (node.is_array()) {
        for (const auto& v : node) {
            collectContinuation(v, token, depth + 1);
            if (!token.empty()) return;
        }
    }
}

// ── Header metadata ──────────────────────────────────────────

inline std::string headerTitle(const json& root) {
    if (!root.is_object()) return "";

    if (root.contains("header") && root["header"].is_object()) {
        const auto& hdr = root["header"];
        if (hdr.contains("pageHeaderRenderer")) {
            const auto& phr = hdr["pageHeaderRenderer"];
            std::string t = safeStr(phr, "pageTitle");
            if (!t.empty()) return t;
            if (phr.contains("content") && phr["content"].is_object() &&
                phr["content"].contains("pageHeaderViewModel")) {
                const auto& phvm = phr["content"]["pageHeaderViewModel"];
                if (phvm.contains("title")) {
                    t = textOf(phvm["title"]);
                    if (!t.empty()) return t;
                    t = findFirstKeyString(phvm["title"], "content");
                    if (!t.empty()) return t;
                }
            }
        }
        if (hdr.contains("playlistHeaderRenderer")) {
            std::string t = textOf(hdr["playlistHeaderRenderer"].contains("title")
                                   ? hdr["playlistHeaderRenderer"]["title"] : json::object());
            if (!t.empty()) return t;
        }
        if (hdr.contains("c4TabbedHeaderRenderer")) {
            std::string t = safeStr(hdr["c4TabbedHeaderRenderer"], "title");
            if (!t.empty()) return t;
        }
    }

    if (root.contains("metadata") && root["metadata"].is_object() &&
        root["metadata"].contains("playlistMetadataRenderer")) {
        std::string t = safeStr(root["metadata"]["playlistMetadataRenderer"], "title");
        if (!t.empty()) return t;
    }
    return "";
}

inline std::string headerDescription(const json& root) {
    if (!root.is_object()) return "";
    if (root.contains("header") && root["header"].is_object() &&
        root["header"].contains("playlistHeaderRenderer")) {
        const auto& phr = root["header"]["playlistHeaderRenderer"];
        if (phr.contains("descriptionText")) return textOf(phr["descriptionText"]);
    }
    return "";
}

inline std::string headerAvatar(const json& root) {
    if (!root.is_object() || !root.contains("header") || !root["header"].is_object()) return "";
    const auto& hdr = root["header"];
    if (hdr.contains("c4TabbedHeaderRenderer") &&
        hdr["c4TabbedHeaderRenderer"].contains("avatar")) {
        std::string url = findFirstKeyString(hdr["c4TabbedHeaderRenderer"]["avatar"], "url");
        if (!url.empty()) return url;
    }
    return findFirstKeyString(root["header"], "url");
}

} // namespace parser
} // namespace lby
