# How NewPipe Extractor Does It

Notes from the `NewPipeExtractor-dev` sources unpacked next to this file.
The useful reference code lives in:

```
NewPipeExtractor-dev/extractor/src/main/java/org/schabi/newpipe/extractor/
├── services/youtube/
│   ├── YoutubeService.java              ← service registration / link handlers
│   ├── YoutubeParsingHelper.java        ← clients, contexts, headers, ytcfg
│   ├── ClientsConstants.java            ← WEB / WEB_REMIX / VISIONOS identities
│   ├── YoutubeStreamHelper.java         ← player requests per client
│   ├── YoutubeJavaScriptPlayerManager.java ← signature + n deobfuscation
│   ├── PoTokenProvider.java             ← pluggable bot-guard tokens
│   ├── linkHandler/                     ← URL → id, per content type
│   └── extractors/
│       ├── YoutubeStreamExtractor.java
│       ├── YoutubeSearchExtractor.java
│       ├── YoutubeChannelExtractor.java
│       ├── YoutubeChannelTabExtractor.java
│       ├── YoutubePlaylistExtractor.java
│       ├── YoutubeMixPlaylistExtractor.java
│       └── YoutubeReelInfoItemExtractor.java
├── downloader/                          ← OkHttp Request/Response wrapper
└── stream/, channel/, playlist/         ← Info + InfoItem + collector types
```

NewPipe Extractor is the pure-Java extraction layer used by the NewPipe app.
It has no UI and no download engine: it turns YouTube URLs into plain
`Info` objects (streams, channels, playlists) and leaves playback/download
to the app. That split is exactly LullabyeYT's split too, so its file layout
is a good map for ours.

---

## 1. The pipeline

```
URL string
  → LinkHandlerFactory   (acceptUrl → getId → cleanUrl)
  → Extractor            (onFetchPage → getInitialPage)
  → Downloader           (POST /browse, /player, /next)
  → JSON parse           (JsonUtils / nanojson)
  → InfoItemsCollector   (StreamInfoItem / ChannelInfoItem / PlaylistInfoItem)
  → InfoItemsPage        (items + Page continuation + cookies)
```

Key ideas worth copying:

- **One extractor per URL shape.** A watch URL, a playlist URL and a channel
  URL are different `LinkHandlerFactory` implementations that all produce a
  canonical id. Mixes (`watch?v=…&list=RD…`) get their own playlist extractor
  (`YoutubeMixPlaylistExtractor`) because they behave differently.
- **Pagination is a `Page` object, not an index.** It carries a continuation
  token, a request URL, an optional POST body and cookies. A page is fetched by
  replaying that request verbatim.
- **Extractors throw typed exceptions** (`AgeRestrictedContentException`,
  `PrivateContentException`, `SignInConfirmNotBotException`, …) instead of
  returning nulls. LullabyeYT keeps a lightweight `error` string but the same
  categories appear in `playabilityStatus`.

---

## 2. Client identities (the most important part)

YouTube's responses depend on which client you claim to be. NewPipe models
this explicitly in `ClientsConstants` + `YoutubeParsingHelper`:

| Role | Client | Notes |
|---|---|---|
| Pages: search, browse, channel, playlist | `WEB` | `clientVersion` is read from `ytcfg` when possible; hardcoded fallback `2.20260805.01.00` |
| Video metadata | `WEB` | Only WEB returns `microformat.playerMicroformatRenderer` (category, publish date, canonical URL) |
| Streams | `VISIONOS` (current dev), historically `ANDROID` / `IOS` | Returns `streamingData` with direct `googlevideo` URLs for DASH |
| Music | `WEB_REMIX` | Separate client for YouTube Music |

Other client facts:

- `visitorData` is fetched once (`getVisitorData`) and attached to every
  context and to `X-Goog-Visitor-Id`.
- A `cpn` (content playback nonce) is generated per playback request and put
  in the `X-Goog-Content-Playback-Nonce` header.
- Headers mimic the real app: `Origin`, `Referer`, `Accept-Language`,
  `X-YouTube-Client-Name` / `X-YouTube-Client-Version` for mobile clients.
