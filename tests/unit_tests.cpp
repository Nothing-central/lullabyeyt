#include <cassert>
#include <iostream>
#include <string>
#include <vector>

#include "../main/lullabye.hpp"
#include "../logic/ntoken.hpp"
#include "../logic/url_builder.hpp"
#include "../extrators/format_picker.hpp"
#include "../extrators/search_extractor.hpp"
#include "../extrators/player_extractor.hpp"
#include "../extrators/browse_extractor.hpp"
#include "../extrators/playlist_extractor.hpp"
#include "../services/caption_fetcher.hpp"
#include "../logic/stream_resolver.hpp"
#include "../api/player_js.hpp"
#include "../hooks/event_bus.hpp"
#include "../android/jni_bridge.h"

void testNTokenTransformer() {
    std::cout << "[Test] NTokenTransformer ... ";
    lby::NTokenTransformer transformer;

    std::string rules_json = R"([
        { "op": "reverse" },
        { "op": "swap", "index": 2 },
        { "op": "splice", "index": 1 },
        { "op": "push", "value": "Z" },
        { "op": "unshift", "value": "A" }
    ])";

    bool ok = transformer.loadRulesFromJson(rules_json);
    assert(ok);
    assert(transformer.hasRules());

    // Original: "abcdef"
    // 1. reverse: "fedcba"
    // 2. swap(2): 'f' and 'd' -> "defcba"
    // 3. splice(1): removes 1 char at start -> "efcba"
    // 4. push 'Z' -> "efcbaZ"
    // 5. unshift 'A' -> "AefcbaZ"
    std::string transformed = transformer.transform("abcdef");
    assert(transformed == "AefcbaZ");
    std::cout << "PASSED\n";
}

void testUrlBuilder() {
    std::cout << "[Test] UrlBuilder ... ";
    std::string url = "https://rr3---sn-4g5ednks.googlevideo.com/videoplayback?expire=123&sabr=1&n=abc12345&itag=999#frag";

    // getQueryParam
    assert(lby::UrlBuilder::getQueryParam(url, "expire") == "123");
    assert(lby::UrlBuilder::getQueryParam(url, "sabr") == "1");
    assert(lby::UrlBuilder::getQueryParam(url, "n") == "abc12345");
    assert(lby::UrlBuilder::getQueryParam(url, "missing") == "");

    // removeQueryParam
    std::string without_sabr = lby::UrlBuilder::removeQueryParam(url, "sabr");
    assert(lby::UrlBuilder::getQueryParam(without_sabr, "sabr") == "");
    assert(lby::UrlBuilder::getQueryParam(without_sabr, "expire") == "123");

    // setQueryParam
    std::string updated_itag = lby::UrlBuilder::setQueryParam(url, "itag", "137");
    assert(lby::UrlBuilder::getQueryParam(updated_itag, "itag") == "137");

    // buildFormatUrl
    std::string fmt_url = lby::UrlBuilder::buildFormatUrl(url, 140, 5000000, nullptr);
    assert(lby::UrlBuilder::getQueryParam(fmt_url, "sabr") == "");
    assert(lby::UrlBuilder::getQueryParam(fmt_url, "itag") == "140");
    assert(lby::UrlBuilder::getQueryParam(fmt_url, "range") == "0-5000000");

    std::cout << "PASSED\n";
}

