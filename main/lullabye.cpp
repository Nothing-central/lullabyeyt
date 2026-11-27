#include "lullabye.hpp"
#include "../api/player_js.hpp"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <set>
#include <sstream>

namespace lby {

using json = nlohmann::json;

// ── File names ───────────────────────────────────────────────

std::string sanitizeFilename(const std::string& name, size_t max_len) {
    std::string cleaned;
    cleaned.reserve(name.size());
    for (unsigned char c : name) {
        if (c < 0x20 || c == 0x7f) {
            cleaned.push_back(' ');
        } else if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' ||
                   c == '"' || c == '<' || c == '>' || c == '|') {
            // Replace with a space: still unambiguously not a path separator,
            // and it reads better in a title than a run of underscores.
            cleaned.push_back(' ');
        } else {
            cleaned.push_back(static_cast<char>(c));
        }
    }

    std::string out;
    out.reserve(cleaned.size());
    bool prev_space = false;
    for (char c : cleaned) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (!out.empty() && !prev_space) out.push_back(' ');
            prev_space = true;
        } else {
            out.push_back(c);
            prev_space = false;
        }
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    while (!out.empty() && (out.front() == ' ' || out.front() == '.')) out.erase(out.begin());

    if (out.size() > max_len) {
        out.resize(max_len);
        // Do not cut a multi-byte UTF-8 sequence in half.
        while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0) == 0x80) out.pop_back();
        while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    }
    return out;
}

std::string downloadFilePath(const std::string& out_dir,
                             const std::string& title,
                             const std::string& video_id,
                             const std::string& kind,
                             int itag,
                             const std::string& ext) {
    std::string base = sanitizeFilename(title);
    if (base.empty()) base = video_id;

    std::string path = out_dir + "/" + base + "_" + kind + "_" +
                       std::to_string(itag) + "." + ext;
    std::error_code ec;
    if (std::filesystem::exists(path, ec)) {
        path = out_dir + "/" + base + " [" + video_id + "]_" + kind + "_" +
               std::to_string(itag) + "." + ext;
    }
    return path;
}

// ── ResolvedDownloadUrls ─────────────────────────────────────

std::string ResolvedDownloadUrls::toJsonString() const {
    json j;
    j["ok"] = ok;
    if (!error.empty()) j["error"] = error;

    if (ok) {
        json d;
        d["videoId"] = video_id;
        d["title"] = title;
        d["videoUrl"] = video_url;
        d["audioUrl"] = audio_url;
        d["videoItag"] = video_itag;
        d["audioItag"] = audio_itag;
        d["expiresIn"] = expires_in_seconds;

        json cl;
        if (video_content_length > 0) cl["video"] = video_content_length;
        if (audio_content_length > 0) cl["audio"] = audio_content_length;
        d["contentLength"] = cl;

        j["data"] = d;
    }

    return j.dump();
}

// ── PlaylistPage tokens ──────────────────────────────────────
// Mix pages have no continuation token: the next page is "the video at
// index N of playlist X, with these params". We pack that into one
// opaque string so the HTTP API can stay a single ?page= parameter.

std::string PlaylistPage::densePage() const {
    if (!is_mix) return continuation_token;
    if (!has_next) return "";
    std::ostringstream oss;
    oss << "mix|" << next_video_id << "|" << next_index << "|" << next_params;
    return oss.str();
}

std::string PlaylistPage::toJsonString() const {
    json j;
    j["ok"] = ok;
    if (!error.empty()) j["error"] = error;

    if (ok) {
        json d;
        d["url"] = url;
        d["playlistId"] = playlist_id;
        d["title"] = title;
        d["isMix"] = is_mix;
        d["currentVideoId"] = video_id;
        d["currentIndex"] = index;
        d["nextPageToken"] = densePage();

        json arr = json::array();
        for (const auto& it : items) {
            json item;
            item["id"] = it.id;
            item["title"] = it.title;
            item["type"] = it.type;
            item["channelName"] = it.channel_name;
            item["durationText"] = it.duration_text;
            item["viewCountText"] = it.view_count_text;
            item["thumbnail"] = it.best_thumbnail_url;
            item["isShort"] = it.is_short;
            arr.push_back(item);
        }
        d["items"] = arr;
        j["data"] = d;
    }
    return j.dump();
}

