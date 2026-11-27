#pragma once
#include <string>
#include <memory>
#include <thread>
#include <atomic>

namespace lby {

class Lullabye;

class HttpServer {
public:
    explicit HttpServer(Lullabye& lullabye);
    ~HttpServer();

    // Start server in background thread on specified host and port
    bool start(const std::string& host = "127.0.0.1", int port = 7731);

    // Run synchronously on calling thread (blocks until stop() called)
    bool run(const std::string& host = "127.0.0.1", int port = 7731);

    // Stop the server
    void stop();

    bool isRunning() const { return is_running_; }
    int getPort() const { return port_; }
    std::string getHost() const { return host_; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;

    Lullabye& lullabye_;
    std::string host_;
    int port_ = 7731;
    std::atomic<bool> is_running_{false};
    std::thread server_thread_;
};

} // namespace lby
