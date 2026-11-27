#include "caption_fetcher.hpp"
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <sstream>
#include <iomanip>

namespace lby {

using json = nlohmann::json;

static size_t curlCaptionWrite(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* out = static_cast<std::string*>(userdata);
    out->append(ptr, size * nmemb);
    return size * nmemb;
}

std::string CaptionFetcher::fetchRaw(const std::string& base_url, const std::string& format) {
    if (base_url.empty()) return "";

    std::string url = base_url;
    if (!format.empty() && url.find("fmt=") == std::string::npos) {
        url += (url.find('?') == std::string::npos ? "?" : "&");
        url += "fmt=" + format;
    }

    CURL* curl = curl_easy_init();
    if (!curl) return "";

    std::string response;
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlCaptionWrite);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);

    CURLcode res = curl_easy_perform(curl);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) {
        return "";
    }
    return response;
}

std::vector<SubtitleCue> CaptionFetcher::parseJson3(const std::string& json3_content) {
    std::vector<SubtitleCue> cues;
    try {
        json j = json::parse(json3_content);
        if (!j.contains("events") || !j["events"].is_array()) return cues;

        for (const auto& ev : j["events"]) {
            if (!ev.is_object()) continue;
            if (!ev.contains("segs") || !ev["segs"].is_array()) continue;

            SubtitleCue cue;
            if (ev.contains("tStartMs") && ev["tStartMs"].is_number()) {
                cue.start_ms = ev["tStartMs"].get<int64_t>();
            }
            if (ev.contains("dDurationMs") && ev["dDurationMs"].is_number()) {
                cue.duration_ms = ev["dDurationMs"].get<int64_t>();
            }

            for (const auto& seg : ev["segs"]) {
                if (seg.is_object() && seg.contains("utf8") && seg["utf8"].is_string()) {
                    cue.text += seg["utf8"].get<std::string>();
                }
            }

            // Remove any trailing newlines from text
            while (!cue.text.empty() && (cue.text.back() == '\n' || cue.text.back() == '\r')) {
                cue.text.pop_back();
            }

            if (!cue.text.empty()) {
                cues.push_back(std::move(cue));
            }
        }
    } catch (...) {
        // Return whatever cues were parsed before error
    }
    return cues;
}

std::string CaptionFetcher::formatTimestamp(int64_t ms, bool is_vtt) {
    if (ms < 0) ms = 0;
    int64_t total_sec = ms / 1000;
    int64_t millis = ms % 1000;
    int64_t hours = total_sec / 3600;
    int64_t mins = (total_sec % 3600) / 60;
    int64_t secs = total_sec % 60;

    std::ostringstream ss;
    ss << std::setfill('0') << std::setw(2) << hours << ":"
       << std::setfill('0') << std::setw(2) << mins << ":"
       << std::setfill('0') << std::setw(2) << secs
       << (is_vtt ? "." : ",")
       << std::setfill('0') << std::setw(3) << millis;
    return ss.str();
}

std::string CaptionFetcher::cuesToSrt(const std::vector<SubtitleCue>& cues) {
    std::ostringstream ss;
    int seq = 1;
    for (const auto& cue : cues) {
        int64_t end_ms = cue.start_ms + cue.duration_ms;
        ss << seq++ << "\n";
        ss << formatTimestamp(cue.start_ms, false) << " --> " << formatTimestamp(end_ms, false) << "\n";
        ss << cue.text << "\n\n";
    }
    return ss.str();
}

std::string CaptionFetcher::json3ToSrt(const std::string& json3_content) {
    auto cues = parseJson3(json3_content);
    return cuesToSrt(cues);
}

std::string CaptionFetcher::cuesToVtt(const std::vector<SubtitleCue>& cues) {
    std::ostringstream ss;
    ss << "WEBVTT\n\n";
    for (const auto& cue : cues) {
        int64_t end_ms = cue.start_ms + cue.duration_ms;
        ss << formatTimestamp(cue.start_ms, true) << " --> " << formatTimestamp(end_ms, true) << "\n";
        ss << cue.text << "\n\n";
    }
    return ss.str();
}

std::string CaptionFetcher::json3ToVtt(const std::string& json3_content) {
    auto cues = parseJson3(json3_content);
    return cuesToVtt(cues);
}

} // namespace lby