void testFormatPicker() {
    std::cout << "[Test] FormatPicker ... ";
    std::vector<lby::StreamFormat> formats;

    lby::StreamFormat v1080;
    v1080.itag = 137;
    v1080.is_video = true;
    v1080.height = 1080;
    v1080.quality_label = "1080p";
    v1080.bitrate = 3000000;
    v1080.mime_type = "video/mp4";
    formats.push_back(v1080);

    lby::StreamFormat v720;
    v720.itag = 136;
    v720.is_video = true;
    v720.height = 720;
    v720.quality_label = "720p";
    v720.bitrate = 1500000;
    v720.mime_type = "video/mp4";
    formats.push_back(v720);

    lby::StreamFormat a140;
    a140.itag = 140;
    a140.is_audio = true;
    a140.bitrate = 128000;
    a140.mime_type = "audio/mp4";
    formats.push_back(a140);

    lby::StreamFormat a251;
    a251.itag = 251;
    a251.is_audio = true;
    a251.bitrate = 160000;
    a251.mime_type = "audio/webm";
    formats.push_back(a251);

    // findByItag
    assert(lby::FormatPicker::findByItag(formats, 137) != nullptr);
    assert(lby::FormatPicker::findByItag(formats, 999) == nullptr);

    // pickBestAudio (prefer mp4)
    const auto* best_audio = lby::FormatPicker::pickBestAudio(formats, "audio/mp4");
    assert(best_audio != nullptr);
    assert(best_audio->itag == 140);

    // pickBestVideo
    const auto* best_vid = lby::FormatPicker::pickBestVideo(formats);
    assert(best_vid != nullptr);
    assert(best_vid->itag == 137);

    // pickDownloadPair
    auto pair = lby::FormatPicker::pickDownloadPair(formats, "720p");
    assert(pair.has_video);
    assert(pair.video.itag == 136);
    assert(pair.has_audio);
    assert(pair.audio.itag == 140);

    std::cout << "PASSED\n";
}

