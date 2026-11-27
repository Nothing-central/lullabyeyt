# LullabyeYT — Technical Specification

> **Vision**: A cross-platform C++ library that scrapes YouTube using its own internal InnerTube API.  
> Ships as `.so` (Android), `.dll` (Windows), `.deb` (Linux).  
> Exposed as a local web service. No browser. No webdriver. No JS engine bundled.

---

## 1. What We Are Building

LullabyeYT is a **native C++ library** that:

- Speaks directly to YouTube's internal API (InnerTube / `youtubei/v1`)
- Mimics the **WEB client** (desktop browser identity) — we have the exact context from captured traffic
- Exposes a simple **local HTTP API** (REST-like) that any app can call
- Has **zero browser dependencies** at runtime
- Ships a **thin update mechanism** for when YouTube rotates its stream tokens

```
flowchart:

  [Your App / Frontend]
       |
       | HTTP (localhost)
       v
  [LullabyeYT Web Service]  ← the .so / .dll / .deb
       |
       | HTTPS POST (libcurl)
       v
  [YouTube InnerTube API]
  www.youtube.com/youtubei/v1/...
```

---

## 2. Client Identity (WEB)

We use the **WEB client** — the same identity a desktop Chrome browser uses.  
We have the exact real values from captured traffic.

### Context Block (sent with every request)

```json
{
  "context": {
    "client": {
      "hl": "en",
      "gl": "KE",
      "clientName": "WEB",
      "clientVersion": "2.20261118.01.00",
      "platform": "DESKTOP",
      "clientFormFactor": "UNKNOWN_FORM_FACTOR",
      "osName": "X11",
      "osVersion": "",
      "userAgent": "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/156.0.0.0 Safari/537.36,gzip(gfe)",
      "visitorData": "<rotatable session token>"
    }
  }
}
```

| Field | Notes |
|---|---|
| `clientName` | Always `"WEB"` for our purposes |
| `clientVersion` | Tracks YouTube web app version — updatable |
| `visitorData` | Base64 protobuf token. Captured from real session. Can be refreshed. |
| `userAgent` | Standard Chrome UA string |

### Required HTTP Headers

```
Content-Type: application/json
X-Goog-Visitor-Id: <same as visitorData>
User-Agent: Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 ...
```

### API Key

```
AIzaSyAO_FJ2SlqU8Q4STEHLGCilw_Y9_11qcW8
```

Appended as `?key=<API_KEY>` on every request URL.

### 2.1 Playback Client (IOS) — required since Nov 2026

The WEB client is still the right identity for **pages** (search, browse,
channel tabs, playlists) because the modern `lockupViewModel` renderers only
exist there. It is no longer usable for **streams**:

```
POST /youtubei/v1/player   (WEB)
→ playabilityStatus.status = "UNPLAYABLE"
→ reason = "The page needs to be reloaded."
→ streamingData = absent        (no serverAbrStreamingUrl, no formats)
```

Every video downloads fine when the same request is sent as the **IOS**
client, which returns `streamingData.adaptiveFormats[]` with direct, signed
googlevideo URLs (and usually no `n=` parameter at all):

```json
{
  "context": {
    "client": {
      "hl": "en",
      "gl": "KE",
      "clientName": "IOS",
      "clientVersion": "20.10.4",
      "deviceMake": "Apple",
      "deviceModel": "iPhone16,2",
      "osName": "iPhone",
      "osVersion": "18.3.2.22D82",
      "userAgent": "com.google.ios.youtube/20.10.4 (iPhone16,2; U; CPU iOS 18_3_2 like Mac OS X;)"
    }
  }
}
```

| Client | Used for | Result (Nov 2026, logged out) |
|---|---|---|
| `WEB` | search, browse, guide, next, player **metadata** | pages OK; player `UNPLAYABLE` but still returns `videoDetails` + `microformat` |
| `IOS` | `/player` streaming data | `OK`, 27 formats with URLs, no `n=` |
| `ANDROID` | fallback streaming | `OK`, 30 formats with URLs |
| `ANDROID_VR` | — | `LOGIN_REQUIRED` "Sign in to confirm you're not a bot" |
| `TVHTML5_SIMPLY_EMBEDDED_PLAYER` | — | `ERROR` "YouTube is no longer supported in this app" |
| `WEB_EMBEDDED_PLAYER` | — | `ERROR` "This video is unavailable" |

**Therefore:** `getVideo()` performs two player calls — WEB first for
`videoDetails` / `microformat` / captions, then IOS only when
`adaptiveFormats` is empty — and merges the IOS streams in. Browse, search and
Next stay on WEB.

