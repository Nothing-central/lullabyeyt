#pragma once
#include <string>

// ─────────────────────────────────────────────────────────────
// LullabyeYT — Client Config
// Values extracted from real browser capture (session 11).
// clientVersion and apiKey are the only things that drift;
// update them when YouTube bumps the web app version.
// ─────────────────────────────────────────────────────────────

namespace lby {
namespace config {

// InnerTube API key (from ytcfg.INNERTUBE_API_KEY in index.html)
inline constexpr const char* API_KEY =
    "AIzaSyAO_FJ2SlqU8Q4STEHLGCilw_Y9_11qcW8";

// YouTube web client version (from ytcfg.INNERTUBE_CLIENT_VERSION)
inline constexpr const char* CLIENT_VERSION = "2.20261118.01.00";

// Client name — we always pretend to be the desktop web client
inline constexpr const char* CLIENT_NAME = "WEB";

// Platform values
inline constexpr const char* PLATFORM        = "DESKTOP";
inline constexpr const char* CLIENT_FORM     = "UNKNOWN_FORM_FACTOR";
inline constexpr const char* OS_NAME         = "X11";
inline constexpr const char* OS_VERSION      = "";
inline constexpr const char* HL              = "en";
inline constexpr const char* GL              = "KE";

// User-agent string — must match a real Chrome on Linux
inline constexpr const char* USER_AGENT =
    "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 "
    "(KHTML, like Gecko) Chrome/156.0.0.0 Safari/537.36,gzip(gfe)";

// ── Playback client (IOS) ───────────────────────────────────
// As of Nov 2026 the WEB /player response is UNPLAYABLE/SABR: it has
// no direct format URLs. The IOS client still returns signed
// googlevideo URLs (usually without an n= throttling param), so all
// /player requests go out as IOS. Browse/search stay WEB because the
// modern lockupViewModel renderers only exist there.
inline constexpr const char* IOS_CLIENT_NAME    = "IOS";
inline constexpr const char* IOS_CLIENT_VERSION = "20.10.4";
inline constexpr const char* IOS_DEVICE_MAKE    = "Apple";
inline constexpr const char* IOS_DEVICE_MODEL   = "iPhone16,2";
inline constexpr const char* IOS_OS_NAME        = "iPhone";
inline constexpr const char* IOS_OS_VERSION     = "18.3.2.22D82";
inline constexpr const char* IOS_USER_AGENT =
    "com.google.ios.youtube/20.10.4 (iPhone16,2; U; CPU iOS 18_3_2 like Mac OS X;)";

// googlevideo checks that the User-Agent matches the client encoded in the
// URL's &c= parameter. Downloads pick the right one in Downloader.
inline constexpr const char* ANDROID_USER_AGENT =
    "com.google.android.youtube/20.10.38 (Linux; U; Android 14) gzip";

// Android client identity. yt-dlp's client matrix includes it because it is
// the only client that still serves the progressive muxed stream (itag 18)
// with an ungated URL — the one format that downloads fully in every
// environment we have measured.
inline constexpr const char* ANDROID_CLIENT_NAME    = "ANDROID";
inline constexpr const char* ANDROID_CLIENT_VERSION = "20.10.38";
inline constexpr int         ANDROID_SDK_VERSION    = 34;
inline constexpr const char* ANDROID_OS_NAME        = "Android";
inline constexpr const char* ANDROID_OS_VERSION     = "14";

// ── Channel tab params (protobuf-encoded, same values NewPipe uses) ─
inline constexpr const char* CHANNEL_TAB_VIDEOS    = "EgZ2aWRlb3PyBgQKAjoA";
inline constexpr const char* CHANNEL_TAB_SHORTS    = "EgZzaG9ydHPyBgUKA5oBAA%3D%3D";
inline constexpr const char* CHANNEL_TAB_LIVE      = "EgdzdHJlYW1z8gYECgJ6AA%3D%3D";
inline constexpr const char* CHANNEL_TAB_PLAYLISTS = "EglwbGF5bGlzdHPyBgQKAkIA";
inline constexpr const char* CHANNEL_TAB_SEARCH    = "EgZzZWFyY2g%3D";

// visitorData captured from the session in ../11 (see SPEC §13). YouTube's
// logged-out home feed is built from watch history; a brand-new visitor id
// gets the empty "Try searching to get started" page instead of a feed.
// This token already has history and still returns a populated home feed,
// which is why it is the default. Callers can override it via init()/config.
inline constexpr const char* DEFAULT_VISITOR_DATA =
    "CgtLRUo1OVBoZmNtVSj_8_nXBjIKCgJLRRIEGgAgIkgBYqsCCqgCQ3RzQkNBVVNqUUVCREI2UERFWVhtN0ptaDJYd0lkODVrS2tzM2tDYlRoVXRnMUZGOE15V0xkQXNEcm5LbnFxS2ktNXRWTzA0WUwyUzRvVVVIUlB3RjNUb09qTlB0V0JpdElRV1ljVnExbjF5U3ZQVndiTFBJREdnVmdGaHBHdnVidEpkdlR2dXlBdUl5SFZQZ1RsWTgtVEVOQ0JWZVpzV3FsZ1R0WmEtcGhOeWhhbjFOaC0xSWhkTWdBekMxZTFuOTF5R3RPa29CVEpGQVJ4WTlXcHA5amdpVktiUjE3dVozZ05BQ3Ric1MyaGMwanZpd0ExVEhEek8xM0poQktpSk5oV1h1c0dqZjNGNnpEY2dkWHZvT1dlTkJqenc0NENhdGNqS1Nta0w%3D";

// Playlist pages are browsed with a VL prefix (VLPL..., VLUU...).
inline constexpr const char* PLAYLIST_BROWSE_PREFIX = "VL";

// Shorts videos are always <= 3 minutes; used only as a fallback hint.
inline constexpr int SHORTS_MAX_SECONDS = 180;

// Base URLs
inline constexpr const char* INNERTUBE_BASE  = "https://www.youtube.com/youtubei/v1";
inline constexpr const char* YTIMG_BASE      = "https://i.ytimg.com/vi";
inline constexpr const char* TIMEDTEXT_BASE  = "https://www.youtube.com/api/timedtext";

// Local web service port (desktop only — not used on Android)
inline constexpr int SERVICE_PORT = 7731;

// Stream URL expiry buffer — treat streams as expired N seconds early
inline constexpr int EXPIRY_BUFFER_SECS = 300;

} // namespace config
} // namespace lby
