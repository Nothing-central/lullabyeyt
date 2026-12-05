# LullabyeYT — Installation & Usage Guide

This guide covers building and installing `liblullabyeyt.so` (and the `.deb` package), launching the `lullabyeyt-daemon` HTTP service, and using both the native shared library and the web API with a real playlist sample (`https://youtu.be/AyAcGYNOquU?list=RDAyAcGYNOquU`).

---

## 1. Prerequisites

- **C++17 compiler** (`g++` or `clang++`)
- **CMake** ≥ 3.16
- **libcurl** development headers (`libcurl4-openssl-dev` on Debian/Ubuntu)
- **Python 3** (used at build time by `scripts/embed_file.py` to embed `thirdparty/js/yt_solver.bundle.js`)

On Debian / Ubuntu:

```bash
sudo apt update
sudo apt install -y build-essential cmake libcurl4-openssl-dev python3
```

---

## 2. Build

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

This produces inside `build/`:
- `liblullabyeyt.so` — Shared library (C ABI + C++ symbols)
- `liblullabyeyt-static.a` — Static library
- `lullabyeyt-daemon` — Standalone HTTP web service
- `lullabye-cli` — CLI tool
- `unit-tests` — Unit test runner

Verify the build with:

```bash
./build/unit-tests
```

## WE MIGHT WIRE A GITHUB RELEASE SO THAT YOU CAN DOWNLOAD FROM GITHUB EASILY SOON OR LATER 

---

## 3. Installing `liblullabyeyt.so`

### Option A — System-wide install via CMake

Installs `liblullabyeyt.so`, `liblullabyeyt-static.a`, `lullabyeyt-daemon`, and headers into `/usr/local` (or your `CMAKE_INSTALL_PREFIX`):

```bash
sudo cmake --install build
sudo ldconfig
```

Verify the linker can find it:

```bash
ldconfig -p | grep lullabyeyt
```

### Option B — Build & install a `.deb` package

```bash
cd build
cpack -G DEB
sudo dpkg -i lullabyeyt-1.0.0-Linux.deb
```

### Option C — Use locally without system install

Load `./build/liblullabyeyt.so` directly via `dlopen` / Python `ctypes`, or run binaries with:

```bash
LD_LIBRARY_PATH=./build ./your-app
```

### Option D — Android `.so` (NDK)

Cross-compile with the Android NDK toolchain and copy `liblullabyeyt.so` into your app's `app/src/main/jniLibs/<abi>/`:

```bash
"$VCPKG_ROOT/vcpkg" install curl:arm64-android
cmake -S android -B build-android \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DVCPKG_CHAINLOAD_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DVCPKG_TARGET_TRIPLET=arm64-android \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build-android --parallel 2
```

The x86_64 Android emulator build uses `curl:x64-android`, `-DVCPKG_TARGET_TRIPLET=x64-android`, and `-DANDROID_ABI=x86_64`. Copy the resulting library into `app/src/main/jniLibs/<abi>/` and load it in Kotlin/Java with `System.loadLibrary("lullabyeyt")`.

---

## 4. Launching the Web Service

Start `lullabyeyt-daemon`:

```bash
# Default: 127.0.0.1:7731
./build/lullabyeyt-daemon

# Or if installed system-wide:
lullabyeyt-daemon
```

Options:

```text
Usage: lullabyeyt-daemon [options]
  --host <ip>       Listen host (default: 127.0.0.1)
  --port <port>     Listen port (default: 7731)
  --config <path>   Path to config.json
  --help, -h        Show this help message
```

To expose on your LAN or server:

```bash
lullabyeyt-daemon --host 0.0.0.0 --port 7731
```

---

## 5. Sample Usage (Playlist: `https://youtu.be/AyAcGYNOquU?list=RDAyAcGYNOquU`)

In this URL:
- **Video ID:** `AyAcGYNOquU`
- **Playlist / Mix ID:** `RDAyAcGYNOquU`

### A. Using `liblullabyeyt.so` directly (Python `ctypes`)

All C exports are declared in `android/jni_bridge.h`. Every returned `const char*` is a UTF-8 JSON string allocated by the library and must be freed with `lby_free()`.

