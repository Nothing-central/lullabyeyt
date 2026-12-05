#include "jni_bridge.h"
#include "../main/lullabye.hpp"
#include "../api/player_js.hpp"
#include "../logic/js_solver.hpp"
#include <nlohmann/json.hpp>
#include <cstring>
#include <cstdlib>
#include <mutex>
#include <memory>

static std::unique_ptr<lby::Lullabye> g_lullabye;
static std::mutex g_lullabye_mtx;

static lby::Lullabye& getLullabye() {
    std::lock_guard<std::mutex> lock(g_lullabye_mtx);
    if (!g_lullabye) {
        g_lullabye = std::make_unique<lby::Lullabye>();
    }
    return *g_lullabye;
}

static char* duplicateString(const std::string& str) {
    char* copy = static_cast<char*>(std::malloc(str.size() + 1));
    if (copy) {
        std::memcpy(copy, str.c_str(), str.size() + 1);
    }
    return copy;
}

extern "C" {

int lby_init(const char* config_json) {
    std::string cfg = config_json ? config_json : "";
    bool ok = getLullabye().init(cfg);
    return ok ? 0 : -1;
}

const char* lby_search(const char* query, const char* continuation_token) {
    std::string q = query ? query : "";
    std::string cont = continuation_token ? continuation_token : "";
    auto result = getLullabye().search(q, cont);
    return duplicateString(result.toJsonString());
}

const char* lby_get_video(const char* video_id) {
    std::string vid = video_id ? video_id : "";
    auto result = getLullabye().getVideo(vid);
    return duplicateString(result.toJsonString());
}

const char* lby_get_download_urls(const char* video_id, int preferred_itag) {
    std::string vid = video_id ? video_id : "";
    auto result = getLullabye().getDownloadUrls(vid, preferred_itag);
    return duplicateString(result.toJsonString());
}

const char* lby_get_streams(const char* video_id, const char* po_token) {
    std::string vid = video_id ? video_id : "";
    std::string pot = po_token ? po_token : "";
    return duplicateString(getLullabye().getStreams(vid, pot));
}

const char* lby_solve_challenges(const char* player_js,
                                 const char* sig_challenges_json,
                                 const char* n_challenges_json) {
    std::vector<std::string> sigs, ns;
    auto parseList = [](const char* src, std::vector<std::string>& out) {
        if (!src || !*src) return;
        try {
            nlohmann::json j = nlohmann::json::parse(src);
            if (j.is_array()) {
                for (const auto& v : j) if (v.is_string()) out.push_back(v.get<std::string>());
            } else if (j.is_string()) {
                out.push_back(j.get<std::string>());
            }
        } catch (...) {}
    };
    parseList(sig_challenges_json, sigs);
    parseList(n_challenges_json, ns);

    lby::JsChallengeResult r = lby::JsSolver::instance().solve(
        player_js ? player_js : "", sigs, ns);

    nlohmann::json out;
    out["ok"] = r.ok;
    if (!r.error.empty()) out["error"] = r.error;
    out["sig"] = r.sig;
    out["n"] = r.n;
    return duplicateString(out.dump());
}

const char* lby_player_js_version(void) {
    return duplicateString(lby::PlayerJs::lastPlayerVersion());
}

const char* lby_get_home(const char* continuation_token) {
    std::string cont = continuation_token ? continuation_token : "";
    auto result = getLullabye().getHome(cont);
    return duplicateString(result.toJsonString());
}

const char* lby_get_trending(const char* continuation_token) {
    std::string cont = continuation_token ? continuation_token : "";
    auto result = getLullabye().getTrending(cont);
    return duplicateString(result.toJsonString());
}

const char* lby_get_playlist(const char* playlist_id, const char* continuation_token) {
    std::string pid = playlist_id ? playlist_id : "";
    std::string cont = continuation_token ? continuation_token : "";
    auto result = getLullabye().getPlaylist(pid, cont);
    return duplicateString(result.toJsonString());
}

const char* lby_get_channel(const char* channel_id, const char* continuation_token) {
    std::string cid = channel_id ? channel_id : "";
    std::string cont = continuation_token ? continuation_token : "";
    auto result = getLullabye().getChannel(cid, cont);
    return duplicateString(result.toJsonString());
}

const char* lby_search_channel(const char* channel_id, const char* query, const char* continuation_token) {
    std::string cid = channel_id ? channel_id : "";
    std::string q = query ? query : "";
    std::string cont = continuation_token ? continuation_token : "";
    auto result = getLullabye().searchChannel(cid, q, cont);
    return duplicateString(result.toJsonString());
}

const char* lby_get_shorts(const char* channel_id, const char* continuation_token) {
    std::string cid = channel_id ? channel_id : "";
    std::string cont = continuation_token ? continuation_token : "";
    auto result = getLullabye().getShorts(cid, cont);
    return duplicateString(result.toJsonString());
}

const char* lby_get_playlist_url(const char* url, const char* page_token) {
    std::string u = url ? url : "";
    std::string page = page_token ? page_token : "";
    auto result = getLullabye().getPlaylistUrl(u, page);
    return duplicateString(result.toJsonString());
}

const char* lby_download_playlist(const char* url, const char* quality, const char* out_dir, int max_items) {
    std::string u = url ? url : "";
    std::string q = quality ? quality : "720p";
    std::string dir = out_dir ? out_dir : "./downloads";
    return duplicateString(getLullabye().downloadPlaylist(u, q, dir, max_items, true));
}

const char* lby_get_captions(const char* video_id, const char* lang_code) {
    std::string vid = video_id ? video_id : "";
    std::string lang = lang_code ? lang_code : "en";
    std::string caps = getLullabye().getCaptions(vid, lang, "srt");
    return duplicateString(caps);
}

void lby_free(const char* ptr) {
    if (ptr) {
        std::free(const_cast<char*>(ptr));
    }
}

} // extern "C"

