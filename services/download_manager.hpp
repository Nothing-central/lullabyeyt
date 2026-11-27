#pragma once
#include <string>
#include <vector>
#include <memory>
#include <mutex>
#include <thread>
#include <queue>
#include <condition_variable>
#include <atomic>
#include <map>
#include "downloader.hpp"
#include "../hooks/event_bus.hpp"

namespace lby {

struct DownloadTaskInfo {
    std::string task_id;
    std::string video_id;
    std::string url;
    std::string dest_path;
    int itag = 0;
    int64_t expected_size = 0;
    int64_t bytes_downloaded = 0;
    int64_t total_bytes = 0;
    double speed_bps = 0.0;
    double progress_percentage = 0.0;
    DownloadStatus status = DownloadStatus::IDLE;
    std::string error;
};

class DownloadManager {
public:
    static DownloadManager& instance();

    DownloadManager();
    ~DownloadManager();

    // Enqueue a download task and return its task_id
    std::string enqueue(const std::string& url,
                        const std::string& dest_path,
                        const std::string& video_id = "",
                        int itag = 0,
                        int64_t expected_size = 0);

    // Cancel a task by task_id
    bool cancel(const std::string& task_id);

    // Retrieve info for a single task
    bool getTaskInfo(const std::string& task_id, DownloadTaskInfo& out_info);

    // Retrieve all active and completed tasks
    std::vector<DownloadTaskInfo> getAllTasks();

    // Block until the queue is empty and no task is still running.
    // timeout_ms <= 0 waits indefinitely; returns true when idle.
    bool waitForAll(int timeout_ms = 0);

    // Shutdown worker threads and cancel all pending downloads
    void shutdown();

private:
    void workerLoop();

    std::mutex mtx_;
    std::condition_variable cv_;
    std::queue<std::string> queue_;
    std::map<std::string, DownloadTaskInfo> tasks_;
    std::map<std::string, std::shared_ptr<Downloader>> active_downloaders_;

    std::thread worker_thread_;
    std::atomic<bool> running_{true};
    uint64_t next_id_ = 1;
};

} // namespace lby
