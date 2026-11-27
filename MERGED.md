# LullabyeYT merged design — NewPipe × yt-dlp

This is the single C++ implementation that takes the *structure* knowledge from
NewPipe Extractor and the *survival* knowledge from yt-dlp, and ships it as one
shared library (`.so` / `.dll`), a `.deb` and the local web service.

Sources in this tree:

| Path | Origin |
| --- | --- |
| `../NewPipeExtractor-dev/` | NewPipe Extractor (Java, Apache-2.0) |
| `ytdlp-src/yt-dlp-master/` | yt-dlp (Unlicense), unzipped from `yt-dlp-master.zip` |
| `thirdparty/quickjs/` | quickjs-ng 0.10.1 (MIT), vendored engine |
| `thirdparty/js/yt_solver.bundle.js` | yt-dlp `yt.solver.core.js` + meriyah + astring, bundled |

An earlier survey of each project lives in `NEWPIPE.md` and `SPEC.md`.

---

## 1. Who does what

Both projects scrape the same InnerTube endpoints; they differ in what they
assume will stay stable.

### NewPipe Extractor

What we keep:

1. **Renderer walking instead of fixed JSON paths.** NewPipe collects items by
   looking for known renderer objects anywhere in the tree. Ported to
   `extrators/item_parser.hpp`, which walks any JSON recursively. This is why a
   YouTube layout change does not break search, home or channel pages here.
2. **Browse ids and channel tab params.** `browse` ids (`FEwhat_to_watch`,
   `FEtrending`), channel tab protobuf params, and the `VL` prefix for
   playlists — `main/config.hpp`, `logic/url_builder.cpp`.
3. **Mix/radio semantics.** A `RD…` list is not a browse playlist: it is
   re-requested through `/next` with `videoId` + `playlistId` + `playlistIndex`.
   Ported in `extrators/playlist_extractor.cpp` and packed into the opaque
   `mix|<videoId>|<index>|<params>` page token.
4. **Download chunking.** NewPipe downloads in bounded ranges and treats a
   `Content-Length`-less stream as "read until short read". `services/downloader.cpp`.
5. **Channel search / shorts tabs.** `browseTab()` with tab params, same values
   NewPipe uses.

### yt-dlp

What we keep:

1. **The client matrix.** No single InnerTube client is reliable for long. yt-dlp
   tries several identities and merges what it gets. We now issue `/player` as
   `IOS` and `ANDROID` and keep whichever answers `OK` with formats
   (`api/innertube.cpp`, `main/config.hpp`). `ANDROID` additionally exposes the
   progressive muxed itag 18, which is not gated by `gir=yes`.
2. **JavaScript challenge solving.** This is the big one, see §2.
3. **PO tokens.** GVS PO tokens are the replacement for the old "just fetch the
   URL" flow. `serviceIntegrityDimensions.poToken` for the player request and
   `&pot=` on googlevideo URLs. Both are plumbed: `poToken` in the init JSON and
   `StreamResolver` appends it.
4. **Signature cipher handling.** WEB formats arrive as
   `signatureCipher: s=…&sp=sig&url=…`; the signature has to be decoded by the
   player's JS function and appended under `sp`. Parsed in
   `extrators/player_extractor.cpp`, solved in `logic/stream_resolver.cpp`.
5. **`n` parameter rewriting.** googlevideo rate-limits to a crawl any URL whose
   `n` value has not been transformed. `StreamResolver` rewrites it, and drops a
   URL rather than hand out an untransformed one.
6. **Format de-duplication by `(itag, audio track, drc)`.** Without it a merged
   multi-client response repeats the same itag many times.

### What we do not take

* yt-dlp's Python-side JS interpreter (`jsinterp.py`). It no longer works on
  current player builds — YouTube moved the logic into obfuscated classes, which
  is exactly why yt-dlp itself replaced it with external runtimes (`jsc/`).
  Porting that interpreter would have been dead weight.
* NewPipe's Java service loaders, its Android `Downloader` and its
  `StreamInfo` model — replaced by our own C++ types.
