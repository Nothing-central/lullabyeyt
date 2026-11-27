# Contributing to LullabyeYT

YouTube breaks things constantly. This project exists because I'm going to keep scraping it regardless, and I'd rather have help doing it right than do it alone and badly. If you have something useful to add, great — read this first.

---

## Philosophy

This is a scraping library. It has no authorization with YouTube, it does not care about YouTube's Terms of Service, and it never will. If that bothers you, this is the wrong project.

The code is C++17, it ships as a shared library, and it has zero runtime dependencies on Python, Node, a browser, or anything else that isn't either statically linked or available as a system `.so`. That is a hard constraint, not a preference. Every design decision flows from it.

**Direct > clever.** If a JSON path works, use it. If renderer walking is required (it usually is — YouTube changes paths constantly), walk the tree. Don't add abstractions for their own sake.

**No exceptions across the public API.** Every function that can fail returns a struct with `ok` and `error` fields. The caller decides what to do with an error; we don't throw at them.

**No login, no cookies, no browser.** The scope of this project is anonymous InnerTube. The moment you add an auth flow, you've added a whole different problem. Don't.

If you are going to contribute: be direct about what your change does, be honest if something is broken or limited, and don't send vague pull requests with no test coverage.

## Good first issues

Issues marked `good first issue` are scoped for a first contribution and should include enough context to reproduce or implement the work. If you want to take one, comment on the issue before starting so maintainers can avoid duplicate work. Pull requests should use the repository template and include the commands used to verify the change.

---

## What We Want

### New extractors and response parsers

YouTube's InnerTube responses are JSON but the schema changes without notice. The existing parsers use **renderer walking** (see `extrators/item_parser.hpp`) rather than fixed key paths — this is load-bearing architecture taken from NewPipe. If you're adding a new extractor:

- Walk the tree; don't hardcode paths like `["contents"][0]["twoColumnSearchResultsRenderer"]`
- Handle the case where a renderer simply isn't there (return `ok = false`, set `error`)
- Add a unit test with a real InnerTube response sample (redact anything sensitive)

Extractors we'd welcome:

- Comment extractor (`/next` with continuation)
- Related videos / `watchNextResults` parser
- Channel community posts
- Shorts feed parser improvements (the `shortsLockupViewModel` and `reelItemRenderer` paths both exist and both need handling)
- Better `videoDetails` parsing (description, chapters, like count where available)

### Bug fixes for YouTube layout changes

InnerTube response schemas drift constantly. If a renderer key vanishes or moves, the fix is usually two lines. What we need from you:

1. A concrete sample of the broken response (even a minimal reproduction)
2. The fix in the relevant `*_extractor.cpp`
3. A test case that would have caught the regression

Don't file an issue that just says "search is broken". Tell us what the response looks like now vs. what the parser expects.

### Performance: caching, connection pooling, memory

The HTTP client (`api/innertube.cpp`) currently opens a new connection for every request. CURL has connection pooling; it's not wired up. If you want to fix that, great — just don't change the API surface.

The player JS cache (`api/player_js.cpp`) writes to `$XDG_CACHE_HOME/lullabyeyt/player/<hash>.js`. The challenge answer cache goes to `$XDG_CACHE_HOME/lullabyeyt/challenges/<hash>.json`. Both are file-based and uncoordinated if you run two instances. If you want to add locking, do it without introducing a platform dependency.

Memory: we don't do anything exotic. If you find an allocation that can be avoided or a string copy that can be a view, the patch is welcome.

### New platform targets

Currently tested and shipping:

| Target | Output |
|---|---|
| Linux x86_64 | `liblullabyeyt.so`, `lullabyeyt-daemon`, `lullabye-cli`, `.deb` |
| Windows x86_64 | `lullabyeyt.dll` |
| Android arm64 | `liblullabyeyt.so` (NDK 27, `aarch64-linux-android26`) |

Platforms we'd accept:

- macOS (`.dylib`) — CURL and QuickJS both build there, it's just untested
- Android x86_64 (for emulators)
- Windows ARM64

Do **not** add platform-specific code to `main/`, `api/`, `extrators/`, or `logic/`. Platform shims belong in `linux/`, `win/`, or `android/`.

### Tests

The test file is `tests/unit_tests.cpp`. It uses plain `assert()` and writes to stdout. No test framework. Keep it that way.