void testSearchExtractor() {
    std::cout << "[Test] SearchExtractor ... ";
    std::string sample = R"({
        "estimatedResults": "42",
        "contents": {
            "twoColumnSearchResultsRenderer": {
                "primaryContents": {
                    "sectionListRenderer": {
                        "contents": [
                            {
                                "itemSectionRenderer": {
                                    "contents": [
                                        {
                                            "lockupViewModel": {
                                                "contentId": "test12345",
                                                "contentType": "LOCKUP_CONTENT_TYPE_VIDEO",
                                                "metadata": {
                                                    "lockupMetadataViewModel": {
                                                        "title": { "content": "Awesome Song" }
                                                    }
                                                },
                                                "contentImage": {
                                                    "thumbnailViewModel": {
                                                        "image": {
                                                            "sources": [
                                                                { "url": "https://i.ytimg.com/vi/test12345/hqdefault.jpg", "width": 320, "height": 180 }
                                                            ]
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    ]
                                }
                            },
                            {
                                "continuationItemRenderer": {
                                    "continuationEndpoint": {
                                        "continuationCommand": {
                                            "token": "tokenABC"
                                        }
                                    }
                                }
                            }
                        ]
                    }
                }
            }
        }
    })";

    auto sr = lby::SearchExtractor::parse(sample);
    assert(sr.ok);
    assert(sr.estimated_results == "42");
    assert(sr.continuation_token == "tokenABC");
    assert(sr.items.size() == 1);
    assert(sr.items[0].id == "test12345");
    assert(sr.items[0].title == "Awesome Song");
    assert(sr.items[0].best_thumbnail_url == "https://i.ytimg.com/vi/test12345/hqdefault.jpg");

    std::cout << "PASSED\n";
}

void testCaptionFetcher() {
    std::cout << "[Test] CaptionFetcher ... ";
    std::string sample_json3 = R"({
        "events": [
            {
                "tStartMs": 1500,
                "dDurationMs": 2000,
                "segs": [ { "utf8": "Hello, world!" } ]
            },
            {
                "tStartMs": 4000,
                "dDurationMs": 1500,
                "segs": [ { "utf8": "This is LullabyeYT." } ]
            }
        ]
    })";

    auto cues = lby::CaptionFetcher::parseJson3(sample_json3);
    assert(cues.size() == 2);
    assert(cues[0].start_ms == 1500);
    assert(cues[0].text == "Hello, world!");

    std::string srt = lby::CaptionFetcher::cuesToSrt(cues);
    assert(srt.find("00:00:01,500 --> 00:00:03,500") != std::string::npos);
    assert(srt.find("Hello, world!") != std::string::npos);

    std::string vtt = lby::CaptionFetcher::cuesToVtt(cues);
    assert(vtt.find("WEBVTT") != std::string::npos);
    assert(vtt.find("00:00:01.500 --> 00:00:03.500") != std::string::npos);

    std::cout << "PASSED\n";
}

void testPlaylistUrlParsing() {
    std::cout << "[Test] Playlist URL parsing ... ";

    const std::string watch =
        "https://www.youtube.com/watch?v=GZjLRX_aWSA&list=RDGZjLRX_aWSA&start_radio=1";
    assert(lby::UrlBuilder::extractVideoId(watch) == "GZjLRX_aWSA");
    assert(lby::UrlBuilder::extractPlaylistId(watch) == "RDGZjLRX_aWSA");
    assert(lby::UrlBuilder::isMixPlaylist("RDGZjLRX_aWSA"));
    assert(!lby::UrlBuilder::isMixPlaylist("PLFyzdnjqCUfrMi4p2sQ2LKxkckmnq10fm"));

    assert(lby::UrlBuilder::extractVideoId("https://youtu.be/abc12345678") == "abc12345678");
    assert(lby::UrlBuilder::extractVideoId("https://www.youtube.com/shorts/KwycOldJ4Qc") == "KwycOldJ4Qc");
    assert(lby::UrlBuilder::extractVideoId("https://www.youtube.com/embed/KwycOldJ4Qc") == "KwycOldJ4Qc");
    assert(lby::UrlBuilder::extractVideoId("GZjLRX_aWSA") == "GZjLRX_aWSA");

    assert(lby::UrlBuilder::extractPlaylistId("https://www.youtube.com/playlist?list=PLabc") == "PLabc");
    assert(lby::UrlBuilder::extractPlaylistId("PLabc") == "PLabc");
    assert(lby::UrlBuilder::playlistBrowseId("PLabc") == "VLPLabc");
    assert(lby::UrlBuilder::playlistBrowseId("VLPLabc") == "VLPLabc");

    std::cout << "PASSED\n";
}

void testMixPlaylistExtractor() {
    std::cout << "[Test] Mix playlist extractor ... ";

    std::string sample = R"({
        "contents": {
            "twoColumnWatchNextResults": {
                "playlist": {
                    "playlist": {
                        "playlistId": "RDGZjLRX_aWSA",
                        "title": "Mix - ksubi jeans",
                        "ownerName": "YouTube",
                        "currentIndex": 0,
                        "isInfinite": true,
                        "contents": [
                            { "playlistPanelVideoRenderer": {
                                "videoId": "GZjLRX_aWSA",
                                "selected": true,
                                "title": { "simpleText": "ksubi jeans" },
                                "lengthText": { "simpleText": "2:44" },
                                "thumbnail": { "thumbnails": [
                                    { "url": "https://i.ytimg.com/vi/GZjLRX_aWSA/hqdefault.jpg", "width": 480, "height": 360 }
                                ] }
                            } },
                            { "playlistPanelVideoRenderer": {
                                "videoId": "fnM78zWijPw",
                                "title": { "simpleText": "next track" },
                                "navigationEndpoint": { "watchEndpoint": {
                                    "videoId": "fnM78zWijPw", "playlistId": "RDGZjLRX_aWSA",
                                    "index": 25, "params": "OAE%3D"
                                } }
                            } }
                        ]
                    }
                }
            }
        }
    })";

    auto mix = lby::PlaylistExtractor::parseMix(sample);
    assert(mix.ok);
    assert(mix.playlist_id == "RDGZjLRX_aWSA");
    assert(mix.title == "Mix - ksubi jeans");
    assert(mix.items.size() == 2);
    assert(mix.items[0].id == "GZjLRX_aWSA");
    assert(mix.current_video_id == "GZjLRX_aWSA");
    assert(mix.has_next);
    assert(mix.next_video_id == "fnM78zWijPw");
    assert(mix.next_index == 26);
    assert(mix.next_params == "OAE%3D");

    std::cout << "PASSED\n";
}

