#pragma once
#include <string>
#include <vector>
#include <memory>

#include "config.hpp"
#include "../api/innertube.hpp"
#include "../api/endpoints.hpp"
#include "../logic/ntoken.hpp"
#include "../logic/stream_resolver.hpp"
#include "../logic/url_builder.hpp"
#include "../extrators/search_extractor.hpp"
#include "../extrators/player_extractor.hpp"
#include "../extrators/browse_extractor.hpp"
#include "../extrators/playlist_extractor.hpp"
#include "../extrators/format_picker.hpp"
#include "../services/caption_fetcher.hpp"
#include "../services/download_manager.hpp"
#include "../hooks/event_bus.hpp"

namespace lby {

// Turn a video title into a filesystem-safe base name: path separators and
// reserved characters become '_', control characters and runs of whitespace
// are collapsed, leading/trailing dots and spaces are dropped, and the length
// is capped without splitting UTF-8. May return an empty string.
std::string sanitizeFilename(const std::string& name, size_t max_len = 120);

// Build "<dir>/<title>_<kind>_<itag>.<ext>" where kind is "video" or "audio".
// Falls back to the video id when the title is unusable, and adds " [id]" when
// the title-based name is already taken so two videos never overwrite.
std::string downloadFilePath(const std::string& out_dir,
                            const std::string& title,
                            const std::string& video_id,
                            const std::string& kind,
                            int itag,
                            const std::string& ext);

struct ResolvedDownloadUrls {
    bool ok = false;
    std::string error;
    std::string video_id;
    std::string title;
    std::string video_url;
    std::string audio_url;
    int video_itag = 0;
    int audio_itag = 0;
    int64_t video_content_length = 0;
    int64_t audio_content_length = 0;
    int64_t expires_in_seconds = 0;

    std::string toJsonString() const;
};

// One page of any playlist: a browse playlist (PL...), an uploads
// playlist (UU...), or a radio / mix (RD...). Mixes are fetched through
// /next and paginated with the next video + index + params instead of a
// continuation token.
struct PlaylistPage {
    bool ok = false;
    std::string error;
    std::string url;
    std::string playlist_id;
    std::string title;
    std::string video_id;   // the video the request was anchored on
    int index = 0;
    bool is_mix = false;

    // browse playlists
    std::string continuation_token;

    // mixes
    bool has_next = false;
    std::string next_video_id;
    std::string next_params;
    int next_index = 0;

    std::vector<BrowseItem> items;

    std::string densePage() const;
    std::string toJsonString() const;
};

class Lullabye {
public:
    Lullabye();
    ~Lullabye();

    // Initialize with optional JSON config (e.g. clientVersion, visitorData, nTokenRules)
    bool init(const std::string& config_json = "");

    // Search for videos/playlists
    SearchResult search(const std::string& query, const std::string& continuation = "");

    // Search inside one channel (browse search tab, params = EgZzZWFyY2g=)
    SearchResult searchChannel(const std::string& channel_id,
                               const std::string& query,
                               const std::string& continuation = "");

    // Get full video details & stream formats (with direct stream URLs resolved)
    PlayerResult getVideo(const std::string& video_id);

    // Resolve every format of a video and return them plus the yt-dlp
    // challenge report (sig/n solved, poToken applied).
    std::string getStreams(const std::string& video_id, const std::string& po_token = "");

    // Get resolved download URLs for a video (with n-transform applied)
    ResolvedDownloadUrls getDownloadUrls(const std::string& video_id,
                                        int preferred_itag = 0,
                                        const std::string& quality = "1080p");

    // Feed / Browse methods
    BrowseResult getHome(const std::string& continuation = "");
    BrowseResult getTrending(const std::string& continuation = "");
    BrowseResult getPlaylist(const std::string& playlist_id, const std::string& continuation = "");
    BrowseResult getChannel(const std::string& channel_id, const std::string& continuation = "");

    // Shorts tab of a channel (browse params = EgZzaG9ydHPyBgUKA5oBAA==)
    BrowseResult getShorts(const std::string& channel_id, const std::string& continuation = "");

    // Resolve a watch/playlist URL (or bare playlist id) into a playlist page.
    // `page` is either a browse continuation token or the token returned by
    // PlaylistPage::densePage() for mixes.
    PlaylistPage getPlaylistUrl(const std::string& url_or_id,
                                const std::string& page = "",
                                const std::string& video_id = "");

    // Resolve (and optionally enqueue) every video of a playlist URL.
    // Returns a JSON summary string. max_items = 0 means "all" for normal
    // playlists and 50 for infinite mixes.
    std::string downloadPlaylist(const std::string& url_or_id,
                                 const std::string& quality = "720p",
                                 const std::string& out_dir = "./downloads",
                                 int max_items = 0,
                                 bool enqueue = true,
                                 const std::string& start_page = "");

    // Captions / Subtitles
    std::string getCaptions(const std::string& video_id,
                           const std::string& lang_code = "en",
                           const std::string& format = "srt");

    // Accessors to subsystems
    InnerTubeClient& client() { return client_; }
    NTokenTransformer& transformer() { return ntoken_; }

    // poToken (GVS) appended to every resolved googlevideo URL.
    void setPoToken(const std::string& pot) { po_token_ = pot; }

private:
    InnerTubeClient client_;
    NTokenTransformer ntoken_;
    std::string po_token_;
};

} // namespace lby
