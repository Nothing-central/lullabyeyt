#include "url_builder.hpp"
#include <sstream>
#include <vector>

namespace lby {

static void splitUrl(const std::string& url, std::string& base_and_path, std::string& query, std::string& fragment) {
    size_t hash_pos = url.find('#');
    std::string no_frag = (hash_pos != std::string::npos) ? url.substr(0, hash_pos) : url;
    fragment = (hash_pos != std::string::npos) ? url.substr(hash_pos) : "";

    size_t q_pos = no_frag.find('?');
    if (q_pos != std::string::npos) {
        base_and_path = no_frag.substr(0, q_pos);
        query = no_frag.substr(q_pos + 1);
    } else {
        base_and_path = no_frag;
        query = "";
    }
}

static std::vector<std::pair<std::string, std::string>> parseQueryParams(const std::string& query) {
    std::vector<std::pair<std::string, std::string>> params;
    if (query.empty()) return params;

    std::stringstream ss(query);
    std::string token;
    while (std::getline(ss, token, '&')) {
        if (token.empty()) continue;
        size_t eq_pos = token.find('=');
        if (eq_pos != std::string::npos) {
            params.emplace_back(token.substr(0, eq_pos), token.substr(eq_pos + 1));
        } else {
            params.emplace_back(token, "");
        }
    }
    return params;
}

static std::string buildQueryString(const std::vector<std::pair<std::string, std::string>>& params) {
    std::string out;
    for (size_t i = 0; i < params.size(); ++i) {
        if (i > 0) out += "&";
        out += params[i].first;
        if (!params[i].second.empty()) {
            out += "=";
            out += params[i].second;
        }
    }
    return out;
}

std::string UrlBuilder::getQueryParam(const std::string& url, const std::string& param_name) {
    std::string base, query, frag;
    splitUrl(url, base, query, frag);
    auto params = parseQueryParams(query);
    for (const auto& kv : params) {
        if (kv.first == param_name) {
            return kv.second;
        }
    }
    return "";
}

std::string UrlBuilder::setQueryParam(const std::string& url, const std::string& key, const std::string& value) {
    std::string base, query, frag;
    splitUrl(url, base, query, frag);
    auto params = parseQueryParams(query);

    bool found = false;
    for (auto& kv : params) {
        if (kv.first == key) {
            kv.second = value;
            found = true;
            break;
        }
    }
    if (!found) {
        params.emplace_back(key, value);
    }

    std::string new_query = buildQueryString(params);
    std::string result = base;
    if (!new_query.empty()) {
        result += "?" + new_query;
    }
    result += frag;
    return result;
}

std::string UrlBuilder::removeQueryParam(const std::string& url, const std::string& key) {
    std::string base, query, frag;
    splitUrl(url, base, query, frag);
    auto params = parseQueryParams(query);

    std::vector<std::pair<std::string, std::string>> filtered;
    for (const auto& kv : params) {
        if (kv.first != key) {
            filtered.push_back(kv);
        }
    }

    std::string new_query = buildQueryString(filtered);
    std::string result = base;
    if (!new_query.empty()) {
        result += "?" + new_query;
    }
    result += frag;
    return result;
}

std::string UrlBuilder::transformNParam(const std::string& url, const NTokenTransformer& transformer) {
    std::string n_val = getQueryParam(url, "n");
    if (n_val.empty() || !transformer.hasRules()) {
        return url;
    }
    std::string transformed_n = transformer.transform(n_val);
    return setQueryParam(url, "n", transformed_n);
}

// ── YouTube URL parsing ──────────────────────────────────────

static std::string takeUntilDelimiter(const std::string& s, size_t start) {
    size_t end = s.find_first_of("?&#/", start);
    return (end == std::string::npos) ? s.substr(start) : s.substr(start, end - start);
}

std::string UrlBuilder::extractVideoId(const std::string& input) {
    if (input.empty()) return "";

    // A full URL always has a scheme, a slash or a query string.
    bool looks_like_url = input.find("://") != std::string::npos ||
                          input.find('/')   != std::string::npos ||
                          input.find('?')   != std::string::npos;

    std::string v = getQueryParam(input, "v");
    if (!v.empty()) return v;

    if (!looks_like_url) return input; // bare video id

    // Strip scheme
    std::string rest = input;
    size_t scheme = rest.find("://");
    if (scheme != std::string::npos) rest = rest.substr(scheme + 3);

    // youtu.be/<id>
    if (rest.rfind("youtu.be/", 0) == 0) {
        return takeUntilDelimiter(rest, 9);
    }

    // /shorts/<id>, /embed/<id>, /live/<id>, /v/<id>
    static const char* path_prefixes[] = { "/shorts/", "/embed/", "/live/", "/v/" };
    for (const char* prefix : path_prefixes) {
        size_t pos = rest.find(prefix);
        if (pos != std::string::npos) {
            return takeUntilDelimiter(rest, pos + std::string(prefix).size());
        }
    }

    return "";
}

std::string UrlBuilder::extractPlaylistId(const std::string& input) {
    if (input.empty()) return "";

    std::string list = getQueryParam(input, "list");
    if (!list.empty()) return list;

    bool looks_like_url = input.find("://") != std::string::npos ||
                          input.find('/')   != std::string::npos ||
                          input.find('?')   != std::string::npos;
    if (!looks_like_url) return input; // bare playlist id

    return "";
}

bool UrlBuilder::isMixPlaylist(const std::string& playlist_id) {
    return playlist_id.rfind("RD", 0) == 0;
}

std::string UrlBuilder::playlistBrowseId(const std::string& playlist_id) {
    if (playlist_id.rfind("VL", 0) == 0) return playlist_id;
    return std::string("VL") + playlist_id;
}

std::string UrlBuilder::buildFormatUrl(const std::string& server_abr_streaming_url,
                                     int itag,
                                     long long content_length,
                                     const NTokenTransformer* transformer) {
    if (server_abr_streaming_url.empty()) {
        return "";
    }

    // 1. Remove &sabr=1
    std::string url = removeQueryParam(server_abr_streaming_url, "sabr");

    // 2. Set or replace itag
    if (itag > 0) {
        url = setQueryParam(url, "itag", std::to_string(itag));
    }

    // 3. Add range if content_length is known
    if (content_length > 0) {
        std::string range_val = "0-" + std::to_string(content_length);
        url = setQueryParam(url, "range", range_val);
    }

    // 4. Transform n= if transformer is supplied and has rules
    if (transformer && transformer->hasRules()) {
        url = transformNParam(url, *transformer);
    }

    return url;
}

} // namespace lby