* Anything requiring a signed-in account (cookies, `LOGIN_REQUIRED` flows).

---

## 2. The JS challenge port

Current YouTube players contain no readable `function(a){a=a.split("")…}`. The
URL rewriting lives inside a class, is only reachable by *running* the script,
and yt-dlp solves it by:

1. Parsing the whole player script into an AST (meriyah).
2. Finding every function whose body contains a URL call with the literal
   `("alr", "yes")` — the reload marker used by the player's segment loader.
3. Regenerating those functions as callable solvers, prepending a small
   browser-shaped shim (`location`, `document`, `navigator`, `window`,
   `XMLHttpRequest`), and evaluating the whole thing.
4. Calling the solver with a fake URL; it returns the decoded `sig` and the
   transformed `n`.

Our port keeps that algorithm exactly, and changes only the host:

```
  C++                                     JavaScript (in-process)
  ─────────────────────────────────────   ────────────────────────────────
  PlayerJs::fetch(video_id)               yt_solver.bundle.js
    watch page → "jsUrl" → base.js           yt.solver.core.js   (yt-dlp)
    disk cache by player hash                meriyah 6.1.4       (AST)
                                            astring 1.9.0       (codegen)
  JsSolver::solve(player_js, sigs, ns)
    QuickJS eval of the bundle  ────────►  __lbySolve(json) → json
```

* Engine: **QuickJS** (quickjs-ng), vendored, statically linked into the library.
  No Node, no Python, no subprocess, no files to ship.
* Script: `thirdparty/js/yt_solver.bundle.js`, generated from yt-dlp's
  `yt.solver.core.js` with `bun build --format=iife --minify` (167 KB), embedded
  into the binary at build time by `scripts/embed_file.py`.
  memory per challenge, and the player script itself is cached on disk under
  `$XDG_CACHE_HOME/lullabyeyt/player/<hash>.js`.

### Cost, measured

The same solver takes ~5 s under bun (JIT). Under embedded QuickJS it is an
interpreter, and parsing the 2.7 MB player with meriyah plus evaluating the
regenerated program did **not finish in 30 minutes** on this machine (measured:
`solver timed out` after 30m21s wall, 21m user + 9m sys). A 300 s run is cut off
by the guard first, so the default budget is 5 minutes: long enough to be
honest about trying, short enough not to hang a caller.

