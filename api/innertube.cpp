#include "innertube.hpp"
#include "endpoints.hpp"
#include "../main/config.hpp"

#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <string>
#include <sstream>
#include <mutex>

// ─────────────────────────────────────────────────────────────
// LullabyeYT — InnerTube HTTP Client Implementation
// ─────────────────────────────────────────────────────────────

namespace lby {

// ── libcurl write callback ────────────────────────────────────

static size_t curlWriteCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* out = static_cast<std::string*>(userdata);
    out->append(ptr, size * nmemb);
    return size * nmemb;
}

// ── Impl struct ───────────────────────────────────────────────

struct InnerTubeClient::Impl {
    CURL*       curl        = nullptr;
    std::string visitor_data;
    std::string client_version;
    mutable std::mutex mtx; // curl handle is not thread-safe

    Impl() {
        curl_global_init(CURL_GLOBAL_DEFAULT);
        curl = curl_easy_init();
        // Seeded from the captured session; callers may override it.
        visitor_data   = config::DEFAULT_VISITOR_DATA;
        client_version = config::CLIENT_VERSION;
    }

    ~Impl() {
        if (curl) curl_easy_cleanup(curl);
        curl_global_cleanup();
    }
};

// ── Constructor / Destructor ──────────────────────────────────

InnerTubeClient::InnerTubeClient()  : impl_(new Impl()) {}
InnerTubeClient::~InnerTubeClient() { delete impl_; }

// ── Configuration ─────────────────────────────────────────────

void InnerTubeClient::setVisitorData(const std::string& vd) {
    std::lock_guard<std::mutex> lock(impl_->mtx);
    impl_->visitor_data = vd;
}

void InnerTubeClient::setClientVersion(const std::string& ver) {
    std::lock_guard<std::mutex> lock(impl_->mtx);
    impl_->client_version = ver;
}

std::string InnerTubeClient::visitorData() const {
    std::lock_guard<std::mutex> lock(impl_->mtx);
    return impl_->visitor_data;
}

