#ifndef ZLMEDIAKIT_HLSPLAYBACKAUTH_H
#define ZLMEDIAKIT_HLSPLAYBACKAUTH_H

#include <string>

namespace mediakit {

// Empty when absent; malformed/duplicate playback tokens throw invalid_argument.
std::string hlsPlaybackTokenQuery(const std::string &params);
bool hlsPlaybackPathInScope(const std::string &path, const std::string &stream_path);
std::string rewriteHlsPlaybackPlaylist(const std::string &content, const std::string &playlist_path,
                                      const std::string &params, const std::string &stream_path = "");

} // namespace mediakit

#endif
