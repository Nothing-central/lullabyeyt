#include "js_solver.hpp"

#include "quickjs.h"
#include <nlohmann/json.hpp>

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <cstdlib>

extern const unsigned char lby_yt_solver_bundle[];
extern const unsigned int lby_yt_solver_bundle_len;

namespace lby {

using json = nlohmann::json;

namespace {

struct InterruptState {
    std::chrono::steady_clock::time_point deadline;
    bool timed_out = false;
};

int interruptHandler(JSRuntime* /*rt*/, void* opaque) {
    auto* st = static_cast<InterruptState*>(opaque);
    if (std::chrono::steady_clock::now() > st->deadline) {
        st->timed_out = true;
        return 1; // abort evaluation
    }
    return 0;
}

std::string jsValueToStdString(JSContext* ctx, JSValueConst v) {
    size_t len = 0;
    const char* s = JS_ToCStringLen(ctx, &len, v);
    if (!s) return "";
    std::string out(s, len);
    JS_FreeCString(ctx, s);
    return out;
}

// QuickJS interprets the 2.7 MB player script and the JS parser bundled with
// yt-dlp, which is orders of magnitude slower than a JIT. Solving is therefore
// cached on disk, keyed by the player source hash and the challenge itself, so
// each (player build, challenge) pair is solved at most once on a machine.
std::string challengeCachePath(const std::string& player_js) {
    // FNV-1a over the script identifies the build without hashing utils.
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : player_js) {
        h ^= c;
        h *= 1099511628211ull;
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(h));

    std::string base;
    const char* xdg = std::getenv("XDG_CACHE_HOME");
    const char* home = std::getenv("HOME");
    const char* tmp = std::getenv("TMPDIR"); // Android sets this per app
    if (xdg && *xdg) base = xdg;
    else if (home) base = std::string(home) + "/.cache";
    else if (tmp && *tmp) base = tmp;
    else base = ".cache";
    return base + "/lullabyeyt/challenges/" + buf + ".json";
}

json loadChallengeCache(const std::string& path) {
    std::ifstream in(path);
    if (!in) return json::object();
    try {
        json j;
        in >> j;
        return j.is_object() ? j : json::object();
    } catch (...) {
        return json::object();
    }
}

void saveChallengeCache(const std::string& path, const json& j) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    std::ofstream out(path, std::ios::trunc);
    if (!out) return;
    out << j.dump();
}

} // namespace

JsSolver& JsSolver::instance() {
    static JsSolver solver;
    return solver;
}

JsSolver::~JsSolver() {
    if (ctx_) JS_FreeContext(static_cast<JSContext*>(ctx_));
    if (rt_)  JS_FreeRuntime(static_cast<JSRuntime*>(rt_));
}

bool JsSolver::ensureEngine(std::string* error) {
    if (ctx_) return true;
    if (engine_failed_) {
        if (error) *error = engine_error_;
        return false;
    }

    JSRuntime* rt = JS_NewRuntime();
    if (!rt) {
        engine_failed_ = true;
        engine_error_ = "JS_NewRuntime failed";
        if (error) *error = engine_error_;
        return false;
    }
    JS_SetMemoryLimit(rt, 512u * 1024u * 1024u);
    JS_SetMaxStackSize(rt, 16u * 1024u * 1024u);

    JSContext* ctx = JS_NewContext(rt);
    if (!ctx) {
        JS_FreeRuntime(rt);
        engine_failed_ = true;
        engine_error_ = "JS_NewContext failed";
        if (error) *error = engine_error_;
        return false;
    }

    InterruptState state;
    state.deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    JS_SetInterruptHandler(rt, interruptHandler, &state);

    JSValue r = JS_Eval(ctx, reinterpret_cast<const char*>(lby_yt_solver_bundle),
                        lby_yt_solver_bundle_len,
                        "<yt_solver.bundle.js>", JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(r)) {
        JSValue exc = JS_GetException(ctx);
        engine_error_ = "solver bundle failed to load: " + jsValueToStdString(ctx, exc);
        JS_FreeValue(ctx, exc);
        JS_FreeValue(ctx, r);
        JS_FreeContext(ctx);
        JS_FreeRuntime(rt);
        engine_failed_ = true;
        if (error) *error = engine_error_;
        return false;
    }
    JS_FreeValue(ctx, r);

    rt_ = rt;
    ctx_ = ctx;
    return true;
}

bool JsSolver::available() const {
    return ctx_ != nullptr && !engine_failed_;
}