We want:

- Parser tests for every extractor (see the existing pattern — embed a sample JSON response, parse it, assert on the output)
- Edge case tests: empty response, partial response, missing renderer keys
- URL manipulation tests (`logic/url_builder.cpp`, `logic/stream_resolver.cpp`)
- Round-trip tests for caption format conversion (SRT ↔ WebVTT)

---

## What We Do NOT Want

### Login and auth flows

No cookie handling. No `VISITOR_INFO1_LIVE`. No `SAPISID`. No `__Secure-3PAPISID`. No age-restricted video workarounds. If a video requires a logged-in account to access, we don't serve it, and that's by design.

The `DEFAULT_VISITOR_DATA` in `config.hpp` is a logged-out visitor token captured from a real session. That's the ceiling. Don't go above it.

### Browser runtime dependencies

No CEF. No Electron. No Playwright. No Puppeteer. No Chrome DevTools Protocol. The JS challenge is handled by QuickJS, embedded and statically linked. If you think you need a browser for something, you probably don't — look harder at what the browser is actually doing.

### Breaking the C API without a deprecation plan

The C API surface is in `android/jni_bridge.h`. Everything there is callable from Android Java/Kotlin via JNI and from Windows applications via `GetProcAddress`. Breaking it means breaking consumers who don't even know this project exists.

**Rule:** if you want to change a function signature in `jni_bridge.h`, you must:

