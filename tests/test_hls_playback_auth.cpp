#include <iostream>
#include <stdexcept>
#include "Http/HlsPlaybackAuth.h"

using namespace mediakit;

int main() {
    unsigned failed = 0;
    auto equal = [&](const std::string &actual, const std::string &expected, const char *name) {
        if (actual != expected) {
            std::cerr << "[FAIL] " << name << std::endl;
            ++failed;
        }
    };
    equal(hlsPlaybackTokenQuery("play_token=one&cache=1"), "play_token=one", "stable viewer identity");
    equal(hlsPlaybackTokenQuery("cache=2&play%5Ftoken=o%6Ee"), "play_token=one", "decoded query identity");
    equal(hlsPlaybackTokenQuery("unrelated=value"), "", "legacy query unchanged");
    for (auto params : {"play_token=", "play_token=a&play_token=b", "play_token=a&play%5Ftoken=a"}) {
        try {
            hlsPlaybackTokenQuery(params);
            std::cerr << "[FAIL] ambiguous token accepted" << std::endl;
            ++failed;
        } catch (const std::invalid_argument &) {}
    }
    const std::string path = "/rtp/camera/hls.m3u8";
    for (auto candidate : {"/rtp/other/a.ts", "/rtp/camera/../other/a.ts", "/rtp/camera/%2e%2e/other/a.ts",
                           "/rtp/camera2/a.ts", "/rtp/camera/..%2fother/a.ts"}) {
        if (hlsPlaybackPathInScope(candidate, "/rtp/camera/")) {
            std::cerr << "[FAIL] cross-stream path accepted" << std::endl;
            ++failed;
        }
    }
    if (!hlsPlaybackPathInScope("/rtp/camera/2026/a.ts", "/rtp/camera/")) {
        std::cerr << "[FAIL] valid media path rejected" << std::endl;
        ++failed;
    }
    const std::string playlist = "#EXTM3U\r\n#EXTINF:2,\r\n2026/segment.ts\r\n";
    equal(rewriteHlsPlaybackPlaylist(playlist, path, "play_token=one"),
          "#EXTM3U\r\n#EXTINF:2,\r\n2026/segment.ts?play_token=one\r\n", "relative segment and CRLF");
    equal(rewriteHlsPlaybackPlaylist("segment.ts?part=1&play_token=old#position\n", path, "play_token=one"),
          "segment.ts?part=1&play_token=one#position\n", "merge query without duplicate token");
    equal(rewriteHlsPlaybackPlaylist("#EXT-X-MAP:URI=\"init.mp4\",BYTERANGE=\"16@0\"\n"
                                    "#EXT-X-KEY:METHOD=AES-128,URI=\"key.bin\"\nchild.m3u8\n", path, "play_token=one"),
          "#EXT-X-MAP:URI=\"init.mp4?play_token=one\",BYTERANGE=\"16@0\"\n"
          "#EXT-X-KEY:METHOD=AES-128,URI=\"key.bin?play_token=one\"\nchild.m3u8?play_token=one\n",
          "URI attributes and child playlists");
    const std::string outside = "https://outside.test/segment.ts\n//outside.test/segment.ts\n"
                                "../other/segment.ts\n%2e%2e/other/segment.ts\n/rtp/other/segment.ts\n"
                                "data:text/plain,key\n";
    equal(rewriteHlsPlaybackPlaylist(outside, path, "play_token=one"), outside, "never leak token outside stream");
    equal(rewriteHlsPlaybackPlaylist("/rtp/camera/segment.ts\n", path, "play_token=one&vhost=tenant&unused=secret"),
          "/rtp/camera/segment.ts?play_token=one&vhost=tenant\n", "preserve virtual host only");
    equal(rewriteHlsPlaybackPlaylist(playlist, path, ""), playlist, "unauthenticated playlist unchanged");
    equal(rewriteHlsPlaybackPlaylist(playlist, path, "play_token=two"),
          "#EXTM3U\r\n#EXTINF:2,\r\n2026/segment.ts?play_token=two\r\n", "independent per-viewer response");
    std::cout << (failed ? "FAIL" : "PASS") << ": HLS playback authorization" << std::endl;
    return failed ? 1 : 0;
}
