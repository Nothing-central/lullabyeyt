# LullabyeYT

> **A native C++ YouTube extraction library. No browser. No Python. No apologies.**

LullabyeYT speaks directly to YouTube's internal InnerTube API — the same API the YouTube website itself uses — and ships as a `.so` for Android, a `.dll` for Windows, and a `.deb` for Linux. It is a full native reimplementation, not a wrapper. The extraction architecture comes from [NewPipe Extractor](https://github.com/TeamNewPipe/NewPipeExtractor) (renderer walking, browse/mix semantics). The survival techniques — the client matrix, JS challenge solving, `n`-token rewriting, PO tokens — come from [yt-dlp](https://github.com/yt-dlp/yt-dlp). Both are merged here, in C++17, as one shared library with a clean API. See [`MERGED.md`](MERGED.md) for the full design rationale.

---

## The Vibe

i genuinely do not care about YouTube's terms of service. if YouTube wants to do something about it they can come to Kenya. as long as i am breathing i will scrape YouTube. if you have a problem with that, don't use it. if you don't, welcome.

this is not a YouTube clone or a frontend. it is a backend library that does all the heavy lifting — fetching data, parsing responses, resolving streams, downloading — and exposes a clean simple API for whatever frontend wants to use it. one javascript engine for the player challenge is compiled in. nothing else at runtime.

---

## Features

### What it does

- **Search** YouTube globally, or inside a single channel
- **Home feed, trending, channels, playlists** — all browse types
- **Channel Shorts tab** — scrape and download Shorts
- **Mix / radio playlists** (RD… IDs, resolved via `/next` — not `/browse`)
- **Full video metadata** — title, author, views, description, thumbnails, duration, like count, publish date, category
- **Stream resolution** — `signatureCipher` decoding + `n`-parameter rewriting, both handled
- **Multi-client strategy** — WEB for metadata/browse, IOS for stream URLs, ANDROID for the ungated muxed fallback (itag 18)
- **Chunked download** with progress callbacks, resume support, per-format URLs
- **Captions / subtitles** — fetch and return as SRT or WebVTT
- **Storyboard previews** (scrubbing thumbnails)
- **Continuation tokens** for pagination on every result type
- **Whole-playlist download** — resolves every video and queues each track

### What it does not do (yet)

| Feature | Status |
|---|---|
| Login / accounts | Not implemented |
| Age-restricted content | Requires auth — out of scope |
| Live streams (HLS/DASH) | Out of scope for now |
| Comments | Out of scope for now |
| YouTube Music | Different client — later |

---

## How It Works

### InnerTube — the real API

YouTube has an internal API called InnerTube (`/youtubei/v1/`). Every request is a plain HTTPS POST with a JSON body that includes a `context` block identifying the client. We replicate that identity exactly and hit the endpoints directly. No browser, no WebDriver, no page rendering.

```
Your App / Frontend
      │
      │  HTTP (localhost:7731) or direct function call
      ▼
LullabyeYT  (.so / .dll / .deb)
      │
      │  HTTPS POST via libcurl
      ▼
YouTube InnerTube API  (www.youtube.com/youtubei/v1/...)
```

### The client matrix

No single InnerTube client identity works for everything. As of November 2026:

| Client | Used for | Why |
|---|---|---|
| `WEB` | Search, browse, guide, next, player metadata | The only client that returns modern `lockupViewModel` renderers |
| `IOS` | Player streaming data | Returns direct signed `googlevideo.com` URLs; WEB now returns `UNPLAYABLE` with no `streamingData` |
| `ANDROID` | Fallback streaming | Returns the progressive muxed itag 18 — ungated, full download confirmed |

`getVideo()` issues two `/player` calls: WEB first for `videoDetails` / `microformat` / captions, then IOS if `adaptiveFormats` is empty. Browse and search stay on WEB.

### JS challenge solving

Stream URLs come with two protections:

1. **`signatureCipher`** — web formats have their URL encrypted with a cipher function inside YouTube's `base.js`. Must be decoded to get a playable URL.
2. **`n` parameter** — every `googlevideo.com` URL carries an `n=` value. Without transforming it, downloads are throttled to ~50 KB/s.

The old approach (port the transform function to C++) no longer works: YouTube obfuscates the logic inside classes that are only reachable by actually *running* the script. This is exactly the same wall yt-dlp hit, and their solution is the one we use:

**An embedded QuickJS engine executes yt-dlp's own solver bundle (`thirdparty/js/yt_solver.bundle.js`) in-process.** No subprocess. No external runtime. The solver parses the player script's AST, finds the cipher and `n`-transform functions, and returns the decoded values.

```
PlayerJs::fetch(video_id)
  watch page → "jsUrl" → base.js
  disk cache by player version hash
        │
        ▼
JsSolver::solve(player_js, ciphers, n_values)
  QuickJS eval of yt_solver.bundle.js
        │
        ▼
  __lbySolve(json) → { sig: "...", n: "..." }
```

**Caching:** Solved challenges are cached per player build hash in `$XDG_CACHE_HOME/lullabyeyt/challenges/<playerhash>.json`. The player script itself is cached at `$XDG_CACHE_HOME/lullabyeyt/player/<hash>.js`. When YouTube rotates `base.js`, the solver reads the new script itself — nothing needs to be recompiled or redeployed.

> [!NOTE]
> QuickJS is an interpreter, not a JIT. Parsing and evaluating the full 2.7 MB player script takes several minutes on a desktop CPU. In practice this is never on the hot path: the ANDROID client returns itag 18 with an ungated URL that needs no solving, and IOS URLs typically carry no `n=` either. The solver fires only when a format actually requires it, results are cached per machine, and `lby_solve_challenges` accepts precomputed answers from an external JIT runtime (such as bun or Node) through the same cache format.

---

## Platforms

| Target | Output | How it loads |
|---|---|---|
| Android arm64-v8a | `liblullabyeyt.so` | `System.loadLibrary("lullabyeyt")`, called through JNI C exports |
| Linux | `liblullabyeyt.so` + `liblullabyeyt.a` + `.deb` | Link directly, or run `lullabyeyt-daemon` as a local web service |
| Windows | `lullabyeyt.dll` + `lullabyeyt.lib` | `LoadLibrary` + `GetProcAddress`, or link at build time |
| macOS arm64 | `liblullabyeyt.dylib` | Link from a native macOS application |

Android releases include **arm64-v8a** for devices and **x86_64** for Android emulators. Linux x86_64, Windows x86_64, and macOS arm64 builds are also published. Push a version tag such as `v1.0.0` to build every target and publish both per-platform archives and a combined bundle on GitHub Releases.

---

## Dependencies

| Library | How it's included | Purpose |
|---|---|---|
| `libcurl` | System (`apt`/`brew`/vcpkg) | All HTTPS requests |
| `nlohmann/json` | Header-only in `thirdparty/` | Parse InnerTube JSON responses |
| `cpp-httplib` | Header-only in `thirdparty/` | Local web service on desktop (not used on Android) |
| `quickjs` (quickjs-ng 0.10.1) | Vendored C source in `thirdparty/quickjs/` | In-process JS engine for player challenge solving |
| `yt_solver.bundle.js` | Embedded binary blob in `thirdparty/js/` | yt-dlp's AST-based sig/n solver, bundled with meriyah + astring |

Nothing at runtime beyond libcurl. The JS engine and solver are compiled into the library.

---

## Build

### Prerequisites

```sh
# Ubuntu / Debian
apt install cmake build-essential libcurl4-openssl-dev

# macOS
brew install cmake curl

# Windows (vcpkg)
vcpkg install curl:x64-windows
```

### Linux (shared lib + CLI + daemon)

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

Outputs: `build/liblullabyeyt.so`, `build/liblullabyeyt.a`, `build/lullabye-cli`, `build/lullabyeyt-daemon`