---

## 3. InnerTube Endpoints

Base URL: `https://www.youtube.com/youtubei/v1/`  
All requests are `POST` with JSON body.

---

### 3.1 Search — `/youtubei/v1/search`

**Request:**
```json
{
  "context": { ... },
  "query": "DJ Deekay",
  "params": ""
}
```

**For next page (pagination):**
```json
{
  "context": { ... },
  "continuation": "<token from continuationItemRenderer>"
}
```

**Response — parsing video results:**

```
response
 └── contents
      └── twoColumnSearchResultsRenderer
           └── primaryContents
                └── sectionListRenderer
                     └── contents[]
                          ├── itemSectionRenderer
                          │    └── contents[]
                          │         └── lockupViewModel          ← video/playlist result
                          └── continuationItemRenderer           ← next page token
                               └── continuationEndpoint
                                    └── continuationCommand
                                         └── token: "EsYF..."
```

**Extracting from `lockupViewModel`:**

| Field path | Contains |
|---|---|
| `lockupViewModel.contentId` | video ID (e.g. `"7XD69urrZPQ"`) |
| `lockupViewModel.contentType` | `"LOCKUP_CONTENT_TYPE_VIDEO"` or `"LOCKUP_CONTENT_TYPE_PLAYLIST"` |
| `lockupViewModel.metadata.lockupMetadataViewModel.title.content` | Video title |
| `lockupViewModel.contentImage.thumbnailViewModel.image.sources[]` | Array of `{url, width, height}` |

---

### 3.2 Player — `/youtubei/v1/player`

The most important endpoint. Returns everything about a video.

**Request:**
```json
{
  "context": { ... },
  "videoId": "7XD69urrZPQ",
  "contentCheckOk": true,
  "racyCheckOk": true
}
```

**Response top-level shape:**
```
response
 ├── playabilityStatus        ← is the video watchable?
 ├── streamingData            ← stream URLs
 ├── videoDetails             ← title, author, duration, views
 ├── microformat              ← publish date, category, like count, country availability
 ├── captions                 ← subtitle track URLs
 ├── storyboards              ← preview thumbnail strips
 ├── playerConfig             ← playback settings
 └── playbackTracking         ← analytics ping URLs (we can ignore)
```

#### 3.2.1 videoDetails

```json
{
  "videoId": "7XD69urrZPQ",
  "title": "DJ Deekay - Dudula (Official Video)",
  "lengthSeconds": "191",
  "channelId": "UCopq69FyiHA1YDgULmxvUUA",
  "author": "DJ Deekay",
  "viewCount": "187863",
  "isPrivate": false,
  "isLiveContent": false,
  "shortDescription": "...",
  "thumbnail": {
    "thumbnails": [
      { "url": "https://i.ytimg.com/vi/ID/hqdefault.jpg", "width": 336, "height": 188 },
      { "url": "https://i.ytimg.com/vi/ID/maxresdefault.jpg", "width": 1920, "height": 1080 }
    ]
  }
}
```

#### 3.2.2 microformat (extra metadata)

From `microformat.playerMicroformatRenderer`:

| Field | Example |
|---|---|
| `category` | `"Music"` |
| `publishDate` | `"2026-10-23T11:06:46-07:00"` |
| `uploadDate` | same |
| `viewCount` | `"187863"` |
| `likeCount` | `"4200"` |
| `isFamilySafe` | `true` |
| `availableCountries` | `["KE", "US", ...]` |
| `ownerProfileUrl` | channel URL |
| `ownerChannelName` | `"DJ Deekay"` |
| `canonicalUrl` | full watch URL |

#### 3.2.3 streamingData

```json
{
  "expiresInSeconds": "21540",
  "serverAbrStreamingUrl": "https://rr3---sn-...googlevideo.com/videoplayback?...",
  "adaptiveFormats": [ ... ]
}
```

`adaptiveFormats` entries (no direct `url` field in WEB client — SABR mode):

| Field | Example |
|---|---|
| `itag` | `140` |
| `mimeType` | `"audio/mp4; codecs=\"mp4a.40.2\""` |
| `bitrate` | `130637` |
| `contentLength` | `"3088057"` |
| `quality` | `"tiny"` (audio) / `"hd1080"` (video) |
| `qualityLabel` | `"1080p"` |
| `width` / `height` | for video formats |
| `fps` | for video formats |
| `audioSampleRate` | for audio formats |
| `audioChannels` | for audio formats |
| `approxDurationMs` | `"190751"` |
| `initRange` | `{start, end}` — byte range for DASH init segment |
| `indexRange` | `{start, end}` — byte range for DASH index |

