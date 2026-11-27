#pragma once
#include <string>
#include <vector>

namespace lby {

struct SubtitleCue {
    int64_t start_ms = 0;
    int64_t duration_ms = 0;
    std::string text;
};

class CaptionFetcher {
public:
    // Fetches the raw caption content from baseUrl (appends &fmt=json3 or &fmt=vtt)
    static std::string fetchRaw(const std::string& base_url, const std::string& format = "json3");

    // Parses json3 format into a list of SubtitleCue
    static std::vector<SubtitleCue> parseJson3(const std::string& json3_content);

    // Converts cues or json3 into standard SubRip (.srt) format
    static std::string cuesToSrt(const std::vector<SubtitleCue>& cues);
    static std::string json3ToSrt(const std::string& json3_content);

    // Converts cues or json3 into WebVTT (.vtt) format
    static std::string cuesToVtt(const std::vector<SubtitleCue>& cues);
    static std::string json3ToVtt(const std::string& json3_content);

    // Helper to format milliseconds to HH:MM:SS,mmm (SRT) or HH:MM:SS.mmm (VTT)
    static std::string formatTimestamp(int64_t ms, bool is_vtt = false);
};

} // namespace lby
