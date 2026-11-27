#pragma once
#include <string>

// ─────────────────────────────────────────────────────────────
// LullabyeYT — player script fetcher
//
// yt-dlp reads the player script URL straight out of the watch
// page (`"jsUrl":"/s/player/<hash>/...base.js"`) or ytcfg's
// PLAYER_JS_URL. The ANDROID/IOS /player responses carry no
// assets.js, so the watch page is the reliable source.
//
// Scripts are keyed by their hash path and cached on disk; a new
// player build changes the path, so the cache invalidates itself.
// ─────────────────────────────────────────────────────────────

namespace lby {

class PlayerJs {
public:
    // Fetch the player script for a video (uses the watch page).
    // Returns the script source, or empty on failure with `error` set.
    static std::string fetch(const std::string& video_id, std::string* error = nullptr);

    // Fetch a script by absolute or site-relative URL.
    static std::string fetchUrl(const std::string& url, std::string* error = nullptr);

    // Extract the jsUrl from watch-page HTML.
    static std::string extractJsUrl(const std::string& html);

    // Override the on-disk cache directory (default: $XDG_CACHE_HOME/lullabyeyt/player).
    static void setCacheDir(const std::string& dir);
    static std::string cacheDir();

    // The hash/path identifying the last successfully loaded build.
    static std::string lastPlayerVersion();
};

} // namespace lby
