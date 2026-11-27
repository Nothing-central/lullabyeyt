#include "stream_resolver.hpp"

#include "js_solver.hpp"
#include "../api/player_js.hpp"

#include <map>
#include <mutex>
#include <set>

namespace lby {

namespace {

// challenge -> answer, keyed by player build so a new script invalidates.
std::mutex g_cache_mutex;
std::map<std::string, std::string> g_sig_cache;
std::map<std::string, std::string> g_n_cache;

bool isHex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return c - 'A' + 10;
}

} // namespace

std::string StreamResolver::percentDecode(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '%' && i + 2 < in.size() && isHex(in[i + 1]) && isHex(in[i + 2])) {
            out.push_back(static_cast<char>(hexVal(in[i + 1]) * 16 + hexVal(in[i + 2])));
            i += 2;
        } else if (in[i] == '+') {
            out.push_back(' ');
        } else {
            out.push_back(in[i]);
        }
    }
    return out;
}

std::string StreamResolver::percentEncode(const std::string& in) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    out.reserve(in.size() * 3);
    for (unsigned char c : in) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 0xF]);
        }
    }
    return out;
}

std::string StreamResolver::getQueryParam(const std::string& url, const std::string& key) {
    size_t q = url.find('?');
    if (q == std::string::npos) return "";
    size_t pos = q + 1;
    while (pos < url.size()) {
        size_t amp = url.find('&', pos);
        size_t end = (amp == std::string::npos) ? url.size() : amp;
        size_t eq = url.find('=', pos);
        if (eq != std::string::npos && eq < end) {
            if (url.compare(pos, eq - pos, key) == 0) {
                return percentDecode(url.substr(eq + 1, end - eq - 1));
            }
        }
        if (amp == std::string::npos) break;
        pos = amp + 1;
    }
    return "";
}

std::string StreamResolver::setQueryParam(const std::string& url,
                                          const std::string& key,
                                          const std::string& value) {
    const std::string encoded = percentEncode(value);
    const std::string needle = key + "=";

    size_t q = url.find('?');
    size_t pos = (q == std::string::npos) ? std::string::npos : q + 1;

    // Replace an existing parameter.
    while (pos != std::string::npos && pos < url.size()) {
        size_t amp = url.find('&', pos);
        size_t end = (amp == std::string::npos) ? url.size() : amp;
        if (url.compare(pos, needle.size(), needle) == 0) {
            return url.substr(0, pos) + needle + encoded + url.substr(end);
        }
        pos = (amp == std::string::npos) ? std::string::npos : amp + 1;
    }

    if (q == std::string::npos) return url + "?" + needle + encoded;
    return url + "&" + needle + encoded;
}

StreamResolveReport StreamResolver::resolve(std::vector<StreamFormat>& formats,
                                            const std::string& player_js,
                                            const std::string& pot) {
    StreamResolveReport report;
    report.total = static_cast<int>(formats.size());

    std::set<std::string> sig_set;
    std::set<std::string> n_set;

    for (const auto& f : formats) {
        if (f.has_cipher && !f.cipher_s.empty()) {
            sig_set.insert(f.cipher_s);
        }
        if (!f.url.empty()) {
            std::string n = getQueryParam(f.url, "n");
            if (!n.empty()) n_set.insert(n);
        }
    }

    // Reuse answers from earlier calls for the same player build.
    std::map<std::string, std::string> cache_sig, cache_n;
    {
        std::lock_guard<std::mutex> lock(g_cache_mutex);
        cache_sig = g_sig_cache;
        cache_n = g_n_cache;
    }

    std::vector<std::string> need_sig, need_n;
    for (const auto& s : sig_set) {
        if (cache_sig.find(s) == cache_sig.end()) need_sig.push_back(s);
    }
    for (const auto& n : n_set) {
        if (cache_n.find(n) == cache_n.end()) need_n.push_back(n);
    }

    if (!need_sig.empty() || !need_n.empty()) {
        if (player_js.empty()) {
            report.ok = false;
            report.error = "signature/n challenges present but no player script available";
            report.failed = static_cast<int>(formats.size());
            return report;
        }
        JsChallengeResult solved = JsSolver::instance().solve(player_js, need_sig, need_n);
        if (!solved.ok) {
            report.ok = false;
            report.error = solved.error;
            // A partial answer can still be applied (sig or n only).
            if (solved.sig.empty() && solved.n.empty()) {
                report.failed = static_cast<int>(formats.size());
                return report;
            }
        }
        {
            std::lock_guard<std::mutex> lock(g_cache_mutex);
            for (const auto& kv : solved.sig) g_sig_cache[kv.first] = kv.second;
            for (const auto& kv : solved.n)   g_n_cache[kv.first]   = kv.second;
            cache_sig = g_sig_cache;
            cache_n = g_n_cache;
        }
    }

    for (auto& f : formats) {
        std::string url = f.has_cipher && !f.cipher_url.empty() ? f.cipher_url : f.url;

        if (f.has_cipher) {
            auto it = cache_sig.find(f.cipher_s);
            if (it == cache_sig.end()) {
                report.failed++;
                continue;
            }
            const std::string param = f.cipher_sp.empty() ? "signature" : f.cipher_sp;
            url = setQueryParam(url, param, it->second);
            report.sig_solved++;
        }

        if (!url.empty()) {
            std::string n = getQueryParam(url, "n");
            if (!n.empty()) {
                auto it = cache_n.find(n);
                if (it == cache_n.end()) {
                    // Cannot stream with an untransformed n: it is rate limited
                    // to a crawl, so drop the URL rather than hand it out.
                    report.failed++;
                    continue;
                }
                url = setQueryParam(url, "n", it->second);
                report.n_solved++;
            }
        }

        if (!pot.empty() && !url.empty()) {
            url = setQueryParam(url, "pot", pot);
            report.po_token_applied++;
        } else if (!url.empty()) {
            report.already_direct++;
        }

        f.url = url;
        f.has_cipher = false;
        f.cipher_s.clear();
        f.cipher_url.clear();
    }

    report.ok = report.failed == 0 || report.ok;
    report.player_version = PlayerJs::lastPlayerVersion();
    return report;
}

StreamResolveReport StreamResolver::resolveForVideo(std::vector<StreamFormat>& formats,
                                                    const std::string& video_id,
                                                    const std::string& pot) {
    bool needs_js = false;
    for (const auto& f : formats) {
        if (f.has_cipher) { needs_js = true; break; }
        if (!f.url.empty() && !getQueryParam(f.url, "n").empty()) { needs_js = true; break; }
    }
    if (!needs_js) {
        StreamResolveReport report;
        report.total = static_cast<int>(formats.size());
        report.already_direct = report.total;
        report.player_version = PlayerJs::lastPlayerVersion();
        if (!pot.empty()) {
            for (auto& f : formats) {
                if (!f.url.empty()) {
                    f.url = setQueryParam(f.url, "pot", pot);
                    report.po_token_applied++;
                }
            }
        }
        return report;
    }

    std::string err;
    std::string player_js = PlayerJs::fetch(video_id, &err);
    if (player_js.empty()) {
        StreamResolveReport report;
        report.ok = false;
        report.error = err.empty() ? "player script unavailable" : err;
        report.total = static_cast<int>(formats.size());
        return report;
    }
    return resolve(formats, player_js, pot);
}

} // namespace lby
