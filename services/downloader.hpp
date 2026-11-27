#pragma once
#include <string>
#include <functional>
#include <atomic>
#include <cstdint>

namespace lby {

struct DownloadResult {
    bool ok = false;
    int http_status = 0;
    int64_t total_downloaded = 0;
    std::string error;
};

class Downloader {
public:
    using ProgressCallback = std::function<bool(int64_t downloaded_bytes, int64_t total_bytes, double speed_bps)>;

    Downloader();
    ~Downloader();

    // Cancel an ongoing download
    void cancel();
    bool isCancelled() const { return cancelled_; }

    // Download URL directly to a local destination file path.
    // If append_to_existing is true, uses Range header to resume from existing file size.
    // expected_size is the format's contentLength when known. googlevideo
    // refuses an unbounded GET for adaptive formats (HTTP 403) and only
    // answers a bounded Range, so this is used to close the range.
    DownloadResult downloadToFile(const std::string& url,
                                 const std::string& dest_path,
                                 bool append_to_existing = false,
                                 ProgressCallback progress_cb = nullptr,
                                 const std::string& download_id = "",
                                 const std::string& video_id = "",
                                 int itag = 0,
                                 long long expected_size = 0);

private:
    std::atomic<bool> cancelled_{false};
};

} // namespace lby
