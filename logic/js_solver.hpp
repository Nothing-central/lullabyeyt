#pragma once
#include <map>
#include <mutex>
#include <string>
#include <vector>

// ─────────────────────────────────────────────────────────────
// LullabyeYT — JavaScript challenge solver
//
// Ported from yt-dlp. YouTube no longer exposes a readable
// `sig`/`n` function: the player bundles an obfuscated class
// that rewrites URLs. yt-dlp solves this by running the whole
// player script through a JS engine and instrumenting it
// (extractor/youtube/jsc). We do the same in-process:
//
//   QuickJS  ← embedded engine (thirdparty/quickjs)
//   yt_solver.bundle.js ← yt-dlp's yt.solver.core.js, bundled
//                        with meriyah + astring (thirdparty/js)
//
// The bundle exposes __lbySolve(json) -> json, so this class
// only marshals JSON in and out. One runtime is reused for the
// life of the process; calls are serialised because a JSContext
// is single-threaded.
// ─────────────────────────────────────────────────────────────

namespace lby {

struct JsChallengeResult {
    bool ok = false;
    std::string error;

    // challenge -> answer
    std::map<std::string, std::string> sig;
    std::map<std::string, std::string> n;
};

class JsSolver {
public:
    static JsSolver& instance();

    // Solve sig and n challenges against one player script.
    // Either vector may be empty. Results are keyed by challenge string.
    JsChallengeResult solve(const std::string& player_js,
                            const std::vector<std::string>& sig_challenges,
                            const std::vector<std::string>& n_challenges,
                            // Interpreter-only: generous but finite. Measured
                            // runs of a full player build did not complete in
                            // 30 min, so this guard keeps callers from hanging.
                            int timeout_ms = 300000);

    bool available() const;

private:
    JsSolver() = default;
    ~JsSolver();
    JsSolver(const JsSolver&) = delete;
    JsSolver& operator=(const JsSolver&) = delete;

    bool ensureEngine(std::string* error);

    std::mutex mu_;
    void* rt_ = nullptr;   // JSRuntime*
    void* ctx_ = nullptr;  // JSContext*
    bool engine_failed_ = false;
    std::string engine_error_;
};

} // namespace lby