Lullabye::Lullabye() = default;
Lullabye::~Lullabye() = default;

bool Lullabye::init(const std::string& config_json) {
    if (config_json.empty()) {
        return true;
    }

    try {
        json j = json::parse(config_json);
        if (j.contains("clientVersion") && j["clientVersion"].is_string()) {
            client_.setClientVersion(j["clientVersion"].get<std::string>());
        }
        if (j.contains("visitorData") && j["visitorData"].is_string()) {
            client_.setVisitorData(j["visitorData"].get<std::string>());
        }
        if (j.contains("nTokenRules")) {
            std::string rules_str = j["nTokenRules"].is_string()
                                    ? j["nTokenRules"].get<std::string>()
                                    : j["nTokenRules"].dump();
            ntoken_.loadRulesFromJson(rules_str);
        }
        if (j.contains("poToken") && j["poToken"].is_string()) {
            po_token_ = j["poToken"].get<std::string>();
        }
        if (j.contains("playerCacheDir") && j["playerCacheDir"].is_string()) {
            PlayerJs::setCacheDir(j["playerCacheDir"].get<std::string>());
        }
        return true;
    } catch (...) {
        return false;
    }
}

// ── Search ───────────────────────────────────────────────────

SearchResult Lullabye::search(const std::string& query, const std::string& continuation) {
    HttpResult res = client_.search(query, continuation);
    if (!res.ok) {
        SearchResult sr;
        sr.ok = false;
        sr.error = res.error.empty() ? ("HTTP " + std::to_string(res.status_code)) : res.error;
        return sr;
    }
    return SearchExtractor::parse(res.body);
}

SearchResult Lullabye::searchChannel(const std::string& channel_id,
                                     const std::string& query,
                                     const std::string& continuation) {
    HttpResult res = client_.browseTab(channel_id, config::CHANNEL_TAB_SEARCH,
                                       query, continuation);
    if (!res.ok) {
        SearchResult sr;
        sr.ok = false;
        sr.error = res.error.empty() ? ("HTTP " + std::to_string(res.status_code)) : res.error;
        return sr;
    }

    SearchResult sr = SearchExtractor::parse(res.body);
    for (auto& item : sr.items) {
        if (item.channel_id.empty()) item.channel_id = channel_id;
    }
    return sr;
}

// ── Player ───────────────────────────────────────────────────

PlayerResult Lullabye::getVideo(const std::string& video_id) {
    PlayerResult pr;
    HttpResult res = client_.player(video_id);

    if (res.ok) {
        pr = PlayerExtractor::parse(res.body);
    } else {
        pr.ok = false;
        pr.error = res.error.empty() ? ("HTTP " + std::to_string(res.status_code)) : res.error;
    }

    // Always fetch playback as IOS and prefer its streams. The WEB player
    // still returns metadata, and with a visitorData it now also returns
    // format URLs — but those are minted with &c=WEB and answer HTTP 403 to
    // a normal download. IOS URLs are directly downloadable.
    {
        HttpResult pb = client_.playerPlayback(video_id);
        if (pb.ok) {
            PlayerResult play = PlayerExtractor::parse(pb.body);
            if (play.playability_status == "OK" && !play.adaptive_formats.empty()) {
                if (pr.details.title.empty()) pr.details = play.details;
                if (pr.details.video_id.empty()) pr.details.video_id = video_id;
                pr.adaptive_formats = play.adaptive_formats;
                if (pr.captions.empty()) pr.captions = play.captions;
                pr.server_abr_streaming_url = play.server_abr_streaming_url;
                pr.expires_in_seconds = play.expires_in_seconds;
                pr.playability_status = play.playability_status;
                pr.playability_reason.clear();
                pr.ok = true;
                pr.error.clear();
            }
        }
    }

    if (!pr.ok) {
        return pr;
    }

    // yt-dlp's multi-client merge: keep IOS formats and add whatever ANDROID
    // returns that we do not already have. ANDROID is the only client still
    // serving the progressive muxed itag 18 with an ungated URL.
    {
        HttpResult ab = client_.playerPlaybackAndroid(video_id);
        if (ab.ok) {
            PlayerResult android_play = PlayerExtractor::parse(ab.body);
            if (android_play.playability_status == "OK" &&
                !android_play.adaptive_formats.empty()) {
                std::set<int> have;
                for (const auto& f : pr.adaptive_formats) have.insert(f.itag);
                for (const auto& f : android_play.adaptive_formats) {
                    if (have.count(f.itag)) continue;
                    pr.adaptive_formats.push_back(f);
                }
            }
        }
    }

    // Automatically reconstruct download & stream URLs for each format using
    // the SABR base if a format came without its own url.
    for (auto& fmt : pr.adaptive_formats) {
        if (fmt.url.empty() && !pr.server_abr_streaming_url.empty()) {
            fmt.url = UrlBuilder::buildFormatUrl(
                pr.server_abr_streaming_url,
                fmt.itag,
                fmt.content_length,
                ntoken_.hasRules() ? &ntoken_ : nullptr
            );
        }
    }

    // yt-dlp half: decode signatureCipher URLs and rewrite n= throttling
    // params with the player script. Only formats that need it trigger the
    // (cached) player fetch + JS run.
    StreamResolveReport rr = StreamResolver::resolveForVideo(pr.adaptive_formats,
                                                             video_id, po_token_);
    if (!rr.ok) {
        pr.resolve_warning = rr.error;
    }

    return pr;
}

