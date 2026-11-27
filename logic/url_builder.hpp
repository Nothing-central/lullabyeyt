#pragma once
#include <string>
#include <map>
#include "ntoken.hpp"

namespace lby {

class UrlBuilder {
public:
    // Extract the value of a specific query parameter from a URL
    static std::string getQueryParam(const std::string& url, const std::string& param_name);

    // ── YouTube URL parsing ──────────────────────────────────
    // Accepts full URLs or bare ids:
    //   https://www.youtube.com/watch?v=ID&list=LIST
    //   https://youtu.be/ID?list=LIST
    //   https://www.youtube.com/shorts/ID
    //   https://www.youtube.com/playlist?list=LIST
    static std::string extractVideoId(const std::string& url_or_id);
    static std::string extractPlaylistId(const std::string& url_or_id);

    // Radio / mix playlists start with "RD" and are only retrievable
    // through /next, not /browse.
    static bool isMixPlaylist(const std::string& playlist_id);

    // Playlist pages are browsed with a "VL" prefix (VLPL..., VLUU...).
    static std::string playlistBrowseId(const std::string& playlist_id);

    // Set or replace a query parameter in a URL
    static std::string setQueryParam(const std::string& url, const std::string& key, const std::string& value);

    // Remove a query parameter from a URL (e.g., removing &sabr=1)
    static std::string removeQueryParam(const std::string& url, const std::string& key);

    // Transform the 'n' parameter in the URL using the provided transformer
    static std::string transformNParam(const std::string& url, const NTokenTransformer& transformer);

    // Reconstruct a downloadable or streamable direct URL from serverAbrStreamingUrl and format metadata:
    // 1. Removes &sabr=1
    // 2. Injects or replaces &itag=<itag>
    // 3. Transforms n= param if transformer has rules
    // 4. Optionally adds &range=0-<content_length> if content_length > 0
    static std::string buildFormatUrl(const std::string& server_abr_streaming_url,
                                     int itag,
                                     long long content_length = 0,
                                     const NTokenTransformer* transformer = nullptr);
};

} // namespace lby
