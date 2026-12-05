#pragma once
#include <string>
#include <functional>

// ─────────────────────────────────────────────────────────────
// LullabyeYT — InnerTube HTTP Client
//
// Owns the curl handle, builds every InnerTube POST request,
// attaches the right headers and context, and returns the raw
// JSON response string. Everything else in the library parses
// that string — this class does not touch the JSON content.
//
// Two client identities are used:
//   WEB  — browse, search, guide, next. The site's own desktop
//          identity, needed for modern renderers (lockupViewModel).
//   IOS  — /player only. Since late 2026 the WEB player answers
//          UNPLAYABLE/SABR (no direct format URLs), while the IOS
//          client still returns signed googlevideo URLs.
// ─────────────────────────────────────────────────────────────

namespace lby {

enum class ClientProfile {
    WEB,
    IOS,
    ANDROID_APP
};

// Opaque result from every InnerTube call
struct HttpResult {
    bool        ok;
    int         status_code;
    std::string body;        // raw JSON on success
    std::string error;       // human-readable message on failure
};

class InnerTubeClient {
public:
    InnerTubeClient();
    ~InnerTubeClient();

    // Not copyable — owns a curl handle
    InnerTubeClient(const InnerTubeClient&)            = delete;
    InnerTubeClient& operator=(const InnerTubeClient&) = delete;

    // ── Configuration ────────────────────────────────────────

    // Override the visitorData token (refreshed from ytcfg or
    // from a previous session stored on disk).
    void setVisitorData(const std::string& visitor_data);

    // Fetch https://www.youtube.com/ once and scrape ytcfg's VISITOR_DATA.
    // YouTube serves an empty "Try searching to get started" home feed to
    // sessions without a visitor id, so /api/home needs one. Returns true
    // when a token was found and stored.
    bool refreshVisitorData();

    std::string visitorData() const;

    // Override client version when YouTube bumps the web app.
    void setClientVersion(const std::string& version);

    // ── Core request ─────────────────────────────────────────

    // POST to any InnerTube endpoint as the WEB client.
    HttpResult post(const std::string& endpoint,
                    const std::string& body_json) const;

    // POST with an explicit client identity.
    HttpResult postAs(const std::string& endpoint,
                      const std::string& body_json,
                      ClientProfile profile) const;

    // ── Convenience wrappers ──────────────────────────────────

    HttpResult search(const std::string& query,
                      const std::string& continuation = "") const;

    // WEB player — metadata (videoDetails, microformat, captions).
    HttpResult player(const std::string& video_id) const;

    // IOS player — streamingData with direct, signed format URLs.
    HttpResult playerPlayback(const std::string& video_id) const;

    // ANDROID player — adds the progressive muxed itag 18, which is the one
    // format whose URL is not gated by gir=yes.
    HttpResult playerPlaybackAndroid(const std::string& video_id) const;

    HttpResult browse(const std::string& browse_id,
                      const std::string& continuation = "") const;

    // Browse a tab: browseId + params (channel tabs, channel search).
    HttpResult browseTab(const std::string& browse_id,
                         const std::string& params,
                         const std::string& query = "",
                         const std::string& continuation = "") const;

    // Mix / radio playlists: /next with videoId + playlistId + index.
    HttpResult nextPlaylist(const std::string& video_id,
                            const std::string& playlist_id,
                            int index = -1,
                            const std::string& params = "") const;

    HttpResult guide() const;

    HttpResult next(const std::string& video_id,
                    const std::string& continuation = "") const;

    // ── Context builder (public so tests can inspect it) ─────
    std::string buildContext(ClientProfile profile = ClientProfile::WEB) const;
    std::string userAgentFor(ClientProfile profile) const;

private:
    struct Impl;
    Impl* impl_;

    std::string buildUrl(const std::string& endpoint) const;
    std::string mergeBodyWithContext(const std::string& body_json,
                                     ClientProfile profile) const;
    HttpResult postImpl(const std::string& endpoint,
                        const std::string& body_json,
                        ClientProfile profile) const;
};

} // namespace lby