**Full itag reference (from real capture):**

| itag | Type | Quality | Codec |
|---|---|---|---|
| 313 | video | 2160p | vp9 |
| 401 | video | 2160p | av01 |
| 271 | video | 1440p | vp9 |
| 400 | video | 1440p | av01 |
| 137 | video | 1080p | avc1 |
| 248 | video | 1080p | vp9 |
| 399 | video | 1080p | av01 |
| 136 | video | 720p | avc1 |
| 247 | video | 720p | vp9 |
| 135 | video | 480p | avc1 |
| 134 | video | 360p | avc1 |
| 133 | video | 240p | avc1 |
| 160 | video | 144p | avc1 |
| 140 | audio | medium | mp4a AAC-LC |
| 251 | audio | high | opus |
| 250 | audio | medium | opus |
| 249 | audio | low | opus |

#### 3.2.4 captions

```
captions.playerCaptionsTracklistRenderer.captionTracks[]
  ├── baseUrl     → fetch with &fmt=json3 (JSON) or &fmt=vtt (WebVTT)
  ├── languageCode → "en", "ko", etc.
  ├── kind        → "asr" (auto-generated) or empty (manual)
  └── name.simpleText → "English", "Korean (auto-generated)"
```

#### 3.2.5 storyboards (scrub preview)

```
storyboards.playerStoryboardSpecRenderer.spec
```

A `|`-separated string of URL templates for thumbnail strips at different resolutions. Used for video scrubbing previews.

#### 3.2.6 playabilityStatus

```json
{
  "status": "OK",
  "playableInEmbed": true
}
```

Other status values: `"LOGIN_REQUIRED"`, `"UNPLAYABLE"`, `"AGE_CHECK_REQUIRED"`, `"ERROR"`.

---

### 3.3 Browse — `/youtubei/v1/browse`

Used for: home feed, playlists, channels, trending.

**Home feed:**
```json
{ "context": { ... }, "browseId": "FEwhat_to_watch" }
```

**Playlist:**
```json
{ "context": { ... }, "browseId": "PLxxxxxx" }
```

**Channel:**
```json
{ "context": { ... }, "browseId": "UCxxxxxx" }
```

**Trending:**
```json
{ "context": { ... }, "browseId": "FEtrending" }
```

---

### 3.4 Guide — `/youtubei/v1/guide`

Returns the sidebar navigation items. Useful for rendering a home-screen nav.

```json
{ "context": { ... } }
```

Response: `items[]` of `guideSectionRenderer` / `guideEntryRenderer` with titles and browse targets.

---

### 3.5 Next (Related Videos) — `/youtubei/v1/next`

Returns the right-side "Up Next" panel and comments section.

```json
{
  "context": { ... },
  "videoId": "7XD69urrZPQ"
}
```

---

### 3.6 Feedback — `/youtubei/v1/feedback`

Like, dislike, not interested actions. Requires auth session. Out of scope for v1.

---

### 3.7 Shorts — `/reel/reel_item_watch`, `/reel/reel_watch_sequence`

A Short is a normal video with a different presentation:

- `/shorts/<videoId>` is a watch page; `/player` works with the same videoId.
- The reel feed endpoints are `reel/reel_item_watch` (one item + overlay +
  `sequenceContinuation`) and `reel/reel_watch_sequence` (next batch).
  Their responses contain the same `videoDetails` / `streamingData` shape.
- A channel's Shorts tab is `/browse` with
  `browseId = UC…`, `params = "EgZzaG9ydHPyBgUKA5oBAA%3D%3D"`.
- Items arrive as `reelItemRenderer`, `shortsLockupViewModel`, or a
  `lockupViewModel` nested inside
  `shelfRenderer → horizontalListRenderer → items[]`.
- `shortsLockupViewModel` hides the id at
  `onTap.innertubeCommand.reelWatchEndpoint.videoId` or in
  `entityId = "shorts-shelf-item-<id>"`.

Shorts downloads are identical to video downloads: resolve the IOS player,
choose a format with `FormatPicker`, GET the URL. The API surfaces them as
`/api/shorts` and `/api/shorts/{id}/download`.

---

### 3.8 Mix / radio playlists — `/youtubei/v1/next`

A URL like `watch?v=GZjLRX_aWSA&list=RDGZjLRX_aWSA&start_radio=1` is a mix
(playlist id starts with `RD`). Mixes are **not** browseable:

```
POST /browse  { "browseId": "RD…" }  → HTTP 400
```

Instead the queue is delivered by `/next` with the seed video:

```json
{ "context": { ... }, "videoId": "GZjLRX_aWSA", "playlistId": "RDGZjLRX_aWSA" }
```

Shape:

```
contents.twoColumnWatchNextResults.playlist.playlist
 ├── playlistId      "RDGZjLRX_aWSA"
 ├── title           "Mix - …"
 ├── currentIndex    0
 ├── isInfinite      true
 └── contents[25]
      └── playlistPanelVideoRenderer
           ├── videoId, title, lengthText, thumbnail
           └── navigationEndpoint.watchEndpoint { videoId, playlistId, index, params }
```

Pagination: take the **last item's watchEndpoint** and re-request `/next` with
`videoId = endpoint.videoId`, `playlistId = endpoint.playlistId`,
`playlistIndex = endpoint.index + 1`, plus `params`. Mixes are infinite, so
the API caps them by default (50 items) unless `limit` is given.

---

### 3.9 Channel tabs and channel search — `/youtubei/v1/browse`

Tabs are selected with protobuf-encoded `params` (same constants NewPipe uses):

| Tab | `params` |
|---|---|
| Videos | `EgZ2aWRlb3PyBgQKAjoA` |
| Shorts | `EgZzaG9ydHPyBgUKA5oBAA%3D%3D` |
| Live | `EgdzdHJlYW1z8gYECgJ6AA%3D%3D` |
| Playlists | `EglwbGF5bGlzdHPyBgQKAkIA` |
| Search | `EgZzZWFyY2g%3D` |

Channel search is a browse, not `/search`:

```json
{ "context": {...}, "browseId": "UCOlYt2CaZkyfyV3qN5szNFA", "params": "EgZzZWFyY2g%3D", "query": "ksubi" }
```

Items are `lockupViewModel` under
`twoColumnBrowseResultsRenderer → tabs[0] → sectionListRenderer`.

---

## 4. The Download Problem & Solution

### 4.1 The SABR Problem (and the IOS workaround)

Historically the WEB client returned `streamingData` without direct per-format
URLs — only `serverAbrStreamingUrl` plus metadata-only `adaptiveFormats`.
As of the Nov 2026 captures the WEB client goes further and returns
`UNPLAYABLE` ("The page needs to be reloaded.") with **no `streamingData`
at all**.

The fix is the same one NewPipe uses: do not ask WEB for streams.
Ask the **IOS client** for `/player` and it returns
`adaptiveFormats[]` with direct signed `googlevideo.com/videoplayback` URLs
(verified: HTTP 206 on a ranged GET, full audio track 2,651,271 bytes).
Those IOS URLs typically carry **no `n=` parameter**, so the `n`-transform is
a fallback for WEB/embedded URLs rather than a per-download requirement.

| Path | Strategy |
|---|---|
| Metadata | WEB `/player` → `videoDetails`, `microformat`, captions |
| Streams | IOS `/player` → `adaptiveFormats[]` with `url` |
| Fallback URL building | `serverAbrStreamingUrl` + itag + `n`-transform (`UrlBuilder::buildFormatUrl`) |

### 4.2 The `n` Parameter

Every `googlevideo.com` URL contains an `n=` query parameter. Without transforming it, YouTube throttles to ~50 KB/s.

**The `n`-transform is a pure string operation** — no JS engine needed. It's extracted from `base.js`:

```
base.js → find n-transform function → read its logic → reimplement in C++
```

The function performs operations like:
- String split to char array
- Array element swaps
- Reverses
- Simple arithmetic on char codes
- Rejoins to string

We extract this logic from our captured `base.deobf.js` **once per YouTube version**, implement it in C++, and ship it. When YouTube updates, we re-extract.

Since you can recapture `base.js` anytime — you re-extract and redeploy this one function.

### 4.3 Download Strategy

```
Step 1 — Call /youtubei/v1/player (WEB context)
         → Get serverAbrStreamingUrl + adaptiveFormats metadata

Step 2 — Parse serverAbrStreamingUrl
         → Extract the n= param value

Step 3 — Run n-transform (C++ implementation)
         → Get the unthrottled n value

Step 4 — Replace n= in URL with transformed value

Step 5 — HTTP GET the URL with Range: bytes=0-<contentLength>
         → This is the full stream

Step 6 — For separate video+audio (adaptive):
         Reconstruct per-format URLs from the base URL + itag param
         Download both tracks separately
         Mux with ffmpeg (optional — can expose raw streams to caller)
```