### Linux — package as .deb

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
cd build && cpack
```

Output: `build/lullabyeyt_1.0.0_amd64.deb`

### Windows (MinGW or MSVC)

```sh
cmake -S . -B build-win -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=path/to/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build build-win -j4
```

Output: `build-win/lullabyeyt.dll`, `build-win/lullabyeyt.lib`

### Android (NDK cross-compile)

Requires NDK 27+, Python 3, and vcpkg with the Android curl dependency installed. Set `VCPKG_ROOT` and `ANDROID_NDK_HOME` to your local installations.

```sh
"$VCPKG_ROOT/vcpkg" install curl:arm64-android
cmake -S android -B build-android \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DVCPKG_CHAINLOAD_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DVCPKG_TARGET_TRIPLET=arm64-android \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build-android --parallel 2
```

Output: `build-android/liblullabyeyt.so` (ARM64 Android shared library). For the x86_64 emulator, install `curl:x64-android` and use `-DVCPKG_TARGET_TRIPLET=x64-android -DANDROID_ABI=x86_64`.

---

## Quick Start

### C++ API

```cpp
#include "main/lullabye.hpp"

int main() {
    lby::Lullabye lib;
    lib.init(); // loads config, sets up clients

    // Search
    auto results = lib.search("DJ Deekay");
    for (auto& item : results.items) {
        printf("[%s] %s\n", item.id.c_str(), item.title.c_str());
    }

    // Get video metadata + resolved stream URLs
    auto video = lib.getVideo("7XD69urrZPQ");
    if (video.ok) {
        printf("Title: %s\n", video.details.title.c_str());
        printf("Duration: %d s\n", video.details.duration_seconds);
        for (auto& fmt : video.formats) {
            printf("  itag=%d  %s  %s\n",
                   fmt.itag, fmt.mime_type.c_str(), fmt.quality_label.c_str());
        }
    }

    // Resolve download URLs (n-transform applied, PO token appended)
    auto dl = lib.getDownloadUrls("7XD69urrZPQ", 0, "1080p");
    if (dl.ok) {
        printf("Video URL: %s\n", dl.video_url.c_str());
        printf("Audio URL: %s\n", dl.audio_url.c_str());
    }

    // Browse home feed
    auto home = lib.getHome();
    // Paginate: lib.getHome(home.continuation_token)

    // Get a playlist page (also works for RD... radio mixes)
    auto pl = lib.getPlaylistUrl("https://www.youtube.com/watch?v=GZjLRX_aWSA&list=RDGZjLRX_aWSA");

    // Channel Shorts tab
    auto shorts = lib.getShorts("UCopq69FyiHA1YDgULmxvUUA");

    // Captions
    std::string srt = lib.getCaptions("7XD69urrZPQ", "en", "srt");

    return 0;
}
```

### Web service (desktop)

Start the daemon:

```sh
./build/lullabyeyt-daemon
# Listening on 127.0.0.1:7731
```

Then hit it with any HTTP client:

```sh
# Search
curl "http://localhost:7731/api/search?q=DJ+Deekay"

# Video metadata + streams
curl "http://localhost:7731/api/video/7XD69urrZPQ"

# Resolved download URLs (n-transform applied)
curl "http://localhost:7731/api/download/7XD69urrZPQ?quality=1080p"

# Playlist page (works for PL…, RD… mixes, channel uploads)
curl "http://localhost:7731/api/playlist?url=https://www.youtube.com/watch?v=X%26list=RDX"

# Home feed
curl "http://localhost:7731/api/home"

# Trending
curl "http://localhost:7731/api/trending"

# Channel
curl "http://localhost:7731/api/channel/UCopq69FyiHA1YDgULmxvUUA"

# Shorts tab
curl "http://localhost:7731/api/shorts?channel=UCopq69FyiHA1YDgULmxvUUA"

# Captions
curl "http://localhost:7731/api/captions/7XD69urrZPQ?lang=en"