#if __has_include(<jni.h>)
#include <jni.h>

namespace {

std::string fromJavaString(JNIEnv* env, jstring value) {
    if (!value) return {};
    const char* chars = env->GetStringUTFChars(value, nullptr);
    if (!chars) return {};
    std::string result(chars);
    env->ReleaseStringUTFChars(value, chars);
    return result;
}

jstring toJavaStringAndFree(JNIEnv* env, const char* value) {
    jstring result = env->NewStringUTF(value ? value : "");
    lby_free(value);
    return result;
}

} // namespace

extern "C" {

JNIEXPORT jint JNICALL
Java_com_lullabye_Lullabye_lbyInit(JNIEnv* env, jobject /*thiz*/, jstring config_json) {
    const char* c_cfg = config_json ? env->GetStringUTFChars(config_json, nullptr) : nullptr;
    int res = lby_init(c_cfg);
    if (c_cfg) env->ReleaseStringUTFChars(config_json, c_cfg);
    return res;
}

JNIEXPORT jstring JNICALL
Java_com_lullabye_Lullabye_lbySearch(JNIEnv* env, jobject /*thiz*/, jstring query, jstring cont_token) {
    const char* c_q = query ? env->GetStringUTFChars(query, nullptr) : nullptr;
    const char* c_cont = cont_token ? env->GetStringUTFChars(cont_token, nullptr) : nullptr;
    const char* res = lby_search(c_q, c_cont);
    if (c_q) env->ReleaseStringUTFChars(query, c_q);
    if (c_cont) env->ReleaseStringUTFChars(cont_token, c_cont);

    jstring jres = env->NewStringUTF(res ? res : "");
    lby_free(res);
    return jres;
}

JNIEXPORT jstring JNICALL
Java_com_lullabye_Lullabye_lbyGetVideo(JNIEnv* env, jobject /*thiz*/, jstring video_id) {
    const char* c_vid = video_id ? env->GetStringUTFChars(video_id, nullptr) : nullptr;
    const char* res = lby_get_video(c_vid);
    if (c_vid) env->ReleaseStringUTFChars(video_id, c_vid);

    jstring jres = env->NewStringUTF(res ? res : "");
    lby_free(res);
    return jres;
}

JNIEXPORT jstring JNICALL
Java_com_lullabye_Lullabye_lbyGetDownloadUrls(JNIEnv* env, jobject /*thiz*/, jstring video_id, jint preferred_itag) {
    const char* c_vid = video_id ? env->GetStringUTFChars(video_id, nullptr) : nullptr;
    const char* res = lby_get_download_urls(c_vid, preferred_itag);
    if (c_vid) env->ReleaseStringUTFChars(video_id, c_vid);

    jstring jres = env->NewStringUTF(res ? res : "");
    lby_free(res);
    return jres;
}

JNIEXPORT jstring JNICALL
Java_com_lullabye_Lullabye_lbyGetHome(JNIEnv* env, jobject /*thiz*/, jstring cont_token) {
    const char* c_cont = cont_token ? env->GetStringUTFChars(cont_token, nullptr) : nullptr;
    const char* res = lby_get_home(c_cont);
    if (c_cont) env->ReleaseStringUTFChars(cont_token, c_cont);

    jstring jres = env->NewStringUTF(res ? res : "");
    lby_free(res);
    return jres;
}

JNIEXPORT jstring JNICALL
Java_com_lullabye_Lullabye_lbyGetPlaylist(JNIEnv* env, jobject /*thiz*/, jstring playlist_id, jstring cont_token) {
    const char* c_pid = playlist_id ? env->GetStringUTFChars(playlist_id, nullptr) : nullptr;
    const char* c_cont = cont_token ? env->GetStringUTFChars(cont_token, nullptr) : nullptr;
    const char* res = lby_get_playlist(c_pid, c_cont);
    if (c_pid) env->ReleaseStringUTFChars(playlist_id, c_pid);
    if (c_cont) env->ReleaseStringUTFChars(cont_token, c_cont);

    jstring jres = env->NewStringUTF(res ? res : "");
    lby_free(res);
    return jres;
}

JNIEXPORT jstring JNICALL
Java_com_lullabye_Lullabye_lbyGetCaptions(JNIEnv* env, jobject /*thiz*/, jstring video_id, jstring lang_code) {
    const char* c_vid = video_id ? env->GetStringUTFChars(video_id, nullptr) : nullptr;
    const char* c_lang = lang_code ? env->GetStringUTFChars(lang_code, nullptr) : nullptr;
    const char* res = lby_get_captions(c_vid, c_lang);
    if (c_vid) env->ReleaseStringUTFChars(video_id, c_vid);
    if (c_lang) env->ReleaseStringUTFChars(lang_code, c_lang);

    jstring jres = env->NewStringUTF(res ? res : "");
    lby_free(res);
    return jres;
}

JNIEXPORT jstring JNICALL
Java_com_lullabye_Lullabye_lbyGetStreams(JNIEnv* env, jobject /*thiz*/, jstring video_id, jstring po_token) {
    const std::string vid = fromJavaString(env, video_id);
    const std::string token = fromJavaString(env, po_token);
    return toJavaStringAndFree(env, lby_get_streams(vid.c_str(), token.c_str()));
}

JNIEXPORT jstring JNICALL
Java_com_lullabye_Lullabye_lbySolveChallenges(JNIEnv* env, jobject /*thiz*/, jstring player_js,
                                              jstring sig_challenges_json, jstring n_challenges_json) {
    const std::string player = fromJavaString(env, player_js);
    const std::string sigs = fromJavaString(env, sig_challenges_json);
    const std::string ns = fromJavaString(env, n_challenges_json);
    return toJavaStringAndFree(env, lby_solve_challenges(player.c_str(), sigs.c_str(), ns.c_str()));
}

JNIEXPORT jstring JNICALL
Java_com_lullabye_Lullabye_lbyPlayerJsVersion(JNIEnv* env, jobject /*thiz*/) {
    return toJavaStringAndFree(env, lby_player_js_version());
}

JNIEXPORT jstring JNICALL
Java_com_lullabye_Lullabye_lbyGetTrending(JNIEnv* env, jobject /*thiz*/, jstring cont_token) {
    const std::string cont = fromJavaString(env, cont_token);
    return toJavaStringAndFree(env, lby_get_trending(cont.c_str()));
}

JNIEXPORT jstring JNICALL
Java_com_lullabye_Lullabye_lbyGetChannel(JNIEnv* env, jobject /*thiz*/, jstring channel_id, jstring cont_token) {
    const std::string channel = fromJavaString(env, channel_id);
    const std::string cont = fromJavaString(env, cont_token);
    return toJavaStringAndFree(env, lby_get_channel(channel.c_str(), cont.c_str()));
}

JNIEXPORT jstring JNICALL
Java_com_lullabye_Lullabye_lbySearchChannel(JNIEnv* env, jobject /*thiz*/, jstring channel_id,
                                            jstring query, jstring cont_token) {
    const std::string channel = fromJavaString(env, channel_id);
    const std::string search_query = fromJavaString(env, query);
    const std::string cont = fromJavaString(env, cont_token);
    return toJavaStringAndFree(env, lby_search_channel(channel.c_str(), search_query.c_str(), cont.c_str()));
}

JNIEXPORT jstring JNICALL
Java_com_lullabye_Lullabye_lbyGetShorts(JNIEnv* env, jobject /*thiz*/, jstring channel_id, jstring cont_token) {
    const std::string channel = fromJavaString(env, channel_id);
    const std::string cont = fromJavaString(env, cont_token);
    return toJavaStringAndFree(env, lby_get_shorts(channel.c_str(), cont.c_str()));
}

JNIEXPORT jstring JNICALL
Java_com_lullabye_Lullabye_lbyGetPlaylistUrl(JNIEnv* env, jobject /*thiz*/, jstring url, jstring page_token) {
    const std::string playlist_url = fromJavaString(env, url);
    const std::string page = fromJavaString(env, page_token);
    return toJavaStringAndFree(env, lby_get_playlist_url(playlist_url.c_str(), page.c_str()));
}

JNIEXPORT jstring JNICALL
Java_com_lullabye_Lullabye_lbyDownloadPlaylist(JNIEnv* env, jobject /*thiz*/, jstring url,
                                                jstring quality, jstring out_dir, jint max_items) {
    const std::string playlist_url = fromJavaString(env, url);
    const std::string download_quality = fromJavaString(env, quality);
    const std::string directory = fromJavaString(env, out_dir);
    return toJavaStringAndFree(env, lby_download_playlist(
        playlist_url.c_str(), download_quality.c_str(), directory.c_str(), max_items));
}

} // extern "C"
#endif
