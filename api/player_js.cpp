#include "player_js.hpp"
#include "../main/config.hpp"

#include <curl/curl.h>
#include <sys/stat.h>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <regex>
#include <sstream>

namespace lby {

namespace {

std::mutex g_mutex;
std::string g_cache_dir;
std::string g_last_version;

size_t writeToString(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* out = static_cast<std::string*>(userdata);
    out->append(ptr, size * nmemb);
    return size * nmemb;
}

struct HttpResponse {
    long status = 0;
    std::string body;
    std::string effective_url;
};

HttpResponse httpGet(const std::string& url, const std::string& ua) {
    HttpResponse r;
    CURL* curl = curl_easy_init();
    if (!curl) return r;
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, ua.c_str());
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeToString);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &r.body);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 45L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    CURLcode res = curl_easy_perform(curl);
    if (res == CURLE_OK) {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &r.status);
        char* eff = nullptr;
        curl_easy_getinfo(curl, CURLINFO_EFFECTIVE_URL, &eff);
        if (eff) r.effective_url = eff;
    }
    curl_easy_cleanup(curl);
    return r;
}

// /s/player/b485e332/player_es6.vflset/en_US/base.js -> b485e332
std::string versionFromUrl(const std::string& url) {
    static const std::regex re(R"(/s/player/([0-9a-zA-Z_-]+)/)");
    std::smatch m;
    if (std::regex_search(url, m, re)) return m[1].str();
    return "unknown";
}

std::string resolveCacheDir() {
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!g_cache_dir.empty()) return g_cache_dir;
    }
    std::string base;
    const char* xdg = std::getenv("XDG_CACHE_HOME");
    if (xdg && *xdg) {
        base = xdg;
    } else {
        const char* home = std::getenv("HOME");
        const char* tmp = std::getenv("TMPDIR"); // Android sets this per app
        if (home) {
            base = std::string(home) + "/.cache";
        } else if (tmp && *tmp) {
            base = tmp;
        } else {
            base = ".cache";
        }
    }
    return base + "/lullabyeyt/player";
}

} // namespace

void PlayerJs::setCacheDir(const std::string& dir) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_cache_dir = dir;
}

std::string PlayerJs::cacheDir() {
    return resolveCacheDir();
}

std::string PlayerJs::lastPlayerVersion() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_last_version;
}

std::string PlayerJs::extractJsUrl(const std::string& html) {
    // "jsUrl":"/s/player/..../base.js" — the same field yt-dlp reads.
    static const std::regex js_url_re(R"RE("jsUrl"\s*:\s*"([^"]+)")RE");
    std::smatch m;
    if (std::regex_search(html, m, js_url_re)) return m[1].str();

    static const std::regex player_js_re(R"RE("PLAYER_JS_URL"\s*:\s*"([^"]+)")RE");
    if (std::regex_search(html, m, player_js_re)) return m[1].str();

    static const std::regex base_re(R"RE(/s/player/[0-9a-zA-Z_-]+/[^"'\s]+?base\.js)RE");
    if (std::regex_search(html, m, base_re)) return m[0].str();

    return "";
}

std::string PlayerJs::fetchUrl(const std::string& url, std::string* error) {
    std::string abs = url;
    if (!abs.empty() && abs[0] == '/') abs = "https://www.youtube.com" + abs;
    if (abs.find("://") == std::string::npos) abs = "https://www.youtube.com/" + abs;

    const std::string version = versionFromUrl(abs);
    const std::string dir = resolveCacheDir();
    const std::string cache_path = dir + "/" + version + ".js";

    std::error_code ec;
    std::filesystem::create_directories(dir, ec);

    struct stat st;
    if (stat(cache_path.c_str(), &st) == 0 && st.st_size > 1024) {
        std::ifstream in(cache_path, std::ios::binary);
        if (in) {
            std::ostringstream ss;
            ss << in.rdbuf();
            std::lock_guard<std::mutex> lock(g_mutex);
            g_last_version = version;
            return ss.str();
        }
    }

    HttpResponse r = httpGet(abs, config::USER_AGENT);
    if (r.status != 200 || r.body.size() < 1024) {
        if (error) {
            *error = "player js fetch failed (HTTP " + std::to_string(r.status) + ")";
        }
        return "";
    }

    {
        std::ofstream out(cache_path, std::ios::binary | std::ios::trunc);
        if (out) out.write(r.body.data(), static_cast<std::streamsize>(r.body.size()));
    }
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_last_version = version;
    }
    return r.body;
}

std::string PlayerJs::fetch(const std::string& video_id, std::string* error) {
    // A cached build is preferred: the watch page costs ~1.4 MB and the
    // script itself ~2.7 MB per call.
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!g_last_version.empty()) {
            std::ifstream in(resolveCacheDir() + "/" + g_last_version + ".js", std::ios::binary);
            if (in) {
                std::ostringstream ss;
                ss << in.rdbuf();
                if (ss.str().size() > 1024) return ss.str();
            }
        }
    }

    const std::string watch = "https://www.youtube.com/watch?v=" + video_id + "&hl=en";
    HttpResponse page = httpGet(watch, config::USER_AGENT);
    if (page.status != 200 || page.body.empty()) {
        if (error) *error = "watch page fetch failed (HTTP " + std::to_string(page.status) + ")";
        return "";
    }

    std::string js_url = extractJsUrl(page.body);
    if (js_url.empty()) {
        if (error) *error = "no jsUrl in watch page";
        return "";
    }
    return fetchUrl(js_url, error);
}

} // namespace lby