void testShortsParsing() {
    std::cout << "[Test] Shorts shelf parsing ... ";

    std::string sample = R"({
        "contents": { "twoColumnBrowseResultsRenderer": { "tabs": [ { "tabRenderer": {
            "content": { "sectionListRenderer": { "contents": [ {
                "itemSectionRenderer": { "contents": [ {
                    "shelfRenderer": { "content": { "horizontalListRenderer": {
                        "items": [
                            { "shortsLockupViewModel": {
                                "entityId": "shorts-shelf-item-AyAcGYNOquU",
                                "overlayMetadata": { "primaryText": { "content": "Gas Pedal" } },
                                "thumbnail": { "sources": [
                                    { "url": "https://i.ytimg.com/vi/AyAcGYNOquU/hqdefault.jpg", "width": 480, "height": 270 }
                                ] }
                            } },
                            { "reelItemRenderer": {
                                "videoId": "KwycOldJ4Qc",
                                "headline": { "simpleText": "another short" },
                                "viewCountText": { "simpleText": "1.2M views" },
                                "thumbnail": { "thumbnails": [
                                    { "url": "https://i.ytimg.com/vi/KwycOldJ4Qc/hqdefault.jpg", "width": 320, "height": 180 }
                                ] }
                            } }
                        ]
                    } } }
                } ] }
            } ] } }
        } } ] } }
    })";

    auto br = lby::BrowseExtractor::parse(sample);
    assert(br.ok);
    assert(br.items.size() == 2);
    assert(br.items[0].id == "AyAcGYNOquU");
    assert(br.items[0].is_short);
    assert(br.items[0].title == "Gas Pedal");
    assert(br.items[1].id == "KwycOldJ4Qc");
    assert(br.items[1].is_short);

    std::cout << "PASSED\n";
}

void testEventBus() {
    std::cout << "[Test] EventBus ... ";
    bool received = false;
    uint64_t sub_id = lby::EventBus::instance().subscribeProgress([&received](const lby::DownloadProgressEvent& ev) {
        if (ev.download_id == "test_dl_1") {
            received = true;
        }
    });

    lby::DownloadProgressEvent ev;
    ev.download_id = "test_dl_1";
    lby::EventBus::instance().publishProgress(ev);
    assert(received);

    lby::EventBus::instance().unsubscribeProgress(sub_id);
    received = false;
    lby::EventBus::instance().publishProgress(ev);
    assert(!received);

    std::cout << "PASSED\n";
}

void testJniBridgeAPI() {
    std::cout << "[Test] JNI / C API ... ";
    int init_res = lby_init(nullptr);
    assert(init_res == 0);

    const char* home_json = lby_get_home(nullptr);
    assert(home_json != nullptr);
    lby_free(home_json);

    std::cout << "PASSED\n";
}

// ── yt-dlp port: URL challenge plumbing ────────────────────

