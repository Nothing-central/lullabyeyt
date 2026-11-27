#pragma once
#include <string>
#include <vector>
#include "search_extractor.hpp" // for Thumbnail

namespace lby {

struct StreamFormat {
    int itag = 0;
    std::string mime_type;
    long long bitrate = 0;
    long long average_bitrate = 0;
    int width = 0;
    int height = 0;
    int fps = 0;
    std::string quality;
    std::string quality_label;
    long long content_length = 0;
    long long approx_duration_ms = 0;
    int audio_sample_rate = 0;
    int audio_channels = 0;
    bool is_audio = false;
    bool is_video = false;
    bool is_muxed = false; // progressive format: video + audio in one file
    std::string url; // empty if SABR mode, populated once resolved

    // yt-dlp's signatureCipher handling: WEB clients return the URL only
    // inside a cipher object, together with an encrypted signature that must
    // be decoded with the player's JS function.
    bool has_cipher = false;
    std::string cipher_s;      // encrypted signature
    std::string cipher_sp;     // query param the decoded sig goes into
    std::string cipher_url;    // base url from the cipher
};

struct CaptionTrack {
    std::string base_url;
    std::string language_code;
    std::string name;
    std::string kind; // e.g. "asr"
};

struct VideoDetails {
    std::string video_id;
    std::string title;
    long long length_seconds = 0;
    std::string author;
    std::string channel_id;
    long long view_count = 0;
    bool is_private = false;
    bool is_live = false;
    std::string description;
    std::string category;
    std::string publish_date;
    bool is_short = false;
    std::vector<Thumbnail> thumbnails;
    std::string best_thumbnail_url;
};

struct PlayerResult {
    bool ok = false;
    std::string error;
    std::string playability_status;
    std::string playability_reason;
    std::string resolve_warning; // set when JS challenge solving failed

    VideoDetails details;
    long long expires_in_seconds = 0;
    std::string server_abr_streaming_url;

    std::vector<StreamFormat> adaptive_formats;
    std::vector<CaptionTrack> captions;

    std::string toJsonString() const;
};

class PlayerExtractor {
public:
    static PlayerResult parse(const std::string& raw_json);
};

} // namespace lby