# Health check
curl "http://localhost:7731/status"
```

All endpoints return the same JSON envelope:

```json
{
  "ok": true,
  "data": { "..." : "..." },
  "error": null
}
```

### Android (JNI)

```kotlin
// In your Application class
System.loadLibrary("lullabyeyt")

// Declare the native functions
external fun lbyInit(configJson: String): Int
external fun lbySearch(query: String, continuationToken: String?): String
external fun lbyGetVideo(videoId: String): String
external fun lbyGetDownloadUrls(videoId: String, preferredItag: Int): String
external fun lbyGetHome(continuationToken: String?): String
external fun lbyFree(ptr: Long)   // not needed from Kotlin — strings are copied

// Use
val json = lbyGetVideo("7XD69urrZPQ")
val video = Gson().fromJson(json, VideoResponse::class.java)
```

All C exports return UTF-8 JSON strings. See [`android/jni_bridge.h`](android/jni_bridge.h) for the full C ABI and [`API.md`](API.md) for complete documentation.

---

## HTTP API Reference (port 7731)

| Method | Path | Description |
|---|---|---|
| `GET` | `/api/search?q={query}&page={token}` | Search YouTube |
| `GET` | `/api/search?q={query}&channel={channelId}` | Search inside one channel |
| `GET` | `/api/video/{videoId}` | Video metadata + stream list |
| `GET` | `/api/download/{videoId}?quality={label}` | Resolved download URLs |
| `GET` | `/api/stream/{videoId}?itag={itag}` | Direct stream proxy |
| `GET` | `/api/playlist/{playlistId}?page={token}` | Browse playlist by ID |
| `GET` | `/api/playlist?url={url}&page={token}&video={videoId}` | Resolve any playlist URL or RD mix |
| `GET` | `/api/playlist/download?url={url}&quality=720p&dir=./downloads&limit=0` | Queue playlist for download |
| `GET` | `/api/channel/{channelId}` | Channel page |
| `GET` | `/api/shorts?channel={channelId}&page={token}` | Channel Shorts tab |
| `GET` | `/api/shorts/{videoId}` | Single Short metadata |
| `GET` | `/api/shorts/{videoId}/download?quality=720p&dir=./downloads` | Download a Short |
| `GET` | `/api/home` | Home feed |
| `GET` | `/api/trending` | Trending feed |
| `GET` | `/api/captions/{videoId}?lang={code}` | Captions (SRT/VTT) |
| `GET` | `/api/storyboard/{videoId}` | Storyboard preview spec |
| `GET` | `/status` | Health check |

See [API.md](API.md) for full request/response documentation.

---

## Project Structure

```
lullabyeyt/
│
├── main/
│   ├── lullabye.hpp          ← public C++ API (the Lullabye class)
│   ├── lullabye.cpp          ← orchestrator — wires all subsystems together
│   └── config.hpp            ← client versions, API key, UA strings (update here)
│
├── api/
│   ├── innertube.hpp/cpp     ← InnerTube HTTP client (WEB / IOS / ANDROID contexts)
│   ├── player_js.hpp/cpp     ← fetches + disk-caches base.js by version hash
│   └── endpoints.hpp         ← endpoint path constants
│
├── extrators/                ← (sic — it's the folder name)
│   ├── item_parser.hpp       ← recursive renderer walker (lockupViewModel, reels, shorts…)
│   ├── search_extractor.hpp  ← parse search response → SearchResult[]
│   ├── player_extractor.hpp  ← parse player response → VideoDetails, StreamFormat[]
│   ├── browse_extractor.hpp  ← parse browse response → BrowseResult
│   ├── playlist_extractor.hpp← parse /next mix queues → PlaylistPage
│   └── format_picker.hpp     ← select best format by quality/codec preference
│
├── logic/
│   ├── js_solver.hpp/cpp     ← QuickJS ↔ yt_solver.bundle.js bridge
│   ├── stream_resolver.hpp/cpp ← applies sig/n/poToken to StreamFormat list
│   ├── ntoken.hpp/cpp        ← n-parameter transformer
│   ├── url_builder.hpp/cpp   ← reconstruct per-format URLs from SABR base URL
│   └── context_builder.hpp   ← build InnerTube context JSON blocks
│
├── services/
│   ├── http_server.hpp/cpp   ← local REST server (cpp-httplib, port 7731)
│   ├── downloader.hpp/cpp    ← chunked download with Range requests
│   ├── download_manager.hpp  ← queue, progress tracking, resume
│   └── caption_fetcher.hpp   ← fetch + parse timedtext → SRT/VTT
│
├── hooks/
│   ├── event_bus.hpp         ← progress callbacks, error events
│   └── plugin_interface.hpp  ← future extension points
│
├── thirdparty/
│   ├── quickjs/              ← quickjs-ng 0.10.1 (vendored C source, MIT)
│   ├── json/                 ← nlohmann/json (header-only)
│   ├── httplib.h             ← cpp-httplib (header-only)
│   └── js/
│       └── yt_solver.bundle.js ← yt-dlp solver + meriyah + astring (167 KB IIFE)
│
├── android/
│   ├── jni_bridge.h          ← C ABI declarations
│   ├── jni_bridge.cpp        ← JNI exports → .so
│   └── CMakeLists.txt
│
├── linux/
│   ├── service_daemon.cpp    ← systemd-compatible daemon
│   └── CMakeLists.txt
│
└── win/
    ├── dll_exports.cpp       ← __declspec(dllexport) → .dll
    └── CMakeLists.txt
```

---

## Architecture

```mermaid
flowchart TD
    subgraph Callers
        A["Android App (Kotlin/Java)"]
        B["Desktop App / Script"]
        C["Any HTTP client"]
    end

    subgraph API["Export Surface"]
        JNI["JNI C ABI\njni_bridge.cpp"]
        WS["HTTP Web Service\nHttpServer :7731"]
        CPP["C++ API\nlby::Lullabye"]
    end

    subgraph Core["Core Library"]
        ORCH["Orchestrator\nlullabye.cpp"]
        IT["InnerTubeClient\nWEB / IOS / ANDROID"]
        PJS["PlayerJs\nbase.js cache"]
        SE["search_extractor"]
        PE["player_extractor"]
        BE["browse_extractor"]
        PLE["playlist_extractor"]
        IP["item_parser\nrenderer walker"]
        SR["StreamResolver\nsig + n + poToken"]
        JS["JsSolver\nQuickJS engine"]
        NT["NTokenTransformer"]
        UB["UrlBuilder"]
        DL["Downloader\nchunked Range GETs"]
        DM["DownloadManager\nqueue + progress"]
        CF["CaptionFetcher"]
        EB["EventBus\nprogress callbacks"]
    end

    subgraph Third["Third-party (compiled in)"]
        QJS["quickjs-ng 0.10.1"]
        YTS["yt_solver.bundle.js\n167 KB IIFE"]
        CURL["libcurl"]
        NJ["nlohmann/json"]
    end

    subgraph YT["YouTube InnerTube API"]
        YT1["/youtubei/v1/search"]
        YT2["/youtubei/v1/player"]
        YT3["/youtubei/v1/browse"]
        YT4["/youtubei/v1/next"]
        YT5["googlevideo.com CDN"]
    end

    A --> JNI --> CPP
    B --> CPP
    C --> WS --> CPP
    CPP --> ORCH
    ORCH --> IT
    ORCH --> SE & PE & BE & PLE
    SE & BE & PLE --> IP
    ORCH --> SR
    SR --> JS & NT & UB
    JS --> QJS
    JS --> YTS
    ORCH --> DL & DM & CF
    DL --> EB
    IT --> CURL
    DL --> CURL
    CF --> CURL
    IT --> NJ
    CURL --> YT1 & YT2 & YT3 & YT4 & YT5
```

---

## C Export ABI

The full library surface is plain C, declared in `android/jni_bridge.h` and exported from `win/dll_exports.cpp`. All strings are UTF-8 JSON, allocated by the library and released with `lby_free`.

```c
int         lby_init(const char* config_json);
const char* lby_search(const char* query, const char* continuation);
const char* lby_search_channel(const char* channel_id, const char* query, const char* continuation);
const char* lby_get_video(const char* video_id);
const char* lby_get_streams(const char* video_id, const char* po_token);
const char* lby_get_download_urls(const char* video_id, int preferred_itag);
const char* lby_get_home(const char* continuation);
const char* lby_get_trending(const char* continuation);
const char* lby_get_playlist(const char* playlist_id, const char* continuation);
const char* lby_get_channel(const char* channel_id, const char* continuation);
const char* lby_get_shorts(const char* channel_id, const char* continuation);
const char* lby_get_playlist_url(const char* url, const char* page_token);
const char* lby_download_playlist(const char* url, const char* quality, const char* out_dir, int max_items);
const char* lby_get_captions(const char* video_id, const char* lang_code);
const char* lby_solve_challenges(const char* player_js, const char* ciphers_json, const char* ns_json);
const char* lby_player_js_version(void);
void        lby_free(const char* ptr);
```

---

## Keeping It Working

YouTube rotates things. Here is what drifts and how to fix it:

| What changes | How often | Impact | Fix |
|---|---|---|---|
| `base.js` player script | Every 1–2 weeks | Throttled downloads if solver cache is cold | Solver reads the new script automatically; cache refreshes once per machine |
| `clientVersion` | ~Weekly | Minor — responses may differ | Update `lby::config::CLIENT_VERSION` in `main/config.hpp` |
| `visitorData` | Per-session | None if refreshed | Auto-refreshed on `init()` |
| `INNERTUBE_API_KEY` | Rarely | 403 on all requests | Update `lby::config::API_KEY` in `main/config.hpp` |

The init JSON passed to `lby_init()` / `Lullabye::init()` can override all of these at runtime without recompiling:

```json
{
  "clientVersion": "2.20261118.01.00",
  "apiKey": "AIzaSyAO_FJ2SlqU8Q4STEHLGCilw_Y9_11qcW8",
  "visitorData": "<base64 token>",
  "poToken": "<GVS PO token>",
  "playerCacheDir": "/tmp/lby"
}
```

---

## Known Limits

- **`gir=yes` CDN gate:** googlevideo serves only the first ~2 MiB of an adaptive-format URL in some session/IP combinations, returning 403 for later byte ranges. This is not fixed by PO tokens or re-minting URLs. Muxed itag 18 (ANDROID client) is not gated and downloads completely. Adaptive formats are resolved and listed, but a full adaptive download may still be refused by the CDN.
- **No login:** Any content that requires a signed-in account is out of scope.
- **QuickJS is an interpreter:** Challenge solving is slow (minutes for a fresh player build). Never call it on the UI thread on Android. It is off the hot path in normal use — the ANDROID client's itag 18 never triggers it.

---

## Inspiration

**[NewPipe Extractor](https://github.com/TeamNewPipe/NewPipeExtractor)** — does this in Java for Android. The renderer-walking approach (`item_parser.hpp`), browse IDs, channel tab params, mix/radio semantics via `/next`, and chunked download strategy all trace back here.

**[yt-dlp](https://github.com/yt-dlp/yt-dlp)** — does this in Python for the CLI. The multi-client strategy (WEB/IOS/ANDROID), JS challenge solving via an embedded runtime, `n`-parameter rewriting, `signatureCipher` decoding, PO tokens, and format de-duplication all come from yt-dlp's playbook.

Both are maintained by people who care. This port exists because I want one binary, in C++, that runs everywhere without dragging in a Python or Java runtime. See [`MERGED.md`](MERGED.md) for the exact mapping of which piece came from which project.

---

## License

the source code will probably be open. i have not decided yet.