### 4.4 Per-Format URL Reconstruction

Even without direct URLs in `adaptiveFormats`, we can construct them from `serverAbrStreamingUrl` by injecting format params:

```
Take serverAbrStreamingUrl base
Remove &sabr=1
Add &itag=<itag>
Add &range=0-<contentLength>
Result → direct stream for that format
```

This is a known technique used by extractors when SABR mode is active.

---

## 5. base.js — What To Do With It

### 5.1 What base.js Actually Contains

`base.js` is YouTube's main player JS. The parts we care about:

1. **The `n`-transform function** — a string scrambling routine that unthrottles stream URLs
2. **The signature cipher** — for decoding `signatureCipher` on formats (less relevant with SABR/WEB client since `serverAbrStreamingUrl` comes pre-signed)

The `n`-transform looks roughly like this in deobfuscated form:
```js
function transformN(a) {
  var b = a.split(""),
      c = [...some lookup array...];
  // sequence of: splice, reverse, swap, push, unshift operations on b[]
  // using values from c[] as indices
  return b.join("");
}
```

It is **pure data manipulation** — no DOM, no network, no browser APIs. Just array operations on a char array.

### 5.2 The Three Options

| Option | How | Pro | Con |
|---|---|---|---|
| **A. Port to C++ statically** | Read the deobf'd function, manually rewrite it in C++ | Zero runtime deps, fastest | Must recompile every time YouTube rotates (~weekly) |
| **B. Data-driven rules** | Extract the operation *sequence* as JSON, C++ interprets the rules | No recompile needed, push config update | Need to build a rules extractor + interpreter |
| **C. Embed a tiny JS engine** | Bundle Duktape or QuickJS (~200KB), eval the function directly | Handles any future changes automatically | Contradicts the "no JS engine" goal |

### 5.3 Decision: Data-Driven Rules (Option B)

We go with **Option B**. Here is why:

- YouTube rotates `base.js` roughly every 1–2 weeks
- Recompiling and shipping a new binary every two weeks is bad UX
- The `n`-transform is always the same ~6 operations (reverse, swap, splice etc.) — just in different order with different indices
- We build a **one-time Python extractor** that reads `base.deobf.js` and outputs the operation sequence as JSON
- C++ reads that JSON at startup and runs the operations
- When YouTube rotates — run the extractor, push the new JSON to your update server, done. No new binary.

### 5.4 C++ Implementation

```cpp
// logic/ntoken.hpp

enum class NTokenOp { REVERSE, SWAP, SPLICE, PUSH, UNSHIFT };

struct NTokenRule {
    NTokenOp op;
    int index;   // used by SWAP, SPLICE etc.
    char value;  // used by PUSH, UNSHIFT
};

class NTokenTransformer {
public:
    // Load rules from JSON (fetched from update server or bundled)
    bool loadRules(const std::string& rules_json);

    // Apply transform to the n= value from a googlevideo URL
    std::string transform(const std::string& n_value) const;

private:
    std::vector<NTokenRule> rules_;
};
```

Rules JSON format (output by the Python extractor):
```json
[
  { "op": "reverse" },
  { "op": "swap",   "index": 7 },
  { "op": "splice", "index": 2 },
  { "op": "swap",   "index": 4 },
  { "op": "reverse" },
  { "op": "splice", "index": 1 }
]
```

### 5.5 The Python Extractor (run when base.js rotates)

You have the captured `base.deobf.js`. You can re-capture it anytime. The extractor:

1. Finds the `n`-transform function name via regex
2. Reads its operation calls
3. Maps each call to a rule (`reverse`, `swap N`, `splice N`, etc.)
4. Outputs the rules JSON

You run this script, get a new `ntoken_rules.json`, upload to your update server. The C++ binary picks it up on next startup via the update mechanism (Section 9).

**We do NOT bundle base.js. We do NOT ship a JS engine. We extract the logic once and represent it as pure data.**

---

## 6. Project Structure