bool InnerTubeClient::refreshVisitorData() {
    std::lock_guard<std::mutex> lock(impl_->mtx);
    if (!impl_->curl) return false;

    std::string body;
    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Accept: text/html");

    curl_easy_reset(impl_->curl);
    curl_easy_setopt(impl_->curl, CURLOPT_URL, "https://www.youtube.com/");
    curl_easy_setopt(impl_->curl, CURLOPT_USERAGENT, config::USER_AGENT);
    curl_easy_setopt(impl_->curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(impl_->curl, CURLOPT_WRITEFUNCTION, curlWriteCallback);
    curl_easy_setopt(impl_->curl, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(impl_->curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(impl_->curl, CURLOPT_TIMEOUT, 20L);

    CURLcode res = curl_easy_perform(impl_->curl);
    curl_slist_free_all(headers);
    if (res != CURLE_OK) return false;

    // ytcfg exposes it as "VISITOR_DATA":"Cgt..." (sometimes lowercase).
    static const char* keys[] = { "\"VISITOR_DATA\":\"", "\"visitorData\":\"" };
    for (const char* key : keys) {
        size_t pos = body.find(key);
        if (pos == std::string::npos) continue;
        pos += std::string(key).size();
        size_t end = body.find('"', pos);
        if (end == std::string::npos) continue;
        std::string token = body.substr(pos, end - pos);
        if (!token.empty()) {
            impl_->visitor_data = token;
            return true;
        }
    }
    return false;
}

// ── Context builder ───────────────────────────────────────────

std::string InnerTubeClient::buildContext(ClientProfile profile) const {
    nlohmann::json ctx;

    if (profile == ClientProfile::IOS) {
        ctx["client"]["hl"]            = config::HL;
        ctx["client"]["gl"]            = config::GL;
        ctx["client"]["clientName"]    = config::IOS_CLIENT_NAME;
        ctx["client"]["clientVersion"] = config::IOS_CLIENT_VERSION;
        ctx["client"]["deviceMake"]    = config::IOS_DEVICE_MAKE;
        ctx["client"]["deviceModel"]   = config::IOS_DEVICE_MODEL;
        ctx["client"]["osName"]        = config::IOS_OS_NAME;
        ctx["client"]["osVersion"]     = config::IOS_OS_VERSION;
        ctx["client"]["userAgent"]     = config::IOS_USER_AGENT;
    } else if (profile == ClientProfile::ANDROID_APP) {
        ctx["client"]["hl"]               = config::HL;
        ctx["client"]["gl"]               = config::GL;
        ctx["client"]["clientName"]       = config::ANDROID_CLIENT_NAME;
        ctx["client"]["clientVersion"]    = config::ANDROID_CLIENT_VERSION;
        ctx["client"]["androidSdkVersion"]= config::ANDROID_SDK_VERSION;
        ctx["client"]["osName"]           = config::ANDROID_OS_NAME;
        ctx["client"]["osVersion"]        = config::ANDROID_OS_VERSION;
        ctx["client"]["userAgent"]        = config::ANDROID_USER_AGENT;
    } else {
        ctx["client"]["hl"]              = config::HL;
        ctx["client"]["gl"]              = config::GL;
        ctx["client"]["clientName"]      = config::CLIENT_NAME;
        ctx["client"]["clientVersion"]   = impl_->client_version;
        ctx["client"]["platform"]        = config::PLATFORM;
        ctx["client"]["clientFormFactor"]= config::CLIENT_FORM;
        ctx["client"]["osName"]          = config::OS_NAME;
        ctx["client"]["osVersion"]       = config::OS_VERSION;
        ctx["client"]["userAgent"]       = config::USER_AGENT;
    }

    if (!impl_->visitor_data.empty())
        ctx["client"]["visitorData"] = impl_->visitor_data;

    return ctx.dump();
}

std::string InnerTubeClient::userAgentFor(ClientProfile profile) const {
    switch (profile) {
        case ClientProfile::IOS:     return config::IOS_USER_AGENT;
        case ClientProfile::ANDROID_APP: return config::ANDROID_USER_AGENT;
        default:                     return config::USER_AGENT;
    }
}

// ── URL builder ───────────────────────────────────────────────

std::string InnerTubeClient::buildUrl(const std::string& endpoint) const {
    std::string url;
    url.reserve(128);
    url += config::INNERTUBE_BASE;
    url += endpoint;
    url += "?key=";
    url += config::API_KEY;
    return url;
}

// ── Merge body JSON with context ──────────────────────────────
// body_json is whatever the caller passes, e.g. {"query":"deekay"}
// We inject {"context":{...}} into it before sending.

std::string InnerTubeClient::mergeBodyWithContext(const std::string& body_json,
                                                  ClientProfile profile) const {
    nlohmann::json body;

    // Parse caller's body (or start empty)
    if (!body_json.empty()) {
        try {
            body = nlohmann::json::parse(body_json);
        } catch (...) {
            body = nlohmann::json::object();
        }
    }

    // Inject context
    body["context"] = nlohmann::json::parse(buildContext(profile));
    return body.dump();
}

// ── Core POST ─────────────────────────────────────────────────

HttpResult InnerTubeClient::postImpl(const std::string& endpoint,
                                     const std::string& body_json,
                                     ClientProfile profile) const {
    std::lock_guard<std::mutex> lock(impl_->mtx);

    if (!impl_->curl) {
        return { false, 0, "", "curl handle is null" };
    }

    std::string url     = buildUrl(endpoint);
    std::string payload = mergeBodyWithContext(body_json, profile);
    std::string ua      = userAgentFor(profile);
    std::string response_body;
    std::string error_buf(CURL_ERROR_SIZE, '\0');

    // ── Build headers ────────────────────────────────────────
    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(headers, "Accept-Language: en-US,en;q=0.9");
    headers = curl_slist_append(headers, "Accept: */*");
    headers = curl_slist_append(headers, "Origin: https://www.youtube.com");
    headers = curl_slist_append(headers, "Referer: https://www.youtube.com/");

    if (!impl_->visitor_data.empty()) {
        std::string vis_hdr = "X-Goog-Visitor-Id: " + impl_->visitor_data;
        headers = curl_slist_append(headers, vis_hdr.c_str());
    }

    // ── Configure curl ───────────────────────────────────────
    curl_easy_reset(impl_->curl);
    curl_easy_setopt(impl_->curl, CURLOPT_URL,            url.c_str());
    curl_easy_setopt(impl_->curl, CURLOPT_USERAGENT,      ua.c_str());
    curl_easy_setopt(impl_->curl, CURLOPT_HTTPHEADER,     headers);
    curl_easy_setopt(impl_->curl, CURLOPT_POST,           1L);
    curl_easy_setopt(impl_->curl, CURLOPT_POSTFIELDS,     payload.c_str());
    curl_easy_setopt(impl_->curl, CURLOPT_POSTFIELDSIZE,  (long)payload.size());
    curl_easy_setopt(impl_->curl, CURLOPT_WRITEFUNCTION,  curlWriteCallback);
    curl_easy_setopt(impl_->curl, CURLOPT_WRITEDATA,      &response_body);
    curl_easy_setopt(impl_->curl, CURLOPT_ERRORBUFFER,    error_buf.data());
    curl_easy_setopt(impl_->curl, CURLOPT_TIMEOUT,        30L);
    curl_easy_setopt(impl_->curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(impl_->curl, CURLOPT_FOLLOWLOCATION, 1L);

    // ── Execute ──────────────────────────────────────────────
    CURLcode res = curl_easy_perform(impl_->curl);
    curl_slist_free_all(headers);

    if (res != CURLE_OK) {
        std::string err = (error_buf[0] != '\0')
                        ? std::string(error_buf.c_str())
                        : std::string(curl_easy_strerror(res));
        return { false, 0, "", err };
    }

    long http_code = 0;
    curl_easy_getinfo(impl_->curl, CURLINFO_RESPONSE_CODE, &http_code);

    if (http_code != 200) {
        return { false, (int)http_code, response_body,
                 "HTTP " + std::to_string(http_code) };
    }

    return { true, 200, response_body, "" };
}

HttpResult InnerTubeClient::post(const std::string& endpoint,
                                 const std::string& body_json) const {
    return postImpl(endpoint, body_json, ClientProfile::WEB);
}

HttpResult InnerTubeClient::postAs(const std::string& endpoint,
                                   const std::string& body_json,
                                   ClientProfile profile) const {
    return postImpl(endpoint, body_json, profile);
}

// ── Convenience wrappers ──────────────────────────────────────

HttpResult InnerTubeClient::search(const std::string& query,
                                    const std::string& continuation) const {
    nlohmann::json body;
    if (!continuation.empty()) {
        // Continuation request — no query, just the token
        body["continuation"] = continuation;
    } else {
        body["query"]  = query;
        body["params"] = "";   // no filters by default
    }
    return post(endpoints::SEARCH, body.dump());
}

HttpResult InnerTubeClient::player(const std::string& video_id) const {
    nlohmann::json body;
    body["videoId"]        = video_id;
    body["contentCheckOk"] = true;
    body["racyCheckOk"]    = true;
    return post(endpoints::PLAYER, body.dump());
}

HttpResult InnerTubeClient::playerPlayback(const std::string& video_id) const {
    nlohmann::json body;
    body["videoId"]        = video_id;
    body["contentCheckOk"] = true;
    body["racyCheckOk"]    = true;
    return postImpl(endpoints::PLAYER, body.dump(), ClientProfile::IOS);
}

HttpResult InnerTubeClient::playerPlaybackAndroid(const std::string& video_id) const {
    nlohmann::json body;
    body["videoId"]        = video_id;
    body["contentCheckOk"] = true;
    body["racyCheckOk"]    = true;
    return postImpl(endpoints::PLAYER, body.dump(), ClientProfile::ANDROID_APP);
}

HttpResult InnerTubeClient::browse(const std::string& browse_id,
                                    const std::string& continuation) const {
    nlohmann::json body;
    if (!continuation.empty()) {
        body["continuation"] = continuation;
    } else {
        body["browseId"] = browse_id;
    }
    return post(endpoints::BROWSE, body.dump());
}

HttpResult InnerTubeClient::browseTab(const std::string& browse_id,
                                       const std::string& params,
                                       const std::string& query,
                                       const std::string& continuation) const {
    nlohmann::json body;
    if (!continuation.empty()) {
        body["continuation"] = continuation;
    } else {
        body["browseId"] = browse_id;
        if (!params.empty()) body["params"] = params;
        if (!query.empty())  body["query"]  = query;
    }
    return post(endpoints::BROWSE, body.dump());
}

HttpResult InnerTubeClient::nextPlaylist(const std::string& video_id,
                                         const std::string& playlist_id,
                                         int index,
                                         const std::string& params) const {
    nlohmann::json body;
    body["videoId"]    = video_id;
    body["playlistId"] = playlist_id;
    if (index >= 0) body["playlistIndex"] = index;
    if (!params.empty()) body["params"] = params;
    return post(endpoints::NEXT, body.dump());
}

HttpResult InnerTubeClient::guide() const {
    return post(endpoints::GUIDE, "{}");
}

HttpResult InnerTubeClient::next(const std::string& video_id,
                                  const std::string& continuation) const {
    nlohmann::json body;
    if (!continuation.empty()) {
        body["continuation"] = continuation;
    } else {
        body["videoId"] = video_id;
    }
    return post(endpoints::NEXT, body.dump());
}

} // namespace lby