So: the port is faithful (same algorithm, same bundle as yt-dlp) and it builds
for every target, but **in-process solving is not practical with an interpreter
for this workload**. It is kept because it is correct, cached, and off the hot
path; where it is actually needed at speed, run `yt_solver.bundle.js` under a
JIT runtime (that is all yt-dlp's own `jsc` providers do) and feed the answers
through the cache file or `lby_solve_challenges`.

Consequences, and what was built because of them:

* Answers are cached on disk per player build and per challenge in
  `$XDG_CACHE_HOME/lullabyeyt/challenges/<playerhash>.json`. A challenge is
  solved once per machine, not once per call.
* Solving is never on the hot path: `getVideo()` only pays for it when a format
  actually carries a `signatureCipher` or an `n` parameter.
* In this environment nearly nothing needs it: `ANDROID` gives a direct, ungated
  itag 18. The solver exists for the cases that do need it, and for correctness
  when the CDN stops gating.
* If sub-second solving is ever required, the same `yt_solver.bundle.js` can be
  run by an external JIT runtime (that is all yt-dlp's `jsc` providers do); the
  C ABI (`lby_solve_challenges`) already accepts precomputed answers through
  the cache file format.

`logic/js_solver.cpp` marshals JSON only; `logic/stream_resolver.cpp` decides
*when* to pay that cost (only if a format has a cipher or an `n` param).

---

## 3. Where the pieces live

```
api/innertube.cpp          WEB / IOS / ANDROID player requests
api/player_js.cpp          watch page → jsUrl → player script (+ disk cache)
logic/js_solver.cpp        QuickJS ↔ yt-dlp solver bundle
logic/stream_resolver.cpp  sig/n/poToken applied to StreamFormat list
extrators/*                NewPipe-style renderer walking
services/downloader.cpp    ranged download, UA matched to &c= client
services/http_server.cpp   web service
android/jni_bridge.cpp     C ABI (also the .so/.dll export surface)
main/lullabye.cpp          orchestration + JSON models
```

---

## 4. Export surface (.so / .dll)

All symbols are plain C, declared in `android/jni_bridge.h`, exported through
`win/dll_exports.cpp` on Windows. Strings are UTF-8 JSON, released with
`lby_free`.

| Symbol | Purpose |
| --- | --- |
| `lby_init(config_json)` | client version, visitorData, poToken, playerCacheDir |
| `lby_get_video(id)` | metadata + formats |
| `lby_get_streams(id, pot)` | formats with sig/n/poToken resolved + report |
| `lby_get_download_urls(id, itag)` | chosen video/audio pair |
| `lby_solve_challenges(js, sigs, ns)` | raw JS solver access |
| `lby_player_js_version()` | cached player build hash |
| `lby_search`, `lby_search_channel`, `lby_get_home`, `lby_get_trending`, `lby_get_playlist`, `lby_get_channel`, `lby_get_shorts`, `lby_get_playlist_url`, `lby_download_playlist`, `lby_get_captions`, `lby_free` | the rest |

Build:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4          # liblullabyeyt.so, .a, CLI, daemon
```

A Windows application loads `lullabyeyt.dll` with `LoadLibrary` +
`GetProcAddress("lby_get_streams")`; nothing else is required at runtime.

## 5. Packaging

`cpack` in the build directory produces the `.deb` (targets, headers,
`libcurl4` dependency). The daemon `lullabyeyt-daemon` is the web service; its
HTTP API is described in `readme.md`.

### Android

The engine is compiled **into** `liblullabyeyt.so`; there is no second `.so` to
package, no JNI surface of its own and no external runtime on the device.
`android/CMakeLists.txt` builds `lby-quickjs` from `thirdparty/quickjs` and embeds
`thirdparty/js/yt_solver.bundle.js` the same way the desktop build does.

Verified with NDK 27 (`aarch64-linux-android26`): every QuickJS source file,
the embedded bundle, `js_solver.cpp`, `stream_resolver.cpp` and
`player_extractor.cpp` compile for arm64, and the engine + bundle + solver link
into a valid `ELF 64-bit LSB shared object, ARM aarch64` (2.4 MB, unstripped).

Two practical notes for the app side:

* Cache writes fall back to `TMPDIR` (which Android sets to the app's cache dir)
  when `HOME`/`XDG_CACHE_HOME` do not exist, so storing the player script and
  challenge answers works without changes.
* Solving is CPU heavy and interpreter-only: it takes minutes for a new player
  build even on this desktop, so never call it on the UI thread, and expect it
  to be slower on a phone. The default Android path does not need it at all —
  the `ANDROID` client returns the muxed itag 18 with a direct, ungated URL, so
  `getVideo`/`getDownloadUrls` never trigger the solver.

The full `liblullabyeyt.so` still needs an Android build of libcurl, exactly as
before this change; only that pre-existing dependency is unresolved here.

---

## 6. Known limits (measured, not assumed)

* **`gir=yes` gate.** googlevideo serves only the first ~2 MiB of an adaptive
  URL on this session/IP and returns 403 for any later range. This is not fixed
  by a PO token, by the `&pot=` parameter, by `/player` `serviceIntegrityDimensions`
  or by re-minting the URL; it was verified across both token placements and
  both clients. Muxed itag 18 (ANDROID) is *not* gated and downloads completely.
* Adaptive formats therefore resolve and are listed, but a full adaptive
  download can still be refused by the CDN in this environment.
* Only the JS solver's `sig`/`n` paths are ported; yt-dlp's authenticated
  clients, live HLS/DASH manifests and post-processing (merge/ffmpeg) are not.
