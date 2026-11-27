#pragma once
#include <string>
#include <vector>
#include "../extrators/player_extractor.hpp"

// ─────────────────────────────────────────────────────────────
// LullabyeYT — unified stream URL resolver
//
// Combines what NewPipe and yt-dlp each do before a URL is usable:
//
//   NewPipe : picks formats, builds SABR/range URLs, retries
//   yt-dlp  : decodes signatureCipher (sig) via the player JS,
//             rewrites the throttling `n` parameter, appends the
//             GVS poToken as &pot=
//
// This class applies the yt-dlp half to the formats NewPipe's
// extractors produced, so every StreamFormat leaves with a URL
// that can actually be fetched.
// ─────────────────────────────────────────────────────────────

namespace lby {

struct StreamResolveReport {
    bool ok = true;
    std::string error;
    std::string player_version;

    int total = 0;
    int already_direct = 0;   // had a plain url with no n= param
    int sig_solved = 0;
    int n_solved = 0;
    int po_token_applied = 0;
    int failed = 0;
};

class StreamResolver {
public:
    // Resolve every format's URL in place.
    //  - signatureCipher formats get `&sp=<decoded sig>`
    //  - URLs carrying n= get the transformed value
    //  - `pot` (GVS poToken), when non-empty, is appended as &pot=
    // `player_js` may be empty, in which case JS solving is skipped.
    static StreamResolveReport resolve(std::vector<StreamFormat>& formats,
                                       const std::string& player_js,
                                       const std::string& pot = "");

    // Convenience: fetch the player script (cached) and resolve.
    static StreamResolveReport resolveForVideo(std::vector<StreamFormat>& formats,
                                               const std::string& video_id,
                                               const std::string& pot = "");

    // Append/replace a query parameter on a googlevideo URL.
    static std::string setQueryParam(const std::string& url,
                                     const std::string& key,
                                     const std::string& value);

    static std::string getQueryParam(const std::string& url, const std::string& key);

    // Percent-decode a query value (yt-dlp's parse_qs step).
    static std::string percentDecode(const std::string& in);
    static std::string percentEncode(const std::string& in);
};

} // namespace lby