JsChallengeResult JsSolver::solve(const std::string& player_js,
                                  const std::vector<std::string>& sig_challenges,
                                  const std::vector<std::string>& n_challenges,
                                  int timeout_ms) {
    JsChallengeResult out;

    if (player_js.empty()) {
        out.error = "empty player javascript";
        return out;
    }
    if (sig_challenges.empty() && n_challenges.empty()) {
        out.ok = true;
        return out;
    }

    std::lock_guard<std::mutex> lock(mu_);

    const std::string cache_path = challengeCachePath(player_js);
    json cache = loadChallengeCache(cache_path);

    std::vector<std::string> missing_sig, missing_n;
    for (const auto& c : sig_challenges) {
        if (cache.contains("sig") && cache["sig"].contains(c) && cache["sig"][c].is_string()) {
            out.sig[c] = cache["sig"][c].get<std::string>();
        } else {
            missing_sig.push_back(c);
        }
    }
    for (const auto& c : n_challenges) {
        if (cache.contains("n") && cache["n"].contains(c) && cache["n"][c].is_string()) {
            out.n[c] = cache["n"][c].get<std::string>();
        } else {
            missing_n.push_back(c);
        }
    }
    if (missing_sig.empty() && missing_n.empty()) {
        out.ok = true;
        return out;
    }

    std::string engine_err;
    if (!ensureEngine(&engine_err)) {
        out.error = engine_err;
        return out;
    }

    JSRuntime* rt = static_cast<JSRuntime*>(rt_);
    JSContext* ctx = static_cast<JSContext*>(ctx_);

    InterruptState state;
    state.deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    JS_SetInterruptHandler(rt, interruptHandler, &state);

    json req;
    req["type"] = "player";
    req["player"] = player_js;
    json requests = json::array();
    if (!missing_sig.empty()) {
        requests.push_back({{"type", "sig"}, {"challenges", missing_sig}});
    }
    if (!missing_n.empty()) {
        requests.push_back({{"type", "n"}, {"challenges", missing_n}});
    }
    req["requests"] = requests;
    const std::string req_str = req.dump();

    JSValue global = JS_GetGlobalObject(ctx);
    JSValue fn = JS_GetPropertyStr(ctx, global, "__lbySolve");
    JS_FreeValue(ctx, global);

    if (!JS_IsFunction(ctx, fn)) {
        JS_FreeValue(ctx, fn);
        out.error = "solver bundle did not expose __lbySolve";
        return out;
    }

    JSValue arg = JS_NewStringLen(ctx, req_str.c_str(), req_str.size());
    JSValue res = JS_Call(ctx, fn, JS_UNDEFINED, 1, &arg);
    JS_FreeValue(ctx, arg);

    if (JS_IsException(res)) {
        JSValue exc = JS_GetException(ctx);
        out.error = state.timed_out ? "solver timed out"
                                    : ("solver threw: " + jsValueToStdString(ctx, exc));
        JS_FreeValue(ctx, exc);
        JS_FreeValue(ctx, fn);
        JS_FreeValue(ctx, res);
        return out;
    }

    const std::string res_str = jsValueToStdString(ctx, res);
    JS_FreeValue(ctx, res);
    JS_FreeValue(ctx, fn);

    json parsed;
    try {
        parsed = json::parse(res_str);
    } catch (const std::exception& e) {
        out.error = std::string("solver returned invalid JSON: ") + e.what();
        return out;
    }

    if (!parsed.value("ok", false)) {
        out.error = parsed.value("error", std::string("solver failed"));
        return out;
    }

    // result.responses[] mirrors the request order: sig first, then n.
    const json& responses = parsed["result"]["responses"];
    size_t idx = 0;
    if (!missing_sig.empty() && idx < responses.size()) {
        const json& r = responses[idx++];
        if (r.value("type", "") == "result") {
            for (auto it = r["data"].begin(); it != r["data"].end(); ++it) {
                out.sig[it.key()] = it.value().is_string() ? it.value().get<std::string>()
                                                           : it.value().dump();
            }
        }
    }
    if (!missing_n.empty() && idx < responses.size()) {
        const json& r = responses[idx++];
        if (r.value("type", "") == "result") {
            for (auto it = r["data"].begin(); it != r["data"].end(); ++it) {
                out.n[it.key()] = it.value().is_string() ? it.value().get<std::string>()
                                                          : it.value().dump();
            }
        }
    }

    // Persist whatever was newly solved.
    if (!out.sig.empty() || !out.n.empty()) {
        if (!out.sig.empty()) {
            if (!cache.contains("sig")) cache["sig"] = json::object();
            for (const auto& kv : out.sig) cache["sig"][kv.first] = kv.second;
        }
        if (!out.n.empty()) {
            if (!cache.contains("n")) cache["n"] = json::object();
            for (const auto& kv : out.n) cache["n"][kv.first] = kv.second;
        }
        saveChallengeCache(cache_path, cache);
    }

    out.ok = !out.sig.empty() || !out.n.empty();
    if (!out.ok && out.error.empty()) {
        out.error = "no challenge solutions produced";
    }
    return out;
}

} // namespace lby
