#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32) || defined(__CYGWIN__)
  #if defined(LBY_BUILD_DLL)
    #define LBY_EXPORT __declspec(dllexport)
  #else
    #define LBY_EXPORT __declspec(dllimport)
  #endif
#else
  #define LBY_EXPORT __attribute__((visibility("default")))
#endif

// Initialize library with optional config JSON (client version, visitor data, nTokenRules)
// Returns 0 on success, non-zero on error.
LBY_EXPORT int lby_init(const char* config_json);

// Search — returns JSON string, caller must free with lby_free()
LBY_EXPORT const char* lby_search(const char* query, const char* continuation_token);

// Get full video info + stream URLs — caller must free with lby_free()
LBY_EXPORT const char* lby_get_video(const char* video_id);

// Resolve every format with yt-dlp's sig/n challenge solver and return the
// formats plus a resolution report. po_token may be NULL.
// — caller must free with lby_free()
LBY_EXPORT const char* lby_get_streams(const char* video_id, const char* po_token);

// Solve JS challenges directly (advanced): sig/n challenge lists are JSON
// arrays of strings. — caller must free with lby_free()
LBY_EXPORT const char* lby_solve_challenges(const char* player_js,
                                            const char* sig_challenges_json,
                                            const char* n_challenges_json);

// Version/hash of the cached player script ("" when none is loaded).
LBY_EXPORT const char* lby_player_js_version(void);

// Resolve download URLs for a video (n-param already transformed) — caller must free with lby_free()
LBY_EXPORT const char* lby_get_download_urls(const char* video_id, int preferred_itag);

// Get home feed — caller must free with lby_free()
LBY_EXPORT const char* lby_get_home(const char* continuation_token);

// Get trending feed — caller must free with lby_free()
LBY_EXPORT const char* lby_get_trending(const char* continuation_token);

// Get playlist — caller must free with lby_free()
LBY_EXPORT const char* lby_get_playlist(const char* playlist_id, const char* continuation_token);

// Get channel — caller must free with lby_free()
LBY_EXPORT const char* lby_get_channel(const char* channel_id, const char* continuation_token);

// Search inside one channel — caller must free with lby_free()
LBY_EXPORT const char* lby_search_channel(const char* channel_id, const char* query, const char* continuation_token);

// Get a channel's Shorts tab — caller must free with lby_free()
LBY_EXPORT const char* lby_get_shorts(const char* channel_id, const char* continuation_token);

// Resolve a watch/playlist URL (list=..., /playlist, RD mixes) into a playlist page
// — caller must free with lby_free()
LBY_EXPORT const char* lby_get_playlist_url(const char* url, const char* page_token);

// Resolve and queue every video of a playlist URL
// — caller must free with lby_free()
LBY_EXPORT const char* lby_download_playlist(const char* url, const char* quality, const char* out_dir, int max_items);

// Get captions (SRT or VTT) — caller must free with lby_free()
LBY_EXPORT const char* lby_get_captions(const char* video_id, const char* lang_code);

// Free a string returned by any lby_* call
LBY_EXPORT void lby_free(const char* ptr);

#ifdef __cplusplus
}
#endif
