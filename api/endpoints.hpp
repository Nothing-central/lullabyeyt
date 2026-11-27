#pragma once

// ─────────────────────────────────────────────────────────────
// LullabyeYT — InnerTube Endpoint Paths
// All are POST. Append ?key=API_KEY to each.
// ─────────────────────────────────────────────────────────────

namespace lby {
namespace endpoints {

inline constexpr const char* SEARCH   = "/search";
inline constexpr const char* PLAYER   = "/player";
inline constexpr const char* BROWSE   = "/browse";
inline constexpr const char* NEXT     = "/next";
inline constexpr const char* GUIDE    = "/guide";
inline constexpr const char* FEEDBACK = "/feedback";

// Known browseId values for /browse
namespace browse_id {
    inline constexpr const char* HOME      = "FEwhat_to_watch";
    inline constexpr const char* TRENDING  = "FEtrending";
    inline constexpr const char* MUSIC     = "FEmusic_home";
    // Playlists  → "PL..."
    // Channels   → "UC..."
}

} // namespace endpoints
} // namespace lby
