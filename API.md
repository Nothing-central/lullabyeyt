# LullabyeYT — API Reference

> **Version:** see `config::CLIENT_VERSION`  
> **Namespace:** `lby::`  
> **Default HTTP port:** `7731` (loopback, `127.0.0.1`)

---

## Table of Contents

1. [Part 1 — C++ Library API](#part-1--c-library-api)
   - [Initialization](#initialization)
   - [Class: `Lullabye`](#class-lullabye)
   - [Struct: `SearchResult` / `SearchItem` / `Thumbnail`](#struct-searchresult--searchitem--thumbnail)
   - [Struct: `PlayerResult` / `VideoDetails` / `StreamFormat` / `CaptionTrack`](#struct-playerresult--videodetails--streamformat--captiontrack)
   - [Struct: `BrowseResult` / `BrowseItem`](#struct-browseresult--browseitem)
   - [Struct: `PlaylistPage` / `MixPlaylistPage`](#struct-playlistpage--mixplaylistpage)
   - [Struct: `ResolvedDownloadUrls`](#struct-resolveddownloadurls)
   - [Free functions](#free-functions)
   - [Error handling pattern](#error-handling-pattern)
   - [Thread safety](#thread-safety)
2. [Part 2 — HTTP Web Service API](#part-2--http-web-service-api)
   - [Response envelope](#response-envelope)
   - [Route index](#route-index)
   - [GET /status](#get-status)
   - [GET /api/search](#get-apisearch)
   - [GET /api/video/{videoId}](#get-apivideovideoid)
   - [GET /api/streams/{videoId}](#get-apistreamsvideoid)
   - [GET /api/stream/{videoId}](#get-apistreamvideoid)
   - [GET /api/download/{videoId}](#get-apidownloadvideoid)
   - [GET /api/tasks](#get-apitasks)
   - [GET /api/tasks/{taskId}](#get-apitaskstaskid)
   - [GET /api/home](#get-apihome)
   - [GET /api/trending](#get-apitrending)
   - [GET /api/shorts](#get-apishorts)
   - [GET /api/shorts/{videoId}](#get-apishortsshortsvideoid)
   - [GET /api/shorts/{videoId}/download](#get-apishortsshortsvideoiddownload)
   - [GET /api/playlist](#get-apiplaylist)
   - [GET /api/playlist/download](#get-apiplaylistdownload)
   - [GET /api/playlist/{playlistId}](#get-apiplaylistplaylistid)
   - [GET /api/channel/{channelId}](#get-apichannelchannelid)
   - [GET /api/captions/{videoId}](#get-apicaptionsvideoid)
3. [Part 3 — C API (JNI & Windows DLL)](#part-3--c-api-jni--windows-dll)
   - [Memory ownership model](#memory-ownership-model)
   - [C function reference](#c-function-reference)
   - [Android JNI bindings](#android-jni-bindings)
4. [Part 4 — JSON Response Structures](#part-4--json-response-structures)
   - [Video / stream info](#video--stream-info)
   - [Search results](#search-results)
   - [Browse / feed results](#browse--feed-results)
   - [Playlist page](#playlist-page)
   - [Download URLs](#download-urls)
   - [Download task status](#download-task-status)
   - [JS challenge solver result](#js-challenge-solver-result)

---

## Part 1 — C++ Library API

### Initialization

Include the main header and link against `liblullabyeyt`:

```cpp
#include "main/lullabye.hpp"

int main() {
    lby::Lullabye lib;

    // Minimal init — uses compiled-in defaults from config.hpp
    lib.init();

    // Or pass a JSON config string to override behaviour at runtime:
    lib.init(R"({
        "clientVersion":  "2.20240101.00.00",
        "visitorData":    "CgtBQkNERUZHSElK",
        "poToken":        "MnSuGM...",
        "playerCacheDir": "/var/cache/lullabye/player",
        "nTokenRules":    []
    })");

    // Optional: set a PO token for googlevideo URLs
    lib.setPoToken("MnSuGM...");

    // ── Use the API ────────────────────────────────────────
    lby::SearchResult sr = lib.search("lofi hip hop");
    if (sr.ok) {
        for (const auto& item : sr.items) {
            printf("[%s] %s\n", item.id.c_str(), item.title.c_str());
        }
    }
}
```

---

### Class: `Lullabye`

**Header:** `main/lullabye.hpp`  
**Namespace:** `lby`

The central orchestrator. One instance per process is typical; it owns an `InnerTubeClient`, an `NTokenTransformer`, and a `po_token_` string. It is **not** internally thread-safe — see [Thread safety](#thread-safety).

#### Constructor / Destructor

```cpp
Lullabye();   // default-constructs all subsystems; does NOT call init()
~Lullabye();  // default destructor; stops nothing — the HTTP server is a separate object
```

---

#### `init()`

```cpp
bool init(const std::string& config_json = "");
```

Applies runtime configuration. Safe to call multiple times; each call overwrites previously set values. Calling with an empty string is a no-op and returns `true`.

| JSON key | Type | Description |
|---|---|---|
| `clientVersion` | string | Overrides the compiled-in InnerTube client version |
| `visitorData` | string | Pre-minted `X-Goog-Visitor-Id` / `visitorData` from a real session |
| `poToken` | string | PO token (GVS) appended to every resolved `googlevideo.com` URL |
| `playerCacheDir` | string | Directory where `base.js` player scripts are cached by version hash |
| `nTokenRules` | string \| object | Precomputed n-token transform rules (avoids a JS run) |

**Returns:** `true` on success, `false` if the JSON is malformed.

---

#### `search()`

```cpp
SearchResult search(const std::string& query,
                    const std::string& continuation = "");
```

Issues an InnerTube `/search` POST with the WEB client identity.

| Parameter | Type | Description |
|---|---|---|
| `query` | string | Search query text |
| `continuation` | string | Continuation token from a previous `SearchResult::continuation_token`; pass empty for the first page |

**Returns:** [`SearchResult`](#struct-searchresult--searchitem--thumbnail)

---

#### `searchChannel()`

```cpp
SearchResult searchChannel(const std::string& channel_id,
                           const std::string& query,
                           const std::string& continuation = "");
```

Restricts the search to a single channel using the browse search tab (`EgZzZWFyY2g=` params). Items that don't carry a channel ID are back-filled with `channel_id`.

| Parameter | Type | Description |
|---|---|---|
| `channel_id` | string | UC-prefixed channel ID |
| `query` | string | Search query text |
| `continuation` | string | Pagination token |

**Returns:** [`SearchResult`](#struct-searchresult--searchitem--thumbnail)

---

#### `getVideo()`

```cpp
PlayerResult getVideo(const std::string& video_id);
```

Fetches full video metadata and all stream formats. Internally this performs a **three-client merge** (identical to yt-dlp's strategy):

1. **WEB** — metadata + initial stream list
2. **IOS** — directly downloadable URLs (preferred for all formats); overrides WEB streams
3. **ANDROID** — adds the progressive muxed itag 18 stream if not already present

After merging, `signatureCipher` URLs are decoded and n-param throttling tokens are rewritten using the cached player JS (QuickJS). Formats that arrive without a URL (SABR mode) are reconstructed from `server_abr_streaming_url`.

| Parameter | Type | Description |
|---|---|---|
| `video_id` | string | 11-character YouTube video ID |

**Returns:** [`PlayerResult`](#struct-playerresult--videodetails--streamformat--captiontrack)

> [!NOTE]
> Live streams and age-restricted content are not supported yet. `playability_status` will reflect the reason.

---

#### `getStreams()`

```cpp
std::string getStreams(const std::string& video_id,
                       const std::string& po_token = "");
```

Calls `getVideo()` and serialises the result as a compact JSON string with an attached JS-challenge resolution report. Useful for inspecting exactly what the solver did to each format URL.

| Parameter | Type | Description |
|---|---|---|
| `video_id` | string | 11-character video ID |
| `po_token` | string | Override PO token for this call only |

**Returns:** JSON string — see [Video / stream info](#video--stream-info).

---

#### `getDownloadUrls()`

```cpp
ResolvedDownloadUrls getDownloadUrls(const std::string& video_id,
                                     int preferred_itag = 0,
                                     const std::string& quality = "1080p");
```

Convenience wrapper: calls `getVideo()` then `FormatPicker::pickDownloadPair()` to select the best separate video+audio pair for the requested quality. For progressive (muxed) streams the returned `audio_url` is empty.

| Parameter | Type | Description |
|---|---|---|
| `video_id` | string | 11-character video ID |
| `preferred_itag` | int | Force a specific itag (0 = auto) |
| `quality` | string | Quality hint: `"2160p"`, `"1440p"`, `"1080p"`, `"720p"`, `"480p"`, `"360p"`, `"240p"`, `"144p"` |

**Returns:** [`ResolvedDownloadUrls`](#struct-resolveddownloadurls)

---

#### `getHome()`

```cpp
BrowseResult getHome(const std::string& continuation = "");
```

Fetches the YouTube home feed via `/browse` with browse ID `FEwhat_to_watch`. If the first request returns an empty feed (no `visitorData`), the client automatically refreshes its visitor ID and retries once.

**Returns:** [`BrowseResult`](#struct-browseresult--browseitem)

---

#### `getTrending()`

```cpp
BrowseResult getTrending(const std::string& continuation = "");
```

Fetches the YouTube trending feed (`FEtrending`).

**Returns:** [`BrowseResult`](#struct-browseresult--browseitem)

---

#### `getPlaylist()`

```cpp
BrowseResult getPlaylist(const std::string& playlist_id,
                         const std::string& continuation = "");
```

Fetches one page of a standard playlist (`PL…`, `UU…`, `OLAK…`) via `/browse` with the `VL`-prefixed browse ID. Does not handle RD-mix playlists — use `getPlaylistUrl()` for those.

**Returns:** [`BrowseResult`](#struct-browseresult--browseitem)

---

#### `getChannel()`

```cpp
BrowseResult getChannel(const std::string& channel_id,
                        const std::string& continuation = "");
```

Fetches the videos tab of a channel (`UC…`).

**Returns:** [`BrowseResult`](#struct-browseresult--browseitem)

---

#### `getShorts()`

```cpp
BrowseResult getShorts(const std::string& channel_id,
                       const std::string& continuation = "");
```

Fetches the Shorts tab of a channel (browse params `EgZzaG9ydHPyBgUKA5oBAA==`). Every item in the returned result has `is_short = true` and `type = "short"`.

**Returns:** [`BrowseResult`](#struct-browseresult--browseitem)

---

#### `getPlaylistUrl()`

```cpp
PlaylistPage getPlaylistUrl(const std::string& url_or_id,
                            const std::string& page = "",
                            const std::string& video_id = "");
```

Universal playlist resolver. Accepts:
- A full watch URL: `https://www.youtube.com/watch?v=...&list=PLxxxx`
- A playlist URL: `https://www.youtube.com/playlist?list=PLxxxx`
- A bare playlist ID: `PLxxxx`, `RDxxxx`
- A radio/mix URL containing an `RD`-prefixed list ID

For regular playlists, `page` is a continuation token. For mixes (RD-prefix), `page` is the opaque token returned by `PlaylistPage::densePage()` — the format is `mix|<videoId>|<index>|<params>`.

| Parameter | Type | Description |
|---|---|---|
| `url_or_id` | string | URL or playlist ID |
| `page` | string | Pagination token from previous `PlaylistPage::densePage()` |
| `video_id` | string | Seed video ID for mix playlists |

**Returns:** [`PlaylistPage`](#struct-playlistpage--mixplaylistpage)

---

#### `downloadPlaylist()`

```cpp
std::string downloadPlaylist(const std::string& url_or_id,
                             const std::string& quality = "720p",
                             const std::string& out_dir = "./downloads",
                             int max_items = 0,
                             bool enqueue = true,
                             const std::string& start_page = "");
```

Iterates every page of a playlist (up to 40 pages), resolves download URLs for each video, and optionally enqueues them in `DownloadManager`. Returns a JSON summary string.

| Parameter | Type | Description |
|---|---|---|
| `url_or_id` | string | URL or playlist ID |
| `quality` | string | Quality hint for format selection |
| `out_dir` | string | Local directory for downloaded files |
| `max_items` | int | Maximum videos to process (0 = all; mixes default-cap at 50) |
| `enqueue` | bool | `true` → start downloads; `false` → dry-run (resolve URLs only) |
| `start_page` | string | Resume from a specific page token |

**Returns:** JSON summary string — see [Playlist page](#playlist-page).

---

#### `getCaptions()`

```cpp
std::string getCaptions(const std::string& video_id,
                        const std::string& lang_code = "en",
                        const std::string& format = "srt");
```

Fetches subtitles for a video. First tries an exact language-code match, then a prefix match, then falls back to the first available track.

| Parameter | Type | Description |
|---|---|---|
| `video_id` | string | 11-character video ID |
| `lang_code` | string | BCP-47 language code, e.g. `"en"`, `"fr"`, `"zh-Hans"` |
| `format` | string | `"srt"` (default), `"vtt"`, `"json3"` / `"raw"` |

**Returns:** Caption text in the requested format, or empty string if not available.

---

#### `setPoToken()`

```cpp
void setPoToken(const std::string& pot);
```

Sets the GVS PO token that is appended to every resolved `googlevideo.com` URL. Can also be set through `init()`. Overriding it here takes effect for all subsequent calls.

---

#### Subsystem accessors

```cpp
InnerTubeClient& client();        // access to the raw InnerTube HTTP client
NTokenTransformer& transformer(); // access to the n-token transformer
```

These expose the underlying subsystems for advanced users who need to call InnerTube endpoints directly or manage n-token rules manually.

---

### Struct: `SearchResult` / `SearchItem` / `Thumbnail`

**Header:** `extrators/search_extractor.hpp`

#### `Thumbnail`

| Field | Type | Description | Example |
|---|---|---|---|
| `url` | `string` | Full HTTPS URL to the thumbnail image | `"https://i.ytimg.com/vi/dQw4w9WgXcQ/hqdefault.jpg"` |
| `width` | `int` | Pixel width (may be 0 if not provided) | `480` |
| `height` | `int` | Pixel height | `360` |

#### `SearchItem`

| Field | Type | Description | Example |
|---|---|---|---|
| `id` | `string` | Video or playlist ID | `"dQw4w9WgXcQ"` |
| `title` | `string` | Video or playlist title | `"Never Gonna Give You Up"` |
| `type` | `string` | `"video"` or `"playlist"` | `"video"` |
| `channel_name` | `string` | Channel display name | `"Rick Astley"` |
| `channel_id` | `string` | UC-prefixed channel ID | `"UCuAXFkgsw1L7xaCfnd5JJOw"` |
| `duration_text` | `string` | Human-readable duration | `"3:33"` |
| `view_count_text` | `string` | Human-readable view count | `"1.5B views"` |
| `thumbnails` | `vector<Thumbnail>` | All available thumbnail sizes | — |
| `best_thumbnail_url` | `string` | URL of the highest-resolution available thumbnail | `"https://i.ytimg.com/vi/…/maxresdefault.jpg"` |

#### `SearchResult`

| Field | Type | Description |
|---|---|---|
| `ok` | `bool` | `true` if the request succeeded |
| `error` | `string` | Error message if `ok == false` |
| `estimated_results` | `string` | YouTube's estimated result count (string; may be `""`) |
| `continuation_token` | `string` | Pass to next `search()` call to load the next page; empty on last page |
| `items` | `vector<SearchItem>` | Search result items |

**`toJsonString()`** — returns a compact JSON string following the envelope format described in [Part 4](#part-4--json-response-structures).

---

### Struct: `PlayerResult` / `VideoDetails` / `StreamFormat` / `CaptionTrack`

**Header:** `extrators/player_extractor.hpp`

#### `CaptionTrack`

| Field | Type | Description | Example |
|---|---|---|---|
| `base_url` | `string` | Caption fetch URL (append `&fmt=srt` etc.) | `"https://www.youtube.com/api/timedtext?…"` |
| `language_code` | `string` | BCP-47 code | `"en"` |
| `name` | `string` | Display name | `"English"` |
| `kind` | `string` | `"asr"` for auto-generated, `""` for manual | `"asr"` |

#### `VideoDetails`

| Field | Type | Description | Example |
|---|---|---|---|
| `video_id` | `string` | 11-character ID | `"dQw4w9WgXcQ"` |
| `title` | `string` | Video title | `"Never Gonna Give You Up"` |
| `length_seconds` | `long long` | Duration in seconds | `212` |
| `author` | `string` | Channel name | `"Rick Astley"` |
| `channel_id` | `string` | UC-prefixed channel ID | `"UCuAXFkgsw1L7xaCfnd5JJOw"` |
| `view_count` | `long long` | View count | `1500000000` |
| `is_private` | `bool` | Whether the video is private | `false` |
| `is_live` | `bool` | Whether the video is a live stream | `false` |
| `description` | `string` | Full video description | `"The classic…"` |
| `category` | `string` | YouTube category | `"Music"` |
| `publish_date` | `string` | ISO 8601 publish date | `"2009-10-25"` |
| `is_short` | `bool` | Whether YouTube classified the video as a Short | `false` |
| `thumbnails` | `vector<Thumbnail>` | All thumbnail variants | — |
| `best_thumbnail_url` | `string` | Highest-resolution thumbnail URL | — |

#### `StreamFormat`

| Field | Type | Description | Example |
|---|---|---|---|
| `itag` | `int` | YouTube itag identifier | `137`, `140`, `18` |
| `mime_type` | `string` | MIME type including codec string | `"video/mp4; codecs=\"avc1.640028\""` |
| `bitrate` | `long long` | Peak bitrate in bps | `4000000` |
| `average_bitrate` | `long long` | Average bitrate in bps | `3200000` |
| `width` | `int` | Video width px (0 for audio-only) | `1920` |
| `height` | `int` | Video height px (0 for audio-only) | `1080` |
| `fps` | `int` | Frame rate (0 for audio-only) | `30` |
| `quality` | `string` | Quality label string | `"hd1080"` |
| `quality_label` | `string` | Human-readable quality label | `"1080p"` |
| `content_length` | `long long` | File size in bytes (0 if unknown) | `123456789` |
| `approx_duration_ms` | `long long` | Approximate duration in milliseconds | `212004` |
| `audio_sample_rate` | `int` | Audio sample rate Hz (0 for video-only) | `44100` |
| `audio_channels` | `int` | Number of audio channels | `2` |
| `is_audio` | `bool` | Audio-only adaptive format | `false` |
| `is_video` | `bool` | Video-only adaptive format | `true` |
| `is_muxed` | `bool` | Progressive format with both video + audio | `false` |
| `url` | `string` | Fully resolved, unthrottled direct URL | `"https://rr3---sn-…googlevideo.com/…"` |
| `has_cipher` | `bool` | Whether this format required signatureCipher decoding | `true` |
| `cipher_s` | `string` | Encrypted signature (internal; already applied to `url`) | — |
| `cipher_sp` | `string` | Query param the decoded signature goes into | — |
| `cipher_url` | `string` | Base URL from the cipher object | — |

#### `PlayerResult`

| Field | Type | Description |
|---|---|---|
| `ok` | `bool` | `true` if the fetch + resolution succeeded |
| `error` | `string` | Error message if `ok == false` |
| `playability_status` | `string` | YouTube playability status: `"OK"`, `"UNPLAYABLE"`, `"LOGIN_REQUIRED"`, etc. |
| `playability_reason` | `string` | Human-readable reason if not `"OK"` |
| `resolve_warning` | `string` | Non-fatal warning if JS challenge solving partially failed |
| `details` | `VideoDetails` | Video metadata |
| `expires_in_seconds` | `long long` | Seconds until the stream URLs expire |
| `server_abr_streaming_url` | `string` | SABR base URL (internal; used to reconstruct format URLs) |
| `adaptive_formats` | `vector<StreamFormat>` | All adaptive format streams (video-only + audio-only) |
| `captions` | `vector<CaptionTrack>` | Available subtitle tracks |

**`toJsonString()`** — see [Video / stream info JSON](#video--stream-info).

---

### Struct: `BrowseResult` / `BrowseItem`

**Header:** `extrators/browse_extractor.hpp`

#### `BrowseItem`

| Field | Type | Description | Example |
|---|---|---|---|
| `id` | `string` | Video / playlist / channel ID | `"dQw4w9WgXcQ"` |
| `title` | `string` | Display title | `"Never Gonna Give You Up"` |
| `type` | `string` | `"video"`, `"short"`, `"playlist"`, `"channel"` | `"video"` |
| `channel_name` | `string` | Channel display name | `"Rick Astley"` |
| `channel_id` | `string` | UC-prefixed channel ID | `"UCuAXFkgsw1L7xaCfnd5JJOw"` |
| `duration_text` | `string` | Human-readable duration | `"3:33"` |
| `view_count_text` | `string` | Human-readable view count | `"1.5B views"` |
| `publish_time_text` | `string` | Relative publish time | `"15 years ago"` |
| `thumbnails` | `vector<Thumbnail>` | All thumbnail variants | — |
| `best_thumbnail_url` | `string` | Highest-resolution thumbnail URL | — |
| `is_short` | `bool` | YouTube Shorts classification | `false` |

#### `BrowseResult`

| Field | Type | Description |
|---|---|---|
| `ok` | `bool` | `true` if the fetch succeeded |
| `error` | `string` | Error message if `ok == false` |
| `title` | `string` | Feed / channel / playlist title |
| `description` | `string` | Description (non-empty for channel/playlist pages) |
| `header_avatar_url` | `string` | Channel avatar URL (non-empty for channel pages) |
| `continuation_token` | `string` | Pass to the next browse call to load the next page |
| `items` | `vector<BrowseItem>` | Feed items |

---

### Struct: `PlaylistPage` / `MixPlaylistPage`

**Headers:** `main/lullabye.hpp` / `extrators/playlist_extractor.hpp`

#### `PlaylistPage`

Returned by `Lullabye::getPlaylistUrl()`. Covers both regular playlists and RD-mix playlists.

| Field | Type | Description |
|---|---|---|
| `ok` | `bool` | `true` on success |
| `error` | `string` | Error message if `ok == false` |
| `url` | `string` | Original URL passed into the call |
| `playlist_id` | `string` | Canonical playlist ID (without VL prefix) |
| `title` | `string` | Playlist title |
| `video_id` | `string` | Seed/anchor video ID |
| `index` | `int` | Current video index within the playlist |
| `is_mix` | `bool` | Whether this is a radio/mix (RD) playlist |
| `continuation_token` | `string` | Continuation token (regular playlists only) |
| `has_next` | `bool` | Whether more items are available |
| `next_video_id` | `string` | Video ID for the next mix page (mix only) |
| `next_params` | `string` | Params for the next mix page (mix only) |
| `next_index` | `int` | Index for the next mix page (mix only) |
| `items` | `vector<BrowseItem>` | Videos in this page |

**`densePage()`** — returns an opaque pagination token. For regular playlists this is `continuation_token`. For mixes it encodes as `mix|<videoId>|<index>|<params>`. Pass this to the `page` parameter of the next `getPlaylistUrl()` call.

**`toJsonString()`** — see [Playlist page JSON](#playlist-page).

#### `MixPlaylistPage`

Internal struct returned by `PlaylistExtractor::parseMix()`. Exposed indirectly via `PlaylistPage`.

| Field | Type | Description |
|---|---|---|
| `ok` | `bool` | Parse success |
| `error` | `string` | Error message |
| `playlist_id` | `string` | RD-prefixed playlist ID |
| `title` | `string` | Mix title |
| `owner_name` | `string` | Mix owner name |
| `current_video_id` | `string` | The video this page is anchored on |
| `current_index` | `int` | Current position in the mix |
| `is_infinite` | `bool` | Whether the mix is effectively endless |
| `items` | `vector<BrowseItem>` | Videos in this page |
| `has_next` | `bool` | More pages available |
| `next_video_id` | `string` | Video ID for the next page |
| `next_params` | `string` | Params for the next page |
| `next_index` | `int` | Index for the next page |

---

### Struct: `ResolvedDownloadUrls`

**Header:** `main/lullabye.hpp`

| Field | Type | Description | Example |
|---|---|---|---|
| `ok` | `bool` | `true` on success | `true` |
| `error` | `string` | Error message if `ok == false` | — |
| `video_id` | `string` | Video ID | `"dQw4w9WgXcQ"` |
| `title` | `string` | Video title | `"Never Gonna Give You Up"` |
| `video_url` | `string` | Direct download URL for the video-only stream | `"https://rr3---sn…googlevideo.com/…"` |
| `audio_url` | `string` | Direct download URL for the audio-only stream (empty for muxed) | `"https://rr3---sn…googlevideo.com/…"` |
| `video_itag` | `int` | itag of the selected video format | `137` |
| `audio_itag` | `int` | itag of the selected audio format (0 for muxed) | `140` |
| `video_content_length` | `int64_t` | Exact video file size in bytes | `245678901` |
| `audio_content_length` | `int64_t` | Exact audio file size in bytes | `4567890` |
| `expires_in_seconds` | `int64_t` | Seconds until these URLs expire | `21600` |

**`toJsonString()`** — see [Download URLs JSON](#download-urls).

---

### Free functions

**Header:** `main/lullabye.hpp`

```cpp
// Turn a video title into a filesystem-safe base name.
// Strips path separators, control chars, reserved chars.
// Collapses whitespace runs. Caps at max_len bytes without splitting UTF-8.
// Returns empty string if nothing survives.
std::string sanitizeFilename(const std::string& name, size_t max_len = 120);

// Build a full output file path:
//   <out_dir>/<title>_<kind>_<itag>.<ext>
// Falls back to video_id if title is empty.
// Appends " [video_id]" if the path already exists.
std::string downloadFilePath(const std::string& out_dir,
                             const std::string& title,
                             const std::string& video_id,
                             const std::string& kind,   // "video" or "audio"
                             int itag,
                             const std::string& ext);   // "mp4" or "m4a"
```

---

### Error handling pattern

Every result struct follows the same `ok` / `error` convention:

```cpp
lby::PlayerResult pr = lib.getVideo("dQw4w9WgXcQ");
if (!pr.ok) {
    fprintf(stderr, "Error: %s\n", pr.error.c_str());
    // pr.playability_status may give more detail
    return 1;
}
// pr.ok == true: use pr.details, pr.adaptive_formats, pr.captions
```

The library **never throws exceptions** across the public API surface. All errors are returned through the `ok`/`error` fields.

---

### Thread safety

| Scenario | Safety |
|---|---|
| Multiple `Lullabye` instances in separate threads | ✅ Safe |
| Sharing one `Lullabye` instance across threads | ❌ **Not safe** — no internal locking |
| `DownloadManager::instance()` | ✅ Thread-safe singleton |
| `HttpServer` calling `Lullabye` methods | ✅ Safe if `HttpServer` is the only caller (cpp-httplib is single-thread dispatched per route by default) |
| C API (JNI/DLL) | ✅ Protected by a global `std::mutex` (`g_lullabye_mtx`) |

If you need concurrent extraction, create one `Lullabye` instance per thread.

---

## Part 2 — HTTP Web Service API

### Response envelope

Every endpoint returns JSON with this outer shape:

```json
{
  "ok":    true,
  "data":  { ... },
  "error": null
}
```

On error:

```json
{
  "ok":    false,
  "data":  null,
  "error": "Human-readable error message"
}
```

CORS headers `Access-Control-Allow-Origin: *` are set on every response. All endpoints support OPTIONS pre-flight.

---

### Route index

| Method | Path | Description |
|---|---|---|
| `GET` | `/status` | Health check |
| `GET` | `/api/search` | Search videos/playlists |
| `GET` | `/api/video/{videoId}` | Video metadata + streams |
| `GET` | `/api/streams/{videoId}` | Full stream info with JS resolution report |
| `GET` | `/api/stream/{videoId}` | Stream redirect (307) |
| `GET` | `/api/download/{videoId}` | Resolved download URLs |
| `GET` | `/api/tasks` | All download tasks |
| `GET` | `/api/tasks/{taskId}` | Single task status |
| `GET` | `/api/home` | Home feed |
| `GET` | `/api/trending` | Trending feed |
| `GET` | `/api/shorts` | Channel Shorts tab |
| `GET` | `/api/shorts/{videoId}` | Short video metadata |
| `GET` | `/api/shorts/{videoId}/download` | Short download URLs |
| `GET` | `/api/playlist` | Resolve playlist URL (paginated) |
| `GET` | `/api/playlist/download` | Download/resolve whole playlist |
| `GET` | `/api/playlist/{playlistId}` | Browse playlist by ID |
| `GET` | `/api/channel/{channelId}` | Channel videos tab |
| `GET` | `/api/captions/{videoId}` | Subtitles (SRT/VTT/JSON3) |

---

### GET /status

Health check. No parameters.

**Response:**
```json
{
  "ok": true,
  "data": {
    "service":   "LullabyeYT",
    "status":    "online",
    "version":   "2.20240101.00.00",
    "downloads": 3
  },
  "error": null
}
```

**curl:**
```sh
curl http://127.0.0.1:7731/status
```

---

### GET /api/search

Search for videos and playlists.

**Query parameters:**

| Parameter | Required | Description |
|---|---|---|
| `q` | Required* | Search query |
| `page` | No | Continuation token from a previous response's `nextPageToken` |
| `channel` / `channelId` | No | Restrict search to this UC-prefixed channel ID |

*`q` may be omitted if `page` is provided (continuation-only request).

**curl:**
```sh
# First page
curl "http://127.0.0.1:7731/api/search?q=lofi+hip+hop"

# Next page
curl "http://127.0.0.1:7731/api/search?q=lofi+hip+hop&page=CBQQABiiBg%3D%3D"

# Within a channel
curl "http://127.0.0.1:7731/api/search?q=remix&channel=UCxxxxxx"
```

**Response `data`:**
```json
{
  "estimatedResults": "1230000",
  "nextPageToken":    "CBQQABiiBg==",
  "results": [
    {
      "type":      "video",
      "id":        "jfKfPfyJRdk",
      "title":     "lofi hip hop radio 📚",
      "thumbnail": "https://i.ytimg.com/vi/jfKfPfyJRdk/maxresdefault.jpg",
      "duration":  "LIVE",
      "channel":   "Lofi Girl",
      "channelId": "UCSJ4gkVC6NrvII8umztf0Ow",
      "viewCount": "123M views"
    }
  ]
}
```

---

### GET /api/video/{videoId}

Full video metadata including all stream formats and caption tracks.

**Path:** `/api/video/{videoId}` — `videoId` must match `[a-zA-Z0-9_-]+`

**curl:**
```sh
curl http://127.0.0.1:7731/api/video/dQw4w9WgXcQ
```

**Response `data`:**
```json
{
  "id":          "dQw4w9WgXcQ",
  "title":       "Never Gonna Give You Up",
  "author":      "Rick Astley",
  "channelId":   "UCuAXFkgsw1L7xaCfnd5JJOw",
  "duration":    212,
  "viewCount":   1500000000,
  "category":    "Music",
  "publishDate": "2009-10-25",
  "description": "The official video for "Never Gonna Give You Up"…",
  "isLive":      false,
  "isPrivate":   false,
  "thumbnails": [
    { "url": "https://i.ytimg.com/vi/dQw4w9WgXcQ/maxresdefault.jpg", "width": 1280, "height": 720 },
    { "url": "https://i.ytimg.com/vi/dQw4w9WgXcQ/hqdefault.jpg",    "width": 480,  "height": 360 }
  ],
  "streams": [
    {
      "itag":          137,
      "mimeType":      "video/mp4; codecs=\"avc1.640028\"",
      "bitrate":       4000000,
      "width":         1920,
      "height":        1080,
      "quality":       "1080p",
      "contentLength": 245678901,
      "url":           "https://rr3---sn-…googlevideo.com/…",
      "isAudio":       false,
      "isVideo":       true
    },
    {
      "itag":          140,
      "mimeType":      "audio/mp4; codecs=\"mp4a.40.2\"",
      "bitrate":       128000,
      "quality":       "tiny",
      "contentLength": 4567890,
      "url":           "https://rr3---sn-…googlevideo.com/…",
      "isAudio":       true,
      "isVideo":       false
    }
  ],
  "captions": [
    { "lang": "en", "name": "English",  "kind": "asr" },
    { "lang": "fr", "name": "French",   "kind": ""    }
  ]
}
```

---

### GET /api/streams/{videoId}

Returns all formats with the full JS-challenge resolution report attached. Useful for debugging sig/n/poToken application.

**Query parameters:**

| Parameter | Required | Description |
|---|---|---|
| `pot` | No | PO token override for this request |

**curl:**
```sh
curl "http://127.0.0.1:7731/api/streams/dQw4w9WgXcQ?pot=MnSuGM..."
```

> [!NOTE]
> This endpoint returns the raw JSON from `Lullabye::getStreams()` directly — it is **not** wrapped in the standard `{"ok":…,"data":…}` envelope. The `ok` field is at the top level of the response body.

**Response:**
```json
{
  "ok":               true,
  "videoId":          "dQw4w9WgXcQ",
  "title":            "Never Gonna Give You Up",
  "playabilityStatus":"OK",
  "resolution": {
    "ok":             true,
    "playerVersion":  "a1b2c3d4",
    "total":          18,
    "sigSolved":      5,
    "nSolved":        18,
    "poTokenApplied": true,
    "failed":         0
  },
  "formats": [
    {
      "itag":          137,
      "mimeType":      "video/mp4; codecs=\"avc1.640028\"",
      "bitrate":       4000000,
      "width":         1920,
      "height":        1080,
      "qualityLabel":  "1080p",
      "contentLength": 245678901,
      "isAudio":       false,
      "isVideo":       true,
      "isMuxed":       false,
      "url":           "https://rr3---sn-…googlevideo.com/…"
    }
  ]
}
```

---

### GET /api/stream/{videoId}

Issues a **307 Temporary Redirect** directly to the stream URL. Useful for media players that can follow redirects.

**Query parameters:**

| Parameter | Required | Description |
|---|---|---|
| `itag` | No | Force a specific itag; defaults to best available video, then best audio |

**curl:**
```sh
# Play in mpv
mpv "http://127.0.0.1:7731/api/stream/dQw4w9WgXcQ?itag=137"

# Redirect target
curl -L "http://127.0.0.1:7731/api/stream/dQw4w9WgXcQ"
```

**Response:** `307 Temporary Redirect` → `Location: https://rr3---sn-…googlevideo.com/…`

---

### GET /api/download/{videoId}

Returns resolved direct download URLs for separate video + audio tracks. Optionally triggers a local background download via `DownloadManager`.

**Query parameters:**

| Parameter | Required | Description |
|---|---|---|
| `quality` | No | Quality hint: `1080p`, `720p`, `480p`, etc. (default: `1080p`) |
| `itag` | No | Force a specific itag |
| `download` / `start` | No | If present (any value), enqueue a background download |
| `dir` | No | Output directory when `download` is set (default: `./downloads`) |

**curl:**
```sh
# Get URLs only
curl "http://127.0.0.1:7731/api/download/dQw4w9WgXcQ?quality=720p"

# Get URLs and start background download
curl "http://127.0.0.1:7731/api/download/dQw4w9WgXcQ?quality=1080p&download=1&dir=/tmp/yt"
```

**Response `data`:**
```json
{
  "videoId":    "dQw4w9WgXcQ",
  "title":      "Never Gonna Give You Up",
  "downloadId": "dl_dQw4w9WgXcQ",
  "videoUrl":   "https://rr3---sn-…googlevideo.com/…",
  "audioUrl":   "https://rr3---sn-…googlevideo.com/…",
  "videoItag":  137,
  "audioItag":  140,
  "expiresIn":  21600,
  "contentLength": {
    "video": 245678901,
    "audio": 4567890
  },
  "tasks": {
    "videoTaskId": "task_abc123",
    "videoFile":   "/tmp/yt/Never Gonna Give You Up_video_137.mp4",
    "audioTaskId": "task_def456",
    "audioFile":   "/tmp/yt/Never Gonna Give You Up_audio_140.m4a"
  }
}
```

> [!NOTE]
> `tasks` is only present when `download` or `start` is in the query string.

---

### GET /api/tasks

Returns all current download tasks managed by `DownloadManager`.

**curl:**
```sh
curl http://127.0.0.1:7731/api/tasks
```

**Response `data`:** Array of task objects — see [Download task status JSON](#download-task-status).

---

### GET /api/tasks/{taskId}

Returns the status of a single download task.

**Path:** `/api/tasks/{taskId}`

**curl:**
```sh
curl http://127.0.0.1:7731/api/tasks/task_abc123
```

**Response `data`:**
```json
{
  "taskId":            "task_abc123",
  "videoId":           "dQw4w9WgXcQ",
  "destPath":          "/tmp/yt/Never Gonna Give You Up_video_137.mp4",
  "itag":              137,
  "bytesDownloaded":   52428800,
  "totalBytes":        245678901,
  "speedBytesPerSec":  5242880,
  "progressPercentage":21.3,
  "status":            "DOWNLOADING"
}
```

---

### GET /api/home

Fetches the YouTube home feed. On the first call without `visitorData` configured, the client auto-refreshes its visitor ID and retries.

**Query parameters:**

| Parameter | Required | Description |
|---|---|---|
| `page` | No | Continuation token |

**curl:**
```sh
curl http://127.0.0.1:7731/api/home
curl "http://127.0.0.1:7731/api/home?page=CBQQABiiBg%3D%3D"
```

**Response `data`:**
```json
{
  "title":         "",
  "nextPageToken": "CBQQABiiBg==",
  "items": [
    {
      "id":        "dQw4w9WgXcQ",
      "title":     "Never Gonna Give You Up",
      "type":      "video",
      "channel":   "Rick Astley",
      "duration":  "3:33",
      "viewCount": "1.5B views",
      "thumbnail": "https://i.ytimg.com/vi/dQw4w9WgXcQ/maxresdefault.jpg"
    }
  ]
}
```

---

### GET /api/trending

Fetches the YouTube trending feed.

**Query parameters:**

| Parameter | Required | Description |
|---|---|---|
| `page` | No | Continuation token |

**curl:**
```sh
curl http://127.0.0.1:7731/api/trending
```

**Response `data`:** Same shape as `/api/home`.

---

### GET /api/shorts

Fetches the Shorts tab of a channel.

**Query parameters:**

| Parameter | Required | Description |
|---|---|---|
| `channel` / `channelId` | Required | UC-prefixed channel ID |
| `page` | No | Continuation token |

**curl:**
```sh
curl "http://127.0.0.1:7731/api/shorts?channel=UCxxxxxx"
```

**Response `data`:**
```json
{
  "channelId":     "UCxxxxxx",
  "title":         "Shorts",
  "nextPageToken": "CBQQABiiBg==",
  "items": [
    {
      "id":        "abc123",
      "title":     "My Short",
      "type":      "short",
      "channel":   "My Channel",
      "channelId": "UCxxxxxx",
      "duration":  "0:45",
      "viewCount": "2.1M views",
      "thumbnail": "https://i.ytimg.com/vi/abc123/maxresdefault.jpg",
      "isShort":   true
    }
  ]
}
```

---

### GET /api/shorts/{videoId}

Returns full metadata for a Short. Response shape mirrors `/api/video/{videoId}` with an additional `isShort` field.

**curl:**
```sh
curl http://127.0.0.1:7731/api/shorts/abc123
```

---

### GET /api/shorts/{videoId}/download

Resolved download URLs for a Short. Same parameters and response shape as `/api/download/{videoId}`, plus `"isShort": true` in the response data.

**Query parameters:** Same as `/api/download/{videoId}`.

**curl:**
```sh
curl "http://127.0.0.1:7731/api/shorts/abc123/download?quality=720p&download=1"
```

---

### GET /api/playlist

Resolves a full playlist URL — including watch URLs with `list=` parameters, `/playlist?list=` URLs, and RD-mix URLs — into a single page of items.

**Query parameters:**

| Parameter | Required | Description |
|---|---|---|
| `url` / `id` | Required | Full URL or bare playlist ID |
| `page` | No | Pagination token from previous `nextPageToken` |
| `video` | No | Seed video ID for RD-mix playlists |

**curl:**
```sh
# Regular playlist
curl "http://127.0.0.1:7731/api/playlist?url=https://www.youtube.com/playlist?list=PLxxxxxx"

# Mix/radio
curl "http://127.0.0.1:7731/api/playlist?url=https://www.youtube.com/watch?v=dQw4w9WgXcQ%26list=RDdQw4w9WgXcQ&video=dQw4w9WgXcQ"

# Next page
curl "http://127.0.0.1:7731/api/playlist?url=https://...&page=mix%7CvideoId%7C5%7Cparams"
```

**Response `data`:** See [Playlist page JSON](#playlist-page).

---

### GET /api/playlist/download

Resolves every video in a playlist and optionally enqueues all downloads. This is a long-running endpoint — it pages through up to 40 pages of playlist results before responding.

> [!IMPORTANT]
> Must be called **before** `/api/playlist/{playlistId}` in route registration (and it is). Calling with `dryRun` present does URL resolution only, no downloads.

**Query parameters:**

| Parameter | Required | Description |
|---|---|---|
| `url` / `id` | Required | Full URL or bare playlist ID |
| `quality` | No | Quality hint (default: `720p`) |
| `dir` | No | Output directory (default: `./downloads`) |
| `limit` | No | Max videos to process (0 = all) |
| `dryRun` | No | If present, skip enqueueing (resolve URLs only) |
| `download` | No | Explicit download flag (`0`/`false` to disable) |
| `page` | No | Resume from this continuation token |

**curl:**
```sh
# Dry run — resolve all URLs without downloading
curl "http://127.0.0.1:7731/api/playlist/download?url=https://www.youtube.com/playlist?list=PLxxxxxx&dryRun"

# Download first 10 videos at 720p
curl "http://127.0.0.1:7731/api/playlist/download?url=...&quality=720p&limit=10&dir=/tmp/playlist"
```

**Response `data`:**
```json
{
  "ok":         true,
  "url":        "https://www.youtube.com/playlist?list=PLxxxxxx",
  "quality":    "720p",
  "downloaded": true,
  "playlistId": "PLxxxxxx",
  "title":      "My Playlist",
  "isMix":      false,
  "resolved":   10,
  "failed":     0,
  "enqueued":   10,
  "items": [
    {
      "videoId":    "dQw4w9WgXcQ",
      "title":      "Never Gonna Give You Up",
      "ok":         true,
      "videoUrl":   "https://rr3---sn-…",
      "audioUrl":   "https://rr3---sn-…",
      "videoItag":  247,
      "audioItag":  140,
      "tasks": {
        "videoTaskId": "task_abc123",
        "videoFile":   "./downloads/Never Gonna Give You Up_video_247.mp4",
        "audioTaskId": "task_def456",
        "audioFile":   "./downloads/Never Gonna Give You Up_audio_140.m4a"
      }
    }
  ]
}
```

---

### GET /api/playlist/{playlistId}

Fetches one page of a standard playlist by ID using the `/browse` endpoint.

**Path:** `/api/playlist/{playlistId}` — ID must match `[a-zA-Z0-9_-]+`

**Query parameters:**

| Parameter | Required | Description |
|---|---|---|
| `page` | No | Continuation token |

**curl:**
```sh
curl http://127.0.0.1:7731/api/playlist/PLxxxxxx
curl "http://127.0.0.1:7731/api/playlist/PLxxxxxx?page=CBQQABiiBg%3D%3D"
```

**Response `data`:**
```json
{
  "title":         "My Playlist",
  "description":   "A cool playlist",
  "nextPageToken": "CBQQABiiBg==",
  "items": [
    {
      "id":        "dQw4w9WgXcQ",
      "title":     "Never Gonna Give You Up",
      "type":      "video",
      "channel":   "Rick Astley",
      "duration":  "3:33",
      "thumbnail": "https://i.ytimg.com/vi/dQw4w9WgXcQ/maxresdefault.jpg"
    }
  ]
}
```

---

### GET /api/channel/{channelId}

Fetches the videos tab of a channel.

**Path:** `/api/channel/{channelId}` — ID must match `[a-zA-Z0-9_-]+`

**Query parameters:**

| Parameter | Required | Description |
|---|---|---|
| `page` | No | Continuation token |

**curl:**
```sh
curl http://127.0.0.1:7731/api/channel/UCuAXFkgsw1L7xaCfnd5JJOw
```

**Response `data`:**
```json
{
  "title":         "Rick Astley",
  "avatar":        "https://yt3.ggpht.com/…",
  "nextPageToken": "CBQQABiiBg==",
  "items": [
    {
      "id":        "dQw4w9WgXcQ",
      "title":     "Never Gonna Give You Up",
      "type":      "video",
      "duration":  "3:33",
      "viewCount": "1.5B views",
      "thumbnail": "https://i.ytimg.com/vi/dQw4w9WgXcQ/maxresdefault.jpg"
    }
  ]
}
```

---

### GET /api/captions/{videoId}

Returns subtitle/caption text. The `Content-Type` of the response depends on the requested format.

**Path:** `/api/captions/{videoId}`

**Query parameters:**

| Parameter | Required | Description |
|---|---|---|
| `lang` | No | BCP-47 language code (default: `en`). Falls back to prefix match, then first available. |
| `fmt` | No | `srt` (default), `vtt`, `json3` / `raw` |

**Content-Type by format:**

| `fmt` | Content-Type |
|---|---|
| `srt` | `text/plain; charset=utf-8` |
| `vtt` | `text/vtt` |
| `json3` / `raw` | `application/json` |

**curl:**
```sh
# SRT (default)
curl "http://127.0.0.1:7731/api/captions/dQw4w9WgXcQ?lang=en" > captions.srt

# WebVTT
curl "http://127.0.0.1:7731/api/captions/dQw4w9WgXcQ?lang=en&fmt=vtt" > captions.vtt
```

**Response:** Raw caption text (not JSON-wrapped).

---

## Part 3 — C API (JNI & Windows DLL)

**Header:** `android/jni_bridge.h`  
**Windows DLL implementation:** `win/dll_exports.cpp` (re-exports the same symbols via `jni_bridge.h`)

The C API exposes every capability of the `Lullabye` class through plain C functions. A single process-global `Lullabye` instance is managed internally and protected by a `std::mutex`.

---

### Memory ownership model

> [!IMPORTANT]
> **Every `const char*` returned by any `lby_*` function is heap-allocated with `malloc`. The caller is responsible for freeing it by passing it to `lby_free()`.**

```c
const char* json = lby_search("lofi", NULL);
// ... use json ...
lby_free(json);  // mandatory — do NOT use free() directly
```

Passing `NULL` to `lby_free()` is safe (no-op).

String input parameters may be `NULL`; they are treated as empty strings internally.

---

### C function reference

#### `lby_init`

```c
int lby_init(const char* config_json);
```

Initializes the library. Equivalent to `Lullabye::init()`.

| Parameter | Description |
|---|---|
| `config_json` | JSON config string; `NULL` or `""` for defaults |

**Returns:** `0` on success, `-1` on parse error.

---

#### `lby_search`

```c
const char* lby_search(const char* query, const char* continuation_token);
```

**Returns:** JSON string (`SearchResult::toJsonString()`). **Caller must free.**

---

#### `lby_get_video`

```c
const char* lby_get_video(const char* video_id);
```

**Returns:** JSON string (`PlayerResult::toJsonString()`). **Caller must free.**

---

#### `lby_get_streams`

```c
const char* lby_get_streams(const char* video_id, const char* po_token);
```

Returns the full stream info + JS resolution report as produced by `Lullabye::getStreams()`. `po_token` may be `NULL`.

**Returns:** JSON string. **Caller must free.**

---

#### `lby_solve_challenges`

```c
const char* lby_solve_challenges(const char* player_js,
                                 const char* sig_challenges_json,
                                 const char* n_challenges_json);
```

Advanced: directly invokes the QuickJS solver on supplied challenge lists without going through the full player pipeline. `sig_challenges_json` and `n_challenges_json` are JSON arrays of strings (or a single string). Either may be `NULL`/`""`.

**Returns:** JSON string:
```json
{
  "ok":    true,
  "sig":   ["solved_sig_1", "solved_sig_2"],
  "n":     ["rewritten_n_1"]
}
```
**Caller must free.**

---

#### `lby_player_js_version`

```c
const char* lby_player_js_version(void);
```

Returns the FNV-1a hash / version string of the last loaded player script, or `""` if no script has been loaded yet.

**Returns:** String. **Caller must free.**

---

#### `lby_get_download_urls`

```c
const char* lby_get_download_urls(const char* video_id, int preferred_itag);
```

**Returns:** JSON string (`ResolvedDownloadUrls::toJsonString()`). **Caller must free.**

---

#### `lby_get_home`

```c
const char* lby_get_home(const char* continuation_token);
```

**Returns:** JSON string (`BrowseResult::toJsonString()`). **Caller must free.**

---

#### `lby_get_trending`

```c
const char* lby_get_trending(const char* continuation_token);
```

**Returns:** JSON string (`BrowseResult::toJsonString()`). **Caller must free.**

---

#### `lby_get_playlist`

```c
const char* lby_get_playlist(const char* playlist_id, const char* continuation_token);
```

**Returns:** JSON string (`BrowseResult::toJsonString()`). **Caller must free.**

---

#### `lby_get_channel`

```c
const char* lby_get_channel(const char* channel_id, const char* continuation_token);
```

**Returns:** JSON string (`BrowseResult::toJsonString()`). **Caller must free.**

---

#### `lby_search_channel`

```c
const char* lby_search_channel(const char* channel_id,
                               const char* query,
                               const char* continuation_token);
```

**Returns:** JSON string (`SearchResult::toJsonString()`). **Caller must free.**

---

#### `lby_get_shorts`

```c
const char* lby_get_shorts(const char* channel_id, const char* continuation_token);
```

**Returns:** JSON string (`BrowseResult::toJsonString()`). **Caller must free.**

---

#### `lby_get_playlist_url`

```c
const char* lby_get_playlist_url(const char* url, const char* page_token);
```

Resolves a playlist URL (including RD-mix URLs). `page_token` is the opaque token from a previous call's `nextPageToken`.

**Returns:** JSON string (`PlaylistPage::toJsonString()`). **Caller must free.**

---

#### `lby_download_playlist`

```c
const char* lby_download_playlist(const char* url,
                                   const char* quality,
                                   const char* out_dir,
                                   int max_items);
```

Enqueues downloads for every video in the playlist. Always sets `enqueue = true`.

| Parameter | Description |
|---|---|
| `url` | Full URL or bare playlist ID |
| `quality` | Quality hint (e.g. `"720p"`); `NULL` defaults to `"720p"` |
| `out_dir` | Output directory; `NULL` defaults to `"./downloads"` |
| `max_items` | Max videos to process; `0` = all (mixes cap at 50) |

**Returns:** JSON summary string. **Caller must free.**

---

#### `lby_get_captions`

```c
const char* lby_get_captions(const char* video_id, const char* lang_code);
```

Always returns SRT format. For VTT or JSON3, use the C++ API or HTTP API.

**Returns:** SRT text string. **Caller must free.**

---

#### `lby_free`

```c
void lby_free(const char* ptr);
```

Releases memory allocated by any `lby_*` function. Safe to call with `NULL`.

---

### Android JNI bindings

The JNI layer wraps the C functions above. All JNI methods belong to the class `com.lullabye.Lullabye`.

| JNI Method | C equivalent | Notes |
|---|---|---|
| `lbyInit(String config)` → `int` | `lby_init` | Returns 0 on success |
| `lbySearch(String query, String cont)` → `String` | `lby_search` | Memory managed by JNI layer |
| `lbyGetVideo(String videoId)` → `String` | `lby_get_video` | — |
| `lbyGetDownloadUrls(String videoId, int itag)` → `String` | `lby_get_download_urls` | — |
| `lbyGetHome(String cont)` → `String` | `lby_get_home` | — |
| `lbyGetPlaylist(String playlistId, String cont)` → `String` | `lby_get_playlist` | — |
| `lbyGetCaptions(String videoId, String lang)` → `String` | `lby_get_captions` | SRT only |

The JNI wrappers automatically call `lby_free()` before constructing the returned `jstring` — callers on the Java/Kotlin side do **not** need to free anything.

---

## Part 4 — JSON Response Structures

### Video / stream info

Returned by `PlayerResult::toJsonString()` (C API / JNI) and embedded in `/api/video/{videoId}` and `/api/streams/{videoId}` (HTTP API).

```jsonc
// PlayerResult::toJsonString() — C API shape
{
  "ok":               true,
  "videoId":          "dQw4w9WgXcQ",
  "title":            "Never Gonna Give You Up",
  "author":           "Rick Astley",
  "channelId":        "UCuAXFkgsw1L7xaCfnd5JJOw",
  "duration":         212,            // seconds
  "viewCount":        1500000000,
  "category":         "Music",
  "publishDate":      "2009-10-25",
  "description":      "The official video…",
  "isLive":           false,
  "isPrivate":        false,
  "isShort":          false,
  "playabilityStatus":"OK",
  "expiresIn":        21600,          // seconds until URLs expire
  "thumbnails": [
    { "url": "https://i.ytimg.com/vi/dQw4w9WgXcQ/maxresdefault.jpg", "width": 1280, "height": 720 }
  ],
  "formats": [
    {
      "itag":          137,
      "mimeType":      "video/mp4; codecs=\"avc1.640028\"",
      "bitrate":       4000000,
      "width":         1920,
      "height":        1080,
      "fps":           30,
      "quality":       "hd1080",
      "qualityLabel":  "1080p",
      "contentLength": 245678901,
      "approxDurationMs": 212004,
      "isAudio":       false,
      "isVideo":       true,
      "isMuxed":       false,
      "url":           "https://rr3---sn-…googlevideo.com/videoplayback?…"
    },
    {
      "itag":          140,
      "mimeType":      "audio/mp4; codecs=\"mp4a.40.2\"",
      "bitrate":       128000,
      "audioSampleRate": 44100,
      "audioChannels": 2,
      "contentLength": 4567890,
      "isAudio":       true,
      "isVideo":       false,
      "isMuxed":       false,
      "url":           "https://rr3---sn-…googlevideo.com/videoplayback?…"
    },
    {
      "itag":          18,
      "mimeType":      "video/mp4; codecs=\"avc1.42001E, mp4a.40.2\"",
      "bitrate":       500000,
      "width":         640,
      "height":        360,
      "quality":       "medium",
      "qualityLabel":  "360p",
      "isAudio":       false,
      "isVideo":       false,
      "isMuxed":       true,          // progressive: audio + video combined
      "url":           "https://rr3---sn-…googlevideo.com/videoplayback?…"
    }
  ],
  "captions": [
    { "lang": "en", "name": "English", "kind": "asr" },
    { "lang": "fr", "name": "French",  "kind": "" }
  ]
}
```

The `getStreams()` / `/api/streams/` variant adds a `resolution` block:

```jsonc
{
  "ok":               true,
  "videoId":          "dQw4w9WgXcQ",
  "title":            "Never Gonna Give You Up",
  "playabilityStatus":"OK",
  "resolution": {
    "ok":             true,
    "playerVersion":  "a1b2c3d4",   // FNV-1a hash of player base.js
    "total":          18,            // total formats processed
    "sigSolved":      5,             // formats that needed signatureCipher decoding
    "nSolved":        18,            // formats that needed n-param rewriting
    "poTokenApplied": true,          // whether pot= was appended
    "failed":         0
  },
  "formats": [ ... ]                 // same format objects as above
}
```

---

### Search results

Returned by `SearchResult::toJsonString()`:

```jsonc
{
  "ok": true,
  "data": {
    "estimatedResults": "1230000",
    "nextPageToken":    "CBQQABiiBg==",   // empty string on last page
    "items": [
      {
        "type":      "video",
        "id":        "jfKfPfyJRdk",
        "title":     "lofi hip hop radio 📚",
        "thumbnail": "https://i.ytimg.com/vi/jfKfPfyJRdk/maxresdefault.jpg",
        "duration":  "LIVE",
        "channel":   "Lofi Girl",
        "channelId": "UCSJ4gkVC6NrvII8umztf0Ow",
        "viewCount": "123M views"
      },
      {
        "type":      "playlist",
        "id":        "PLxxxxxx",
        "title":     "Lofi Playlist",
        "thumbnail": "https://i.ytimg.com/vi/…/hqdefault.jpg",
        "duration":  "",
        "channel":   "Lofi Girl",
        "channelId": "UCSJ4gkVC6NrvII8umztf0Ow",
        "viewCount": ""
      }
    ]
  }
}
```

---

### Browse / feed results

Returned by `BrowseResult::toJsonString()`. Applies to home, trending, channel, and playlist browse endpoints:

```jsonc
{
  "ok": true,
  "data": {
    "title":         "Home",             // empty for home feed, channel name for channels
    "description":   "",                 // non-empty for channel/playlist pages
    "headerAvatar":  "",                 // non-empty for channel pages
    "nextPageToken": "CBQQABiiBg==",
    "items": [
      {
        "id":              "dQw4w9WgXcQ",
        "title":           "Never Gonna Give You Up",
        "type":            "video",       // "video" | "short" | "playlist" | "channel"
        "channelName":     "Rick Astley",
        "channelId":       "UCuAXFkgsw1L7xaCfnd5JJOw",
        "durationText":    "3:33",
        "viewCountText":   "1.5B views",
        "thumbnail":       "https://i.ytimg.com/vi/dQw4w9WgXcQ/maxresdefault.jpg",
        "isShort":         false
      }
    ]
  }
}
```

> [!NOTE]
> The HTTP API's browse endpoints (home, trending, channel, playlist) use slightly different field names (e.g. `channel` vs `channelName`) compared to `BrowseResult::toJsonString()`. The C API uses the struct's own `toJsonString()` output. See each endpoint section above for the exact HTTP response shape.

---

### Playlist page

Returned by `PlaylistPage::toJsonString()` (C API) and `/api/playlist` (HTTP API):

```jsonc
{
  "ok": true,
  "data": {
    "url":            "https://www.youtube.com/playlist?list=PLxxxxxx",
    "playlistId":     "PLxxxxxx",
    "title":          "My Playlist",
    "isMix":          false,
    "currentVideoId": "",             // anchor video for mixes
    "currentIndex":   0,
    "nextPageToken":  "CBQQABiiBg==", // empty string when no more pages
    "items": [
      {
        "id":           "dQw4w9WgXcQ",
        "title":        "Never Gonna Give You Up",
        "type":         "video",
        "channelName":  "Rick Astley",
        "durationText": "3:33",
        "viewCountText":"1.5B views",
        "thumbnail":    "https://i.ytimg.com/vi/dQw4w9WgXcQ/maxresdefault.jpg",
        "isShort":      false
      }
    ]
  }
}
```

For mix/radio playlists (`isMix: true`), `nextPageToken` takes the form `mix|<videoId>|<index>|<params>` — pass it verbatim to the `page` parameter of the next call.

---

### Download URLs

Returned by `ResolvedDownloadUrls::toJsonString()` (C API) and `/api/download/{videoId}` (HTTP API):

```jsonc
{
  "ok": true,
  "data": {
    "videoId":    "dQw4w9WgXcQ",
    "title":      "Never Gonna Give You Up",
    "downloadId": "dl_dQw4w9WgXcQ",    // HTTP API only
    "videoUrl":   "https://rr3---sn-…googlevideo.com/videoplayback?…",
    "audioUrl":   "https://rr3---sn-…googlevideo.com/videoplayback?…",
    "videoItag":  137,
    "audioItag":  140,
    "expiresIn":  21600,
    "contentLength": {
      "video": 245678901,
      "audio": 4567890
    }
  }
}
```

For progressive (muxed) streams: `audioUrl` is `""` and `audioItag` is `0` — the video file already contains audio.

---

### Download task status

Returned by `/api/tasks` (array) and `/api/tasks/{taskId}` (single object):

```jsonc
{
  "taskId":            "task_abc123",
  "videoId":           "dQw4w9WgXcQ",
  "destPath":          "/tmp/yt/Never Gonna Give You Up_video_137.mp4",
  "itag":              137,
  "bytesDownloaded":   52428800,
  "totalBytes":        245678901,
  "speedBytesPerSec":  5242880,
  "progressPercentage":21.3,
  "status":            "DOWNLOADING",   // "IDLE" | "DOWNLOADING" | "COMPLETED" | "FAILED" | "CANCELLED"
  "error":             ""               // present and non-empty only on FAILED
}
```

---

### JS challenge solver result

Returned by `lby_solve_challenges()`:

```jsonc
{
  "ok":    true,
  "sig":   ["decoded_sig_value_1", "decoded_sig_value_2"],
  "n":     ["rewritten_n_param_1"],
  "error": ""    // present only on failure
}
```
