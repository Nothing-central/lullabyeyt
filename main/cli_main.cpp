#include "lullabye.hpp"
#include "../api/player_js.hpp"
#include "../android/jni_bridge.h"
#include "../services/download_manager.hpp"

#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    std::cout << "=== LullabyeYT CLI Test Tool ===\n";

    lby::Lullabye lby;
    lby.init();

    if (argc < 2) {
        std::cout << "Usage:\n"
                  << "  lullabye-cli search <query>\n"
                  << "  lullabye-cli video <video_id>\n"
                  << "  lullabye-cli streams <video_id> [po_token]\n"
                  << "  lullabye-cli solve-js <video_id> [sig_challenge]\n"
                  << "  lullabye-cli download-url <video_id> [quality|itag]\n"
                  << "  lullabye-cli home\n"
                  << "  lullabye-cli trending\n"
                  << "  lullabye-cli channel-search <channel_id> <query>\n"
                  << "  lullabye-cli shorts <channel_id>\n"
                  << "  lullabye-cli playlist <playlistId|url> [page_token]\n"
                  << "  lullabye-cli download-playlist <url> [quality] [dir] [limit]\n"
                  << "  lullabye-cli captions <video_id> [lang]\n";
        return 0;
    }

    std::string cmd = argv[1];

    if (cmd == "search") {
        if (argc < 3) {
            std::cerr << "Error: query required\n";
            return 1;
        }
        std::string query = argv[2];
        std::cout << "Searching for: " << query << "\n";
        auto res = lby.search(query);
        std::cout << res.toJsonString() << "\n";
    } else if (cmd == "streams") {
        if (argc < 3) {
            std::cerr << "Error: video_id required\n";
            return 1;
        }
        std::string pot = (argc >= 4) ? argv[3] : "";
        std::cout << lby.getStreams(argv[2], pot) << "\n";
    } else if (cmd == "solve-js") {
        // Verifies the embedded QuickJS + yt-dlp solver against a live player.
        if (argc < 3) {
            std::cerr << "Error: video_id required\n";
            return 1;
        }
        std::string err;
        std::string player_js = lby::PlayerJs::fetch(argv[2], &err);
        if (player_js.empty()) {
            std::cerr << "player js unavailable: " << err << "\n";
            return 1;
        }
        std::cout << "player version: " << lby::PlayerJs::lastPlayerVersion()
                  << " (" << player_js.size() << " bytes)\n";
        std::string sig = (argc >= 4) ? argv[3] : std::string("0123456789abcdef");
        std::string sig_json = "[\"" + sig + "\"]";
        std::string n_json = "[\"abcdefghijklmnop\"]";
        const char* res = lby_solve_challenges(player_js.c_str(), sig_json.c_str(), n_json.c_str());
        std::cout << (res ? res : "null") << "\n";
        lby_free(res);
    } else if (cmd == "video") {
        if (argc < 3) {
            std::cerr << "Error: video_id required\n";
            return 1;
        }
        std::string vid = argv[2];
        std::cout << "Fetching video: " << vid << "\n";
        auto res = lby.getVideo(vid);
        std::cout << res.toJsonString() << "\n";
    } else if (cmd == "download-url") {
        if (argc < 3) {
            std::cerr << "Error: video_id required\n";
            return 1;
        }
        std::string vid = argv[2];
        std::string quality = (argc >= 4) ? argv[3] : "1080p";
        int itag = 0;
        try {
            itag = std::stoi(quality);
        } catch (...) {
            itag = 0;
        }

        std::cout << "Resolving download URLs for: " << vid << "\n";
        auto res = lby.getDownloadUrls(vid, itag, quality);
        std::cout << res.toJsonString() << "\n";
    } else if (cmd == "home") {
        std::cout << "Fetching home feed...\n";
        auto res = lby.getHome();
        std::cout << res.toJsonString() << "\n";
    } else if (cmd == "trending") {
        std::cout << "Fetching trending feed...\n";
        auto res = lby.getTrending();
        std::cout << res.toJsonString() << "\n";
    } else if (cmd == "channel-search") {
        if (argc < 4) {
            std::cerr << "Error: channel_id and query required\n";
            return 1;
        }
        auto res = lby.searchChannel(argv[2], argv[3]);
        std::cout << res.toJsonString() << "\n";
    } else if (cmd == "shorts") {
        if (argc < 3) {
            std::cerr << "Error: channel_id required\n";
            return 1;
        }
        auto res = lby.getShorts(argv[2]);
        std::cout << res.toJsonString() << "\n";
    } else if (cmd == "playlist") {
        if (argc < 3) {
            std::cerr << "Error: playlist id or URL required\n";
            return 1;
        }
        std::string page = (argc >= 4) ? argv[3] : "";
        auto res = lby.getPlaylistUrl(argv[2], page);
        std::cout << res.toJsonString() << "\n";
    } else if (cmd == "download-playlist") {
        if (argc < 3) {
            std::cerr << "Error: playlist URL required\n";
            return 1;
        }
        std::string url = argv[2];
        std::string quality = (argc >= 4) ? argv[3] : "720p";
        std::string dir = (argc >= 5) ? argv[4] : "./downloads";
        int limit = (argc >= 6) ? std::stoi(argv[5]) : 0;
        std::cout << "Resolving playlist: " << url << "\n";
        std::cout << lby.downloadPlaylist(url, quality, dir, limit, true) << "\n";

        // The downloader runs on its own worker thread; wait for it before
        // the process exits, otherwise files are left half-written.
        std::cout << "Downloading...\n";
        lby::DownloadManager::instance().waitForAll();
        for (const auto& task : lby::DownloadManager::instance().getAllTasks()) {
            std::cout << "  " << task.task_id << " " << task.video_id
                      << " itag " << task.itag << " " << task.dest_path
                      << " status=" << static_cast<int>(task.status)
                      << " bytes=" << task.bytes_downloaded
                      << (task.error.empty() ? "" : (" error=" + task.error))
                      << "\n";
        }
    } else if (cmd == "captions") {
        if (argc < 3) {
            std::cerr << "Error: video_id required\n";
            return 1;
        }
        std::string vid = argv[2];
        std::string lang = (argc >= 4) ? argv[3] : "en";
        std::cout << "Fetching captions for: " << vid << " (lang: " << lang << ")\n";
        std::string srt = lby.getCaptions(vid, lang, "srt");
        std::cout << srt << "\n";
    } else {
        std::cerr << "Unknown command: " << cmd << "\n";
        return 1;
    }

    return 0;
}