```
lullabyeyt/
│
├── main/
│   ├── lullabye.hpp          ← public C++ API header
│   ├── lullabye.cpp          ← main orchestrator
│   └── config.hpp            ← client version, API key, UA string
│
├── api/
│   ├── innertube.hpp         ← InnerTube HTTP client
│   ├── innertube.cpp         ← POST builder, response handler
│   └── endpoints.hpp         ← endpoint path constants
│
├── extrators/
│   ├── item_parser.hpp       ← renderer-agnostic tree walker (lockupViewModel,
│   │                           videoRenderer, reels, shorts, playlists…)
│   ├── search_extractor.hpp  ← parse search response → SearchResult[]
│   ├── player_extractor.hpp  ← parse player response → VideoInfo + StreamInfo[]
│   ├── browse_extractor.hpp  ← parse browse response → FeedItem[]
│   ├── playlist_extractor.hpp← parse /next mix queues (playlistPanelVideoRenderer)
│   └── format_picker.hpp     ← select best stream by quality/codec prefs
│
├── logic/
│   ├── ntoken.hpp            ← n-param transformer
│   ├── ntoken.cpp
│   ├── url_builder.hpp       ← reconstruct stream URLs from SABR base
│   └── context_builder.hpp   ← build InnerTube context JSON
│
├── services/
│   ├── http_server.hpp       ← local REST server (cpp-httplib)
│   ├── downloader.hpp        ← stream download with Range requests
│   ├── download_manager.hpp  ← queue, progress, resume
│   └── caption_fetcher.hpp   ← fetch + parse timedtext
│
├── hooks/
│   ├── event_bus.hpp         ← progress callbacks, error events
│   └── plugin_interface.hpp  ← optional future extension points
│
├── android/
│   ├── jni_bridge.cpp        ← JNI wrapper → .so
│   └── CMakeLists.txt
│
├── linux/
│   ├── service_daemon.cpp    ← systemd-compatible daemon → .deb
│   └── CMakeLists.txt
│
└── win/
    ├── dll_exports.cpp       ← __declspec(dllexport) → .dll
    └── CMakeLists.txt
```

---

## 7. External Dependencies (C++)

| Library | Purpose | Why |
|---|---|---|
| `libcurl` | All HTTP requests | Standard, available everywhere, supports HTTPS + range requests |
| `nlohmann/json` | Parse InnerTube JSON | Header-only, fast, easy |
| `cpp-httplib` | Local web service | Header-only, no boost needed |
| `ffmpeg` (optional) | Mux video+audio | Only if bundling mux — can also expose raw streams |

No browser. No V8. No Node. No Python. No webdriver.

---

## 8. API Surface

LullabyeYT has **two API modes** depending on platform.

---

### 8.0 Android — Direct C Function Calls via JNI

On Android there is **no localhost, no web server, no sockets**. The `.so` is loaded via `System.loadLibrary("lullabyeyt")` and the app calls exported C functions directly through JNI.

```c
// Exported C API (android/jni_bridge.h)

// Initialize with config JSON (api key, client version, ntoken rules)
int lby_init(const char* config_json);

// Search — returns JSON string, caller frees with lby_free()
const char* lby_search(const char* query, const char* continuation_token);

// Get full video info + stream URLs
const char* lby_get_video(const char* video_id);

// Resolve download URLs for a video (n-param already transformed)
const char* lby_get_download_urls(const char* video_id, int preferred_itag);

// Get home feed
const char* lby_get_home(const char* continuation_token);

// Get playlist
const char* lby_get_playlist(const char* playlist_id, const char* continuation_token);

// Search inside one channel
const char* lby_search_channel(const char* channel_id, const char* query,
                               const char* continuation_token);

// Channel Shorts tab
const char* lby_get_shorts(const char* channel_id, const char* continuation_token);

// Resolve a watch/playlist URL (list=…, /playlist, RD mixes) into a page
const char* lby_get_playlist_url(const char* url, const char* page_token);

// Resolve and queue every video of a playlist URL
const char* lby_download_playlist(const char* url, const char* quality,
                                  const char* out_dir, int max_items);

// Get captions
const char* lby_get_captions(const char* video_id, const char* lang_code);

// Free a string returned by any lby_* call
void lby_free(const char* ptr);
```

The Java/Kotlin side calls these via JNI declarations:
```kotlin
external fun lbyInit(configJson: String): Int
external fun lbySearch(query: String, continuationToken: String?): String
external fun lbyGetVideo(videoId: String): String
external fun lbyGetDownloadUrls(videoId: String, preferredItag: Int): String
// ...
```

All return values are JSON strings. The caller parses them. This keeps the boundary simple and language-agnostic.

---

### 8.1 Desktop — Local Web Service (Linux / Windows)

On desktop, LullabyeYT runs a local HTTP server (default port `7731`).

### Endpoints

