#pragma once
#include <string>
#include <vector>
#include "browse_extractor.hpp"

namespace lby {

// A page of a radio / mix playlist (playlist id starting with "RD").
//
// Mixes are not browseable: YouTube 400s a /browse for them and renders
// no playlist panel on the WEB watch page. The queue is delivered by
// /next (videoId + playlistId + playlistIndex) inside
// contents.twoColumnWatchNextResults.playlist.playlist, and each page is
// advanced with the watchEndpoint of the last item.
struct MixPlaylistPage {
    bool ok = false;
    std::string error;
    std::string playlist_id;
    std::string title;
    std::string owner_name;
    std::string current_video_id;
    int current_index = 0;
    bool is_infinite = false;
    std::vector<BrowseItem> items;

    bool has_next = false;
    std::string next_video_id;
    std::string next_params;
    int next_index = 0;

    std::string toJsonString() const;
};

class PlaylistExtractor {
public:
    static MixPlaylistPage parseMix(const std::string& raw_json);
};

} // namespace lby
