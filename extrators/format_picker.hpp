#pragma once
#include <string>
#include <vector>
#include "player_extractor.hpp"

namespace lby {

struct DownloadPair {
    StreamFormat video;
    StreamFormat audio;
    bool has_video = false;
    bool has_audio = false;
};

class FormatPicker {
public:
    // Find format by exact itag
    static const StreamFormat* findByItag(const std::vector<StreamFormat>& formats, int itag);

    // Pick best audio format (prioritizing higher bitrate; optionally preferring mp4a vs opus)
    static const StreamFormat* pickBestAudio(const std::vector<StreamFormat>& formats,
                                            const std::string& preferred_mime = "");

    // Pick best video format up to max_height (or highest if max_height == 0)
    static const StreamFormat* pickBestVideo(const std::vector<StreamFormat>& formats,
                                            int max_height = 0,
                                            const std::string& preferred_mime = "");

    // Pick video by quality label, e.g. "1080p", "720p", "480p"
    static const StreamFormat* pickVideoByQuality(const std::vector<StreamFormat>& formats,
                                                 const std::string& quality_label,
                                                 const std::string& preferred_mime = "");

    // Pick a matched video + audio pair for downloading
    // If preferred_itag is provided and is video, picks that video + best audio
    // If preferred_itag is audio, picks that audio (and optionally best video if requested)
    static DownloadPair pickDownloadPair(const std::vector<StreamFormat>& formats,
                                        const std::string& quality_label = "1080p",
                                        int preferred_itag = 0);
};

} // namespace lby