```python
import ctypes
import json

lib = ctypes.CDLL("./build/liblullabyeyt.so")
lib.lby_init.argtypes = [ctypes.c_char_p]
lib.lby_init.restype = ctypes.c_int
lib.lby_get_playlist_url.argtypes = [ctypes.c_char_p, ctypes.c_char_p]
lib.lby_get_playlist_url.restype = ctypes.c_void_p
lib.lby_get_download_urls.argtypes = [ctypes.c_char_p, ctypes.c_int]
lib.lby_get_download_urls.restype = ctypes.c_void_p
lib.lby_free.argtypes = [ctypes.c_void_p]

def call_json(ptr):
    raw = ctypes.cast(ptr, ctypes.c_char_p).value.decode("utf-8")
    lib.lby_free(ptr)
    return json.loads(raw)

# 1. Initialize
assert lib.lby_init(None) == 0

# 2. Resolve playlist / mix URL
playlist = call_json(
    lib.lby_get_playlist_url(b"https://youtu.be/AyAcGYNOquU?list=RDAyAcGYNOquU", None)
)
print(json.dumps(playlist, indent=2))

# 3. Resolve download URLs for the video
dl = call_json(lib.lby_get_download_urls(b"AyAcGYNOquU", 0))
print(json.dumps(dl, indent=2))
```

**Sample `lby_get_download_urls("AyAcGYNOquU", 0)` output:**

```json
{
  "data": {
    "audioItag": 0,
    "audioUrl": "",
    "contentLength": null,
    "expiresIn": 21540,
    "title": "DeeKay x Slevpy808 - Gas Pedal",
    "videoId": "AyAcGYNOquU",
    "videoItag": 18,
    "videoUrl": "https://rr7---sn-n545gpjvh-ocvr.googlevideo.com/videoplayback?expire=1795704891&...&itag=18&..."
  },
  "ok": true
}
```

### B. Using C++ directly

```cpp
#include "main/lullabye.hpp"
#include <iostream>

int main() {
    lby::Lullabye yt;
    yt.init();

    auto page = yt.getPlaylistUrl("https://youtu.be/AyAcGYNOquU?list=RDAyAcGYNOquU");
    std::cout << page.toJsonString() << "\n";

    auto dl = yt.getDownloadUrls("AyAcGYNOquU", 0, "720p");
    std::cout << dl.toJsonString() << "\n";
}
```

Compile against the installed `.so`:

```bash
g++ -std=c++17 app.cpp -I/usr/local/include/lullabyeyt -llullabyeyt -o app
```

### C. Using the CLI (`lullabye-cli`)

```bash
./build/lullabye-cli playlist "https://youtu.be/AyAcGYNOquU?list=RDAyAcGYNOquU"
./build/lullabye-cli video AyAcGYNOquU
./build/lullabye-cli download-url AyAcGYNOquU 720p
./build/lullabye-cli download-playlist "https://youtu.be/AyAcGYNOquU?list=RDAyAcGYNOquU" 720p ./downloads 5
```

### D. Using the HTTP Web Service (`curl`)

#### 1. Health check — `GET /status`

```bash
curl -s http://127.0.0.1:7731/status
```

```json
{
  "data": {
    "downloads": 0,
    "service": "LullabyeYT",
    "status": "online",
    "version": "2.20261118.01.00"
  },
  "error": null,
  "ok": true
}
```

#### 2. Resolve Playlist / Mix URL — `GET /api/playlist?url=...`

```bash
curl -s --get \
  --data-urlencode "url=https://youtu.be/AyAcGYNOquU?list=RDAyAcGYNOquU" \
  http://127.0.0.1:7731/api/playlist
```

```json
{
  "data": {
    "currentIndex": 0,
    "currentVideoId": "AyAcGYNOquU",
    "isMix": true,
    "items": [
      {
        "channelName": "DeeKay",
        "durationText": "2:27",
        "id": "AyAcGYNOquU",
        "isShort": false,
        "thumbnail": "https://i.ytimg.com/vi/AyAcGYNOquU/hqdefault.jpg?...",
        "title": "DeeKay x Slevpy808 - Gas Pedal",
        "type": "video",
        "viewCountText": ""
      },
      {
        "channelName": "Toxic チーム",
        "durationText": "2:36",
        "id": "nzc7qEjL9Uc",
        "isShort": false,
        "thumbnail": "https://i.ytimg.com/vi/nzc7qEjL9Uc/hqdefault.jpg?...",
        "title": "YCK - Fast Lane",
        "type": "video",
        "viewCountText": ""
      }
    ],
    "nextPageToken": "mix|sgmX5ImThLs|25|OAE%3D",
    "playlistId": "RDAyAcGYNOquU",
    "title": "Mix - DeeKay x Slevpy808 - Gas Pedal",
    "url": "https://youtu.be/AyAcGYNOquU?list=RDAyAcGYNOquU"
  },
  "error": null,
  "ok": true
}
```