std::string Lullabye::getStreams(const std::string& video_id, const std::string& po_token) {
    PlayerResult player = getVideo(video_id);

    json out;
    out["ok"] = player.ok;
    if (!player.error.empty()) out["error"] = player.error;
    out["videoId"] = video_id;
    out["title"] = player.details.title;
    out["playabilityStatus"] = player.playability_status;
    if (!player.playability_reason.empty()) out["playabilityReason"] = player.playability_reason;
    if (!player.resolve_warning.empty()) out["resolveWarning"] = player.resolve_warning;

    if (!player.ok) return out.dump();

    // Re-apply an explicitly supplied token over the configured one.
    const std::string pot = po_token.empty() ? po_token_ : po_token;
    StreamResolveReport rr = StreamResolver::resolve(player.adaptive_formats,
                                                     PlayerJs::fetch(video_id), pot);

    json rep;
    rep["ok"] = rr.ok;
    if (!rr.error.empty()) rep["error"] = rr.error;
    rep["playerVersion"] = rr.player_version;
    rep["total"] = rr.total;
    rep["sigSolved"] = rr.sig_solved;
    rep["nSolved"] = rr.n_solved;
    rep["poTokenApplied"] = rr.po_token_applied;
    rep["failed"] = rr.failed;
    out["resolution"] = rep;

    json formats = json::array();
    for (const auto& f : player.adaptive_formats) {
        json fj;
        fj["itag"] = f.itag;
        fj["mimeType"] = f.mime_type;
        fj["bitrate"] = f.bitrate;
        if (f.width > 0) fj["width"] = f.width;
        if (f.height > 0) fj["height"] = f.height;
        if (!f.quality_label.empty()) fj["qualityLabel"] = f.quality_label;
        if (f.content_length > 0) fj["contentLength"] = f.content_length;
        fj["isAudio"] = f.is_audio;
        fj["isVideo"] = f.is_video;
        fj["isMuxed"] = f.is_muxed;
        if (!f.url.empty()) fj["url"] = f.url;
        formats.push_back(fj);
    }
    out["formats"] = formats;
    return out.dump();
}

