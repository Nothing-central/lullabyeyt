#include "format_picker.hpp"
#include <algorithm>

namespace lby {

const StreamFormat* FormatPicker::findByItag(const std::vector<StreamFormat>& formats, int itag) {
    for (const auto& f : formats) {
        if (f.itag == itag) return &f;
    }
    return nullptr;
}

const StreamFormat* FormatPicker::pickBestAudio(const std::vector<StreamFormat>& formats,
                                               const std::string& preferred_mime) {
    const StreamFormat* best = nullptr;

    for (const auto& f : formats) {
        if (!f.is_audio) continue;

        if (!preferred_mime.empty() && f.mime_type.find(preferred_mime) == std::string::npos) {
            // If we have no candidate yet or previous candidate didn't match preferred mime either,
            // we may consider this, but matching preferred_mime takes precedence.
            if (best && best->mime_type.find(preferred_mime) != std::string::npos) {
                continue;
            }
        }

        if (!best) {
            best = &f;
            continue;
        }

        // If current matches preferred mime but previous best did not, switch to current
        if (!preferred_mime.empty()) {
            bool curr_match = (f.mime_type.find(preferred_mime) != std::string::npos);
            bool best_match = (best->mime_type.find(preferred_mime) != std::string::npos);
            if (curr_match && !best_match) {
                best = &f;
                continue;
            }
            if (!curr_match && best_match) {
                continue;
            }
        }

        // Compare bitrates
        if (f.bitrate > best->bitrate) {
            best = &f;
        }
    }

    return best;
}

const StreamFormat* FormatPicker::pickBestVideo(const std::vector<StreamFormat>& formats,
                                               int max_height,
                                               const std::string& preferred_mime) {
    const StreamFormat* best = nullptr;

    for (const auto& f : formats) {
        if (!f.is_video) continue;
        if (max_height > 0 && f.height > max_height) continue;

        if (!best) {
            best = &f;
            continue;
        }

        // Check preferred mime
        if (!preferred_mime.empty()) {
            bool curr_match = (f.mime_type.find(preferred_mime) != std::string::npos);
            bool best_match = (best->mime_type.find(preferred_mime) != std::string::npos);
            if (curr_match && !best_match) {
                best = &f;
                continue;
            }
            if (!curr_match && best_match) {
                continue;
            }
        }

        // Prefer higher height/resolution, then higher bitrate, then higher fps
        if (f.height > best->height) {
            best = &f;
        } else if (f.height == best->height) {
            if (f.bitrate > best->bitrate) {
                best = &f;
            } else if (f.bitrate == best->bitrate && f.fps > best->fps) {
                best = &f;
            }
        }
    }

    return best;
}

const StreamFormat* FormatPicker::pickVideoByQuality(const std::vector<StreamFormat>& formats,
                                                    const std::string& quality_label,
                                                    const std::string& preferred_mime) {
    if (quality_label.empty()) {
        return pickBestVideo(formats, 0, preferred_mime);
    }

    const StreamFormat* best = nullptr;
    for (const auto& f : formats) {
        if (!f.is_video) continue;
        if (f.quality_label == quality_label || f.quality_label.find(quality_label) != std::string::npos) {
            if (!best) {
                best = &f;
                continue;
            }
            if (!preferred_mime.empty()) {
                bool curr_match = (f.mime_type.find(preferred_mime) != std::string::npos);
                bool best_match = (best->mime_type.find(preferred_mime) != std::string::npos);
                if (curr_match && !best_match) {
                    best = &f;
                    continue;
                }
                if (!curr_match && best_match) {
                    continue;
                }
            }
            if (f.bitrate > best->bitrate) {
                best = &f;
            }
        }
    }

    // Fallback: if exact quality label not matched, try parsing height integer (e.g. "1080p" -> 1080)
    if (!best) {
        int target_height = 0;
        try {
            target_height = std::stoi(quality_label);
        } catch (...) {
            target_height = 0;
        }
        if (target_height > 0) {
            best = pickBestVideo(formats, target_height, preferred_mime);
        }
    }

    // Final fallback: best overall video
    if (!best) {
        best = pickBestVideo(formats, 0, preferred_mime);
    }

    return best;
}

DownloadPair FormatPicker::pickDownloadPair(const std::vector<StreamFormat>& formats,
                                           const std::string& quality_label,
                                           int preferred_itag) {
    DownloadPair pair;

    // If preferred_itag specified
    if (preferred_itag > 0) {
        const StreamFormat* direct = findByItag(formats, preferred_itag);
        if (direct) {
            if (direct->is_video) {
                pair.video = *direct;
                pair.has_video = true;
                const StreamFormat* audio = pickBestAudio(formats, "audio/mp4");
                if (audio) {
                    pair.audio = *audio;
                    pair.has_audio = true;
                }
                return pair;
            } else if (direct->is_audio) {
                pair.audio = *direct;
                pair.has_audio = true;
                return pair;
            }
        }
    }

    // Default: prefer the progressive muxed stream. Measured behaviour of
    // googlevideo from a third-party client: adaptive (DASH) URLs carry
    // gir=yes and only serve the first ~2 MiB, while the muxed itag 18 URL
    // is not gated at all. So a muxed track is the only one that downloads
    // completely; separate tracks are the fallback.
    std::vector<StreamFormat> muxed;
    for (const auto& f : formats) {
        if (f.is_video && f.is_muxed) muxed.push_back(f);
    }

    const StreamFormat* vid = nullptr;
    if (!muxed.empty()) {
        vid = pickVideoByQuality(muxed, quality_label, "video/mp4");
    }
    if (!vid) {
        std::vector<StreamFormat> separate;
        for (const auto& f : formats) {
            if (f.is_video && !f.is_muxed) separate.push_back(f);
        }
        if (!separate.empty()) {
            vid = pickVideoByQuality(separate, quality_label, "video/mp4");
        }
    }
    if (!vid) {
        vid = pickVideoByQuality(formats, quality_label, "video/mp4");
    }

    if (vid) {
        pair.video = *vid;
        pair.has_video = true;
    }

    const StreamFormat* aud = (pair.has_video && pair.video.is_muxed)
                                  ? nullptr
                                  : pickBestAudio(formats, "audio/mp4");
    if (aud) {
        pair.audio = *aud;
        pair.has_audio = true;
    }

    return pair;
}

} // namespace lby