Pass `&page=mix|sgmX5ImThLs|25|OAE%3D` to fetch the next page of the mix.

#### 3. Video Details & Streams — `GET /api/video/{videoId}`

```bash
curl -s http://127.0.0.1:7731/api/video/AyAcGYNOquU
```

```json
{
  "data": {
    "author": "DeeKay",
    "captions": [
      { "kind": "asr", "lang": "en", "name": "English (auto-generated)" }
    ],
    "category": "People & Blogs",
    "channelId": "UCOlYt2CaZkyfyV3qN5szNFA",
    "description": "OUT ON ALL PLATS!!!...",
    "duration": 146,
    "id": "AyAcGYNOquU",
    "isLive": false,
    "isPrivate": false,
    "publishDate": "2023-07-06T23:23:14-07:00",
    "streams": [
      {
        "bitrate": 688631,
        "contentLength": 12043864,
        "height": 720,
        "isAudio": false,
        "isVideo": true,
        "itag": 136,
        "mimeType": "video/mp4; codecs=\"avc1.4D401F\"",
        "quality": "720p",
        "url": "https://rr7---sn-n545gpjvh-ocvr.googlevideo.com/videoplayback?...",
        "width": 716
      }
    ],
    "thumbnails": [
      { "height": 94, "url": "https://i.ytimg.com/vi/AyAcGYNOquU/hqdefault.jpg?...", "width": 168 }
    ],
    "title": "DeeKay x Slevpy808 - Gas Pedal",
    "viewCount": 715348
  },
  "error": null,
  "ok": true
}
```

#### 4. Resolve Download URL — `GET /api/download/{videoId}?quality=720p`

```bash
curl -s "http://127.0.0.1:7731/api/download/AyAcGYNOquU?quality=720p"
```

```json
{
  "data": {
    "audioItag": 0,
    "audioUrl": "",
    "contentLength": null,
    "downloadId": "dl_AyAcGYNOquU",
    "expiresIn": 21540,
    "title": "DeeKay x Slevpy808 - Gas Pedal",
    "videoId": "AyAcGYNOquU",
    "videoItag": 18,
    "videoUrl": "https://rr7---sn-n545gpjvh-ocvr.googlevideo.com/videoplayback?..."
  },
  "error": null,
  "ok": true
}
```

Add `&download=1&dir=./downloads` to enqueue the download locally on the daemon, then poll `GET /api/tasks` or `GET /api/tasks/{taskId}`.

#### 5. Batch Resolve / Download Playlist — `GET /api/playlist/download`

```bash
curl -s --get \
  --data-urlencode "url=https://youtu.be/AyAcGYNOquU?list=RDAyAcGYNOquU" \
  --data-urlencode "limit=2" \
  --data-urlencode "dryRun=1" \
  http://127.0.0.1:7731/api/playlist/download
```

```json
{
  "data": {
    "downloaded": false,
    "failed": 0,
    "isMix": true,
    "items": [
      {
        "audioItag": 0,
        "audioUrl": "",
        "ok": true,
        "title": "DeeKay x Slevpy808 - Gas Pedal",
        "videoId": "AyAcGYNOquU",
        "videoItag": 18,
        "videoUrl": "https://rr7---sn-n545gpjvh-ocvr.googlevideo.com/videoplayback?..."
      },
      {
        "audioItag": 0,
        "audioUrl": "",
        "ok": true,
        "title": "YCK - Fast Lane",
        "videoId": "nzc7qEjL9Uc",
        "videoItag": 18,
        "videoUrl": "https://rr7---sn-n545gpjvh-ocvr.googlevideo.com/videoplayback?..."
      }
    ],
    "ok": true,
    "playlistId": "RDAyAcGYNOquU",
    "quality": "720p",
    "resolved": 2,
    "title": "Mix - DeeKay x Slevpy808 - Gas Pedal",
    "url": "https://youtu.be/AyAcGYNOquU?list=RDAyAcGYNOquU"
  },
  "error": null,
  "ok": true
}
```

Omit `dryRun=1` (and optionally pass `&dir=./downloads`) to enqueue all resolved tracks in the daemon's download manager.

---

## Further Documentation

- [API.md](API.md) — Complete C++, C ABI, and HTTP API reference
- [RESPONSES.md](RESPONSES.md) — All JSON response schemas and examples
- [README.md](README.md) — Project overview and architecture
- [CONTRIBUTING.md](CONTRIBUTING.md) — Development and contribution guide