- **Stream URLs remember which client minted them.** NewPipe inspects the URL
  for `&c=IOS`, `&c=ANDROID`, `&c=VISIONOS`, `&c=WEB_EMBEDDED_PLAYER` and uses
  the matching User-Agent when downloading, otherwise `googlevideo` can
  reject the request.
- **PoToken.** `PoTokenProvider` is an interface the app implements to supply
  `poToken` / `visitorData` pairs for clients that get bot-checked
  (`SignInConfirmNotBotException`). The library itself cannot mint them.
- **Invalid-response detection.** Because YouTube sometimes swaps in a decoy
  player response, `isPlayerResponseNotValid()` checks that
  `videoDetails.videoId` equals the requested id. Cheap and worth doing.

**The WEB player no longer returns streams.** NewPipe therefore does two
requests for one video: WEB for metadata/thumbnails/microformat (and it
deliberately does *not* check playability on that request), then a
streaming client for `streamingData`. LullabyeYT implements the same split
with WEB + IOS.

---

## 3. Signature cipher and the `n` parameter

`YoutubeJavaScriptPlayerManager` fetches `base.js` (`/s/player/<hash>/player_plocache/.../base.js`),
then uses a small JavaScript engine to:

1. extract the **signature timestamp** (`signatureTimestamp` / `sts`),
2. run the **signature deobfuscation** function on `signatureCipher.s`,
3. run the **throttling (`n`) deobfuscation** function on the `n=` query param.

It caches the player code and both extracted functions, and re-extracts when
the player hash changes. NewPipe can do this because it already ships a JS
engine for other reasons; LullabyeYT's spec chose the data-driven rule
interpreter instead (see `logic/ntoken.*`, `scripts/extract_ntoken.py`).

Practical note from the 2026 captures: direct URLs minted by the **IOS**
client usually contain no `n=` at all, so `n`-transform is a fallback for
WEB/embedded URLs rather than a requirement for every download.

---

## 4. Search

`YoutubeSearchExtractor` POSTs `/youtubei/v1/search` with `query` and an
optional `params` blob. The blob is how YouTube encodes filters (content
type, upload date, duration, sort order, features). Results are read from
either `lockupViewModel` (current desktop UI) or the classic
`videoRenderer` / `channelRenderer` / `playlistRenderer` nodes, and the
continuation comes from the last `continuationItemRenderer`.

**Channel search** is not `/search`: it is `/browse` with
`browseId = UC…`, `params = "EgZzZWFyY2g%3D"` (the encoded "search" tab) and
`query`. The response nests items under
`twoColumnBrowseResultsRenderer → tabs[0] → sectionListRenderer`.

---

## 5. Channel tabs and Shorts

Channel tabs are selected with protobuf-encoded `params` strings
(`YoutubeChannelTabExtractor`):

| Tab | params |
|---|---|
| Videos | `EgZ2aWRlb3PyBgQKAjoA` |
| Shorts | `EgZzaG9ydHPyBgUKA5oBAA%3D%3D` |
| Live | `EgdzdHJlYW1z8gYECgJ6AA%3D%3D` |
| Playlists | `EglwbGF5bGlzdHPyBgQKAkIA` |
| Search | `EgZzZWFyY2g%3D` |

Shorts appear in three shapes and NewPipe handles all of them:

- `reelItemRenderer` — `videoId`, `headline.simpleText`, `viewCountText`,
  thumbnail. Extracted by `YoutubeReelInfoItemExtractor`.
- `shortsLockupViewModel` — newer shelf item; the id sits inside
  `onTap → innertubeCommand → reelWatchEndpoint → videoId`, or in
  `entityId = "shorts-shelf-item-<id>"`.
- Shorts shelves are nested deeper than normal grids
  (`shelfRenderer → horizontalListRenderer → items[]`), which is why a
  generic tree walk beats fixed paths.

The **Shorts player** itself is not the watch page: the reel endpoints are
`/youtubei/v1/reel/reel_item_watch` (one short + overlay + sequence
continuation) and `/youtubei/v1/reel/reel_watch_sequence` (the next batch of
reels). Both were captured in `../nothing-data/artifacts/`; they return the
same `videoDetails`/`streamingData` shape, so stream extraction is identical
to a normal video.

---

## 6. Playlists

### Normal playlists (`PL…`, `UU…`, `OLAK…`)

- Browse with **`browseId = "VL" + playlistId`**. A bare `PL…` browse id
  returns HTTP 400.