1. Add the new signature under a new name (e.g. `lby_get_video_v2`)
2. Keep the old name working (even if it's a wrapper)
3. Mark the old name deprecated with a comment
4. Document the deprecation in the PR description

---

## Code Style

**Language:** C++17. No C++20 features, no compiler extensions.

**No exceptions across the public API.** Use the `ok` / `error` pattern:

```cpp
struct MyResult {
    bool ok = false;
    std::string error;
    // ... fields ...
};
```

If an internal function can throw (e.g. `nlohmann::json` parsing), catch at the boundary and return an error result. Never let an exception escape a function that is callable from C.

**Prefer `std` over Boost.** We don't have Boost as a dependency. If you're reaching for Boost for something, there's probably a `std::` equivalent in C++17.

**Naming conventions:**

| Thing | Convention | Example |
|---|---|---|
| Namespace | lowercase | `lby` |
| Classes / structs | PascalCase | `SearchExtractor`, `StreamFormat` |
| Member variables | `snake_case` | `continuation_token`, `best_thumbnail_url` |
| Free functions | `snake_case` | `sanitizeFilename`, `downloadFilePath` |
| Static class methods | PascalCase | `SearchExtractor::parse()`, `FormatPicker::pickBestAudio()` |
| Constants | `ALL_CAPS` | `API_KEY`, `SERVICE_PORT` |
| Enum values | `ALL_CAPS` or `PascalCase` | match what already exists near the code |

**Headers:** `#pragma once`, not include guards.

**JSON:** `nlohmann::json` everywhere. Use `value("key", default)` instead of `at("key")` when the key may be absent. When iterating unknown structures, use `contains()` checks.

**Formatting:** 4-space indentation. 100-char line limit. Braces on the same line as the control statement. No trailing whitespace. No tabs.

**Includes:** system headers first, then third-party, then project headers. Alphabetical within each group.

---

## How to Build

**Dependencies:**

- CMake ≥ 3.16
- A C++17 compiler (GCC 9+, Clang 10+, MSVC 2019+)
- libcurl (dev headers)
- Python 3 (only at build time, for `scripts/embed_file.py` which embeds the JS bundle)

**Standard build (Linux/macOS):**

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

This produces:
- `build/liblullabyeyt.so` — shared library
- `build/liblullabyeyt.a` — static library
- `build/lullabyeyt-daemon` — web service daemon (port 7731)
- `build/lullabye-cli` — CLI tool
- `build/unit-tests` — test binary

**Debug build:**

```sh
cmake -S . -B build-debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build-debug -j$(nproc)
```

**Windows (MSVC, Developer Command Prompt):**

```sh
cmake -S . -B build -G "Ninja" -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

You will need to supply `CURL_ROOT` or install libcurl via vcpkg:

```sh
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build build
```

**Android cross-compile (NDK 27, aarch64):**

```sh
cmake -S . -B build-android \
  -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake \
  -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=android-26 \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build-android -j$(nproc)
```

Replace `$NDK` with your NDK root path. You need an Android build of libcurl — the NDK does not include one.

**Package (.deb):**

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
cd build && cpack
```

---

## How to Run Tests

```sh
./build/unit-tests
```

Expected output:

```
=========================================
Running LullabyeYT Unit Tests
=========================================
[Test] NTokenTransformer ... PASSED
[Test] UrlBuilder ... PASSED
[Test] FormatPicker ... PASSED
[Test] SearchExtractor ... PASSED
[Test] CaptionFetcher ... PASSED
[Test] Playlist URL parsing ... PASSED
[Test] Mix playlist extractor ... PASSED
[Test] Shorts shelf parsing ... PASSED
[Test] EventBus ... PASSED
[Test] StreamResolver ... PASSED
[Test] Download file names ... PASSED
[Test] JNI / C API ... PASSED
=========================================
ALL UNIT TESTS PASSED SUCCESSFULLY!
=========================================
```

If a test fails, the binary aborts with the failing `assert()`. Check which test function it's in (the `[Test] Name ...` line before the abort) and work backwards.

**All tests must pass before you open a PR.** No exceptions.

---

## How to Add a New Extractor

Here's the full pattern. We'll use `comment_extractor` as the example.

### 1. Create the header

`extrators/comment_extractor.hpp`:

```cpp
#pragma once
#include <string>
#include <vector>

namespace lby {

struct CommentItem {
    std::string id;
    std::string author;
    std::string author_id;
    std::string text;
    std::string like_count_text;
    std::string published_time_text;
    bool is_pinned = false;
};

struct CommentResult {
    bool ok = false;
    std::string error;
    std::string continuation_token;
    std::vector<CommentItem> items;

    std::string toJsonString() const;
};

class CommentExtractor {
public:
    static CommentResult parse(const std::string& raw_json);
};

} // namespace lby
```

Rules:
- Always have `ok` and `error` in the result struct
- Always have `toJsonString()` in the result struct
- The `parse()` method is always `static`, always takes `const std::string&`
- Use `std::vector` for collections

### 2. Create the implementation

`extrators/comment_extractor.cpp`:

```cpp
#include "comment_extractor.hpp"
#include <nlohmann/json.hpp>
#include <sstream>

using json = nlohmann::json;

namespace lby {

CommentResult CommentExtractor::parse(const std::string& raw_json) {
    CommentResult result;
    try {
        auto j = json::parse(raw_json);
        // Walk the tree — do NOT hardcode a path that will break next month.
        // Use item_parser.hpp helpers if you're walking renderers.
        // ...
        result.ok = true;
    } catch (const std::exception& e) {
        result.error = e.what();
    }
    return result;
}

std::string CommentResult::toJsonString() const {
    // Build a JSON string from the struct fields.
    // Use nlohmann::json for this too.
    json j;
    j["ok"] = ok;
    j["error"] = ok ? nullptr : json(error);
    // ... fill items ...
    return j.dump();
}

} // namespace lby
```

### 3. Add to CMakeLists.txt

Add your `.cpp` to `CORE_SOURCES` in `CMakeLists.txt`:

```cmake
set(CORE_SOURCES
    # ... existing files ...
    extrators/comment_extractor.cpp
    # ...
)
```

### 4. Wire it into `Lullabye`

If the extractor is exposed through the main API:

- Add a method to `main/lullabye.hpp` and implement it in `main/lullabye.cpp`
- Add a C export to `android/jni_bridge.h` and `android/jni_bridge.cpp`
- Add an HTTP route in `services/http_server.cpp`

The pattern for `lullabye.cpp` is always:

```cpp
CommentResult Lullabye::getComments(const std::string& video_id,
                                    const std::string& continuation) {
    // 1. Build InnerTube request JSON
    // 2. POST to the right endpoint (usually /next)
    // 3. Parse the response with CommentExtractor::parse()
    // 4. Return the result
}
```

### 5. Add a test

Add a `testCommentExtractor()` function to `tests/unit_tests.cpp`. Embed a minimal but real InnerTube response in a raw string literal. Assert on:

- `result.ok == true`
- item count
- at least one specific field value
- the continuation token if present

Call it from `main()` at the bottom of the test file.

---

## How to Update the YouTube Client Version

When YouTube bumps its web app version (you'll know because InnerTube starts returning errors or the response format changes), update `main/config.hpp`:

```cpp
// YouTube web client version (from ytcfg.INNERTUBE_CLIENT_VERSION)
inline constexpr const char* CLIENT_VERSION = "2.20261118.01.00";
```

**How to find the new version:**

1. Open YouTube in a browser, open DevTools
2. In the console: `ytcfg.get("INNERTUBE_CLIENT_VERSION")`
3. Update `CLIENT_VERSION`
4. While you're there: check `ytcfg.get("INNERTUBE_API_KEY")` and update `API_KEY` if it changed (it rarely does)
5. If the IOS or ANDROID client starts failing, update `IOS_CLIENT_VERSION` and `ANDROID_CLIENT_VERSION` the same way — you'll need to find current values from the respective app release notes or by capturing traffic from a real device

Bump the IOS and ANDROID versions from real app releases:
- IOS: Check the iOS App Store for the current YouTube app version
- ANDROID: Check the Play Store or APKMirror for the current YouTube APK version

After updating, run the full test suite. If a test that was using a hardcoded response sample now fails, the sample may need to be refreshed too.

---

## How to Update the JS Solver Bundle

The JS solver (`thirdparty/js/yt_solver.bundle.js`) is yt-dlp's `yt.solver.core.js` bundled with meriyah and astring into a single IIFE. It is embedded into the binary at build time by `scripts/embed_file.py`.

**When to update:** when yt-dlp releases a new `yt.solver.core.js` that handles a new player obfuscation pattern.

**Steps:**

1. Get the new `yt.solver.core.js` from the [yt-dlp repository](https://github.com/yt-dlp/yt-dlp) (`yt_dlp/jsinterp/jsc/yt.solver.core.js`)

2. Bundle it:

```sh
bun build yt.solver.core.js \
  --format=iife \
  --minify \
  --outfile thirdparty/js/yt_solver.bundle.js
```

   If you don't have bun: `npm install -g bun` or use `esbuild` with `--bundle --format=iife --minify`.

3. Rebuild — CMake will detect that `yt_solver.bundle.js` changed and re-run `embed_file.py` automatically:

```sh
cmake --build build
```

4. Test the solver. The `testStreamResolver()` test in `unit_tests.cpp` covers the sig/n plumbing at the C++ level, but to verify that the new bundle actually solves challenges you need a real player script. Use the daemon or CLI against a real video:

```sh
./build/lullabye-cli <video_id>
```

   If formats resolve without a `signatureCipher` warning, the solver is working.

> **Note:** As documented in `MERGED.md §2`, the QuickJS interpreter is slow for this workload (minutes, not seconds, for a cold player). The bundle is correct and cached — once a player version is solved, the answer is on disk and subsequent calls are instant. If you need sub-second solving in development, run the bundle under Node or Bun directly and feed the result through the cache file.

---

## PR Process

### What a good PR looks like

- **One thing.** Don't fix a parser bug and add a new extractor and refactor the downloader in the same PR. Split it.
- **Tests.** If you touched a parser, there's a test. If the test didn't exist before, you wrote it.
- **Builds clean.** Zero new warnings. If you're introducing a warning that was already there, note it in the PR but fix it anyway.
- **Description says what broke.** For bug fixes: what was the broken response, what does the fix do, is there a test that would have caught it.
- **Description says what's new.** For features: what does it do, how does someone use it, what are the limits.
- **C API changes have a deprecation plan.** See above.
- **Small diff.** Reviewers have finite time. 200 lines of meaningful change is a good PR. 2000 lines is a problem.

### What will be rejected

- Login / auth code of any kind
- Browser runtime dependencies
- Code that breaks `./build/unit-tests`
- Code that introduces `boost::` as a dependency
- C++ exceptions propagating across public API boundaries
- Changes to `jni_bridge.h` that break the existing C signatures without a deprecation wrapper
- "Cleanup" PRs that only rename things or reformat code (run the formatter yourself before you commit; don't send a PR that is only whitespace changes)
- Features that are explicitly out of scope: live streams, age-restricted content, authenticated endpoints

If you're unsure whether something is in scope, open an issue first and ask. That's cheaper than a full implementation that gets turned down.

---

## Reporting a Broken Endpoint

YouTube changes InnerTube constantly. If something stops working, file an issue with:

1. **Which function broke.** `getVideo`, `search`, `getHome`, `getChannel`, etc.
2. **What it returns now.** The raw JSON response from InnerTube if you can get it, or at least the error field from the returned struct.
3. **What it returned before** (if you know).
4. **Which version of the client config you're using.** Check `config.hpp` — specifically `CLIENT_VERSION`, `IOS_CLIENT_VERSION`, `ANDROID_CLIENT_VERSION`.
5. **A reproduction case.** A video ID or search query that triggers it.

Don't just say "search is broken". That tells us nothing.

If you've already identified the fix (a new renderer key, a moved JSON path, a changed client version), skip the issue and open a PR with a test that covers the broken case.

---

## Versioning

The version is set in `CMakeLists.txt`:

```cmake
project(lullabyeyt VERSION 1.0.0 LANGUAGES C CXX)
```

And mirrored in `CPACK_PACKAGE_VERSION`. We don't have a formal release cadence. Version bumps happen when:

- The C API surface changes (minor bump for additions, major bump for incompatible changes)
- The JS solver bundle is updated to handle a new player build (patch bump)
- A client version update is required to keep InnerTube working (patch bump)

If you're packaging this for a distribution, pin to a specific commit hash rather than a version tag, since the version number doesn't change as often as the code.

The `.deb` produced by CPack will carry whatever `CPACK_PACKAGE_VERSION` is set to in `CMakeLists.txt` at build time.

---

## Directory Layout (for reference)

```
lullabyeyt/
├── main/
│   ├── lullabye.hpp / .cpp      # Lullabye class — public C++ API
│   ├── config.hpp               # Client versions, API keys, constants
│   └── cli_main.cpp             # lullabye-cli entry point
├── api/
│   ├── innertube.cpp            # HTTP client, WEB/IOS/ANDROID requests
│   └── player_js.cpp            # Watch page → jsUrl → player script + cache
├── extrators/                   # Note: spelled this way in the codebase
│   ├── item_parser.hpp          # Renderer-walking helpers (shared)
│   ├── search_extractor.*       # /search → SearchResult
│   ├── player_extractor.*       # /player → PlayerResult + StreamFormat[]
│   ├── browse_extractor.*       # /browse → BrowseResult
│   ├── playlist_extractor.*     # /browse (VL*) + /next (mixes) → PlaylistPage
│   └── format_picker.*          # Selects best audio/video format from a list
├── logic/
│   ├── js_solver.cpp            # QuickJS ↔ yt_solver.bundle.js
│   ├── stream_resolver.cpp      # sig/n/poToken applied to StreamFormat[]
│   ├── ntoken.cpp               # n-parameter transform rule engine
│   └── url_builder.cpp          # URL parsing, video ID extraction, etc.
├── services/
│   ├── http_server.cpp          # cpp-httplib web service (port 7731)
│   ├── downloader.cpp           # Chunked HTTP downloader
│   ├── download_manager.cpp     # Task queue + progress tracking
│   └── caption_fetcher.cpp      # json3/srv3/vtt caption fetch + format convert
├── hooks/
│   └── event_bus.hpp            # Progress callback subscriptions
├── android/
│   ├── jni_bridge.h             # C API declarations (also the DLL export surface)
│   └── jni_bridge.cpp           # JNI + C API implementation
├── win/
│   └── dll_exports.cpp          # Windows DLL_EXPORT wrappers
├── linux/
│   └── service_daemon.cpp       # lullabyeyt-daemon entry point
├── thirdparty/
│   ├── quickjs/                 # quickjs-ng 0.10.1 (vendored, MIT)
│   ├── nlohmann/json.hpp        # nlohmann/json (header-only, MIT)
│   ├── httplib.h                # cpp-httplib (header-only, MIT)
│   └── js/yt_solver.bundle.js   # yt-dlp solver + meriyah + astring (IIFE bundle)
├── scripts/
│   └── embed_file.py            # Embeds yt_solver.bundle.js into a .cpp at build time
└── tests/
    └── unit_tests.cpp           # All tests (plain assert, no framework)
```

---

That's it. Build it, test it, send a diff.