void testStreamResolver() {
    std::cout << "[Test] StreamResolver ... ";

    // percent-decode / encode round trip
    assert(lby::StreamResolver::percentDecode("a%2Fb%3D") == "a/b=");
    assert(lby::StreamResolver::percentEncode("a/b=") == "a%2Fb%3D");

    // query parameter read
    const std::string url = "https://rr.googlevideo.com/videoplayback?itag=18&n=abc123&c=ANDROID";
    assert(lby::StreamResolver::getQueryParam(url, "itag") == "18");
    assert(lby::StreamResolver::getQueryParam(url, "n") == "abc123");
    assert(lby::StreamResolver::getQueryParam(url, "missing").empty());

    // replace + append
    const std::string replaced = lby::StreamResolver::setQueryParam(url, "n", "xyz");
    assert(replaced.find("n=xyz") != std::string::npos);
    assert(replaced.find("n=abc123") == std::string::npos);
    const std::string appended = lby::StreamResolver::setQueryParam(url, "pot", "tok");
    assert(appended.find("&pot=tok") != std::string::npos);

    // signatureCipher parsing (WEB player shape)
    const std::string player_json = R"({
      "playabilityStatus": {"status": "OK"},
      "streamingData": {"adaptiveFormats": [
        {"itag": 18, "mimeType": "video/mp4", "signatureCipher":
          "s=ENCRYPTED%3D&sp=sig&url=https%3A%2F%2Frr1.googlevideo.com%2Fvideoplayback%3Fitag%3D18"}
      ]}
    })";
    lby::PlayerResult pr = lby::PlayerExtractor::parse(player_json);
    assert(pr.ok);
    assert(pr.adaptive_formats.size() == 1);
    const auto& f = pr.adaptive_formats[0];
    assert(f.has_cipher);
    assert(f.cipher_s == "ENCRYPTED=");
    assert(f.cipher_sp == "sig");
    assert(f.cipher_url == "https://rr1.googlevideo.com/videoplayback?itag=18");

    // No player script -> resolution reports the failure instead of handing
    // out a URL that cannot be fetched.
    auto formats = pr.adaptive_formats;
    auto report = lby::StreamResolver::resolve(formats, "", "");
    assert(!report.ok);
    assert(formats[0].url.empty());

    // Direct URLs pass through untouched, and a poToken is appended.
    lby::StreamFormat direct;
    direct.itag = 18;
    direct.url = "https://rr1.googlevideo.com/videoplayback?itag=18";
    std::vector<lby::StreamFormat> direct_formats{direct};
    auto report2 = lby::StreamResolver::resolve(direct_formats, "", "POT");
    assert(report2.ok);
    assert(direct_formats[0].url.find("pot=POT") != std::string::npos);

    // jsUrl extraction from watch-page HTML (yt-dlp's regex)
    const std::string html = R"HT(<script>var x={"jsUrl":"/s/player/abc123/player_es6.vflset/en_US/base.js"};</script>)HT";
    assert(lby::PlayerJs::extractJsUrl(html) ==
           "/s/player/abc123/player_es6.vflset/en_US/base.js");

    std::cout << "PASSED\n";
}

void testDownloadFileNames() {
    std::cout << "[Test] Download file names ... ";

    // Titles become the file name, not the video id.
    assert(lby::sanitizeFilename("deekay x lilbubblegum - ksubi jeans! (prod. killheen)") ==
           "deekay x lilbubblegum - ksubi jeans! (prod. killheen)");

    // Path separators and reserved characters are neutralised.
    assert(lby::sanitizeFilename("a/b\\c:d*e?f\"g<h>i|j") == "a b c d e f g h i j");
    assert(lby::sanitizeFilename("../../etc/passwd").find('/') == std::string::npos);

    // Whitespace collapses, edges are trimmed, nothing escapes the directory.
    assert(lby::sanitizeFilename("  ..//  spaced   out  ") == "spaced out");
    assert(lby::sanitizeFilename("..").empty());
    assert(lby::sanitizeFilename("...").empty());

    // Long titles are capped and never end on a partial UTF-8 sequence.
    const std::string capped = lby::sanitizeFilename(std::string(200, 'x') + "\xC3\xA9", 10);
    assert(capped == std::string(10, 'x'));

    // Path assembly: title first, id only when the title is unusable.
    assert(lby::downloadFilePath("/tmp/dl", "My Song", "abc123", "video", 18, "mp4") ==
           "/tmp/dl/My Song_video_18.mp4");
    assert(lby::downloadFilePath("/tmp/dl", "", "abc123", "audio", 140, "m4a") ==
           "/tmp/dl/abc123_audio_140.m4a");

    std::cout << "PASSED\n";
}

int main() {
    std::cout << "=========================================\n";
    std::cout << "Running LullabyeYT Unit Tests\n";
    std::cout << "=========================================\n";

    testNTokenTransformer();
    testUrlBuilder();
    testFormatPicker();
    testSearchExtractor();
    testCaptionFetcher();
    testPlaylistUrlParsing();
    testMixPlaylistExtractor();
    testShortsParsing();
    testEventBus();
    testStreamResolver();
    testDownloadFileNames();
    testJniBridgeAPI();

    std::cout << "=========================================\n";
    std::cout << "ALL UNIT TESTS PASSED SUCCESSFULLY!\n";
    std::cout << "=========================================\n";
    return 0;
}