```
GET  /api/search?q={query}&page={continuation_token}
GET  /api/search?q={query}&channel={channelId}  ← search inside one channel
GET  /api/video/{videoId}
GET  /api/download/{videoId}?quality={itag}&format={mp4|webm}
GET  /api/stream/{videoId}?itag={itag}         ← direct stream proxy
GET  /api/playlist/{playlistId}?page={token}
GET  /api/playlist?url={watchUrl}&page={token}&video={videoId}   ← resolve any playlist URL / RD mix
GET  /api/playlist/download?url={url}&quality=720p&dir=./downloads&limit=0&dryRun=1
GET  /api/channel/{channelId}
GET  /api/shorts?channel={channelId}&page={token}                ← channel Shorts tab
GET  /api/shorts/{videoId}                                      ← Shorts metadata
GET  /api/shorts/{videoId}/download?quality=720p&download=1&dir=./downloads
GET  /api/home
GET  /api/trending
GET  /api/captions/{videoId}?lang={code}
GET  /api/storyboard/{videoId}
GET  /status                                    ← health check
```

All new endpoints return the same `{ok, data, error}` envelope.

### Response Shape (all endpoints)

```json
{
  "ok": true,
  "data": { ... },
  "error": null
}
```

### `/api/search?q=deekay`

```json
{
  "ok": true,
  "data": {
    "estimatedResults": "162644",
    "results": [
      {
        "type": "video",
        "id": "7XD69urrZPQ",
        "title": "DJ Deekay - Dudula (Official Video)",
        "thumbnail": "https://i.ytimg.com/vi/7XD69urrZPQ/hq720.jpg",
        "duration": 191,
        "channel": "DJ Deekay"
      }
    ],
    "nextPageToken": "EsYFEgZkZWVrYX..."
  }
}
```

### `/api/video/{id}`

```json
{
  "ok": true,
  "data": {
    "id": "7XD69urrZPQ",
    "title": "DJ Deekay - Dudula (Official Video)",
    "author": "DJ Deekay",
    "channelId": "UCopq69FyiHA1YDgULmxvUUA",
    "duration": 191,
    "viewCount": 187863,
    "likeCount": 4200,
    "category": "Music",
    "publishDate": "2026-10-23",
    "description": "...",
    "thumbnails": [ { "url": "...", "width": 1920, "height": 1080 } ],
    "streams": [
      { "itag": 137, "mimeType": "video/mp4", "quality": "1080p", "bitrate": 2500000 },
      { "itag": 140, "mimeType": "audio/mp4", "quality": "medium", "bitrate": 130637 }
    ],
    "captions": [
      { "lang": "en", "kind": "asr", "label": "English (auto)" }
    ],
    "isLive": false,
    "isPrivate": false
  }
}
```

### `/api/download/{id}?quality=1080p`

```json
{
  "ok": true,
  "data": {
    "videoId": "7XD69urrZPQ",
    "title": "DJ Deekay - Dudula (Official Video)",
    "downloadId": "dl_abc123",
    "videoUrl": "https://rr3---sn-...googlevideo.com/videoplayback?...&itag=137&n=TRANSFORMED",
    "audioUrl": "https://rr3---sn-...googlevideo.com/videoplayback?...&itag=140&n=TRANSFORMED",
    "expiresIn": 21540,
    "contentLength": { "video": 42000000, "audio": 3088057 }
  }
}
```

---

## 9. Updatability — When YouTube Rotates Things

YouTube changes two things periodically:

| What changes | Frequency | Impact | Our fix |
|---|---|---|---|
| `base.js` (n-transform function) | ~1–2 weeks | Downloads throttle to 50 KB/s | Re-extract rules JSON from new `base.js`, push config update |
| `clientVersion` | ~weekly | Minor — responses may differ | Update `config.hpp` value |
| `visitorData` | Per-session | None if refreshed | Auto-refresh on startup |
| `INNERTUBE_API_KEY` | Rarely | Requests fail with 403 | Update `config.hpp` |

### Update Mechanism

LullabyeYT checks a config endpoint (your server or a file you host) on startup:

```json
{
  "clientVersion": "2.20261118.01.00",
  "apiKey": "AIzaSyAO_FJ2SlqU8Q4STEHLGCilw_Y9_11qcW8",
  "nTokenRules": [ ... ]
}
```

This keeps the binary stable while allowing you to push fixes without a full release.

---

## 10. What We Do NOT Need

| Thing | Why not needed |
|---|---|
| CEF / Electron / WebView | We replicate what the browser sends, not render it |
| Node.js / V8 | n-transform is reimplemented in C++ from extracted rules |
| Selenium / Playwright | No page interaction needed — pure API calls |
| Python / Java runtime | Pure C++ with libcurl |
| YouTube Data API v3 | That's the official API — ours is the internal one with no quota |
| OAuth / login | WEB client works fine logged-out for public content |