ResolvedDownloadUrls Lullabye::getDownloadUrls(const std::string& video_id,
                                              int preferred_itag,
                                              const std::string& quality) {
    ResolvedDownloadUrls res;
    res.video_id = video_id;

    PlayerResult player = getVideo(video_id);
    if (!player.ok) {
        res.ok = false;
        res.error = player.error;
        return res;
    }

    res.title = player.details.title;
    res.expires_in_seconds = player.expires_in_seconds;

    DownloadPair pair = FormatPicker::pickDownloadPair(player.adaptive_formats, quality, preferred_itag);

    if (pair.has_video) {
        res.video_url = pair.video.url;
        res.video_itag = pair.video.itag;
        res.video_content_length = pair.video.content_length;
    }

    if (pair.has_audio) {
        res.audio_url = pair.audio.url;
        res.audio_itag = pair.audio.itag;
        res.audio_content_length = pair.audio.content_length;
    }

    if (!pair.has_video && !pair.has_audio) {
        res.ok = false;
        res.error = "No suitable stream formats found";
        return res;
    }

    // A progressive (muxed) stream already contains audio. Do not report a
    // separate audio URL for it.
    if (pair.has_video && pair.video.is_muxed) {
        res.audio_url.clear();
        res.audio_itag = 0;
        res.audio_content_length = 0;
    }

    res.ok = true;
    return res;
}

// ── Browse feeds ─────────────────────────────────────────────

static BrowseResult browseFailure(const HttpResult& res) {
    BrowseResult br;
    br.ok = false;
    br.error = res.error.empty() ? ("HTTP " + std::to_string(res.status_code)) : res.error;
    return br;
}

BrowseResult Lullabye::getHome(const std::string& continuation) {
    HttpResult res = client_.browse(endpoints::browse_id::HOME, continuation);
    if (!res.ok) return browseFailure(res);

    BrowseResult br = BrowseExtractor::parse(res.body);

    // A session with no visitorData / watch history gets an empty home feed
    // ("Try searching to get started"). Refresh the visitor id and retry once.
    if (br.ok && br.items.empty() && continuation.empty() &&
        client_.visitorData().empty() && client_.refreshVisitorData()) {
        HttpResult retry = client_.browse(endpoints::browse_id::HOME, "");
        if (retry.ok) return BrowseExtractor::parse(retry.body);
    }
    return br;
}

BrowseResult Lullabye::getTrending(const std::string& continuation) {
    HttpResult res = client_.browse(endpoints::browse_id::TRENDING, continuation);
    if (!res.ok) return browseFailure(res);
    return BrowseExtractor::parse(res.body);
}

BrowseResult Lullabye::getPlaylist(const std::string& playlist_id, const std::string& continuation) {
    // Playlist pages need the VL prefix; a raw PL/UU/OLAK id returns HTTP 400.
    HttpResult res = client_.browse(UrlBuilder::playlistBrowseId(playlist_id), continuation);
    if (!res.ok) return browseFailure(res);
    return BrowseExtractor::parse(res.body);
}

BrowseResult Lullabye::getChannel(const std::string& channel_id, const std::string& continuation) {
    HttpResult res = client_.browse(channel_id, continuation);
    if (!res.ok) return browseFailure(res);
    return BrowseExtractor::parse(res.body);
}

BrowseResult Lullabye::getShorts(const std::string& channel_id, const std::string& continuation) {
    HttpResult res = client_.browseTab(channel_id, config::CHANNEL_TAB_SHORTS,
                                       "", continuation);
    if (!res.ok) return browseFailure(res);

    BrowseResult br = BrowseExtractor::parse(res.body);
    for (auto& item : br.items) {
        item.is_short = true;
        item.type = "short";
        if (item.channel_id.empty()) item.channel_id = channel_id;
    }
    return br;
}

// ── Playlist URL resolution ──────────────────────────────────

