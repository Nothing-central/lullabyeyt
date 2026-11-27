# LullabyeYT — JSON Response Reference

This document is the authoritative reference for every JSON shape returned by the LullabyeYT HTTP API (`http://127.0.0.1:7731`) and by the C++ `toJsonString()` methods. For method signatures and route summaries see **API.md**; this file is purely about the wire format.

---

## Table of Contents

1. [Envelope](#1-envelope)
2. [Error Response](#2-error-response)
3. [VideoInfo](#3-videoinfo)
4. [StreamFormat](#4-streamformat)
5. [CaptionTrack](#5-captiontrack)
6. [Thumbnail](#6-thumbnail)
7. [SearchResult](#7-searchresult)
8. [SearchItem](#8-searchitem)
9. [BrowseResult](#9-browseresult)
10. [BrowseItem](#10-browseitem)
11. [PlaylistPage](#11-playlistpage)
12. [ResolvedDownloadUrls](#12-resolveddownloadurls)
13. [DownloadTaskStatus](#13-downloadtaskstatus)
14. [PlaylistDownloadSummary](#14-playlistdownloadsummary)
15. [ServiceStatus](#15-servicestatus)
16. [StreamsReport](#16-streamsreport)

---

## 1. Envelope

**Every** route wraps its payload in this three-field envelope. Routes that succeed set `ok: true` and put the payload in `data`; routes that fail set `ok: false` and explain the problem in `error`.

### Schema

```typescript
interface Envelope<T> {
  ok:    boolean;       // true on success, false on error
  data:  T | null;      // payload on success; null on error
  error: string | null; // error message on failure; null on success
}
```

### Success example

```json
{
  "ok": true,
  "data": { /* route-specific payload */ },
  "error": null
}
```

### Error example

```json
{
  "ok": false,
  "data": null,
  "error": "Video not found"
}
```

### Notes

- `ok` is always present and always a boolean.
- `data` is `null` (JSON null, not absent) when `ok` is `false`.
- `error` is `null` (JSON null, not absent) when `ok` is `true`.
- HTTP status codes mirror the logical outcome: `200` for success, `400` for bad input, `404` for missing resource, `500`/`502` for upstream failures.

---

## 2. Error Response

**Routes:** any route that encounters a bad request, missing resource, or upstream failure.

The envelope itself is the error response. `data` is always `null`.

### Example — missing video

```json
{
  "ok": false,
  "data": null,
  "error": "Video not found"
}
```

### Example — bad query parameters

```json
{
  "ok": false,
  "data": null,
  "error": "Query parameter 'q' is required"
}
```

### Example — upstream InnerTube failure

```json
{
  "ok": false,
  "data": null,
  "error": "HTTP 429"
}
```

### Common error strings

| Situation | Error string |
|-----------|-------------|
| Missing `q` on `/api/search` | `"Query parameter 'q' is required"` |
| Missing `channel` on `/api/shorts` | `"Query parameter 'channel' is required"` |
| Missing `url` on `/api/playlist` | `"Query parameter 'url' is required"` |
| Video/playlist not found | `"Video not found"` / `"Task not found"` |
| Stream pick failed | `"No suitable stream formats found"` |
| Upstream HTTP error | `"HTTP <statusCode>"` (e.g. `"HTTP 429"`) |

---

## 3. VideoInfo

**Route:** `GET /api/video/:videoId`  
**Also:** `GET /api/shorts/:videoId` (identical shape, adds `isShort: true`)

The `data` field of the envelope for a successful video fetch.

### Schema

```typescript
interface VideoInfo {
  id:           string;        // YouTube video ID (11 chars)
  title:        string;
  author:       string;        // channel display name
  channelId:    string;        // e.g. "UCxxxxxxxxxxxxxxxxxxxxxx"
  duration:     number;        // length in seconds (integer)
  viewCount:    number;        // raw integer view count
  category:     string;        // e.g. "Music", "Gaming"
  publishDate:  string;        // "YYYY-MM-DD" or empty string
  description:  string;        // full description; may be empty
  isLive:       boolean;
  isPrivate:    boolean;
  thumbnails:   Thumbnail[];   // see §6; ordered smallest → largest
  streams:      StreamFormat[]; // see §4; adaptive formats
  captions:     CaptionTrack[]; // see §5; empty array if none
  // Only present on /api/shorts/:videoId:
  isShort?:     boolean;
}
```

### Full example

```json
{
  "ok": true,
  "data": {
    "id": "dQw4w9WgXcQ",
    "title": "Rick Astley - Never Gonna Give You Up (Official Music Video)",
    "author": "Rick Astley",
    "channelId": "UCuAXFkgsw1L7xaCfnd5JJOw",
    "duration": 213,
    "viewCount": 1457000000,
    "category": "Music",
    "publishDate": "2009-10-25",
    "description": "The official video for "Never Gonna Give You Up" by Rick Astley\n"Never Gonna Give You Up" was a global smash on its release in July 1987...",
    "isLive": false,
    "isPrivate": false,
    "thumbnails": [
      {
        "url": "https://i.ytimg.com/vi/dQw4w9WgXcQ/default.jpg",
        "width": 120,
        "height": 90
      },
      {
        "url": "https://i.ytimg.com/vi/dQw4w9WgXcQ/mqdefault.jpg",
        "width": 320,
        "height": 180
      },
      {
        "url": "https://i.ytimg.com/vi/dQw4w9WgXcQ/hqdefault.jpg",
        "width": 480,
        "height": 360
      },
      {
        "url": "https://i.ytimg.com/vi/dQw4w9WgXcQ/maxresdefault.jpg",
        "width": 1280,
        "height": 720
      }
    ],
    "streams": [
      {
        "itag": 248,
        "mimeType": "video/webm; codecs=\"vp9\"",
        "bitrate": 1500000,
        "width": 1920,
        "height": 1080,
        "quality": "1080p",
        "contentLength": 95832048,
        "url": "https://rr2---sn-aigl6nsr.googlevideo.com/videoplayback?expire=...",
        "isAudio": false,
        "isVideo": true
      },
      {
        "itag": 251,
        "mimeType": "audio/webm; codecs=\"opus\"",
        "bitrate": 160000,
        "quality": "tiny",
        "contentLength": 3449012,
        "url": "https://rr2---sn-aigl6nsr.googlevideo.com/videoplayback?expire=...",
        "isAudio": true,
        "isVideo": false
      }
    ],
    "captions": [
      {
        "lang": "en",
        "name": "English",
        "kind": "asr"
      }
    ]
  },
  "error": null
}
```

### Optional / conditional fields

| Field | When absent / null |
|-------|--------------------|
| `description` | Present but may be an empty string `""` |
| `publishDate` | Present but may be an empty string `""` for livestreams |
| `category` | Present but may be an empty string `""` |
| `captions` | Always present; empty array `[]` if no caption tracks |
| `thumbnails` | Always present; may be an empty array for very new or deleted videos |
| `isShort` | Only present on `/api/shorts/:videoId` responses |

### Notes

- `duration` is in **seconds** (integer). Zero for live streams or when duration is unknown.
- `viewCount` is a raw integer, not a formatted string — use it for sorting/display formatting.
- `streams` contains only **adaptive** formats (audio-only or video-only), except when YouTube returns a progressive (muxed) itag 18 — in that case a stream entry has `isAudio: true` AND `isVideo: true` with no separate audio track needed.
- Stream URLs (`url`) are signed and expire. See `expiresIn` in `ResolvedDownloadUrls` for the TTL.

---

## 4. StreamFormat

A single adaptive format entry inside `VideoInfo.streams` or `StreamsReport.formats`.

### Schema

```typescript
interface StreamFormat {
  itag:          number;          // YouTube itag identifier
  mimeType:      string;          // e.g. "video/mp4; codecs=\"avc1.640028\""
  bitrate:       number;          // peak bitrate in bps
  isAudio:       boolean;
  isVideo:       boolean;

  // Video-only fields — ABSENT (not null) on audio-only streams
  width?:        number;          // pixel width
  height?:       number;          // pixel height
  quality?:      string;          // human label e.g. "1080p", "720p60", "tiny"

  // Present when known
  contentLength?: number;         // exact file size in bytes; absent if unknown
  url?:           string;         // absent when stream URL could not be resolved
}
```

> **Note:** The `/api/streams/:videoId` route returns a superset of fields (see [StreamsReport §16](#16-streamsreport)) that also includes `isMuxed`, `qualityLabel`, `fps`, etc.

### Full example — video stream

```json
{
  "itag": 137,
  "mimeType": "video/mp4; codecs=\"avc1.640028\"",
  "bitrate": 4000000,
  "width": 1920,
  "height": 1080,
  "quality": "1080p",
  "contentLength": 253100240,
  "url": "https://rr5---sn-aigl6nsr.googlevideo.com/videoplayback?expire=1732600000&ei=...&itag=137&...",
  "isAudio": false,
  "isVideo": true
}
```

### Full example — audio stream

```json
{
  "itag": 140,
  "mimeType": "audio/mp4; codecs=\"mp4a.40.2\"",
  "bitrate": 130000,
  "quality": "tiny",
  "contentLength": 3570120,
  "url": "https://rr5---sn-aigl6nsr.googlevideo.com/videoplayback?expire=1732600000&ei=...&itag=140&...",
  "isAudio": true,
  "isVideo": false
}
```

### Full example — progressive muxed stream (itag 18)

```json
{
  "itag": 18,
  "mimeType": "video/mp4; codecs=\"avc1.42001E, mp4a.40.2\"",
  "bitrate": 500000,
  "width": 640,
  "height": 360,
  "quality": "medium",
  "contentLength": 14920480,
  "url": "https://rr5---sn-aigl6nsr.googlevideo.com/videoplayback?expire=1732600000&ei=...&itag=18&...",
  "isAudio": true,
  "isVideo": true
}
```

### Common itag reference

| itag | Type | Resolution / Quality | Codec |
|------|------|----------------------|-------|
| 18   | muxed | 360p | H.264 + AAC |
| 136  | video | 720p | H.264 |
| 137  | video | 1080p | H.264 |
| 248  | video | 1080p | VP9 |
| 271  | video | 1440p | VP9 |
| 313  | video | 2160p (4K) | VP9 |
| 140  | audio | 128 kbps | AAC |
| 251  | audio | ~160 kbps | Opus |
| 141  | audio | 256 kbps | AAC |

### Notes

- `width`, `height`, and `quality` are **absent** (not `null`, not `0`) from audio-only streams.
- `contentLength` is **absent** when YouTube does not report it (e.g. some live/SABR streams).
- `url` is **absent** when stream URL resolution failed (JS challenge unsolved, cipher error, etc.).
- `isAudio` and `isVideo` are both `true` for the progressive itag 18 muxed format.

---

## 5. CaptionTrack

A subtitle/caption track entry inside `VideoInfo.captions`.

### Schema

```typescript
interface CaptionTrack {
  lang: string;   // BCP-47 language code, e.g. "en", "en-US", "fr", "ja"
  name: string;   // Human-readable name, e.g. "English", "English (auto-generated)"
  kind: string;   // "asr" for auto-generated; "" or "standard" for manual
}
```

### Examples

```json
// Auto-generated English caption
{
  "lang": "en",
  "name": "English (auto-generated)",
  "kind": "asr"
}

// Manually uploaded Spanish caption
{
  "lang": "es",
  "name": "Spanish",
  "kind": ""
}

// Japanese
{
  "lang": "ja",
  "name": "Japanese",
  "kind": "asr"
}
```

### Notes

- `kind` is `"asr"` for YouTube's auto-generated speech-recognition captions.
- `kind` is an empty string `""` for manually uploaded captions.
- To fetch the actual caption text, use `GET /api/captions/:videoId?lang=<lang>&fmt=<srt|vtt|json3>`. That route returns raw text/VTT/SRT content, **not** a JSON envelope.
- The `base_url` field (used internally to fetch caption data) is **not** exposed in the HTTP response.

---

## 6. Thumbnail

A single thumbnail image entry. Appears in `VideoInfo.thumbnails`, and as the `thumbnail` **string** field in search/browse items.

### Schema (object form — in VideoInfo.thumbnails)

```typescript
interface Thumbnail {
  url:    string;   // absolute HTTPS URL
  width:  number;   // pixel width
  height: number;   // pixel height
}
```

### Example

```json
{
  "url": "https://i.ytimg.com/vi/dQw4w9WgXcQ/maxresdefault.jpg",
  "width": 1280,
  "height": 720
}
```

### String form (in search / browse / playlist items)

In `SearchItem`, `BrowseItem`, and playlist item responses the thumbnail is exposed as a **single string** field `thumbnail` containing the best-quality URL directly:

```json
{
  "id": "dQw4w9WgXcQ",
  "title": "Rick Astley - Never Gonna Give You Up",
  "thumbnail": "https://i.ytimg.com/vi/dQw4w9WgXcQ/maxresdefault.jpg"
  // ...
}
```

### Notes

- Thumbnail URLs are served from `i.ytimg.com` and do not expire.
- `maxresdefault.jpg` is preferred when available; falls back to `hqdefault.jpg` → `mqdefault.jpg` → `default.jpg`.
- `width` and `height` may be `0` for entries where YouTube did not report dimensions.

---

## 7. SearchResult

**Route:** `GET /api/search?q=<query>[&page=<token>][&channel=<channelId>]`

The `data` field on success.

### Schema

```typescript
interface SearchResult {
  estimatedResults: string;      // stringified integer e.g. "1230000"
  nextPageToken:    string;      // opaque continuation token; "" if last page
  results:          SearchItem[];
}
```

### Full example

```json
{
  "ok": true,
  "data": {
    "estimatedResults": "4820000",
    "nextPageToken": "EokBEPsHGAAgASgAUABqCwoBMBIDEMiABBgB...",
    "results": [
      {
        "type": "video",
        "id": "dQw4w9WgXcQ",
        "title": "Rick Astley - Never Gonna Give You Up (Official Music Video)",
        "thumbnail": "https://i.ytimg.com/vi/dQw4w9WgXcQ/maxresdefault.jpg",
        "duration": "3:33",
        "channel": "Rick Astley",
        "channelId": "UCuAXFkgsw1L7xaCfnd5JJOw",
        "viewCount": "1.4B views"
      },
      {
        "type": "playlist",
        "id": "PLw-VjHDlEOgvtnnnqWlTqByAtC7tXBg6Q",
        "title": "Top 100 Songs of the 80s",
        "thumbnail": "https://i.ytimg.com/vi/someId/maxresdefault.jpg",
        "duration": "",
        "channel": "MusicMix",
        "channelId": "UCxxxxxxxxxxxxxxxxxxxxxx",
        "viewCount": ""
      }
    ]
  },
  "error": null
}
```

### Notes

- `estimatedResults` is a **string** (not a number) because YouTube returns it as a formatted integer.
- `nextPageToken` is an empty string `""` when there are no more pages. Pass it as `?page=<token>` on the next call.
- With `?channel=<channelId>` the search is scoped to that channel's content; the response shape is identical.

---

## 8. SearchItem

A single entry in `SearchResult.results`.

### Schema

```typescript
interface SearchItem {
  type:      "video" | "playlist";
  id:        string;        // video ID or playlist ID
  title:     string;
  thumbnail: string;        // best thumbnail URL (string, not object)
  duration:  string;        // formatted "H:MM:SS" or "MM:SS"; "" for playlists/live
  channel:   string;        // channel display name
  channelId: string;        // "UC..." channel ID
  viewCount: string;        // human-formatted e.g. "1.4B views"; "" for playlists
}
```

### Video example

```json
{
  "type": "video",
  "id": "jNQXAC9IVRw",
  "title": "Me at the zoo",
  "thumbnail": "https://i.ytimg.com/vi/jNQXAC9IVRw/hqdefault.jpg",
  "duration": "0:19",
  "channel": "jawed",
  "channelId": "UC4QobU6STFB0P71PMvkJozA",
  "viewCount": "264M views"
}
```

### Playlist example

```json
{
  "type": "playlist",
  "id": "PLFgquLnL59akA2PflFpeQG9L-5XKzjFRR",
  "title": "Best of 90s Hip-Hop",
  "thumbnail": "https://i.ytimg.com/vi/someId/mqdefault.jpg",
  "duration": "",
  "channel": "HipHopClassics",
  "channelId": "UCxxxxxxxxxxxxxxxxxxxxxx",
  "viewCount": ""
}
```

### Notes

- `duration` and `viewCount` are empty strings `""` for playlists and for live streams with unknown duration.
- `channelId` may be an empty string `""` in rare cases when InnerTube does not include it in the renderer.

---

## 9. BrowseResult

**Routes:**
- `GET /api/home[?page=<token>]`
- `GET /api/trending[?page=<token>]`
- `GET /api/channel/:channelId[?page=<token>]`
- `GET /api/playlist/:playlistId[?page=<token>]`
- `GET /api/shorts?channel=<channelId>[&page=<token>]`

The `data` field on success. The exact fields emitted differ slightly by route (see table below).

### Schema

```typescript
interface BrowseResult {
  title:          string;        // feed title or channel name
  nextPageToken:  string;        // "" if last page

  // /api/channel only:
  avatar?:        string;        // channel avatar URL

  // /api/playlist/:id only:
  description?:   string;        // playlist description; may be ""

  // /api/shorts only:
  channelId?:     string;        // the channel ID that was queried

  items:          BrowseItem[];
}
```

### Field availability by route

| Field | `/api/home` | `/api/trending` | `/api/channel/:id` | `/api/playlist/:id` | `/api/shorts` |
|-------|:-----------:|:---------------:|:------------------:|:-------------------:|:-------------:|
| `title` | ✓ | ✓ | ✓ | ✓ | ✓ |
| `nextPageToken` | ✓ | ✓ | ✓ | ✓ | ✓ |
| `avatar` | — | — | ✓ | — | — |
| `description` | — | — | — | ✓ | — |
| `channelId` | — | — | — | — | ✓ |

### Home feed example

```json
{
  "ok": true,
  "data": {
    "title": "Home",
    "nextPageToken": "CBQSFhILdmlkZW9fcGFnZRgBIAEoAA==",
    "items": [
      {
        "id": "9bZkp7q19f0",
        "title": "PSY - GANGNAM STYLE(강남스타일) M/V",
        "type": "video",
        "channel": "officialpsy",
        "duration": "4:13",
        "viewCount": "5.2B views",
        "thumbnail": "https://i.ytimg.com/vi/9bZkp7q19f0/maxresdefault.jpg",
        "isShort": false
      }
    ]
  },
  "error": null
}
```

### Channel example

```json
{
  "ok": true,
  "data": {
    "title": "Linus Tech Tips",
    "avatar": "https://yt3.ggpht.com/ytc/APkrFKa.....=s176-c-k-c0x00ffffff-no-rj",
    "nextPageToken": "4qmFsgIhEhNVQ2ZxN2tCYXFBakFhM09tUXlvGAUiAggA",
    "items": [
      {
        "id": "EEIk7WjL5pY",
        "title": "We finally found a perfect PC for $500",
        "type": "video",
        "duration": "17:32",
        "viewCount": "1.1M views",
        "thumbnail": "https://i.ytimg.com/vi/EEIk7WjL5pY/maxresdefault.jpg"
      }
    ]
  },
  "error": null
}
```

### Playlist (/api/playlist/:id) example

```json
{
  "ok": true,
  "data": {
    "title": "Lofi Hip Hop Radio - Beats to Relax/Study to",
    "description": "A chill playlist for studying, working, or relaxing.",
    "nextPageToken": "",
    "items": [
      {
        "id": "jfKfPfyJRdk",
        "title": "lofi hip hop radio - beats to relax/study to",
        "type": "video",
        "channel": "Lofi Girl",
        "duration": "1:00:00",
        "thumbnail": "https://i.ytimg.com/vi/jfKfPfyJRdk/hqdefault.jpg"
      }
    ]
  },
  "error": null
}
```

---

## 10. BrowseItem

A single entry in any `BrowseResult.items` array.

### Schema

```typescript
interface BrowseItem {
  id:        string;                              // video or playlist ID
  title:     string;
  type:      "video" | "short" | "playlist" | "channel";
  thumbnail: string;                              // best thumbnail URL

  // Present on most item types:
  channel?:    string;    // channel display name (omitted on /api/channel/:id items)
  channelId?:  string;    // "UC..." (present on /api/home and /api/shorts items)
  duration?:   string;    // "MM:SS" / "H:MM:SS"; "" for playlists/live
  viewCount?:  string;    // human-formatted; "" for playlists
  isShort?:    boolean;   // present on /api/home and /api/shorts; true for shorts
}
```

### Field availability by route

| Field | `/api/home` | `/api/trending` | `/api/channel/:id` | `/api/playlist/:id` | `/api/shorts` |
|-------|:-----------:|:---------------:|:------------------:|:-------------------:|:-------------:|
| `id` | ✓ | ✓ | ✓ | ✓ | ✓ |
| `title` | ✓ | ✓ | ✓ | ✓ | ✓ |
| `type` | ✓ | ✓ | ✓ | ✓ | ✓ (`"short"`) |
| `thumbnail` | ✓ | ✓ | ✓ | ✓ | ✓ |
| `channel` | ✓ | ✓ | — | ✓ | ✓ |
| `channelId` | ✓ | — | — | — | ✓ |
| `duration` | ✓ | ✓ | ✓ | ✓ | ✓ |
| `viewCount` | ✓ | ✓ | ✓ | — | ✓ |
| `isShort` | ✓ | — | — | — | ✓ |

### Video item example

```json
{
  "id": "dQw4w9WgXcQ",
  "title": "Rick Astley - Never Gonna Give You Up (Official Music Video)",
  "type": "video",
  "channel": "Rick Astley",
  "channelId": "UCuAXFkgsw1L7xaCfnd5JJOw",
  "duration": "3:33",
  "viewCount": "1.4B views",
  "thumbnail": "https://i.ytimg.com/vi/dQw4w9WgXcQ/maxresdefault.jpg",
  "isShort": false
}
```

### Short item example (from `/api/shorts`)

```json
{
  "id": "V-_O7nl0Ii0",
  "title": "Mind = Blown 🤯",
  "type": "short",
  "channel": "MrBeast",
  "channelId": "UCX6OQ3DkcsbYNE6H8uQQuVA",
  "duration": "0:58",
  "viewCount": "43M views",
  "thumbnail": "https://i.ytimg.com/vi/V-_O7nl0Ii0/hqdefault.jpg",
  "isShort": true
}
```

---

## 11. PlaylistPage

**Routes:**
- `GET /api/playlist?url=<url>[&page=<token>][&video=<videoId>]` — resolves a watch/playlist URL
- `GET /api/playlist/:playlistId[?page=<token>]` — browse a known playlist ID (returns `BrowseResult` shape, not `PlaylistPage`)

> **Important distinction:** `GET /api/playlist/:playlistId` returns a **BrowseResult** (see §9). `GET /api/playlist?url=...` returns a **PlaylistPage** as described here.

### Schema

```typescript
interface PlaylistPage {
  url:            string;   // the URL or ID that was resolved
  playlistId:     string;   // e.g. "PLxxxxxx" or "RDxxxxxxxx" for mixes
  title:          string;   // playlist or mix title
  isMix:          boolean;  // true for radio/autoplay mixes (RD...)
  currentVideoId: string;   // the video the page is anchored on
  currentIndex:   number;   // 0-based index of currentVideoId in the list
  nextPageToken:  string;   // opaque token; "" if no more pages
                            // for mixes: "mix|<videoId>|<index>|<params>"
  items:          PlaylistItem[];
}

interface PlaylistItem {
  id:           string;
  title:        string;
  type:         "video" | "short";
  channelName:  string;
  durationText: string;      // "MM:SS"; "" if unknown
  viewCountText: string;     // e.g. "2.1M views"; "" if unknown
  thumbnail:    string;      // best thumbnail URL
  isShort:      boolean;
}
```

### Normal playlist example

```json
{
  "ok": true,
  "data": {
    "url": "https://www.youtube.com/playlist?list=PLFgquLnL59akA2PflFpeQG9L-5XKzjFRR",
    "playlistId": "PLFgquLnL59akA2PflFpeQG9L-5XKzjFRR",
    "title": "Best of 90s Hip-Hop",
    "isMix": false,
    "currentVideoId": "",
    "currentIndex": 0,
    "nextPageToken": "EGQaFEM...",
    "items": [
      {
        "id": "BtNjPDWGMQ0",
        "title": "Dr. Dre - Still D.R.E. ft. Snoop Dogg",
        "type": "video",
        "channelName": "Dr. Dre",
        "durationText": "4:50",
        "viewCountText": "520M views",
        "thumbnail": "https://i.ytimg.com/vi/BtNjPDWGMQ0/hqdefault.jpg",
        "isShort": false
      }
    ]
  },
  "error": null
}
```

### Mix/radio example

```json
{
  "ok": true,
  "data": {
    "url": "https://www.youtube.com/watch?v=dQw4w9WgXcQ&list=RDdQw4w9WgXcQ",
    "playlistId": "RDdQw4w9WgXcQ",
    "title": "Mix - Rick Astley",
    "isMix": true,
    "currentVideoId": "dQw4w9WgXcQ",
    "currentIndex": 0,
    "nextPageToken": "mix|M7lc1UVf-VE|1|OAE%3D",
    "items": [
      {
        "id": "dQw4w9WgXcQ",
        "title": "Rick Astley - Never Gonna Give You Up",
        "type": "video",
        "channelName": "Rick Astley",
        "durationText": "3:33",
        "viewCountText": "1.4B views",
        "thumbnail": "https://i.ytimg.com/vi/dQw4w9WgXcQ/maxresdefault.jpg",
        "isShort": false
      },
      {
        "id": "M7lc1UVf-VE",
        "title": "Taylor Swift - Shake It Off",
        "type": "video",
        "channelName": "Taylor Swift",
        "durationText": "3:39",
        "viewCountText": "3.6B views",
        "thumbnail": "https://i.ytimg.com/vi/M7lc1UVf-VE/maxresdefault.jpg",
        "isShort": false
      }
    ]
  },
  "error": null
}
```

### Notes

- `nextPageToken` for a **normal** playlist is a base64 continuation token, identical to browse-style tokens.
- `nextPageToken` for a **mix** is a pipe-delimited opaque string: `"mix|<nextVideoId>|<nextIndex>|<urlEncodedParams>"`. Pass this directly as `?page=` on the next call; the server decodes it.
- `nextPageToken` is `""` when there are no more items.
- `currentVideoId` is the video anchor of the request. For page 0 of a normal playlist it is `""`.
- `PlaylistItem` uses `channelName` and `durationText` (camelCase with suffix) unlike `BrowseItem` which uses `channel` and `duration`. This reflects the internal `toJsonString()` serializer used for playlist pages.

---

## 12. ResolvedDownloadUrls

**Routes:**
- `GET /api/download/:videoId[?quality=<label>][&itag=<itag>][&download=1&dir=<path>]`
- `GET /api/shorts/:videoId/download[?quality=<label>][&download=1&dir=<path>]`

The `data` field on success. Contains the signed, ready-to-download CDN URLs for the video and audio tracks.

### Schema

```typescript
interface ResolvedDownloadUrls {
  videoId:     string;         // YouTube video ID
  title:       string;         // video title (sanitized)
  downloadId:  string;         // convenience ID: "dl_" + videoId
  videoUrl:    string;         // direct googlevideo URL for the video track; "" if none
  audioUrl:    string;         // direct googlevideo URL for the audio track; "" if muxed
  videoItag:   number;         // itag of the selected video track; 0 if none
  audioItag:   number;         // itag of the selected audio track; 0 if muxed/none
  expiresIn:   number;         // seconds until URLs expire (from InnerTube response)
  contentLength: {
    video?: number;            // bytes; absent if unknown
    audio?: number;            // bytes; absent if unknown
  };

  // Only present when ?download=1 or ?start=1 was passed:
  tasks?: {
    videoTaskId?: string;      // task ID for the video download
    videoFile?:   string;      // absolute path where the video will be saved
    audioTaskId?: string;      // task ID for the audio download
    audioFile?:   string;      // absolute path where the audio will be saved
  };

  // Only on /api/shorts/:videoId/download:
  isShort?: boolean;           // always true when present
}
```

### Example — adaptive (separate video + audio)

```json
{
  "ok": true,
  "data": {
    "videoId": "dQw4w9WgXcQ",
    "title": "Rick Astley - Never Gonna Give You Up (Official Music Video)",
    "downloadId": "dl_dQw4w9WgXcQ",
    "videoUrl": "https://rr5---sn-aigl6nsr.googlevideo.com/videoplayback?expire=1732600000&ei=...&itag=137&...",
    "audioUrl": "https://rr5---sn-aigl6nsr.googlevideo.com/videoplayback?expire=1732600000&ei=...&itag=140&...",
    "videoItag": 137,
    "audioItag": 140,
    "expiresIn": 21600,
    "contentLength": {
      "video": 253100240,
      "audio": 3570120
    }
  },
  "error": null
}
```

### Example — with download task queued (`?download=1&dir=./downloads`)

```json
{
  "ok": true,
  "data": {
    "videoId": "dQw4w9WgXcQ",
    "title": "Rick Astley - Never Gonna Give You Up (Official Music Video)",
    "downloadId": "dl_dQw4w9WgXcQ",
    "videoUrl": "https://rr5---sn-aigl6nsr.googlevideo.com/videoplayback?...",
    "audioUrl": "https://rr5---sn-aigl6nsr.googlevideo.com/videoplayback?...",
    "videoItag": 137,
    "audioItag": 140,
    "expiresIn": 21600,
    "contentLength": {
      "video": 253100240,
      "audio": 3570120
    },
    "tasks": {
      "videoTaskId": "task_1",
      "videoFile": "./downloads/Rick Astley - Never Gonna Give You Up (Official Music Video)_video_137.mp4",
      "audioTaskId": "task_2",
      "audioFile": "./downloads/Rick Astley - Never Gonna Give You Up (Official Music Video)_audio_140.m4a"
    }
  },
  "error": null
}
```

### Example — muxed stream (itag 18, `audioUrl` is empty)

```json
{
  "ok": true,
  "data": {
    "videoId": "jNQXAC9IVRw",
    "title": "Me at the zoo",
    "downloadId": "dl_jNQXAC9IVRw",
    "videoUrl": "https://rr5---sn-aigl6nsr.googlevideo.com/videoplayback?...&itag=18&...",
    "audioUrl": "",
    "videoItag": 18,
    "audioItag": 0,
    "expiresIn": 21600,
    "contentLength": {
      "video": 2831024
    }
  },
  "error": null
}
```

### Notes

- `audioUrl` is `""` and `audioItag` is `0` when a **muxed** (progressive) format was selected — the audio is already baked into the video stream.
- `expiresIn` is in **seconds**. Typical value is `21600` (6 hours). Fetch and use the URL promptly.
- `contentLength.video` and `contentLength.audio` are **absent** (not `0`, not `null`) when the size is not known.
- `tasks` is **absent** when `?download=1` was not passed.
- Download files are named `<title>_<kind>_<itag>.<ext>` (e.g. `Never Gonna Give You Up_video_137.mp4`). If the file already exists, `[videoId]` is appended before the kind.

---

## 13. DownloadTaskStatus

**Routes:**
- `GET /api/tasks` — returns an **array** of all tasks (`data` is an array)
- `GET /api/tasks/:taskId` — returns a **single** task object (`data` is an object)

### Schema

```typescript
interface DownloadTaskStatus {
  taskId:             string;    // unique ID, e.g. "task_1", "task_12"
  videoId:            string;    // YouTube video ID this track belongs to
  destPath:           string;    // absolute output file path
  itag:               number;    // stream itag
  bytesDownloaded:    number;    // bytes written so far
  totalBytes:         number;    // expected file size (0 if unknown)
  speedBytesPerSec:   number;    // current download speed (floating point)
  progressPercentage: number;    // 0.0–100.0 (0 if totalBytes is 0)
  status:             "IDLE" | "DOWNLOADING" | "COMPLETED" | "FAILED" | "CANCELLED";
  error?:             string;    // present only when status == "FAILED"
}
```

### Status values

| Value | Meaning |
|-------|---------|
| `"IDLE"` | Queued, not yet started |
| `"DOWNLOADING"` | Actively downloading |
| `"COMPLETED"` | Finished successfully; file is on disk |
| `"FAILED"` | Download failed; see `error` field |
| `"CANCELLED"` | Cancelled by the client |

### Single task example

```json
{
  "ok": true,
  "data": {
    "taskId": "task_3",
    "videoId": "dQw4w9WgXcQ",
    "destPath": "./downloads/Rick Astley - Never Gonna Give You Up_video_137.mp4",
    "itag": 137,
    "bytesDownloaded": 128974848,
    "totalBytes": 253100240,
    "speedBytesPerSec": 4194304.5,
    "progressPercentage": 50.95,
    "status": "DOWNLOADING"
  },
  "error": null
}
```

### Failed task example

```json
{
  "ok": true,
  "data": {
    "taskId": "task_5",
    "videoId": "abc123def45",
    "destPath": "./downloads/Some Video_audio_140.m4a",
    "itag": 140,
    "bytesDownloaded": 0,
    "totalBytes": 0,
    "speedBytesPerSec": 0.0,
    "progressPercentage": 0.0,
    "status": "FAILED",
    "error": "HTTP 403: Forbidden"
  },
  "error": null
}
```

### All tasks example (`GET /api/tasks`)

```json
{
  "ok": true,
  "data": [
    {
      "taskId": "task_1",
      "videoId": "dQw4w9WgXcQ",
      "destPath": "./downloads/Rick Astley_audio_140.m4a",
      "itag": 140,
      "bytesDownloaded": 3570120,
      "totalBytes": 3570120,
      "speedBytesPerSec": 0.0,
      "progressPercentage": 100.0,
      "status": "COMPLETED"
    },
    {
      "taskId": "task_2",
      "videoId": "dQw4w9WgXcQ",
      "destPath": "./downloads/Rick Astley_video_137.mp4",
      "itag": 137,
      "bytesDownloaded": 128974848,
      "totalBytes": 253100240,
      "speedBytesPerSec": 8388608.0,
      "progressPercentage": 50.95,
      "status": "DOWNLOADING"
    }
  ],
  "error": null
}
```

### Notes

- `error` is **absent** (not `null`, not `""`) unless `status == "FAILED"`.
- `totalBytes` and `progressPercentage` are `0` when the content length was not known at enqueue time.
- `speedBytesPerSec` is a floating-point number (not an integer).
- Task IDs are sequential integers prefixed with `"task_"` (e.g. `"task_1"`, `"task_12"`). They reset when the daemon restarts.

---

## 14. PlaylistDownloadSummary

**Route:** `GET /api/playlist/download?url=<url>[&quality=<label>][&dir=<path>][&limit=<n>][&dryRun=1]`

A summary of a batch resolve (and optional enqueue) operation on a whole playlist or mix.

> **Note:** This route is returned wrapped in the standard envelope: `{ ok, data, error }`. The summary itself is the `data` field. When `dryRun=1` is set, URLs are resolved but nothing is queued.

### Schema

```typescript
interface PlaylistDownloadSummary {
  ok:         boolean;      // false only if the first page fails entirely
  url:        string;       // the URL/ID that was passed in
  quality:    string;       // quality label used (e.g. "720p")
  downloaded: boolean;      // true when downloads were actually enqueued
  playlistId: string;       // resolved playlist ID
  title:      string;       // playlist title
  isMix:      boolean;      // true for radio/autoplay mixes
  resolved:   number;       // count of videos successfully resolved
  failed:     number;       // count of videos that could not be resolved
  enqueued?:  number;       // count of tasks queued (absent when downloaded=false)
  items:      PlaylistDownloadItem[];

  // Only present when ok=false:
  error?:     string;
}

interface PlaylistDownloadItem {
  videoId: string;
  title:   string;
  ok:      boolean;

  // When ok=true:
  videoUrl?:   string;
  audioUrl?:   string;
  videoItag?:  number;
  audioItag?:  number;

  // When ok=true and downloaded=true:
  tasks?: {
    videoTaskId?: string;
    videoFile?:   string;
    audioTaskId?: string;
    audioFile?:   string;
  };

  // When ok=false:
  error?: string;
}
```

### Dry-run example (`dryRun=1`, no tasks queued)

```json
{
  "ok": true,
  "data": {
    "ok": true,
    "url": "https://www.youtube.com/playlist?list=PLFgquLnL59akA2PflFpeQG9L-5XKzjFRR",
    "quality": "720p",
    "downloaded": false,
    "playlistId": "PLFgquLnL59akA2PflFpeQG9L-5XKzjFRR",
    "title": "Best of 90s Hip-Hop",
    "isMix": false,
    "resolved": 2,
    "failed": 0,
    "items": [
      {
        "videoId": "BtNjPDWGMQ0",
        "title": "Dr. Dre - Still D.R.E. ft. Snoop Dogg",
        "ok": true,
        "videoUrl": "https://rr5---sn-aigl6nsr.googlevideo.com/videoplayback?...&itag=136&...",
        "audioUrl": "https://rr5---sn-aigl6nsr.googlevideo.com/videoplayback?...&itag=140&...",
        "videoItag": 136,
        "audioItag": 140
      },
      {
        "videoId": "pRpeEdMmmQ0",
        "title": "Marvin Gaye - Sexual Healing",
        "ok": false,
        "error": "HTTP 403"
      }
    ]
  },
  "error": null
}
```

### Download example (tasks enqueued)

```json
{
  "ok": true,
  "data": {
    "ok": true,
    "url": "PLFgquLnL59akA2PflFpeQG9L-5XKzjFRR",
    "quality": "1080p",
    "downloaded": true,
    "playlistId": "PLFgquLnL59akA2PflFpeQG9L-5XKzjFRR",
    "title": "Best of 90s Hip-Hop",
    "isMix": false,
    "resolved": 1,
    "failed": 0,
    "enqueued": 1,
    "items": [
      {
        "videoId": "BtNjPDWGMQ0",
        "title": "Dr. Dre - Still D.R.E. ft. Snoop Dogg",
        "ok": true,
        "videoUrl": "https://rr5---sn-aigl6nsr.googlevideo.com/videoplayback?...",
        "audioUrl": "https://rr5---sn-aigl6nsr.googlevideo.com/videoplayback?...",
        "videoItag": 137,
        "audioItag": 140,
        "tasks": {
          "videoTaskId": "task_7",
          "videoFile": "./downloads/Dr. Dre - Still D.R.E_video_137.mp4",
          "audioTaskId": "task_8",
          "audioFile": "./downloads/Dr. Dre - Still D.R.E_audio_140.m4a"
        }
      }
    ]
  },
  "error": null
}
```

### Notes

- The summary `ok` is `true` as long as at least one video was attempted; `false` only when the **first page** of the playlist itself fails (e.g. invalid URL).
- Individual items have their own `ok` field — a summary can be `ok: true` while individual items have `ok: false`.
- `enqueued` counts videos, not tracks; a single video with separate audio + video streams counts as 1 (but creates 2 tasks).
- Mixes cap at 50 items unless `limit` is specified; normal playlists page through all items (up to 40 pages × ~100 items).

---

## 15. ServiceStatus

**Route:** `GET /status`

A health-check endpoint. Not wrapped in the standard envelope — it uses it.

### Schema

```typescript
interface ServiceStatus {
  service:   string;   // always "LullabyeYT"
  status:    string;   // always "online" when reachable
  version:   string;   // InnerTube client version string
  downloads: number;   // total tasks (all statuses) in the download manager
}
```

### Example

```json
{
  "ok": true,
  "data": {
    "service": "LullabyeYT",
    "status": "online",
    "version": "2.20231219.04.00",
    "downloads": 3
  },
  "error": null
}
```

---

## 16. StreamsReport

**Route:** `GET /api/streams/:videoId[?pot=<poToken>]`

Returns a **direct JSON response** (not wrapped in the standard envelope — `ok` is at the top level). Provides a full format list plus a report on how JS challenge solving went.

### Schema

```typescript
interface StreamsReport {
  ok:                boolean;
  error?:            string;         // present when ok=false
  videoId:           string;
  title:             string;
  playabilityStatus: string;         // e.g. "OK", "UNPLAYABLE", "LOGIN_REQUIRED"
  playabilityReason?: string;        // human-readable reason when not "OK"
  resolveWarning?:   string;         // set when JS challenge solving partially failed

  resolution: {
    ok:              boolean;
    error?:          string;
    playerVersion:   string;         // e.g. "98eb7791"
    total:           number;         // total formats processed
    sigSolved:       number;         // count with signatureCipher decoded
    nSolved:         number;         // count with n-token rewritten
    poTokenApplied:  number;         // count with poToken appended
    failed:          number;         // count that could not be resolved
  };

  formats: StreamsReportFormat[];
}

interface StreamsReportFormat {
  itag:         number;
  mimeType:     string;
  bitrate:      number;
  isAudio:      boolean;
  isVideo:      boolean;
  isMuxed:      boolean;

  // Video streams only:
  width?:       number;
  height?:      number;
  qualityLabel?: string;   // e.g. "1080p", "720p60"

  // Present when known:
  contentLength?: number;
  url?:           string;
}
```

### Example

```json
{
  "ok": true,
  "videoId": "dQw4w9WgXcQ",
  "title": "Rick Astley - Never Gonna Give You Up (Official Music Video)",
  "playabilityStatus": "OK",
  "resolution": {
    "ok": true,
    "playerVersion": "98eb7791",
    "total": 14,
    "sigSolved": 0,
    "nSolved": 14,
    "poTokenApplied": 0,
    "failed": 0
  },
  "formats": [
    {
      "itag": 137,
      "mimeType": "video/mp4; codecs=\"avc1.640028\"",
      "bitrate": 4000000,
      "width": 1920,
      "height": 1080,
      "qualityLabel": "1080p",
      "contentLength": 253100240,
      "isAudio": false,
      "isVideo": true,
      "isMuxed": false,
      "url": "https://rr5---sn-aigl6nsr.googlevideo.com/videoplayback?..."
    },
    {
      "itag": 140,
      "mimeType": "audio/mp4; codecs=\"mp4a.40.2\"",
      "bitrate": 130000,
      "contentLength": 3570120,
      "isAudio": true,
      "isVideo": false,
      "isMuxed": false,
      "url": "https://rr5---sn-aigl6nsr.googlevideo.com/videoplayback?..."
    }
  ]
}
```

### Notes

- This route **does not** use the standard `{ok, data, error}` envelope. `ok` is a top-level field in the response body.
- `resolveWarning` is set when the JS challenge solver ran but could not decode all formats.
- `qualityLabel` is distinct from `quality` in the `/api/video/:id` response: `qualityLabel` includes frame rate (e.g. `"720p60"`) while `quality` does not.
- `isMuxed: true` indicates a progressive stream (audio + video combined); separate audio track will not be present for it.

---

## Quick Route → Response Type Map

| Method | Path | Response type (in `data`) |
|--------|------|--------------------------|
| `GET` | `/status` | `ServiceStatus` |
| `GET` | `/api/search` | `SearchResult` |
| `GET` | `/api/video/:videoId` | `VideoInfo` |
| `GET` | `/api/streams/:videoId` | `StreamsReport` (bare, no envelope) |
| `GET` | `/api/stream/:videoId` | `307 Redirect` (no body) |
| `GET` | `/api/download/:videoId` | `ResolvedDownloadUrls` |
| `GET` | `/api/tasks` | `DownloadTaskStatus[]` (array) |
| `GET` | `/api/tasks/:taskId` | `DownloadTaskStatus` |
| `GET` | `/api/home` | `BrowseResult` |
| `GET` | `/api/trending` | `BrowseResult` |
| `GET` | `/api/channel/:channelId` | `BrowseResult` |
| `GET` | `/api/playlist/:playlistId` | `BrowseResult` |
| `GET` | `/api/playlist` (URL param) | `PlaylistPage` |
| `GET` | `/api/playlist/download` | `PlaylistDownloadSummary` |
| `GET` | `/api/shorts` | `BrowseResult` |
| `GET` | `/api/shorts/:videoId` | `VideoInfo` + `isShort: true` |
| `GET` | `/api/shorts/:videoId/download` | `ResolvedDownloadUrls` + `isShort: true` |
| `GET` | `/api/captions/:videoId` | raw text/SRT/VTT/JSON (no envelope) |
