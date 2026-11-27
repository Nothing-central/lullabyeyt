#include "player_extractor.hpp"
#include <nlohmann/json.hpp>
#include <cstdlib>

namespace lby {

using json = nlohmann::json;

static std::string safeStr(const json& j, const std::string& key) {
    if (j.is_object() && j.contains(key) && j[key].is_string()) {
        return j[key].get<std::string>();
    }
    return "";
}

static long long safeInt64(const json& j, const std::string& key) {
    if (!j.is_object() || !j.contains(key)) return 0;
    if (j[key].is_number()) return j[key].get<long long>();
    if (j[key].is_string()) {
        try {
            return std::stoll(j[key].get<std::string>());
        } catch (...) {
            return 0;
        }
    }
    return 0;
}

static int safeInt(const json& j, const std::string& key) {
    return static_cast<int>(safeInt64(j, key));
}

// Pull one value out of a "a=b&c=d" query string, percent-decoded.
static std::string queryValue(const std::string& qs, const std::string& key) {
    size_t pos = 0;
    while (pos < qs.size()) {
        size_t amp = qs.find('&', pos);
        size_t end = (amp == std::string::npos) ? qs.size() : amp;
        size_t eq = qs.find('=', pos);
        if (eq != std::string::npos && eq < end && qs.compare(pos, eq - pos, key) == 0) {
            std::string raw = qs.substr(eq + 1, end - eq - 1);
            std::string out;
            for (size_t i = 0; i < raw.size(); ++i) {
                if (raw[i] == '%' && i + 2 < raw.size()) {
                    auto hex = [](char c) -> int {
                        if (c >= '0' && c <= '9') return c - '0';
                        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                        return -1;
                    };
                    int hi = hex(raw[i + 1]), lo = hex(raw[i + 2]);
                    if (hi >= 0 && lo >= 0) {
                        out.push_back(static_cast<char>(hi * 16 + lo));
                        i += 2;
                        continue;
                    }
                }
                out.push_back(raw[i]);
            }
            return out;
        }
        if (amp == std::string::npos) break;
        pos = amp + 1;
    }
    return "";
}

PlayerResult PlayerExtractor::parse(const std::string& raw_json) {
    PlayerResult result;
    json root;

    try {
        root = json::parse(raw_json);
    } catch (const std::exception& e) {
        result.ok = false;
        result.error = std::string("JSON parse error: ") + e.what();
        return result;
    }

    result.ok = true;

    // 1. Playability Status
    if (root.contains("playabilityStatus") && root["playabilityStatus"].is_object()) {
        const auto& ps = root["playabilityStatus"];
        result.playability_status = safeStr(ps, "status");
        result.playability_reason = safeStr(ps, "reason");
    }

    // 2. Video Details
    if (root.contains("videoDetails") && root["videoDetails"].is_object()) {
        const auto& vd = root["videoDetails"];
        result.details.video_id = safeStr(vd, "videoId");
        result.details.title = safeStr(vd, "title");
        result.details.length_seconds = safeInt64(vd, "lengthSeconds");
        result.details.channel_id = safeStr(vd, "channelId");
        result.details.author = safeStr(vd, "author");
        result.details.description = safeStr(vd, "shortDescription");
        result.details.view_count = safeInt64(vd, "viewCount");
        if (vd.contains("isPrivate") && vd["isPrivate"].is_boolean()) {
            result.details.is_private = vd["isPrivate"].get<bool>();
        }
        if (vd.contains("isLiveContent") && vd["isLiveContent"].is_boolean()) {
            result.details.is_live = vd["isLiveContent"].get<bool>();
        }

        if (vd.contains("thumbnail") && vd["thumbnail"].contains("thumbnails") && vd["thumbnail"]["thumbnails"].is_array()) {
            for (const auto& th : vd["thumbnail"]["thumbnails"]) {
                Thumbnail t;
                t.url = safeStr(th, "url");
                t.width = safeInt(th, "width");
                t.height = safeInt(th, "height");
                result.details.thumbnails.push_back(t);
                result.details.best_thumbnail_url = t.url;
            }
        }
    }

    // 3. Microformat metadata (category, publishDate)
    if (root.contains("microformat") && root["microformat"].contains("playerMicroformatRenderer")) {
        const auto& mf = root["microformat"]["playerMicroformatRenderer"];
        result.details.category = safeStr(mf, "category");
        result.details.publish_date = safeStr(mf, "publishDate");
        std::string canonical = safeStr(mf, "urlCanonical");
        if (canonical.find("/shorts/") != std::string::npos) {
            result.details.is_short = true;
        }
    }

    // 4. Streaming Data (adaptiveFormats & serverAbrStreamingUrl)
    if (root.contains("streamingData") && root["streamingData"].is_object()) {
        const auto& sd = root["streamingData"];
        result.expires_in_seconds = safeInt64(sd, "expiresInSeconds");
        result.server_abr_streaming_url = safeStr(sd, "serverAbrStreamingUrl");

        auto ingestFormats = [&result](const json& arr, bool muxed) {
            if (!arr.is_array()) return;
            for (const auto& af : arr) {
                if (!af.is_object()) continue;
                StreamFormat fmt;
                fmt.itag = safeInt(af, "itag");
                fmt.mime_type = safeStr(af, "mimeType");
                fmt.bitrate = safeInt64(af, "bitrate");
                fmt.average_bitrate = safeInt64(af, "averageBitrate");
                fmt.width = safeInt(af, "width");
                fmt.height = safeInt(af, "height");
                fmt.fps = safeInt(af, "fps");
                fmt.quality = safeStr(af, "quality");
                fmt.quality_label = safeStr(af, "qualityLabel");
                fmt.content_length = safeInt64(af, "contentLength");
                fmt.approx_duration_ms = safeInt64(af, "approxDurationMs");
                fmt.audio_sample_rate = safeInt(af, "audioSampleRate");
                fmt.audio_channels = safeInt(af, "audioChannels");

                fmt.is_audio = (fmt.mime_type.rfind("audio/", 0) == 0);
                fmt.is_video = (fmt.mime_type.rfind("video/", 0) == 0);
                fmt.is_muxed = muxed;
                fmt.url = safeStr(af, "url");

                // WEB clients only publish the URL inside signatureCipher.
                if (fmt.url.empty() && af.contains("signatureCipher") &&
                    af["signatureCipher"].is_string()) {
                    const std::string sc = af["signatureCipher"].get<std::string>();
                    const std::string enc = queryValue(sc, "s");
                    const std::string base = queryValue(sc, "url");
                    if (!enc.empty() && !base.empty()) {
                        fmt.has_cipher = true;
                        fmt.cipher_s = enc;
                        fmt.cipher_sp = queryValue(sc, "sp");
                        if (fmt.cipher_sp.empty()) fmt.cipher_sp = "signature";
                        fmt.cipher_url = base;
                    }
                }

                result.adaptive_formats.push_back(std::move(fmt));
            }
        };

        // adaptiveFormats = separate video/audio DASH tracks
        // formats         = progressive muxed tracks (video + audio)
        if (sd.contains("adaptiveFormats")) ingestFormats(sd["adaptiveFormats"], false);
        if (sd.contains("formats"))          ingestFormats(sd["formats"], true);
    }

    // 5. Captions
    if (root.contains("captions") && root["captions"].contains("playerCaptionsTracklistRenderer")) {
        const auto& pctr = root["captions"]["playerCaptionsTracklistRenderer"];
        if (pctr.contains("captionTracks") && pctr["captionTracks"].is_array()) {
            for (const auto& ct : pctr["captionTracks"]) {
                if (!ct.is_object()) continue;
                CaptionTrack cap;
                cap.base_url = safeStr(ct, "baseUrl");
                cap.language_code = safeStr(ct, "languageCode");
                cap.kind = safeStr(ct, "kind");
                if (ct.contains("name") && ct["name"].contains("simpleText")) {
                    cap.name = safeStr(ct["name"], "simpleText");
                }
                result.captions.push_back(std::move(cap));
            }
        }
    }

    return result;
}

std::string PlayerResult::toJsonString() const {
    json j;
    j["ok"] = ok;
    if (!error.empty()) j["error"] = error;
    j["playabilityStatus"] = playability_status;
    if (!playability_reason.empty()) j["playabilityReason"] = playability_reason;
    if (!resolve_warning.empty()) j["resolveWarning"] = resolve_warning;

    json d;
    d["id"] = details.video_id;
    d["title"] = details.title;
    d["lengthSeconds"] = details.length_seconds;
    d["author"] = details.author;
    d["channelId"] = details.channel_id;
    d["viewCount"] = details.view_count;
    d["isPrivate"] = details.is_private;
    d["isLive"] = details.is_live;
    d["description"] = details.description;
    d["category"] = details.category;
    d["publishDate"] = details.publish_date;
    d["isShort"] = details.is_short;
    d["thumbnail"] = details.best_thumbnail_url;
    j["details"] = d;

    j["serverAbrStreamingUrl"] = server_abr_streaming_url;
    j["expiresInSeconds"] = expires_in_seconds;

    json formats_arr = json::array();
    for (const auto& f : adaptive_formats) {
        json fj;
        fj["itag"] = f.itag;
        fj["mimeType"] = f.mime_type;
        fj["bitrate"] = f.bitrate;
        if (f.width > 0) fj["width"] = f.width;
        if (f.height > 0) fj["height"] = f.height;
        if (f.fps > 0) fj["fps"] = f.fps;
        if (!f.quality_label.empty()) fj["qualityLabel"] = f.quality_label;
        if (f.content_length > 0) fj["contentLength"] = f.content_length;
        if (!f.url.empty()) fj["url"] = f.url;
        fj["isAudio"] = f.is_audio;
        fj["isVideo"] = f.is_video;
        formats_arr.push_back(fj);
    }
    j["adaptiveFormats"] = formats_arr;

    json caps_arr = json::array();
    for (const auto& c : captions) {
        json cj;
        cj["lang"] = c.language_code;
        cj["name"] = c.name;
        cj["kind"] = c.kind;
        cj["url"] = c.base_url;
        caps_arr.push_back(cj);
    }
    j["captions"] = caps_arr;

    return j.dump();
}

} // namespace lby