PlaylistPage Lullabye::getPlaylistUrl(const std::string& url_or_id,
                                      const std::string& page,
                                      const std::string& video_id) {
    PlaylistPage out;
    out.url = url_or_id;

    std::string playlist_id = UrlBuilder::extractPlaylistId(url_or_id);
    if (playlist_id.empty()) playlist_id = url_or_id; // bare id

    // Normalise a VL-prefixed id back to the real playlist id.
    if (playlist_id.rfind("VL", 0) == 0 && playlist_id.size() > 4 &&
        playlist_id[2] != 'D') {
        playlist_id = playlist_id.substr(2);
    }

    if (playlist_id.empty()) {
        out.error = "No playlist id in URL";
        return out;
    }

    out.playlist_id = playlist_id;
    out.is_mix = UrlBuilder::isMixPlaylist(playlist_id);

    if (out.is_mix) {
        // Page token: mix|<videoId>|<index>|<params>
        std::string current_video = video_id;
        int index = -1;
        std::string params;
        bool have_page = false;

        if (!page.empty() && page.rfind("mix|", 0) == 0) {
            std::string rest = page.substr(4);
            size_t p1 = rest.find('|');
            size_t p2 = (p1 == std::string::npos) ? std::string::npos
                                                  : rest.find('|', p1 + 1);
            if (p1 != std::string::npos && p2 != std::string::npos) {
                current_video = rest.substr(0, p1);
                try { index = std::stoi(rest.substr(p1 + 1, p2 - p1 - 1)); }
                catch (...) { index = -1; }
                params = rest.substr(p2 + 1);
                have_page = true;
            }
        }
        (void)have_page;

        if (current_video.empty()) {
            current_video = UrlBuilder::extractVideoId(url_or_id);
        }
        if (current_video.empty()) {
            // A mix id is "RD" + the seed video id.
            current_video = playlist_id.substr(2);
        }

        HttpResult res = client_.nextPlaylist(current_video,
                                              playlist_id,
                                              index >= 0 ? index : -1,
                                              params);
        if (!res.ok) {
            out.error = res.error.empty() ? ("HTTP " + std::to_string(res.status_code))
                                          : res.error;
            return out;
        }

        MixPlaylistPage mix = PlaylistExtractor::parseMix(res.body);
        if (!mix.ok) {
            out.error = mix.error;
            return out;
        }

        out.ok = true;
        out.title = mix.title;
        out.video_id = current_video;
        out.index = mix.current_index;
        out.items = std::move(mix.items);
        out.has_next = mix.has_next;
        out.next_video_id = mix.next_video_id;
        out.next_params = mix.next_params;
        out.next_index = mix.next_index;
        return out;
    }

    // Normal playlist — /browse with "VL" + id.
    HttpResult res = client_.browse(UrlBuilder::playlistBrowseId(playlist_id), page);
    if (!res.ok) {
        out.error = res.error.empty() ? ("HTTP " + std::to_string(res.status_code))
                                      : res.error;
        return out;
    }

    BrowseResult br = BrowseExtractor::parse(res.body);
    if (!br.ok) {
        out.error = br.error;
        return out;
    }

    out.ok = true;
    out.title = br.title;
    out.video_id = video_id;
    out.continuation_token = br.continuation_token;
    out.has_next = !br.continuation_token.empty();
    out.items = std::move(br.items);
    return out;
}

// ── Whole playlist download / resolve ────────────────────────

