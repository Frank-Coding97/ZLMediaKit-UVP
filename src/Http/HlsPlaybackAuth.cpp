#include "HlsPlaybackAuth.h"
#include "Common/strCoding.h"
#include <stdexcept>
#include <vector>

namespace mediakit {
namespace {

using Query = std::vector<std::pair<std::string, std::string>>;

Query queryParts(const std::string &params) {
    Query parts;
    size_t offset = 0;
    while (offset < params.size()) {
        auto end = params.find('&', offset);
        auto part = params.substr(offset, end == std::string::npos ? end : end - offset);
        auto equal = part.find('=');
        parts.emplace_back(strCoding::UrlDecodeComponent(part.substr(0, equal)),
                           equal == std::string::npos ? "" : strCoding::UrlDecodeComponent(part.substr(equal + 1)));
        if (end == std::string::npos) {
            break;
        }
        offset = end + 1;
    }
    return parts;
}

std::string normalizedPath(const std::string &path) {
    std::vector<std::string> parts;
    size_t offset = 0;
    while (offset < path.size()) {
        auto end = path.find('/', offset);
        auto part = path.substr(offset, end == std::string::npos ? end : end - offset);
        if (part == "..") {
            if (parts.empty()) {
                return "";
            }
            parts.pop_back();
        } else if (!part.empty() && part != ".") {
            parts.emplace_back(std::move(part));
        }
        if (end == std::string::npos) {
            break;
        }
        offset = end + 1;
    }
    std::string result;
    for (auto &part : parts) {
        result += '/' + part;
    }
    return result;
}

std::string authorizeUri(const std::string &uri, const std::string &base, const std::string &scope,
                         const std::string &auth, const std::string &vhost) {
    auto fragment = uri.find('#');
    auto query = uri.find('?');
    auto path = uri.substr(0, std::min(query, fragment));
    // ZLM produces local relative URIs. Never export credentials to another authority or scheme.
    if (path.empty() || path.compare(0, 2, "//") == 0 || path.find(':') != std::string::npos) {
        return uri;
    }
    auto decoded = strCoding::UrlDecodeComponent(path);
    if (decoded.find('\\') != std::string::npos || decoded.find('\0') != std::string::npos) {
        return uri;
    }
    auto resolved = normalizedPath(decoded.front() == '/' ? decoded : base + decoded);
    if (resolved.compare(0, scope.size(), scope) != 0) {
        return uri;
    }
    std::string params;
    if (query < fragment) {
        for (auto &part : queryParts(uri.substr(query + 1, fragment == std::string::npos ? fragment : fragment - query - 1))) {
            if (part.first == "play_token" || (!vhost.empty() && part.first == "vhost")) {
                continue;
            }
            params += strCoding::UrlEncodeComponent(part.first) + '=' + strCoding::UrlEncodeComponent(part.second) + '&';
        }
    }
    params += auth;
    if (!vhost.empty()) {
        params += "&vhost=" + strCoding::UrlEncodeComponent(vhost);
    }
    return path + '?' + params + (fragment == std::string::npos ? "" : uri.substr(fragment));
}

} // namespace

std::string hlsPlaybackTokenQuery(const std::string &params) {
    std::string result;
    for (auto &part : queryParts(params)) {
        if (part.first != "play_token") {
            continue;
        }
        if (!result.empty() || part.second.empty()) {
            throw std::invalid_argument("ambiguous HLS playback token");
        }
        result = "play_token=" + strCoding::UrlEncodeComponent(part.second);
    }
    return result;
}

bool hlsPlaybackPathInScope(const std::string &path, const std::string &stream_path) {
    auto decoded = strCoding::UrlDecodeComponent(path);
    if (decoded.empty() || decoded.front() != '/' || decoded.find('\\') != std::string::npos
        || decoded.find('\0') != std::string::npos) {
        return false;
    }
    auto scope = normalizedPath(stream_path) + '/';
    return normalizedPath(decoded).compare(0, scope.size(), scope) == 0;
}

std::string rewriteHlsPlaybackPlaylist(const std::string &content, const std::string &playlist_path,
                                      const std::string &params, const std::string &stream_path) {
    auto auth = hlsPlaybackTokenQuery(params);
    if (auth.empty()) {
        return content;
    }
    auto base = playlist_path.substr(0, playlist_path.rfind('/') + 1);
    auto scope = normalizedPath(stream_path.empty() ? base : stream_path) + '/';
    std::string vhost;
    for (auto &part : queryParts(params)) {
        if (part.first == "vhost") {
            vhost = part.second;
        }
    }
    std::string result;
    size_t offset = 0;
    while (offset < content.size()) {
        auto end = content.find('\n', offset);
        auto line = content.substr(offset, end == std::string::npos ? end : end - offset);
        bool cr = !line.empty() && line.back() == '\r';
        if (cr) {
            line.pop_back();
        }
        if (!line.empty() && line.front() != '#') {
            line = authorizeUri(line, base, scope, auth, vhost);
        } else {
            size_t position = 0;
            while ((position = line.find("URI=\"", position)) != std::string::npos) {
                if (position == 0 || (line[position - 1] != ':' && line[position - 1] != ',')) {
                    position += 5;
                    continue;
                }
                auto start = position + 5;
                auto close = line.find('"', start);
                if (close == std::string::npos) {
                    break;
                }
                auto uri = authorizeUri(line.substr(start, close - start), base, scope, auth, vhost);
                line.replace(start, close - start, uri);
                position = start + uri.size() + 1;
            }
        }
        result += line;
        if (cr) {
            result += '\r';
        }
        if (end == std::string::npos) {
            break;
        }
        result += '\n';
        offset = end + 1;
    }
    return result;
}

} // namespace mediakit
