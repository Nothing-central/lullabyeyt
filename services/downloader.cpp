#include "downloader.hpp"
#include "../hooks/event_bus.hpp"
#include "../main/config.hpp"

#include <curl/curl.h>
#include <fstream>
#include <chrono>
#include <sys/stat.h>
#include <algorithm>

namespace lby {

struct ProgressContext {
    Downloader* downloader = nullptr;
    Downloader::ProgressCallback user_cb;
    std::string download_id;
    std::string video_id;
    int itag = 0;
    int64_t initial_offset = 0;
    int64_t current_downloaded = 0;
    int64_t total_size = 0;
    std::chrono::steady_clock::time_point start_time;
    std::chrono::steady_clock::time_point last_report_time;
};

static size_t curlFileWrite(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* fp = static_cast<FILE*>(userdata);
    return fwrite(ptr, size, nmemb, fp);
}

// googlevideo returns 403 when the request's User-Agent does not match the
// client that minted the URL. The client is encoded as &c=IOS / &c=ANDROID /
// &c=WEB_EMBEDDED_PLAYER. Playback URLs come from the IOS client, so without
// this every download fails even though the URL is valid.
static std::string userAgentForUrl(const std::string& url) {
    if (url.find("c=IOS") != std::string::npos) {
        return config::IOS_USER_AGENT;
    }
    if (url.find("c=ANDROID") != std::string::npos) {
        return config::ANDROID_USER_AGENT;
    }
    return config::USER_AGENT;
}

static int curlProgressCallback(void* clientp,
                                 curl_off_t dltotal,
                                 curl_off_t dlnow,
                                 curl_off_t /*ultotal*/,
                                 curl_off_t /*ulnow*/) {
    auto* ctx = static_cast<ProgressContext*>(clientp);
    if (!ctx || !ctx->downloader) return 0;

    if (ctx->downloader->isCancelled()) {
        return 1; // Abort curl
    }

    auto now = std::chrono::steady_clock::now();
    double elapsed_total = std::chrono::duration<double>(now - ctx->start_time).count();

    ctx->current_downloaded = ctx->initial_offset + dlnow;
    if (dltotal > 0) {
        ctx->total_size = ctx->initial_offset + dltotal;
    }

    double speed_bps = (elapsed_total > 0.05) ? (static_cast<double>(dlnow) / elapsed_total) : 0.0;
    double percent = (ctx->total_size > 0) ? (static_cast<double>(ctx->current_downloaded) * 100.0 / ctx->total_size) : 0.0;

    // Report periodically or on completion (throttle event publishing to ~100ms)
    double time_since_last = std::chrono::duration<double>(now - ctx->last_report_time).count();
    if (time_since_last >= 0.1 || dlnow == dltotal) {
        ctx->last_report_time = now;

        DownloadProgressEvent ev;
        ev.download_id = ctx->download_id;
        ev.video_id = ctx->video_id;
        ev.itag = ctx->itag;
        ev.bytes_downloaded = ctx->current_downloaded;
        ev.total_bytes = ctx->total_size;
        ev.speed_bytes_per_sec = speed_bps;
        ev.progress_percentage = percent;
        ev.status = DownloadStatus::DOWNLOADING;
        EventBus::instance().publishProgress(ev);

        if (ctx->user_cb) {
            bool cont = ctx->user_cb(ctx->current_downloaded, ctx->total_size, speed_bps);
            if (!cont) {
                ctx->downloader->cancel();
                return 1;
            }
        }
    }

    return 0;
}

Downloader::Downloader() = default;
Downloader::~Downloader() = default;

void Downloader::cancel() {
    cancelled_ = true;
}

DownloadResult Downloader::downloadToFile(const std::string& url,
                                         const std::string& dest_path,
                                         bool append_to_existing,
                                         ProgressCallback progress_cb,
                                         const std::string& download_id,
                                         const std::string& video_id,
                                         int itag,
                                         long long expected_size) {
    DownloadResult result;
    cancelled_ = false;

    if (url.empty()) {
        result.error = "Empty download URL";
        return result;
    }

    int64_t start_offset = 0;
    if (append_to_existing) {
        struct stat st;
        if (stat(dest_path.c_str(), &st) == 0) {
            start_offset = st.st_size;
        }
    }

    // Already complete?
    if (expected_size > 0 && start_offset >= expected_size) {
        result.ok = true;
        result.total_downloaded = start_offset;
        result.http_status = 206;
        return result;
    }

    FILE* fp = fopen(dest_path.c_str(), (start_offset > 0 ? "ab" : "wb"));
    if (!fp) {
        result.error = "Cannot open destination file: " + dest_path;
        return result;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        fclose(fp);
        result.error = "Failed to initialize curl";
        return result;
    }

    ProgressContext ctx;
    ctx.downloader = this;
    ctx.user_cb = std::move(progress_cb);
    ctx.download_id = download_id;
    ctx.video_id = video_id;
    ctx.itag = itag;
    ctx.start_time = std::chrono::steady_clock::now();
    ctx.last_report_time = ctx.start_time;

    std::string ua = userAgentForUrl(url);
    // googlevideo 403s an unbounded GET for adaptive formats. Always close
    // the range. When the size is unknown, walk in 8 MiB chunks.
    const int64_t CHUNK = 8 * 1024 * 1024;

    int64_t offset = start_offset;
    long http_code = 0;
    bool finished = false;
    std::string error;

    for (int attempt = 0; attempt < 1000 && !finished; ++attempt) {
        int64_t end = -1;
        if (expected_size > 0) end = expected_size - 1;
        else                   end = offset + CHUNK - 1;

        std::string range = std::to_string(offset) + "-" + std::to_string(end);

        ctx.initial_offset = offset;
        ctx.current_downloaded = offset;
        ctx.total_size = expected_size > 0 ? expected_size : 0;

        curl_easy_reset(curl);
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_USERAGENT, ua.c_str());
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlFileWrite);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, fp);
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, curlProgressCallback);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &ctx);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(curl, CURLOPT_RANGE, range.c_str());

        CURLcode res = curl_easy_perform(curl);
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);

        if (cancelled_) {
            error = "Download cancelled";
            break;
        }
        if (res != CURLE_OK) {
            error = curl_easy_strerror(res);
            break;
        }

        if (http_code == 416) {
            // Requested range not satisfiable — already at EOF.
            finished = true;
            break;
        }
        if (http_code == 200) {
            // Server ignored our range and sent the whole file.
            finished = true;
            break;
        }
        if (http_code != 206) {
            error = "HTTP error " + std::to_string(http_code);
            break;
        }

        if (ctx.current_downloaded <= offset) {
            error = "Empty range response";
            break;
        }
        offset = ctx.current_downloaded;

        if (expected_size > 0 && offset >= expected_size) {
            finished = true;
            break;
        }
        if (expected_size <= 0 && ctx.current_downloaded - ctx.initial_offset < CHUNK) {
            finished = true; // short read on the last chunk
        }
    }

    curl_easy_cleanup(curl);
    fclose(fp);

    result.http_status = static_cast<int>(http_code);
    result.total_downloaded = offset;

    DownloadProgressEvent ev;
    ev.download_id = download_id;
    ev.video_id = video_id;
    ev.itag = itag;
    ev.bytes_downloaded = offset;
    ev.total_bytes = expected_size > 0 ? expected_size : 0;

    if (cancelled_) {
        result.ok = false;
        result.error = error.empty() ? "Download cancelled" : error;
        ev.status = DownloadStatus::CANCELLED;
        ev.error_message = result.error;
        EventBus::instance().publishProgress(ev);
        return result;
    }

    if (!error.empty()) {
        result.ok = false;
        result.error = error;
        ev.status = DownloadStatus::FAILED;
        ev.error_message = result.error;
        EventBus::instance().publishProgress(ev);
        return result;
    }

    result.ok = true;
    ev.status = DownloadStatus::COMPLETED;
    ev.progress_percentage = 100.0;
    EventBus::instance().publishProgress(ev);

    return result;
}

} // namespace lby