std::string Lullabye::downloadPlaylist(const std::string& url_or_id,
                                       const std::string& quality,
                                       const std::string& out_dir,
                                       int max_items,
                                       bool enqueue,
                                       const std::string& start_page) {
    json summary;
    summary["ok"] = false;
    summary["url"] = url_or_id;
    summary["quality"] = quality;
    summary["downloaded"] = enqueue;

    std::string page = start_page;
    std::string current_video;
    std::set<std::string> seen;
    json items_json = json::array();
    std::string playlist_title;
    std::string playlist_id;
    bool is_mix = false;
    int resolved = 0;
    int failed = 0;
    int enqueued = 0;
    int limit = max_items;
    bool is_infinite = false;

    // Mixes are endless by design; cap them unless the caller set a limit.
    if (limit == 0) {
        std::string pid = UrlBuilder::extractPlaylistId(url_or_id);
        if (pid.empty()) pid = url_or_id;
        is_infinite = UrlBuilder::isMixPlaylist(pid);
        if (is_infinite) limit = 50;
    }

    if (enqueue && !out_dir.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(out_dir, ec);
    }

    for (int page_no = 0; page_no < 40; ++page_no) {
        PlaylistPage pl = getPlaylistUrl(url_or_id, page, current_video);
        if (!pl.ok) {
            if (page_no == 0) {
                summary["error"] = pl.error;
                summary["items"] = items_json;
                return summary.dump();
            }
            break;
        }

        if (playlist_title.empty()) playlist_title = pl.title;
        if (playlist_id.empty()) playlist_id = pl.playlist_id;
        is_mix = pl.is_mix;

        for (const auto& item : pl.items) {
            if (item.id.empty()) continue;
            if (!seen.insert(item.id).second) continue;
            if (limit > 0 && resolved + failed >= limit) break;

            json row;
            row["videoId"] = item.id;
            row["title"] = item.title;

            ResolvedDownloadUrls dl = getDownloadUrls(item.id, 0, quality);
            if (!dl.ok) {
                failed++;
                row["ok"] = false;
                row["error"] = dl.error;
                items_json.push_back(row);
                continue;
            }

            resolved++;
            row["ok"] = true;
            row["videoUrl"] = dl.video_url;
            row["audioUrl"] = dl.audio_url;
            row["videoItag"] = dl.video_itag;
            row["audioItag"] = dl.audio_itag;

            if (enqueue) {
                json tasks;
                if (!dl.audio_url.empty()) {
                    std::string path = downloadFilePath(out_dir, item.title, item.id,
                                                        "audio", dl.audio_itag, "m4a");
                    tasks["audioTaskId"] = DownloadManager::instance().enqueue(
                        dl.audio_url, path, item.id, dl.audio_itag, dl.audio_content_length);
                    tasks["audioFile"] = path;
                }
                if (!dl.video_url.empty()) {
                    std::string path = downloadFilePath(out_dir, item.title, item.id,
                                                        "video", dl.video_itag, "mp4");
                    tasks["videoTaskId"] = DownloadManager::instance().enqueue(
                        dl.video_url, path, item.id, dl.video_itag, dl.video_content_length);
                    tasks["videoFile"] = path;
                }
                row["tasks"] = tasks;
                enqueued++;
            }

            items_json.push_back(row);
        }

        if (limit > 0 && resolved + failed >= limit) break;
        if (!pl.has_next) break;

        page = pl.densePage();
        current_video = pl.next_video_id;
        if (page.empty()) break;
    }

    summary["ok"] = (resolved + failed) > 0;
    summary["playlistId"] = playlist_id;
    summary["title"] = playlist_title;
    summary["isMix"] = is_mix;
    summary["resolved"] = resolved;
    summary["failed"] = failed;
    if (enqueue) summary["enqueued"] = enqueued;
    summary["items"] = items_json;

    if (!summary["ok"].get<bool>()) {
        summary["error"] = "Playlist is empty or could not be resolved";
    }
    return summary.dump();
}

// ── Captions ─────────────────────────────────────────────────

std::string Lullabye::getCaptions(const std::string& video_id,
                                 const std::string& lang_code,
                                 const std::string& format) {
    PlayerResult player = getVideo(video_id);
    if (!player.ok || player.captions.empty()) {
        return "";
    }

    const CaptionTrack* selected_track = nullptr;
    for (const auto& track : player.captions) {
        if (track.language_code == lang_code) {
            selected_track = &track;
            break;
        }
    }

    // Fallback: prefix match
    if (!selected_track) {
        for (const auto& track : player.captions) {
            if (track.language_code.rfind(lang_code, 0) == 0) {
                selected_track = &track;
                break;
            }
        }
    }

    // Default to first track if none matched
    if (!selected_track) {
        selected_track = &player.captions.front();
    }

    if (format == "vtt") {
        std::string raw = CaptionFetcher::fetchRaw(selected_track->base_url, "vtt");
        if (!raw.empty()) return raw;
        std::string json3 = CaptionFetcher::fetchRaw(selected_track->base_url, "json3");
        return CaptionFetcher::json3ToVtt(json3);
    } else if (format == "raw" || format == "json3") {
        return CaptionFetcher::fetchRaw(selected_track->base_url, "json3");
    } else {
        // default SRT
        std::string json3 = CaptionFetcher::fetchRaw(selected_track->base_url, "json3");
        return CaptionFetcher::json3ToSrt(json3);
    }
}

} // namespace lby
