#include "http_server.hpp"
#include "../main/lullabye.hpp"
#include "../thirdparty/httplib.h"
#include <nlohmann/json.hpp>
#include <sstream>
#include <filesystem>

namespace lby {

using json = nlohmann::json;

struct HttpServer::Impl {
    httplib::Server svr;
};

static std::string errorResponse(const std::string& msg) {
    json j;
    j["ok"] = false;
    j["data"] = nullptr;
    j["error"] = msg;
    return j.dump();
}

static std::string successResponse(const json& data) {
    json j;
    j["ok"] = true;
    j["data"] = data;
    j["error"] = nullptr;
    return j.dump();
}

static json browseItemsJson(const BrowseResult& br) {
    json items = json::array();
    for (const auto& it : br.items) {
        json item;
        item["id"] = it.id;
        item["title"] = it.title;
        item["type"] = it.type;
        item["channel"] = it.channel_name;
        item["channelId"] = it.channel_id;
        item["duration"] = it.duration_text;
        item["viewCount"] = it.view_count_text;
        item["thumbnail"] = it.best_thumbnail_url;
        item["isShort"] = it.is_short;
        items.push_back(item);
    }
    return items;
}

static json resolvedDownloadJson(const ResolvedDownloadUrls& dl) {
    json data;
    data["videoId"] = dl.video_id;
    data["title"] = dl.title;
    data["downloadId"] = "dl_" + dl.video_id;
    data["videoUrl"] = dl.video_url;
    data["audioUrl"] = dl.audio_url;
    data["videoItag"] = dl.video_itag;
    data["audioItag"] = dl.audio_itag;
    data["expiresIn"] = dl.expires_in_seconds;

    json cl;
    if (dl.video_content_length > 0) cl["video"] = dl.video_content_length;
    if (dl.audio_content_length > 0) cl["audio"] = dl.audio_content_length;
    data["contentLength"] = cl;
    return data;
}

// Enqueues the resolved tracks in the local download manager and adds the
// task ids to `data`.
static void enqueueResolved(const ResolvedDownloadUrls& dl,
                            const std::string& out_dir,
                            json& data) {
    std::error_code ec;
    std::filesystem::create_directories(out_dir, ec);

    json tasks = json::object();
    if (!dl.audio_url.empty()) {
        std::string path = downloadFilePath(out_dir, dl.title, dl.video_id,
                                            "audio", dl.audio_itag, "m4a");
        tasks["audioTaskId"] = DownloadManager::instance().enqueue(
            dl.audio_url, path, dl.video_id, dl.audio_itag, dl.audio_content_length);
        tasks["audioFile"] = path;
    }
    if (!dl.video_url.empty()) {
        std::string path = downloadFilePath(out_dir, dl.title, dl.video_id,
                                            "video", dl.video_itag, "mp4");
        tasks["videoTaskId"] = DownloadManager::instance().enqueue(
            dl.video_url, path, dl.video_id, dl.video_itag, dl.video_content_length);
        tasks["videoFile"] = path;
    }
    data["tasks"] = tasks;
}

HttpServer::HttpServer(Lullabye& lullabye)
    : lullabye_(lullabye), impl_(std::make_unique<Impl>()) {}

HttpServer::~HttpServer() {
    stop();
}

bool HttpServer::run(const std::string& host, int port) {
    host_ = host;
    port_ = port;

    auto& svr = impl_->svr;

    // CORS pre-flight and default headers
    svr.set_default_headers({
        {"Access-Control-Allow-Origin", "*"},
        {"Access-Control-Allow-Methods", "GET, POST, OPTIONS"},
        {"Access-Control-Allow-Headers", "*"}
    });

    svr.Options(R"(.*)", [](const httplib::Request&, httplib::Response& res) {
        res.status = 200;
    });

    // 1. Health check: /status
    svr.Get("/status", [](const httplib::Request&, httplib::Response& res) {
        json d;
        d["service"] = "LullabyeYT";
        d["status"] = "online";
        d["version"] = config::CLIENT_VERSION;
        d["downloads"] = DownloadManager::instance().getAllTasks().size();
        res.set_content(successResponse(d), "application/json");
    });

    // 2. Search: /api/search?q={query}&page={continuation_token}
    svr.Get("/api/search", [this](const httplib::Request& req, httplib::Response& res) {
        std::string q = req.get_param_value("q");
        std::string page = req.get_param_value("page");
        std::string channel = req.get_param_value("channel");
        if (channel.empty()) channel = req.get_param_value("channelId");

        if (q.empty() && page.empty()) {
            res.status = 400;
            res.set_content(errorResponse("Query parameter 'q' is required"), "application/json");
            return;
        }

        // channel=<UC...> restricts the search to that channel.
        SearchResult sr = channel.empty() ? lullabye_.search(q, page)
                                          : lullabye_.searchChannel(channel, q, page);
        if (!sr.ok) {
            res.status = 500;
            res.set_content(errorResponse(sr.error), "application/json");
            return;
        }

        json data;
        data["estimatedResults"] = sr.estimated_results;
        data["nextPageToken"] = sr.continuation_token;

        json results = json::array();
        for (const auto& it : sr.items) {
            json item;
            item["type"] = it.type;
            item["id"] = it.id;
            item["title"] = it.title;
            item["thumbnail"] = it.best_thumbnail_url;
            item["duration"] = it.duration_text;
            item["channel"] = it.channel_name;
            item["channelId"] = it.channel_id;
            item["viewCount"] = it.view_count_text;
            results.push_back(item);
        }
        data["results"] = results;

        res.set_content(successResponse(data), "application/json");
    });

    // 3. Video details: /api/video/{videoId}
    svr.Get(R"(/api/video/([a-zA-Z0-9_-]+))", [this](const httplib::Request& req, httplib::Response& res) {
        std::string video_id = req.matches[1];
        PlayerResult pr = lullabye_.getVideo(video_id);
        if (!pr.ok) {
            res.status = 404;
            res.set_content(errorResponse(pr.error.empty() ? "Video not found" : pr.error), "application/json");
            return;
        }

        json data;
        data["id"] = pr.details.video_id;
        data["title"] = pr.details.title;
        data["author"] = pr.details.author;
        data["channelId"] = pr.details.channel_id;
        data["duration"] = pr.details.length_seconds;
        data["viewCount"] = pr.details.view_count;
        data["category"] = pr.details.category;
        data["publishDate"] = pr.details.publish_date;
        data["description"] = pr.details.description;
        data["isLive"] = pr.details.is_live;
        data["isPrivate"] = pr.details.is_private;

        json thumbs = json::array();
        for (const auto& t : pr.details.thumbnails) {
            json tj;
            tj["url"] = t.url;
            tj["width"] = t.width;
            tj["height"] = t.height;
            thumbs.push_back(tj);
        }
        data["thumbnails"] = thumbs;

        json streams = json::array();
        for (const auto& s : pr.adaptive_formats) {
            json sj;
            sj["itag"] = s.itag;
            sj["mimeType"] = s.mime_type;
            sj["bitrate"] = s.bitrate;
            if (s.width > 0) sj["width"] = s.width;
            if (s.height > 0) sj["height"] = s.height;
            if (!s.quality_label.empty()) sj["quality"] = s.quality_label;
            else if (!s.quality.empty()) sj["quality"] = s.quality;
            if (s.content_length > 0) sj["contentLength"] = s.content_length;
            if (!s.url.empty()) sj["url"] = s.url;
            sj["isAudio"] = s.is_audio;
            sj["isVideo"] = s.is_video;
            streams.push_back(sj);
        }
        data["streams"] = streams;

        json caps = json::array();
        for (const auto& c : pr.captions) {
            json cj;
            cj["lang"] = c.language_code;
            cj["name"] = c.name;
            cj["kind"] = c.kind;
            caps.push_back(cj);
        }
        data["captions"] = caps;

        res.set_content(successResponse(data), "application/json");
    });

    // 4. Download info: /api/download/{videoId}?quality={itag|label}
    svr.Get(R"(/api/download/([a-zA-Z0-9_-]+))", [this](const httplib::Request& req, httplib::Response& res) {
        std::string video_id = req.matches[1];
        std::string quality = req.get_param_value("quality");
        if (quality.empty()) quality = "1080p";

        int itag = 0;
        if (req.has_param("itag")) {
            try {
                itag = std::stoi(req.get_param_value("itag"));
            } catch (...) {
                itag = 0;
            }
        }

        ResolvedDownloadUrls dl = lullabye_.getDownloadUrls(video_id, itag, quality);
        if (!dl.ok) {
            res.status = 404;
            res.set_content(errorResponse(dl.error), "application/json");
            return;
        }

        json data;
        data["videoId"] = dl.video_id;
        data["title"] = dl.title;
        data["downloadId"] = "dl_" + dl.video_id;
        data["videoUrl"] = dl.video_url;
        data["audioUrl"] = dl.audio_url;
        data["videoItag"] = dl.video_itag;
        data["audioItag"] = dl.audio_itag;
        data["expiresIn"] = dl.expires_in_seconds;

        json cl;
        if (dl.video_content_length > 0) cl["video"] = dl.video_content_length;
        if (dl.audio_content_length > 0) cl["audio"] = dl.audio_content_length;
        data["contentLength"] = cl;

        // If client requested the daemon to start downloading locally
        if (req.has_param("download") || req.has_param("start")) {
            std::string out_dir = req.has_param("dir") ? req.get_param_value("dir") : "./downloads";
            std::string cmd_mkdir = "mkdir -p " + out_dir;
            (void)system(cmd_mkdir.c_str());

            json task_ids = json::object();
            if (!dl.audio_url.empty()) {
                std::string audio_path = downloadFilePath(out_dir, dl.title, dl.video_id,
                                                          "audio", dl.audio_itag, "m4a");
                std::string tid = DownloadManager::instance().enqueue(dl.audio_url, audio_path, dl.video_id, dl.audio_itag, dl.audio_content_length);
                task_ids["audioTaskId"] = tid;
                task_ids["audioFile"] = audio_path;
            }
            if (!dl.video_url.empty()) {
                std::string video_path = downloadFilePath(out_dir, dl.title, dl.video_id,
                                                          "video", dl.video_itag, "mp4");
                std::string tid = DownloadManager::instance().enqueue(dl.video_url, video_path, dl.video_id, dl.video_itag, dl.video_content_length);
                task_ids["videoTaskId"] = tid;
                task_ids["videoFile"] = video_path;
            }
            data["tasks"] = task_ids;
        }

        res.set_content(successResponse(data), "application/json");
    });

    // 4b. Tasks list: /api/tasks
    svr.Get("/api/tasks", [](const httplib::Request&, httplib::Response& res) {
        auto tasks = DownloadManager::instance().getAllTasks();
        json arr = json::array();
        for (const auto& t : tasks) {
            json tj;
            tj["taskId"] = t.task_id;
            tj["videoId"] = t.video_id;
            tj["destPath"] = t.dest_path;
            tj["itag"] = t.itag;
            tj["bytesDownloaded"] = t.bytes_downloaded;
            tj["totalBytes"] = t.total_bytes;
            tj["speedBytesPerSec"] = t.speed_bps;
            tj["progressPercentage"] = t.progress_percentage;
            std::string st = "IDLE";
            if (t.status == DownloadStatus::DOWNLOADING) st = "DOWNLOADING";
            else if (t.status == DownloadStatus::COMPLETED) st = "COMPLETED";
            else if (t.status == DownloadStatus::FAILED) st = "FAILED";
            else if (t.status == DownloadStatus::CANCELLED) st = "CANCELLED";
            tj["status"] = st;
            if (!t.error.empty()) tj["error"] = t.error;
            arr.push_back(tj);
        }
        res.set_content(successResponse(arr), "application/json");
    });

    // 4c. Single task status: /api/tasks/:id
    svr.Get(R"(/api/tasks/([a-zA-Z0-9_-]+))", [](const httplib::Request& req, httplib::Response& res) {
        std::string task_id = req.matches[1];
        DownloadTaskInfo t;
        if (!DownloadManager::instance().getTaskInfo(task_id, t)) {
            res.status = 404;
            res.set_content(errorResponse("Task not found"), "application/json");
            return;
        }
        json tj;
        tj["taskId"] = t.task_id;
        tj["videoId"] = t.video_id;
        tj["destPath"] = t.dest_path;
        tj["itag"] = t.itag;
        tj["bytesDownloaded"] = t.bytes_downloaded;
        tj["totalBytes"] = t.total_bytes;
        tj["speedBytesPerSec"] = t.speed_bps;
        tj["progressPercentage"] = t.progress_percentage;
        std::string st = "IDLE";
        if (t.status == DownloadStatus::DOWNLOADING) st = "DOWNLOADING";
        else if (t.status == DownloadStatus::COMPLETED) st = "COMPLETED";
        else if (t.status == DownloadStatus::FAILED) st = "FAILED";
        else if (t.status == DownloadStatus::CANCELLED) st = "CANCELLED";
        tj["status"] = st;
        if (!t.error.empty()) tj["error"] = t.error;
        res.set_content(successResponse(tj), "application/json");
    });

    // 5. Stream redirect / proxy: /api/stream/{videoId}?itag={itag}
    svr.Get(R"(/api/stream/([a-zA-Z0-9_-]+))", [this](const httplib::Request& req, httplib::Response& res) {
        std::string video_id = req.matches[1];
        int itag = 0;
        if (req.has_param("itag")) {
            try {
                itag = std::stoi(req.get_param_value("itag"));
            } catch (...) {
                itag = 0;
            }
        }

        PlayerResult pr = lullabye_.getVideo(video_id);
        if (!pr.ok) {
            res.status = 404;
            res.set_content(errorResponse(pr.error), "application/json");
            return;
        }

        const StreamFormat* target = nullptr;
        if (itag > 0) {
            target = FormatPicker::findByItag(pr.adaptive_formats, itag);
        }
        if (!target) {
            target = FormatPicker::pickBestVideo(pr.adaptive_formats);
        }
        if (!target) {
            target = FormatPicker::pickBestAudio(pr.adaptive_formats);
        }

        if (!target || target->url.empty()) {
            res.status = 404;
            res.set_content(errorResponse("Requested stream not found"), "application/json");
            return;
        }

        // Return a 307 temporary redirect to the unthrottled streaming URL
        res.set_redirect(target->url, 307);
    });

    // 6. Home feed: /api/home
    svr.Get("/api/home", [this](const httplib::Request& req, httplib::Response& res) {
        std::string page = req.get_param_value("page");
        BrowseResult br = lullabye_.getHome(page);
        if (!br.ok) {
            res.status = 500;
            res.set_content(errorResponse(br.error), "application/json");
            return;
        }

        json data;
        data["title"] = br.title;
        data["nextPageToken"] = br.continuation_token;
        json items = json::array();
        for (const auto& it : br.items) {
            json item;
            item["id"] = it.id;
            item["title"] = it.title;
            item["type"] = it.type;
            item["channel"] = it.channel_name;
            item["duration"] = it.duration_text;
            item["viewCount"] = it.view_count_text;
            item["thumbnail"] = it.best_thumbnail_url;
            items.push_back(item);
        }
        data["items"] = items;

        res.set_content(successResponse(data), "application/json");
    });

    // 7. Trending feed: /api/trending
    svr.Get("/api/trending", [this](const httplib::Request& req, httplib::Response& res) {
        std::string page = req.get_param_value("page");
        BrowseResult br = lullabye_.getTrending(page);
        if (!br.ok) {
            res.status = 500;
            res.set_content(errorResponse(br.error), "application/json");
            return;
        }

        json data;
        data["title"] = br.title;
        data["nextPageToken"] = br.continuation_token;
        json items = json::array();
        for (const auto& it : br.items) {
            json item;
            item["id"] = it.id;
            item["title"] = it.title;
            item["type"] = it.type;
            item["channel"] = it.channel_name;
            item["duration"] = it.duration_text;
            item["viewCount"] = it.view_count_text;
            item["thumbnail"] = it.best_thumbnail_url;
            items.push_back(item);
        }
        data["items"] = items;

        res.set_content(successResponse(data), "application/json");
    });

    // 7b. Shorts tab of a channel: /api/shorts?channel={channelId}&page=
    svr.Get("/api/shorts", [this](const httplib::Request& req, httplib::Response& res) {
        std::string channel = req.get_param_value("channel");
        if (channel.empty()) channel = req.get_param_value("channelId");
        if (channel.empty()) {
            res.status = 400;
            res.set_content(errorResponse("Query parameter 'channel' is required"), "application/json");
            return;
        }

        BrowseResult br = lullabye_.getShorts(channel, req.get_param_value("page"));
        if (!br.ok) {
            res.status = 502;
            res.set_content(errorResponse(br.error), "application/json");
            return;
        }

        json data;
        data["channelId"] = channel;
        data["title"] = br.title;
        data["nextPageToken"] = br.continuation_token;
        data["items"] = browseItemsJson(br);
        res.set_content(successResponse(data), "application/json");
    });

    // 6b. Resolved streams (NewPipe extractor + yt-dlp sig/n/poToken):
    //     /api/streams/{videoId}?pot={poToken}
    svr.Get(R"(/api/streams/([a-zA-Z0-9_-]+))", [this](const httplib::Request& req, httplib::Response& res) {
        std::string video_id = req.matches[1];
        std::string pot = req.get_param_value("pot");
        res.set_content(lullabye_.getStreams(video_id, pot), "application/json");
    });


    // 7c. Shorts download: /api/shorts/{videoId}/download?quality=720p&download=1&dir=
    svr.Get(R"(/api/shorts/([a-zA-Z0-9_-]+)/download)", [this](const httplib::Request& req, httplib::Response& res) {
        std::string video_id = req.matches[1];
        std::string quality = req.get_param_value("quality");
        if (quality.empty()) quality = "720p";

        int itag = 0;
        if (req.has_param("itag")) {
            try { itag = std::stoi(req.get_param_value("itag")); } catch (...) { itag = 0; }
        }

        ResolvedDownloadUrls dl = lullabye_.getDownloadUrls(video_id, itag, quality);
        if (!dl.ok) {
            res.status = 404;
            res.set_content(errorResponse(dl.error), "application/json");
            return;
        }

        json data = resolvedDownloadJson(dl);
        data["isShort"] = true;

        if (req.has_param("download") || req.has_param("start")) {
            std::string out_dir = req.has_param("dir") ? req.get_param_value("dir") : "./downloads";
            enqueueResolved(dl, out_dir, data);
        }

        res.set_content(successResponse(data), "application/json");
    });

    // 7d. Shorts details: /api/shorts/{videoId}
    svr.Get(R"(/api/shorts/([a-zA-Z0-9_-]+))", [this](const httplib::Request& req, httplib::Response& res) {
        std::string video_id = req.matches[1];
        PlayerResult pr = lullabye_.getVideo(video_id);
        if (!pr.ok) {
            res.status = 404;
            res.set_content(errorResponse(pr.error.empty() ? "Video not found" : pr.error), "application/json");
            return;
        }

        json data = json::parse(pr.toJsonString());
        data.erase("ok");
        data["isShort"] = pr.details.is_short;
        res.set_content(successResponse(data), "application/json");
    });

    // 8a. Whole playlist download / resolve:
    //     /api/playlist/download?url={watchUrl}&quality=720p&dir=./downloads&limit=0&dryRun=1
    //     Must be registered before /api/playlist/{id}.
    svr.Get("/api/playlist/download", [this](const httplib::Request& req, httplib::Response& res) {
        std::string url = req.get_param_value("url");
        if (url.empty()) url = req.get_param_value("id");
        if (url.empty()) {
            res.status = 400;
            res.set_content(errorResponse("Query parameter 'url' is required"), "application/json");
            return;
        }

        std::string quality = req.get_param_value("quality");
        if (quality.empty()) quality = "720p";
        std::string dir = req.get_param_value("dir");
        if (dir.empty()) dir = "./downloads";

        int limit = 0;
        if (req.has_param("limit")) {
            try { limit = std::stoi(req.get_param_value("limit")); } catch (...) { limit = 0; }
        }

        bool enqueue = !req.has_param("dryRun");
        if (req.has_param("download")) {
            std::string d = req.get_param_value("download");
            enqueue = (d != "0" && d != "false");
        }

        std::string summary = lullabye_.downloadPlaylist(url, quality, dir, limit, enqueue,
                                                        req.get_param_value("page"));
        json s = json::parse(summary);
        if (!s.value("ok", false)) {
            res.status = 502;
            json j;
            j["ok"] = false;
            j["data"] = s;
            j["error"] = s.value("error", "Could not resolve playlist");
            res.set_content(j.dump(), "application/json");
            return;
        }
        res.set_content(successResponse(s), "application/json");
    });

    // 8b. Resolve a playlist URL (watch?v=..&list=.., /playlist?list=.., RD mixes):
    //     /api/playlist?url={url}&page={token}&video={videoId}
    svr.Get("/api/playlist", [this](const httplib::Request& req, httplib::Response& res) {
        std::string url = req.get_param_value("url");
        if (url.empty()) url = req.get_param_value("id");
        if (url.empty()) {
            res.status = 400;
            res.set_content(errorResponse("Query parameter 'url' is required"), "application/json");
            return;
        }

        PlaylistPage pl = lullabye_.getPlaylistUrl(url,
                                                   req.get_param_value("page"),
                                                   req.get_param_value("video"));
        if (!pl.ok) {
            res.status = 404;
            res.set_content(errorResponse(pl.error), "application/json");
            return;
        }

        json pj = json::parse(pl.toJsonString());
        res.set_content(successResponse(pj["data"]), "application/json");
    });

    // 8c. Playlist: /api/playlist/{playlistId}
    svr.Get(R"(/api/playlist/([a-zA-Z0-9_-]+))", [this](const httplib::Request& req, httplib::Response& res) {
        std::string playlist_id = req.matches[1];
        std::string page = req.get_param_value("page");

        BrowseResult br = lullabye_.getPlaylist(playlist_id, page);
        if (!br.ok) {
            res.status = 404;
            res.set_content(errorResponse(br.error), "application/json");
            return;
        }

        json data;
        data["title"] = br.title;
        data["description"] = br.description;
        data["nextPageToken"] = br.continuation_token;
        json items = json::array();
        for (const auto& it : br.items) {
            json item;
            item["id"] = it.id;
            item["title"] = it.title;
            item["type"] = it.type;
            item["channel"] = it.channel_name;
            item["duration"] = it.duration_text;
            item["thumbnail"] = it.best_thumbnail_url;
            items.push_back(item);
        }
        data["items"] = items;

        res.set_content(successResponse(data), "application/json");
    });

    // 9. Channel: /api/channel/{channelId}
    svr.Get(R"(/api/channel/([a-zA-Z0-9_-]+))", [this](const httplib::Request& req, httplib::Response& res) {
        std::string channel_id = req.matches[1];
        std::string page = req.get_param_value("page");

        BrowseResult br = lullabye_.getChannel(channel_id, page);
        if (!br.ok) {
            res.status = 404;
            res.set_content(errorResponse(br.error), "application/json");
            return;
        }

        json data;
        data["title"] = br.title;
        data["avatar"] = br.header_avatar_url;
        data["nextPageToken"] = br.continuation_token;
        json items = json::array();
        for (const auto& it : br.items) {
            json item;
            item["id"] = it.id;
            item["title"] = it.title;
            item["type"] = it.type;
            item["duration"] = it.duration_text;
            item["viewCount"] = it.view_count_text;
            item["thumbnail"] = it.best_thumbnail_url;
            items.push_back(item);
        }
        data["items"] = items;

        res.set_content(successResponse(data), "application/json");
    });

    // 10. Captions: /api/captions/{videoId}?lang={code}&fmt={srt|vtt|json3}
    svr.Get(R"(/api/captions/([a-zA-Z0-9_-]+))", [this](const httplib::Request& req, httplib::Response& res) {
        std::string video_id = req.matches[1];
        std::string lang = req.get_param_value("lang");
        if (lang.empty()) lang = "en";
        std::string fmt = req.get_param_value("fmt");
        if (fmt.empty()) fmt = "srt";

        std::string captions = lullabye_.getCaptions(video_id, lang, fmt);
        if (captions.empty()) {
            res.status = 404;
            res.set_content(errorResponse("Captions not found for requested language"), "application/json");
            return;
        }

        if (fmt == "json3" || fmt == "raw") {
            res.set_content(captions, "application/json");
        } else if (fmt == "vtt") {
            res.set_content(captions, "text/vtt");
        } else {
            res.set_content(captions, "text/plain; charset=utf-8");
        }
    });

    is_running_ = true;
    bool ok = svr.listen(host_.c_str(), port_);
    is_running_ = false;
    return ok;
}

bool HttpServer::start(const std::string& host, int port) {
    if (is_running_) return true;

    server_thread_ = std::thread([this, host, port]() {
        run(host, port);
    });

    // Give a brief moment for socket to bind
    for (int i = 0; i < 20; ++i) {
        if (is_running_) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }

    return true;
}

void HttpServer::stop() {
    if (impl_ && is_running_) {
        impl_->svr.stop();
    }
    if (server_thread_.joinable()) {
        server_thread_.join();
    }
    is_running_ = false;
}

} // namespace lby
