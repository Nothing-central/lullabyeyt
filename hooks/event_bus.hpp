#pragma once
#include <string>
#include <functional>
#include <vector>
#include <mutex>
#include <map>
#include <cstdint>

namespace lby {

enum class LogLevel {
    DEBUG,
    INFO,
    WARN,
    ERROR
};

enum class DownloadStatus {
    IDLE,
    DOWNLOADING,
    PAUSED,
    COMPLETED,
    FAILED,
    CANCELLED
};

struct DownloadProgressEvent {
    std::string download_id;
    std::string video_id;
    int itag = 0;
    int64_t bytes_downloaded = 0;
    int64_t total_bytes = 0;
    double speed_bytes_per_sec = 0.0;
    double progress_percentage = 0.0;
    DownloadStatus status = DownloadStatus::IDLE;
    std::string error_message;
};

class EventBus {
public:
    using ProgressCallback = std::function<void(const DownloadProgressEvent&)>;
    using LogCallback = std::function<void(LogLevel, const std::string&)>;

    static EventBus& instance() {
        static EventBus bus;
        return bus;
    }

    uint64_t subscribeProgress(ProgressCallback cb) {
        std::lock_guard<std::mutex> lock(mtx_);
        uint64_t id = next_id_++;
        progress_cbs_[id] = std::move(cb);
        return id;
    }

    void unsubscribeProgress(uint64_t id) {
        std::lock_guard<std::mutex> lock(mtx_);
        progress_cbs_.erase(id);
    }

    void publishProgress(const DownloadProgressEvent& ev) {
        std::lock_guard<std::mutex> lock(mtx_);
        for (const auto& kv : progress_cbs_) {
            if (kv.second) kv.second(ev);
        }
    }

    uint64_t subscribeLog(LogCallback cb) {
        std::lock_guard<std::mutex> lock(mtx_);
        uint64_t id = next_id_++;
        log_cbs_[id] = std::move(cb);
        return id;
    }

    void unsubscribeLog(uint64_t id) {
        std::lock_guard<std::mutex> lock(mtx_);
        log_cbs_.erase(id);
    }

    void publishLog(LogLevel level, const std::string& msg) {
        std::lock_guard<std::mutex> lock(mtx_);
        for (const auto& kv : log_cbs_) {
            if (kv.second) kv.second(level, msg);
        }
    }

private:
    EventBus() = default;
    ~EventBus() = default;
    EventBus(const EventBus&) = delete;
    EventBus& operator=(const EventBus&) = delete;

    std::mutex mtx_;
    uint64_t next_id_ = 1;
    std::map<uint64_t, ProgressCallback> progress_cbs_;
    std::map<uint64_t, LogCallback> log_cbs_;
};

} // namespace lby
