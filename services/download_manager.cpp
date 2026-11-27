#include "download_manager.hpp"
#include <chrono>

namespace lby {

DownloadManager& DownloadManager::instance() {
    static DownloadManager mgr;
    return mgr;
}

DownloadManager::DownloadManager() {
    worker_thread_ = std::thread(&DownloadManager::workerLoop, this);
}

DownloadManager::~DownloadManager() {
    shutdown();
}

void DownloadManager::shutdown() {
    {
        std::lock_guard<std::mutex> lock(mtx_);
        if (!running_) return;
        running_ = false;

        for (auto& pair : active_downloaders_) {
            if (pair.second) {
                pair.second->cancel();
            }
        }
    }
    cv_.notify_all();
    if (worker_thread_.joinable()) {
        worker_thread_.join();
    }
}

std::string DownloadManager::enqueue(const std::string& url,
                                     const std::string& dest_path,
                                     const std::string& video_id,
                                     int itag,
                                     int64_t expected_size) {
    std::string task_id;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        task_id = "dl_" + std::to_string(next_id_++);

        DownloadTaskInfo info;
        info.task_id = task_id;
        info.video_id = video_id;
        info.url = url;
        info.dest_path = dest_path;
        info.itag = itag;
        info.expected_size = expected_size;
        info.total_bytes = expected_size;
        info.status = DownloadStatus::IDLE;

        tasks_[task_id] = info;
        queue_.push(task_id);
    }
    cv_.notify_one();
    return task_id;
}

bool DownloadManager::cancel(const std::string& task_id) {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = tasks_.find(task_id);
    if (it == tasks_.end()) return false;

    if (it->second.status == DownloadStatus::DOWNLOADING) {
        auto d_it = active_downloaders_.find(task_id);
        if (d_it != active_downloaders_.end() && d_it->second) {
            d_it->second->cancel();
        }
    } else if (it->second.status == DownloadStatus::IDLE) {
        it->second.status = DownloadStatus::CANCELLED;
    }
    return true;
}

bool DownloadManager::getTaskInfo(const std::string& task_id, DownloadTaskInfo& out_info) {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = tasks_.find(task_id);
    if (it == tasks_.end()) return false;
    out_info = it->second;
    return true;
}

std::vector<DownloadTaskInfo> DownloadManager::getAllTasks() {
    std::lock_guard<std::mutex> lock(mtx_);
    std::vector<DownloadTaskInfo> res;
    res.reserve(tasks_.size());
    for (const auto& kv : tasks_) {
        res.push_back(kv.second);
    }
    return res;
}

bool DownloadManager::waitForAll(int timeout_ms) {
    std::unique_lock<std::mutex> lock(mtx_);
    auto idle = [this]() {
        if (!queue_.empty() || !active_downloaders_.empty()) return false;
        for (const auto& kv : tasks_) {
            if (kv.second.status == DownloadStatus::IDLE ||
                kv.second.status == DownloadStatus::DOWNLOADING) {
                return false;
            }
        }
        return true;
    };
    if (timeout_ms <= 0) {
        cv_.wait(lock, idle);
        return true;
    }
    return cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms), idle);
}

void DownloadManager::workerLoop() {
    while (running_) {
        std::string current_task_id;
        DownloadTaskInfo current_task;
        std::shared_ptr<Downloader> downloader;

        {
            std::unique_lock<std::mutex> lock(mtx_);
            cv_.wait(lock, [this]() {
                return !running_ || !queue_.empty();
            });

            if (!running_) break;

            current_task_id = queue_.front();
            queue_.pop();

            auto it = tasks_.find(current_task_id);
            if (it == tasks_.end() || it->second.status == DownloadStatus::CANCELLED) {
                continue;
            }

            it->second.status = DownloadStatus::DOWNLOADING;
            current_task = it->second;

            downloader = std::make_shared<Downloader>();
            active_downloaders_[current_task_id] = downloader;
        }

        // Execute download outside lock
        auto prog_cb = [this, current_task_id](int64_t downloaded, int64_t total, double speed) -> bool {
            std::lock_guard<std::mutex> lock(mtx_);
            auto it = tasks_.find(current_task_id);
            if (it != tasks_.end()) {
                it->second.bytes_downloaded = downloaded;
                it->second.total_bytes = total;
                it->second.speed_bps = speed;
                if (total > 0) {
                    it->second.progress_percentage = static_cast<double>(downloaded) * 100.0 / total;
                }
                return (it->second.status != DownloadStatus::CANCELLED);
            }
            return false;
        };

        DownloadResult res = downloader->downloadToFile(
            current_task.url,
            current_task.dest_path,
            true, // support resume
            prog_cb,
            current_task_id,
            current_task.video_id,
            current_task.itag,
            current_task.expected_size
        );

        {
            std::lock_guard<std::mutex> lock(mtx_);
            active_downloaders_.erase(current_task_id);
            auto it = tasks_.find(current_task_id);
            if (it != tasks_.end()) {
                if (res.ok) {
                    it->second.status = DownloadStatus::COMPLETED;
                    it->second.progress_percentage = 100.0;
                } else if (res.error == "Download cancelled" || it->second.status == DownloadStatus::CANCELLED) {
                    it->second.status = DownloadStatus::CANCELLED;
                } else {
                    it->second.status = DownloadStatus::FAILED;
                    it->second.error = res.error;
                }
            }
        }
        cv_.notify_all();
    }
}

} // namespace lby