- Items come as `playlistVideoRenderer` in older layouts and
  `lockupViewModel` (`contentType = LOCKUP_CONTENT_TYPE_VIDEO`) in the 2026
  desktop layout.
- Metadata comes from `header.playlistHeaderRenderer` (old) or
  `header.pageHeaderRenderer` + `metadata.playlistMetadataRenderer` (new).
- Continuation is a `continuationItemRenderer` /
  `continuationItemViewModel → continuationCommand → innertubeCommand →
  continuationCommand → token`. NewPipe wraps continuation parameters in its
  own `PlaylistContinuation` protobuf and base64s them, so a page is
  self-describing; a plain token is enough for LullabyeYT.

### Mixes / radio (`RD…`, `watch?v=…&list=RD…`)

`YoutubeMixPlaylistExtractor` is a separate class because mixes are special:

- Request `/youtubei/v1/next` with `playlistId`, the seed `videoId`, and
  optionally `playlistIndex`.
- The queue is at
  `contents.twoColumnWatchNextResults.playlist.playlist`, with
  `contents[]` of `playlistPanelVideoRenderer` and a `currentIndex`.
- The mix id is `"RD" + seedVideoId`; thumbnails are derived from the seed
  video id.
- Next page = the **watchEndpoint of the last item**
  (`videoId`, `playlistId`, `index`, `params`), not a continuation token.
  NewPipe sends `index + 1` as `playlistIndex` on the following request.
- A `VISITOR_INFO1_LIVE` cookie is sent so YouTube generates continuations
  without duplicates; mixes are marked `isInfinite` and never end.
- A mix panel can be missing in some countries without consent cookies —
  NewPipe raises "Consent is required in some countries to view Mix
  playlists" rather than silently returning nothing.

---

## 7. Streams and delivery methods

`YoutubeStreamExtractor` builds a list of `StreamInfo` objects with:

- `DeliveryMethod.PROGRESSIVE` — one muxed file (itag 18/22),
- `DeliveryMethod.DASH` — separate video + audio tracks (`adaptiveFormats`),
- `DeliveryMethod.HLS` — live streams,
- `DeliveryMethod.OTF` — SABR/streaming manifests.

It normalizes `mimeType` → `MediaFormat` (MP4, WEBM, MPEG-TS, …), audio
track metadata, `contentLength`, `initRange`/`indexRange`, and marks
`isVideoOnly` / `isAudioOnly`. Downloads are then just HTTP GETs over the
resolved URLs (the NewPipe app adds its own range/resume logic).

LullabyeYT mirrors this with `PlayerResult.adaptive_formats` (+ progressive
`formats` now parsed too), `FormatPicker` for choosing a video/audio pair, and
`Downloader` with `Range` resumption.

---

## 8. What LullabyeYT borrowed

| NewPipe idea | Where it landed in LullabyeYT |
|---|---|
| Separate WEB and playback client identities | `api/innertube.*` (`ClientProfile::WEB` / `IOS`), `main/config.hpp` |
| WEB player for metadata only, other client for streams | `Lullabye::getVideo()` merges WEB metadata + IOS `streamingData` |
| Decoy player detection via `videoDetails.videoId` | `PlayerExtractor` reads `videoId`; merge keeps the WEB details |
| Generic renderer walk instead of fixed JSON paths | `extractors/item_parser.hpp` (`collectItems`) |
| Channel tab params table | `config::CHANNEL_TAB_*` |
| Channel search = browse + search-tab params + query | `Lullabye::searchChannel` / `GET /api/search?channel=` |
| Shorts shelves, `reelItemRenderer`, shorts lockups | `item_parser.hpp`, `Lullabye::getShorts` |
| Playlist browse needs `VL` prefix | `UrlBuilder::playlistBrowseId` |
| Mix playlists live behind `/next` and paginate by last watchEndpoint | `extractors/playlist_extractor.*`, `Lullabye::getPlaylistUrl` |
| `n` / signature deobfuscation from `base.js` | `logic/ntoken.*` + `scripts/extract_ntoken.py` (data-driven, no JS engine) |

Not borrowed: the Java class hierarchy, OkHttp downloader, PoToken machinery
(needs an app-side token provider), age-restricted/login flows, and the JS
engine.
