#include "../main/lullabye.hpp"
#include "../services/http_server.hpp"
#include "../main/config.hpp"

#include <iostream>
#include <string>
#include <csignal>
#include <fstream>
#include <sstream>

static lby::HttpServer* g_server = nullptr;

static void signalHandler(int signum) {
    std::cout << "\n[LullabyeYT] Received signal " << signum << ", shutting down...\n";
    if (g_server) {
        g_server->stop();
    }
}

int main(int argc, char* argv[]) {
    std::string host = "127.0.0.1";
    int port = lby::config::SERVICE_PORT;
    std::string config_path;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--port" && i + 1 < argc) {
            port = std::stoi(argv[++i]);
        } else if (arg == "--host" && i + 1 < argc) {
            host = argv[++i];
        } else if (arg == "--config" && i + 1 < argc) {
            config_path = argv[++i];
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "Usage: lullabyeyt-daemon [options]\n"
                      << "  --host <ip>       Listen host (default: 127.0.0.1)\n"
                      << "  --port <port>     Listen port (default: " << lby::config::SERVICE_PORT << ")\n"
                      << "  --config <path>   Path to config.json\n"
                      << "  --help, -h        Show this help message\n";
            return 0;
        }
    }

    lby::Lullabye lullabye;

    if (!config_path.empty()) {
        std::ifstream f(config_path);
        if (f.is_open()) {
            std::stringstream buffer;
            buffer << f.rdbuf();
            lullabye.init(buffer.str());
            std::cout << "[LullabyeYT] Loaded configuration from " << config_path << "\n";
        } else {
            std::cerr << "[LullabyeYT] Warning: failed to read config from " << config_path << "\n";
        }
    }

    lby::HttpServer server(lullabye);
    g_server = &server;

    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);

    std::cout << "[LullabyeYT] Starting web service daemon on " << host << ":" << port << " ...\n";
    std::cout << "[LullabyeYT] Endpoints available:\n"
              << "  GET /status\n"
              << "  GET /api/search?q={query}[&channel={channelId}]\n"
              << "  GET /api/video/{id}\n"
              << "  GET /api/download/{id}\n"
              << "  GET /api/stream/{id}?itag={itag}\n"
              << "  GET /api/home\n"
              << "  GET /api/trending\n"
              << "  GET /api/playlist/{id}\n"
              << "  GET /api/playlist?url={watchUrl}\n"
              << "  GET /api/playlist/download?url={watchUrl}[&limit=N]\n"
              << "  GET /api/channel/{id}\n"
              << "  GET /api/shorts?channel={id}\n"
              << "  GET /api/shorts/{id}/download\n"
              << "  GET /api/captions/{id}\n";

    if (!server.run(host, port)) {
        std::cerr << "[LullabyeYT] Failed to start server on " << host << ":" << port << "\n";
        return 1;
    }

    std::cout << "[LullabyeYT] Daemon terminated cleanly.\n";
    return 0;
}