---

## 11. What is Out of Scope (v1)

- Age-restricted content (needs auth)
- YouTube Music (different client — later)
- Comments (needs `next` endpoint parsing — later)
- Live streams (HLS/DASH — different stream type — later)
- Login / account features

Shorts, channel search, playlists-by-URL and whole-playlist downloads were
moved **into** scope in 1.1 (see §3.7–3.9 and §8).

---

## 12. Build Targets

```cmake
# Android .so
add_library(lullabyeyt SHARED android/jni_bridge.cpp ...)
target_link_libraries(lullabyeyt curl nlohmann_json)

# Linux shared lib + .deb
add_library(lullabyeyt SHARED linux/service_daemon.cpp ...)
install(TARGETS lullabyeyt DESTINATION /usr/lib)

# Windows DLL
add_library(lullabyeyt SHARED win/dll_exports.cpp ...)
```

One codebase. Three targets. CMake handles all three.

---

## 13. Capture Notes (Nov 2026)

Two browser captures sit next to the project and were used to derive the
shapes above.

### `../11/` — a desktop WEB session

`artifacts/www.youtube.com__search.json` (625 KB) — search results page:
`twoColumnSearchResultsRenderer → primaryContents → sectionListRenderer`, with
`lockupViewModel` items and a trailing `continuationItemRenderer`.

`artifacts/www.youtube.com__guide.json` — sidebar navigation.

`artifacts/www.youtube.com__player.json` — WEB player response with
`videoDetails`, `microformat`, `captions`, `storyboards`, and a
`playabilityStatus` of `UNPLAYABLE` with no `streamingData`.

`artifacts/www.youtube.com__get_watch.json` (592 KB) — the watch page's
`ytInitialData` + `playerResponse`, useful for `next`/related shapes.

`artifacts/www.youtube.com__index.html` — `ytcfg` confirms:

```
INNERTUBE_CLIENT_VERSION = 2.20261118.01.00
INNERTUBE_API_KEY        = AIzaSyAO_FJ2SlqU8Q4STEHLGCilw_Y9_11qcW8
```

### `../nothing-data/` — a Shorts session

Holds `reel_item_watch` (9 variants) and `reel_watch_sequence` responses:

```
reel/reel_item_watch
 ├── status: REEL_ITEM_WATCH_STATUS_SUCCEEDED
 ├── overlay.reelPlayerOverlayRenderer { header, menu, scrubber, nextItemButton… }
 ├── replacementEndpoint.reelWatchEndpoint { videoId, params, ustreamerConfig }
 ├── sequenceContinuation  "GnEKC0t3eWNPbGRKNFFjGAAgATCeyfXilfD67MAB…"
 └── engagementPanels[]

reel/reel_watch_sequence
 ├── entries[]            ← further reels
 ├── continuationEndpoint
 └── onResponseReceivedActions
```

Shorts responses also carry the normal `playerResponse` fields, which is why
`/api/shorts/{id}/download` can reuse the video download path unchanged.

### Live checks against `watch?v=GZjLRX_aWSA&list=RDGZjLRX_aWSA&start_radio=1`

| Check | Result |
|---|---|
| WEB `/player` | `UNPLAYABLE`, no streams, `videoDetails` present (title "deekay x lilbubblegum x letoa - ksubi jeans!", 164 s, 4,577,365 views) |
| IOS `/player` | `OK`, 27 adaptive formats, itag 140 = 2,651,271 bytes, no `n=` |
| Ranged GET on the itag 140 URL | `206 Partial Content`, 65,536 bytes |
| `/next` with `videoId` + `playlistId=RDGZjLRX_aWSA` | 25 `playlistPanelVideoRenderer` items at `contents.twoColumnWatchNextResults.playlist.playlist`, `currentIndex = 0`, `isInfinite = true` |
| `/browse` with `browseId=RD…` | HTTP 400 — confirms mixes cannot be browsed |
| `/browse` with `browseId=VLPL…` | 53 `lockupViewModel` items + continuation |
| `/browse` channel Shorts params | `shelfRenderer → horizontalListRenderer`, items are `lockupViewModel` |
| `/browse` channel search params + `query` | 38 `lockupViewModel` results |
| `FEshorts` home browse id | HTTP 400 — there is no anonymous Shorts home feed; a channel is required |
