// On-disk contract for <state_path>/local_ic: see README.md in this directory.
#include "ic_server/kiki_ic_service.h"
#include "ic_server/achievement_json.h"
#include "ic/progress.hpp"
#include "ic/players.hpp"

extern "C" {
#include "host/host_fs.h"
#include "host/sha256.h"
#include "host/utf8_path.h"
}

#include <algorithm>
#include <chrono>
#include <cerrno>
#include <set>
#include <mutex>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

struct kiki_ic_profile_cache {
    // A device session spans games. Only the game assigns slots and ends
    // logins. These credentials qualify explicitly attributed reports only.
    struct Guest { kiki::ic::Profile profile; std::string owner, grant; bool offered = false; };
    std::mutex guestMutex, progressMutex;
    std::map<std::pair<std::string,std::string>,kiki::ic::progress::Snapshot> progress;
    std::map<std::string, Guest> guests;
    std::map<std::string, std::string> scans;
    std::pair<std::string,std::string> cachedAuth;
    std::map<std::string, std::pair<std::string, std::string>> logins;
    Guest guest(const std::string &uuid, const std::string &owner) {
        std::lock_guard<std::mutex> lock(guestMutex);
        auto it = guests.find(uuid);
        return it != guests.end() && it->second.owner == owner ? it->second : Guest{};
    }
    std::chrono::steady_clock::time_point last_refresh{};
    std::string last_body;
    std::function<bool()> refresh;
};

namespace {

constexpr const char *kDefaultMachineUuid = "00000000-0000-4000-8000-0000000000a1";
constexpr const char *kDefaultPlayerUuid = "00000000-0000-4000-8000-000000000001";
constexpr const char *kDefaultPlayerName = "Player 1";
constexpr const char *kDefaultPlayerColor = "2F80ED";
constexpr const char *kDefaultAccountHash = "offline-player-1";
constexpr const char *kDefaultHomeTeamUuid = "00000000-0000-4000-8000-0000000000b1";
constexpr const char *kDefaultHomeTeamName = "Kiki Home Team";
constexpr size_t kCurlScratchCapacity = 262144u;
constexpr size_t kPlayerDataJsonCapacity = 131072u;
constexpr size_t kPlayerPropertiesJsonCapacity = 16384u;
constexpr size_t kPlayerChecksumJsonCapacity = 256u;

struct Request {
    std::string method;
    std::string url;
    std::string body;
    std::string user_agent;
};

struct Response {
    int status = 200;
    std::string content_type = "application/json";
    std::string body = "{\"success\":true,\"code\":\"SUCCESS\"}";
};

struct PlayerState {
    std::string persistent_player_data = "{}";
    std::string properties = "{}";
    std::string achievements = "[]";
    std::string property_checksum = "\"offline-empty\"";
    std::string achievement_history_generation;
};

struct PlayerProfileSelection {
    std::string uuid, name, avatar, color, initials;
    bool shared = false;
};

struct PlayerSelectionError : std::runtime_error {
    PlayerSelectionError() : std::runtime_error("shared player selection unavailable") {}
};

struct DataStoreError : std::runtime_error {
    DataStoreError() : std::runtime_error("player data store unavailable") {}
};

struct DataStoreRequestError : std::runtime_error {
    DataStoreRequestError() : std::runtime_error("invalid player data store request") {}
};

struct Context {
    kiki_ic_profile_cache_t *profile_cache = nullptr;
    std::string local_ic_dir;
    std::string game_id;
    std::string game_version;
    std::string wire_title;
    std::string machine_configuration_code;
    std::string local_machine_configuration_number;
    std::string stern_model_code;
    std::string stern_game_number;
    std::map<std::string, std::string> local_config;
    bool force_cloud_offline = false;
    bool record_scores = false;
    bool local_players_only = false;
    kiki::ic::Profile paired = kiki::ic::linked();
    bool account(const std::string &uuid) const {
        if (uuid.empty()) return false;
        if (uuid == paired.uuid) return true;
        if (!profile_cache) return false;
        // Disconnecting the cabinet must not turn a signed-in profile into
        // a local one for the rest of the game.
        std::lock_guard<std::mutex> lock(profile_cache->guestMutex);
        return profile_cache->guests.count(uuid) || profile_cache->logins.count(uuid);
    }
    std::string login(const std::string &uuid) const {
        if (local_players_only || !profile_cache || !record_scores || !account(uuid) || !kiki::ic::online()) return {};
        std::lock_guard<std::mutex> lock(profile_cache->guestMutex);
        auto it = profile_cache->logins.find(uuid);
        return it != profile_cache->logins.end() && it->second.first == paired.uuid
            ? it->second.second : std::string{};
    }
    bool authenticated(const std::string &uuid) const { return !login(uuid).empty(); }
    std::string requested_player_uuid;
    mutable bool player_selection_loaded = false;
    mutable PlayerProfileSelection player_selection;
};

std::string trim(std::string value) {
    auto is_ws = [](unsigned char c) { return std::isspace(c) != 0; };
    while (!value.empty() && is_ws(static_cast<unsigned char>(value.front()))) value.erase(value.begin());
    while (!value.empty() && is_ws(static_cast<unsigned char>(value.back()))) value.pop_back();
    if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
        value = value.substr(1, value.size() - 2);
    return value;
}

std::string readFile(const std::string &path) {
    std::ifstream file(std::filesystem::u8path(path), std::ios::binary);
    if (!file) return {};
    std::ostringstream ss;
    ss << file.rdbuf();
    return ss.str();
}

bool mkdirP(const std::string &path) {
    if (path.empty()) return false;
    std::error_code error;
    const std::filesystem::path target = std::filesystem::u8path(path);
    if (std::filesystem::create_directories(target, error))
        return true;
    return !error && std::filesystem::is_directory(target);
}

std::string dirnameOf(const std::string &path) {
#ifdef _WIN32
    const size_t slash = path.find_last_of("/\\");
#else
    const size_t slash = path.find_last_of('/');
#endif
    if (slash == std::string::npos) return ".";
    if (slash == 0) return "/";
    return path.substr(0, slash);
}

bool writeFileAtomic(const std::string &path, const std::string &body) {
    if (!mkdirP(dirnameOf(path))) return false;
    const std::string tmp = path + ".tmp";
    // Never truncate retained staging evidence or follow a hard link to a save.
    FILE *file = kiki_path_fopen(tmp.c_str(), "wbx");
    if (!file) return false;
    const size_t written = std::fwrite(body.data(), 1u, body.size(), file);
    int failed =
        written != body.size() || kiki_host_fs_stream_sync(file) != 0;
    if (std::fclose(file) != 0) failed = 1;
#if defined(_WIN32)
    const std::filesystem::path source = std::filesystem::u8path(tmp);
    const std::filesystem::path destination = std::filesystem::u8path(path);
    if (!failed && !MoveFileExW(
            source.c_str(), destination.c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        failed = 1;
#else
    if (!failed && ::rename(tmp.c_str(), path.c_str()) != 0)
        failed = 1;
#endif
    if (failed) (void)kiki_path_remove_file(tmp.c_str());
    return !failed;
}

std::string pathJoin(const std::string &a, const std::string &b) {
    if (a.empty()) return b;
    if (a.back() == '/') return a + b;
    return a + "/" + b;
}

std::string valueOr(const std::map<std::string, std::string> &m,
                    const std::string &key,
                    const std::string &fallback = {}) {
    auto it = m.find(key);
    return it == m.end() || it->second.empty() ? fallback : it->second;
}

bool startsWith(const std::string &text, const std::string &prefix) {
    return text.rfind(prefix, 0) == 0;
}

// These exact origins are the only URL namespaces this in-process service
// answers. Prefix checks are deliberate: substring matching could mistake an
// allowed origin embedded in an unrelated URL path for a trusted request.
bool isSternCloudHost(const std::string &url) {
    return startsWith(url, "https://api.sternpinball.io/") ||
           startsWith(url, "https://sternapi.sternpinball.com/") ||
           startsWith(url, "https://sternapi.sternpinball.io/");
}

bool isLoopbackServiceHost(const std::string &url) {
    return startsWith(url, "http://127.0.0.1:8345/") ||
           startsWith(url, "http://localhost:8345/") ||
           startsWith(url, "http://[::1]:8345/");
}

bool isServedHost(const std::string &url) {
    return isSternCloudHost(url) || isLoopbackServiceHost(url);
}

std::string requestPath(const std::string &url) {
    const size_t scheme = url.find("://");
    if (scheme == std::string::npos) return {};
    const size_t pathStart = url.find('/', scheme + 3u);
    if (pathStart == std::string::npos) return "/";
    const size_t pathEnd = url.find_first_of("?#", pathStart);
    std::string path = url.substr(
        pathStart,
        pathEnd == std::string::npos ? std::string::npos : pathEnd - pathStart);
    while (path.size() > 1u && path.back() == '/') path.pop_back();
    return path;
}

std::string jsonEscape(const std::string &src) {
    std::string out;
    out.reserve(src.size() + 8);
    for (unsigned char c : src) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[7];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    return out;
}

std::string jsonQuote(const std::string &src) {
    return "\"" + jsonEscape(src) + "\"";
}

const char *skipWs(const char *p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

const char *skipJsonString(const char *p) {
    if (!p || *p != '"') return nullptr;
    p++;
    while (*p) {
        if (*p == '\\' && p[1]) {
            p += 2;
            continue;
        }
        if (*p == '"') return p + 1;
        p++;
    }
    return nullptr;
}

const char *skipBalanced(const char *p, char open, char close) {
    if (!p || *p != open) return nullptr;
    int depth = 0;
    while (*p) {
        if (*p == '"') {
            p = skipJsonString(p);
            if (!p) return nullptr;
            continue;
        }
        if (*p == open) depth++;
        if (*p == close) {
            depth--;
            p++;
            if (depth == 0) return p;
            continue;
        }
        p++;
    }
    return nullptr;
}

const char *skipScalar(const char *p) {
    while (*p && *p != ',' && *p != '}' && *p != ']') p++;
    return p;
}

const char *skipJsonValue(const char *p) {
    if (*p == '"') return skipJsonString(p);
    if (*p == '{') return skipBalanced(p, '{', '}');
    if (*p == '[') return skipBalanced(p, '[', ']');
    return skipScalar(p);
}

std::string rawJsonValue(const std::string &source, const std::string &key) {
    const std::string needle = "\"" + key + "\"";
    const size_t pos = source.find(needle);
    if (pos == std::string::npos) return {};
    const char *p = source.c_str() + pos + needle.size();
    p = skipWs(p);
    if (*p != ':') return {};
    p = skipWs(p + 1);
    const char *end = skipJsonValue(p);
    if (!end) return {};
    while (end > p && std::isspace(static_cast<unsigned char>(end[-1]))) end--;
    return std::string(p, static_cast<size_t>(end - p));
}

std::string jsonStringValue(const std::string &source, const std::string &key) {
    std::string raw = rawJsonValue(source, key);
    if (raw.size() < 2 || raw.front() != '"' || raw.back() != '"') return {};
    std::string out;
    for (size_t i = 1; i + 1 < raw.size(); i++) {
        if (raw[i] == '\\' && i + 2 < raw.size()) {
            i++;
            switch (raw[i]) {
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                default: out += raw[i]; break;
            }
        } else {
            out += raw[i];
        }
    }
    return out;
}

bool jsonObjectIsEmpty(std::string value) {
    value = trim(value);
    return value.empty() || value == "{}";
}

bool jsonArrayIsEmpty(std::string value) {
    value = trim(value);
    return value.empty() || value == "[]";
}

std::string firstArrayObject(const std::string &arrayJson) {
    const char *p = skipWs(arrayJson.c_str());
    if (*p != '[') return {};
    while (*p && *p != '{') p++;
    if (*p != '{') return {};
    const char *end = skipBalanced(p, '{', '}');
    return end ? std::string(p, static_cast<size_t>(end - p)) : std::string();
}

struct JsonObjectMember {
    std::string key;
    std::string text;
};

std::string decodeJsonKey(const char *begin, const char *end) {
    std::string key;
    if (!begin || !end || begin >= end || *begin != '"')
        return key;
    for (const char *cursor = begin + 1; cursor + 1 < end; cursor++) {
        if (*cursor == '\\' && cursor + 2 < end)
            cursor++;
        key.push_back(*cursor);
    }
    return key;
}

bool parseJsonObjectMembers(
    const std::string &json, std::vector<JsonObjectMember> &members) {
    members.clear();
    const std::string value = trim(json);
    const char *cursor = skipWs(value.c_str());
    if (*cursor != '{') return false;
    cursor++;
    for (;;) {
        cursor = skipWs(cursor);
        if (*cursor == '}')
            return skipWs(cursor + 1) == value.c_str() + value.size();
        if (*cursor != '"') return false;

        const char *memberStart = cursor;
        const char *keyEnd = skipJsonString(cursor);
        if (!keyEnd) return false;
        std::string key = decodeJsonKey(cursor, keyEnd);
        cursor = skipWs(keyEnd);
        if (*cursor != ':') return false;
        const char *valueStart = skipWs(cursor + 1);
        const char *valueEnd = skipJsonValue(valueStart);
        if (!valueEnd) return false;

        const char *memberEnd = valueEnd;
        while (memberEnd > memberStart &&
               std::isspace(static_cast<unsigned char>(memberEnd[-1])))
            memberEnd--;
        members.push_back({
            key,
            std::string(
                memberStart,
                static_cast<size_t>(memberEnd - memberStart)),
        });

        cursor = skipWs(valueEnd);
        if (*cursor == ',') {
            cursor++;
            continue;
        }
        if (*cursor == '}')
            return skipWs(cursor + 1) == value.c_str() + value.size();
        return false;
    }
}

bool mergeJsonObjects(
    const std::string &base, const std::string &update,
    size_t capacity, std::string &merged) {
    if (jsonObjectIsEmpty(update)) {
        merged = jsonObjectIsEmpty(base) ? "{}" : base;
        return merged.size() + 1u < capacity;
    }
    if (jsonObjectIsEmpty(base)) {
        merged = update;
        return merged.size() + 1u < capacity;
    }

    std::vector<JsonObjectMember> baseMembers;
    std::vector<JsonObjectMember> updateMembers;
    if (!parseJsonObjectMembers(base, baseMembers) ||
        !parseJsonObjectMembers(update, updateMembers))
        return false;

    merged = "{";
    bool first = true;
    for (const JsonObjectMember &member : baseMembers) {
        const bool replaced = std::any_of(
            updateMembers.begin(), updateMembers.end(),
            [&](const JsonObjectMember &candidate) {
                return candidate.key == member.key;
            });
        if (replaced) continue;
        if (!first) merged += ",";
        merged += member.text;
        first = false;
    }
    for (const JsonObjectMember &member : updateMembers) {
        if (!first) merged += ",";
        merged += member.text;
        first = false;
    }
    merged += "}";
    return merged.size() + 1u < capacity;
}

std::string jsonBodyAsValue(const std::string &body) {
    const std::string t = trim(body);
    if (t.empty()) return "\"\"";
    if ((t.front() == '{' && skipBalanced(t.c_str(), '{', '}') == t.c_str() + t.size()) ||
        (t.front() == '[' && skipBalanced(t.c_str(), '[', ']') == t.c_str() + t.size())) {
        return t;
    }
    return jsonQuote(body);
}

std::string queryValue(const std::string &url, const std::string &key) {
    const size_t q = url.find('?');
    if (q == std::string::npos) return {};
    size_t cursor = q + 1;
    while (cursor < url.size()) {
        const size_t amp = url.find('&', cursor);
        const size_t end = amp == std::string::npos ? url.size() : amp;
        const std::string item = url.substr(cursor, end - cursor);
        const size_t eq = item.find('=');
        if (eq != std::string::npos && item.substr(0, eq) == key)
            return item.substr(eq + 1);
        if (amp == std::string::npos) break;
        cursor = amp + 1;
    }
    return {};
}

bool uuidIsEmptyOrZero(const std::string &uuid) {
    if (uuid.empty()) return true;
    for (char c : uuid) {
        if (c != '0' && c != '-') return false;
    }
    return true;
}

bool uuidLooksCanonical(const std::string &uuid) {
    return uuid.size() == 36 && uuid[8] == '-' && uuid[13] == '-' &&
           uuid[18] == '-' && uuid[23] == '-';
}

std::string safeName(std::string value) {
    if (value.empty()) value = "offline-player";
    for (char &c : value) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (!(std::isalnum(uc) || c == '-' || c == '_')) c = '_';
    }
    return value;
}

std::string configValue(const Context &ctx, const std::string &key, const std::string &fallback) {
    return valueOr(ctx.local_config, key, fallback);
}

// The protocol uses three numeric RGB elements. The host stores six hex
// digits and uses the default player color when those digits are invalid.
std::string backgroundColorJson(const std::string &hex) {
    auto parse = [](const std::string &text, unsigned out[3]) {
        std::string digits = text;
        if (!digits.empty() && digits[0] == '#') digits.erase(0, 1);
        if (digits.size() != 6) return false;
        for (int i = 0; i < 3; ++i) {
            unsigned value = 0;
            for (int j = 0; j < 2; ++j) {
                const char c = digits[static_cast<size_t>(i * 2 + j)];
                unsigned nibble;
                if (c >= '0' && c <= '9') nibble = static_cast<unsigned>(c - '0');
                else if (c >= 'a' && c <= 'f') nibble = static_cast<unsigned>(c - 'a' + 10);
                else if (c >= 'A' && c <= 'F') nibble = static_cast<unsigned>(c - 'A' + 10);
                else return false;
                value = value * 16u + nibble;
            }
            out[i] = value;
        }
        return true;
    };
    unsigned rgb[3] = {0, 0, 0};
    if (!parse(hex, rgb)) parse(kDefaultPlayerColor, rgb);
    return "[" + std::to_string(rgb[0]) + "," + std::to_string(rgb[1]) + "," +
           std::to_string(rgb[2]) + "]";
}

// The avatar digest must match the exact bytes returned to the guest.
std::string sha256Hex(const std::string &data) {
    static const uint32_t k[64] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu,
        0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u, 0xd807aa98u, 0x12835b01u,
        0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u,
        0xc19bf174u, 0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
        0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau, 0x983e5152u,
        0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u,
        0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu,
        0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u,
        0xd6990624u, 0xf40e3585u, 0x106aa070u, 0x19a4c116u, 0x1e376c08u,
        0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu,
        0x682e6ff3u, 0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
        0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};
    uint32_t h[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                     0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    std::string message = data;
    const uint64_t bit_length = static_cast<uint64_t>(data.size()) * 8u;
    message.push_back(static_cast<char>(0x80));
    while (message.size() % 64u != 56u) message.push_back('\0');
    for (int shift = 56; shift >= 0; shift -= 8)
        message.push_back(static_cast<char>((bit_length >> shift) & 0xffu));
    auto rotr = [](uint32_t value, unsigned bits) {
        return (value >> bits) | (value << (32u - bits));
    };
    for (size_t offset = 0; offset < message.size(); offset += 64u) {
        uint32_t w[64];
        for (size_t i = 0; i < 16u; i++) {
            const unsigned char *p =
                reinterpret_cast<const unsigned char *>(message.data()) + offset + i * 4u;
            w[i] = (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
                   (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
        }
        for (size_t i = 16u; i < 64u; i++) {
            const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (size_t i = 0; i < 64u; i++) {
            const uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const uint32_t ch = (e & f) ^ (~e & g);
            const uint32_t t1 = hh + s1 + ch + k[i] + w[i];
            const uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const uint32_t t2 = s0 + maj;
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    static const char digits[] = "0123456789abcdef";
    std::string hex;
    for (uint32_t word : h)
        for (int shift = 28; shift >= 0; shift -= 4)
            hex.push_back(digits[(word >> shift) & 0xfu]);
    return hex;
}

// Insider avatars. The game delegates the URL from `player_auth` to conagent
// with CaPM FILE_TRANSFER_REQUEST; Kiki's in-process conagent fetches it
// through this same function-call exchange and stores it under
// /connectivity/cache. The offline gallery lives in
// <local_ic>/avatars/<Name>.png and is advertised only on the runtime-owned
// loopback origin.
constexpr const char *kAvatarUrlPrefix = "http://127.0.0.1:8345/stern-assets/avatars/";
constexpr const char *kAvatarUrlPath = "/stern-assets/avatars/";
constexpr const char *kDefaultAvatarName = "Axe";

struct AvatarInfo {
    std::string name;
    std::string url;
    std::string sha256;
};

std::string avatarsDir(const Context &ctx) {
    return pathJoin(ctx.local_ic_dir, "avatars");
}

bool avatarNameIsSafe(const std::string &name) {
    if (name.empty() || name.size() > 64u) return false;
    for (char c : name) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (!(std::isalnum(uc) || c == '-' || c == '_')) return false;
    }
    return true;
}

std::string avatarPath(const Context &ctx, const std::string &name) {
    return pathJoin(avatarsDir(ctx), name + ".png");
}

std::vector<std::string> availableAvatars(const Context &ctx) {
    std::vector<std::string> names;
    std::error_code error;
    const std::filesystem::path dir = std::filesystem::u8path(avatarsDir(ctx));
    if (!std::filesystem::is_directory(dir, error)) return names;
    for (const auto &entry : std::filesystem::directory_iterator(dir, error)) {
        if (error) break;
        const std::filesystem::path file = entry.path();
        if (file.extension().u8string() != ".png") continue;
        const std::string stem = file.stem().u8string();
        if (avatarNameIsSafe(stem) && entry.is_regular_file(error)) names.push_back(stem);
    }
    std::sort(names.begin(), names.end());
    return names;
}

// `player_profile.conf`: the host's complete persisted selection for the
// active player. The UUID and name keep a direct cabinet scan from falling
// back to "Player 1" after VPX restarts; avatar and color retain the login
// strip presentation. Older two-field files remain valid.
bool achievementObjects(const std::string &json, std::vector<std::string> &objects);

std::filesystem::path absolutePlayerPath(const std::filesystem::path &path) {
#ifdef _WIN32
    // Normalize relative references without losing the long-path prefix.
    if (kiki::ic::extendedDrivePath(path))
        return L"\\\\?\\" + std::filesystem::path(path.native().substr(4)).lexically_normal().native();
#endif
    return std::filesystem::absolute(path).lexically_normal();
}

// Gadget can supply a per-game pointer. Standalone hosts share a roster
// across games without needing to create or edit a game profile.
std::filesystem::path playerFile(const std::string &dir, bool &configured) {
    namespace fs = std::filesystem;
    configured = false;
    if (!dir.empty()) {
        const auto pointer = fs::u8path(dir) / "player_store.conf";
        if (fs::exists(pointer)) {
            configured = true;
            const auto target = trim(kiki::ic::read(absolutePlayerPath(pointer), 32768));
            if (target.empty() || target.find_first_of("\r\n") != std::string::npos ||
                target.find('\0') != std::string::npos) throw PlayerSelectionError();
            const auto file = fs::u8path(target);
            return absolutePlayerPath(kiki::ic::extendedDrivePath(file) ? file : pointer.parent_path() / file);
        }
    }
    const auto root = kiki::ic::directory();
    if (!root.is_absolute()) return {};
#if defined(_WIN32) && !defined(KIKI_IC_FIXTURE)
    return kiki::ic::windowsPlayerFile(root);
#else
    return root / "insider-connected-players.json";
#endif
}

PlayerProfileSelection readPlayerProfileSelection(const Context &ctx) {
    if (ctx.player_selection_loaded) return ctx.player_selection;
    PlayerProfileSelection selection;
    // An explicit paired scan can coexist with a configured local roster.
    if (!ctx.requested_player_uuid.empty()) {
        const auto linked = ctx.profile_cache && ctx.requested_player_uuid != ctx.paired.uuid
            ? ctx.profile_cache->guest(ctx.requested_player_uuid, ctx.paired.uuid).profile : ctx.paired;
        if (ctx.requested_player_uuid == linked.uuid) {
            selection.shared = true;
            selection.uuid = linked.uuid;
            selection.name = linked.name;
            selection.initials = linked.initials;
            if (linked.avatar.size() < 64) selection.avatar = "Kiki-" + linked.avatar;
            ctx.player_selection = selection;
            ctx.player_selection_loaded = true;
            return selection;
        }
    }
    bool configured = false;
    std::filesystem::path roster;
    try { roster = playerFile(ctx.local_ic_dir, configured); }
    catch (...) { throw PlayerSelectionError(); }
    std::error_code ec;
    const bool shared = configured || (!roster.empty() && std::filesystem::exists(roster, ec));
    if (ec) throw PlayerSelectionError();
    if (shared) {
        const auto document = kiki::ic::read(roster, 2 * 1024 * 1024);
        std::vector<std::string> players;
        if (!AchievementJsonSyntax(document).valid() || rawJsonValue(document, "schema") != "1" ||
            !achievementObjects(rawJsonValue(document, "players"), players)) throw PlayerSelectionError();
        const auto active = jsonStringValue(document, "active_player_id");
        std::set<std::string> ids, uuids;
        bool found = false;
        for (const auto &player : players) {
            const auto id = jsonStringValue(player, "id");
            const auto uuid = jsonStringValue(player, "user_uuid");
            if (id.empty() || !ids.insert(id).second) throw PlayerSelectionError();
            if (!uuid.empty() && !uuids.insert(uuid).second) throw PlayerSelectionError();
            const bool matches = !ctx.requested_player_uuid.empty()
                ? uuid == ctx.requested_player_uuid : id == active;
            if (!matches) continue;
            if (!uuidLooksCanonical(uuid) || uuidIsEmptyOrZero(uuid) ||
                uuid.find_first_not_of("0123456789abcdefABCDEF-") != std::string::npos)
                throw PlayerSelectionError();
            selection.uuid = uuid;
            selection.name = jsonStringValue(player, "display_name");
            if (selection.name.empty()) selection.name = jsonStringValue(player, "label");
            selection.avatar = jsonStringValue(player, "avatar");
            selection.color = jsonStringValue(player, "background_color_rgb");
            selection.initials = jsonStringValue(player, "initials");
            selection.shared = true;
            found = true;
        }
        if (!found) throw PlayerSelectionError();
        ctx.player_selection = selection;
        ctx.player_selection_loaded = true;
        return selection;
    }
    std::istringstream lines(readFile(pathJoin(ctx.local_ic_dir, "player_profile.conf")));
    std::string line;
    while (std::getline(lines, line)) {
        line = trim(line);
        if (startsWith(line, "player1_uuid=")) selection.uuid = trim(line.substr(13));
        else if (startsWith(line, "player1_name=")) selection.name = trim(line.substr(13));
        else if (startsWith(line, "player1_avatar=")) selection.avatar = trim(line.substr(15));
        else if (startsWith(line, "player1_color=")) selection.color = trim(line.substr(14));
    }
    ctx.player_selection = selection;
    ctx.player_selection_loaded = true;
    return selection;
}

// Missing or invalid avatar selection falls back to `Axe`, then to the first
// gallery file, then to no avatar.
std::string selectedAvatarName(const Context &ctx) {
    const std::string configured = readPlayerProfileSelection(ctx).avatar;
    const std::vector<std::string> names = availableAvatars(ctx);
    auto present = [&names](const std::string &name) {
        return std::find(names.begin(), names.end(), name) != names.end();
    };
    if (avatarNameIsSafe(configured) && present(configured)) return configured;
    if (present(kDefaultAvatarName)) return kDefaultAvatarName;
    return names.empty() ? std::string() : names.front();
}

AvatarInfo selectedAvatar(const Context &ctx) {
    AvatarInfo info;
    info.name = selectedAvatarName(ctx);
    if (info.name.empty()) return info;
    const std::string bytes = readFile(avatarPath(ctx, info.name));
    if (bytes.empty()) {
        info.name.clear();
        return info;
    }
    info.url = std::string(kAvatarUrlPrefix) + info.name + ".png";
    info.sha256 = sha256Hex(bytes);
    return info;
}

// Serves GET <loopback>/stern-assets/avatars/<Name>.png[?query]. The game
// strips the query and the extension when it names the cache file, so a
// pre-signed-looking query is accepted and ignored here.
Response serveAvatar(const Context &ctx, const std::string &url) {
    const Response notFound{404, "application/json",
                            "{\"success\":false,\"code\":\"NOT_FOUND\"}"};
    const size_t start = url.find(kAvatarUrlPath);
    if (start == std::string::npos) return notFound;
    std::string file = url.substr(start + std::strlen(kAvatarUrlPath));
    const size_t query = file.find('?');
    if (query != std::string::npos) file = file.substr(0, query);
    const std::string suffix = ".png";
    if (file.size() <= suffix.size() ||
        file.compare(file.size() - suffix.size(), suffix.size(), suffix) != 0)
        return notFound;
    const std::string name = file.substr(0, file.size() - suffix.size());
    if (!avatarNameIsSafe(name)) return notFound;
    const std::string bytes = readFile(avatarPath(ctx, name));
    if (bytes.empty()) return notFound;
    return {200, "image/png", bytes};
}

std::string offlinePlayerUuid(const Context &ctx) {
    const auto selection = readPlayerProfileSelection(ctx);
    if (selection.shared) return selection.uuid;
    const std::string configured = configValue(ctx, "player1_uuid", "");
    if (uuidLooksCanonical(configured)) return configured;
    const std::string persisted = readPlayerProfileSelection(ctx).uuid;
    return uuidLooksCanonical(persisted) ? persisted : kDefaultPlayerUuid;
}

std::string offlinePlayerName(const Context &ctx) {
    const auto selection = readPlayerProfileSelection(ctx);
    if (selection.shared) return selection.name.empty() ? kDefaultPlayerName : selection.name;
    const std::string configured = configValue(ctx, "player1_name", "");
    if (!configured.empty()) return configured;
    const std::string persisted = readPlayerProfileSelection(ctx).name;
    return persisted.empty() ? kDefaultPlayerName : persisted;
}

std::string effectivePlayerUuid(const Context &ctx, const std::string &requested) {
    if (uuidIsEmptyOrZero(requested))
        return offlinePlayerUuid(ctx);
    return requested;
}

std::string playerUuidFromJson(const std::string &json) {
    std::string profile = rawJsonValue(json, "profile");
    std::string uuid = jsonStringValue(profile, "user_uuid");
    if (!uuid.empty()) return uuid;

    std::string user = rawJsonValue(json, "user");
    profile = rawJsonValue(user, "profile");
    uuid = jsonStringValue(profile, "user_uuid");
    if (!uuid.empty()) return uuid;
    uuid = jsonStringValue(user, "user_uuid");
    if (!uuid.empty()) return uuid;
    return jsonStringValue(json, "user_uuid");
}

std::string offlineMachineUuid(const Context &ctx, const std::string &requested = {}) {
    const std::string configured = configValue(ctx, "machine_uuid", "");
    if (!uuidIsEmptyOrZero(configured)) return configured;
    if (!uuidIsEmptyOrZero(requested) && uuidLooksCanonical(requested)) return requested;
    return kDefaultMachineUuid;
}

std::string gameTitleCode(const Context &ctx) {
    if (!ctx.wire_title.empty()) return ctx.wire_title;
    if (!ctx.game_id.empty()) return ctx.game_id;
    return "UNKNOWN";
}

std::string topLevelValue(const std::vector<JsonObjectMember> &members,
                          const std::string &key) {
    for (const auto &member : members) {
        if (member.key != key) continue;
        const char *end = skipJsonString(member.text.c_str());
        return std::string(skipWs(skipWs(end) + 1));
    }
    return {};
}

bool achievementObjects(const std::string &json, std::vector<std::string> &objects) {
    const char *cursor = skipWs(json.c_str());
    if (*cursor++ != '[') return false;
    cursor = skipWs(cursor);
    if (*cursor == ']') return *skipWs(cursor + 1) == '\0';
    for (;;) {
        if (*cursor != '{') return false;
        const char *end = skipBalanced(cursor, '{', '}');
        if (!end) return false;
        objects.emplace_back(cursor, static_cast<size_t>(end - cursor));
        std::vector<JsonObjectMember> members;
        if (!parseJsonObjectMembers(objects.back(), members)) return false;
        cursor = skipWs(end);
        if (*cursor == ']') return *skipWs(cursor + 1) == '\0';
        if (*cursor++ != ',') return false;
        cursor = skipWs(cursor);
    }
}

bool libraryIdentifier(const std::string &value) {
    return !value.empty() && value.size() <= 128 && value != "." && value != ".." &&
        value.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-") == std::string::npos;
}

std::string achievementLibraryRoot(const Context &ctx) {
    const std::string configured = trim(readFile(pathJoin(ctx.local_ic_dir, "achievement_library.conf")));
    if (configured.empty()) return pathJoin(ctx.local_ic_dir, "achievement_library");
    return std::filesystem::u8path(configured).is_absolute() ? configured : pathJoin(ctx.local_ic_dir, configured);
}

// Reads through the host's confined filesystem API: JSON and image paths may
// not escape the selected library, including through links/reparse points.
// 0 = absent, 1 = read, -1 = unreadable/oversized. Never truncate a catalogue.
int readAchievementFile(const Context &ctx, const std::string &relative,
                        size_t limit, std::string &bytes) {
    kiki_host_fs_root_t root{};
    const std::string directory = achievementLibraryRoot(ctx);
    if (kiki_host_fs_root_init(&root, directory.c_str(), 0) != 0)
        return errno == ENOENT ? 0 : -1;
    FILE *file = kiki_host_fs_open(&root, relative.c_str(), 0, "rb");
    const int openError = errno;
    if (!file) { kiki_host_fs_root_destroy(&root); return openError == ENOENT ? 0 : -1; }
    kiki_host_fs_metadata_t metadata{};
    int result = -1;
    if (kiki_host_fs_stream_metadata(file, &metadata) == 0 && !metadata.is_directory && metadata.size <= limit) {
        bytes.resize(static_cast<size_t>(metadata.size));
        if (fread(bytes.data(), 1, bytes.size(), file) == bytes.size() && !ferror(file)) result = 1;
    }
    fclose(file);
    kiki_host_fs_root_destroy(&root);
    return result;
}

std::string libraryString(const std::vector<JsonObjectMember> &fields, const std::string &key) {
    const std::string raw = topLevelValue(fields, key);
    // Used only for IDs/filenames, whose schema permits unescaped ASCII.
    if (raw.size() < 2 || raw.front() != '"' || raw.back() != '"') return {};
    return raw.substr(1, raw.size() - 2);
}

bool libraryInteger(const std::string &raw, unsigned &number) {
    if (raw.empty() || raw.size() > 9 || raw.find_first_not_of("0123456789") != std::string::npos) return false;
    number = static_cast<unsigned>(std::strtoul(raw.c_str(), nullptr, 10));
    return true;
}

bool libraryPng(const std::string &name) {
    return libraryIdentifier(name) && name.size() > 4 && name.substr(name.size() - 4) == ".png";
}

bool isPng(const std::string &bytes) {
    return bytes.size() >= 8 && bytes.compare(0, 8, "\x89PNG\r\n\x1a\n", 8) == 0;
}

constexpr const char *kAchievementImagePath = "/stern-assets/achievements/";

std::string achievementGameFamily(std::string id) {
    for (const std::string suffix : {"_PRO", "_PRE", "_PREMIUM", "_LE"}) {
        if (id.size() > suffix.size() && id.compare(id.size() - suffix.size(), suffix.size(), suffix) == 0) {
            id.resize(id.size() - suffix.size());
            break;
        }
    }
    return id;
}

void achievementWarning(const Context &ctx, const std::string &key, const char *reason) {
    std::fprintf(stderr, "[ic_server] achievement game=%s key=%s: %s\n",
                 ctx.game_id.c_str(), key.c_str(), reason);
}

Response serveAchievementImage(const Context &ctx, const std::string &path) {
    const Response missing{404, "application/json", "{\"success\":false,\"code\":\"NOT_FOUND\"}"};
    if (ctx.local_players_only) return missing;
    const auto family = achievementGameFamily(ctx.game_id);
    if (!libraryIdentifier(family)) return missing;
    const std::string prefix = std::string(kAchievementImagePath) + family + "/";
    if (!startsWith(path, prefix)) return missing;
    const std::string filename = path.substr(prefix.size());
    if (!libraryPng(filename)) return missing;
    std::string bytes;
    if (readAchievementFile(ctx, family + "/images/" + filename,
                            2 * 1024 * 1024, bytes) != 1 || !isPng(bytes)) return missing;
    return {200, "image/png", bytes};
}

Response achievementDescriptors(const Context &ctx, bool includeImages = true) {
    const Response empty{200, "application/json", "{\"success\":true,\"achievement_descriptors\":[]}"};
    if (ctx.local_players_only) return empty;
    const auto invalid = [&](const std::string &reason) {
        achievementWarning(ctx, "catalogue", reason.c_str());
        return empty;
    };
    const auto family = achievementGameFamily(ctx.game_id);
    if (!libraryIdentifier(family)) return invalid("Invalid game family");
    const std::string directory = family + "/";
    std::string raw;
    const int loaded = readAchievementFile(ctx, directory + "achievements.json", 1024 * 1024, raw);
    if (!loaded) return invalid("No catalogue installed");
    if (loaded < 0 || kiki_utf8_validate_text(raw.c_str()) != 0 || !AchievementJsonSyntax(raw).valid())
        return invalid("Unreadable or malformed achievements.json");
    std::vector<JsonObjectMember> catalogue;
    if (!parseJsonObjectMembers(raw, catalogue) || topLevelValue(catalogue, "schema_version") != "1" ||
        libraryString(catalogue, "game_id") != family)
        return invalid("Library schema or game family does not match");
    std::vector<std::string> entries;
    if (!achievementObjects(topLevelValue(catalogue, "achievements"), entries) || entries.size() > 512)
        return invalid("Expected at most 512 achievement objects");
    std::set<std::string> keys, codes;
    std::map<std::string, std::string> imageChecksums;
    std::string response = "{\"success\":true,\"achievement_descriptors\":[";
    for (const auto &entry : entries) {
        std::string diagnosticKey = "entry";
        try {
            std::vector<JsonObjectMember> fields;
            if (!parseJsonObjectMembers(entry, fields)) throw std::runtime_error("Invalid achievement");
            std::string code = libraryString(fields, "code");
            if (topLevelValue(fields, "code").empty()) {
                const auto objective = libraryString(fields, "objective");
                // Preserve the original objective-derived experimental codes.
                code = objective.rfind("OB_", 0) == 0 && objective.size() > 3 ?
                    objective.substr(3) : libraryString(fields, "key");
            }
            // Keep the editable catalogue sparse; expand protocol defaults only in the response.
            const auto value = [&](const char *name) -> std::string {
                const auto supplied = topLevelValue(fields, name);
                if (!supplied.empty()) return supplied;
                const std::string field(name);
                if (field == "objective" || field == "property") return "\"\"";
                if (field == "progress_min") return "0";
                if (field == "progress_max") return "1";
                if (field == "difficulty") return "\"easy\"";
                if (field == "code") return jsonQuote(code);
                return supplied;
            };
            const std::string enabled = value("enabled");
            if (enabled == "false") { achievementWarning(ctx, diagnosticKey, "Definition disabled"); continue; }
            if (!enabled.empty() && enabled != "true") throw std::runtime_error("Enabled must be a boolean");
            const std::string key = libraryString(fields, "key");
            if (libraryIdentifier(key)) diagnosticKey = key;
            if (!libraryIdentifier(key) || !libraryIdentifier(code) || keys.count(key) || codes.count(code))
                throw std::runtime_error("Achievement keys and codes must be valid and unique");
            const std::string objective = libraryString(fields, "objective"), property = libraryString(fields, "property");
            if ((objective.empty() && property.empty()) || (!objective.empty() && !libraryIdentifier(objective)) ||
                (!property.empty() && !libraryIdentifier(property))) throw std::runtime_error("Invalid objective/property");
            for (const char *name : {"title", "description", "category", "objective", "property", "difficulty"}) {
                const std::string text = value(name);
                if (text.size() < 2 || text.front() != '"' || text.back() != '"' || text.size() > 4096)
                    throw std::runtime_error(std::string("Invalid text field: ") + name);
            }
            if (value("title") == "\"\"" || value("category") == "\"\"") throw std::runtime_error("Title/category cannot be empty");
            unsigned points, minimum, maximum;
            if (!libraryInteger(value("points"), points) || !libraryInteger(value("progress_min"), minimum) ||
                !libraryInteger(value("progress_max"), maximum) || maximum <= minimum)
                throw std::runtime_error("Invalid points or progress range");
            const std::string difficulty = topLevelValue(fields, "difficulty").empty() ?
                "easy" : libraryString(fields, "difficulty");
            if (difficulty != "easy" && difficulty != "medium" && difficulty != "hard") throw std::runtime_error("Invalid difficulty");
            std::string icon = "{\"name\":\"\",\"file_name\":\"\",\"icon_url\":\"\",\"file_checksum\":\"\"}";
            const std::string image = value("image");
            try {
            if (includeImages && image != "null") {
                std::vector<JsonObjectMember> imageFields;
                if (!parseJsonObjectMembers(image, imageFields)) throw std::runtime_error("Image must be null or an object");
                const std::string filename = libraryString(imageFields, "file");
                const std::string suppliedName = topLevelValue(imageFields, "name");
                const std::string name = suppliedName.empty() ? value("title") : suppliedName;
                if (!libraryPng(filename) || name.size() < 3 || name.front() != '"' || name.back() != '"')
                    throw std::runtime_error("Image requires a PNG filename and name");
                if (!imageChecksums.count(filename)) {
                    std::string bytes;
                    if (readAchievementFile(ctx, directory + "images/" + filename, 2 * 1024 * 1024, bytes) != 1 || !isPng(bytes))
                        throw std::runtime_error("Missing or invalid image: " + filename);
                    imageChecksums[filename] = sha256Hex(bytes);
                }
                icon = "{\"name\":" + name + ",\"file_name\":" + jsonQuote(filename) +
                    ",\"icon_url\":" + jsonQuote("http://127.0.0.1:8345" + std::string(kAchievementImagePath) + directory + filename) +
                    ",\"file_checksum\":" + jsonQuote(imageChecksums[filename]) + "}";
            }
            } catch (const std::exception &error) {
                achievementWarning(ctx, diagnosticKey, error.what());
            }
            const std::string descriptor = "{\"key\":" + value("key") + ",\"code\":" + value("code") +
                ",\"achievement_title\":" + value("title") + ",\"description\":" + value("description") +
                ",\"category\":" + value("category") + ",\"objective\":" + value("objective") +
                ",\"property\":" + value("property") + ",\"points\":" + value("points") +
                ",\"progress_min\":" + value("progress_min") + ",\"progress_max\":" + value("progress_max") +
                ",\"difficulty\":" + value("difficulty") + ",\"icon\":" + icon + "}";
            if (response.size() + descriptor.size() + 3 >= kCurlScratchCapacity)
                throw std::runtime_error("Descriptor response exceeds guest capacity; entry omitted");
            if (!keys.empty()) response += ",";
            response += descriptor;
            keys.insert(key); codes.insert(code);
        } catch (const std::exception &error) {
            achievementWarning(ctx, diagnosticKey, error.what());
        }
    }
    return {200, "application/json", response + "]}"};
}

std::set<std::string> recognizedAchievementKeys(const Context &ctx) {
    const auto response = achievementDescriptors(ctx, false);
    std::vector<std::string> entries;
    std::set<std::string> keys;
    if (achievementObjects(rawJsonValue(response.body, "achievement_descriptors"), entries))
        for (const auto &entry : entries) keys.insert(jsonStringValue(entry, "key"));
    return keys;
}

std::string recognizedAchievementUpdates(const Context &ctx, const std::string &raw) {
    if (ctx.local_players_only) return "[]";
    std::vector<std::string> entries;
    if (!AchievementJsonSyntax(raw).valid() || !achievementObjects(raw, entries)) {
        achievementWarning(ctx, "report", "Malformed achievement array ignored");
        return "[]";
    }
    if (entries.empty()) return "[]";
    const auto known = recognizedAchievementKeys(ctx);
    std::string result = "[";
    for (const auto &entry : entries) {
        const auto key = jsonStringValue(entry, "achievement_key");
        if (!libraryIdentifier(key) || rawJsonValue(entry, "achievement_key") != jsonQuote(key) || !known.count(key)) {
            achievementWarning(ctx, libraryIdentifier(key) ? key : "report", "Unknown or invalid achievement key ignored");
            continue;
        }
        bool valid = true;
        for (const char *flag : {"completed", "verified", "available"}) {
            const auto value = rawJsonValue(entry, flag);
            if (!value.empty() && value != "true" && value != "false") valid = false;
        }
        unsigned progress;
        const auto value = rawJsonValue(entry, "progress");
        if (!value.empty() && !libraryInteger(value, progress)) valid = false;
        if (!valid) { achievementWarning(ctx, key, "Malformed achievement fields ignored"); continue; }
        if (result.size() > 1) result += ",";
        result += entry;
    }
    return result + "]";
}

std::string modelCode(const Context &ctx) {
    if (!ctx.stern_model_code.empty()) return ctx.stern_model_code;
    if (!ctx.machine_configuration_code.empty()) return ctx.machine_configuration_code;
    return "UNKNOWN";
}

std::string gameNumber(const Context &ctx) {
    if (!ctx.stern_game_number.empty()) return ctx.stern_game_number;
    const std::string code = modelCode(ctx);
    if (code != "UNKNOWN") return "500-55" + code + "-01";
    return "UNKNOWN";
}

std::string gameModelNumberFromMachineConfig(const Context &ctx, const std::string &machineConfig) {
    std::vector<std::string> parts;
    std::stringstream ss(machineConfig);
    std::string part;
    while (std::getline(ss, part, '-')) parts.push_back(part);
    if (parts.size() >= 2 && !parts[1].empty()) return parts[1];
    return modelCode(ctx);
}

bool writeMachineRegistered(const Context &ctx, bool registered, const std::string &reason) {
    std::ostringstream out;
    out << "registered=" << (registered ? 1 : 0) << "\n";
    out << "reason=" << reason << "\n";
    out << "updated_unix=" << static_cast<long long>(std::time(nullptr)) << "\n";
    return writeFileAtomic(
        pathJoin(ctx.local_ic_dir, "machine_state.conf"), out.str());
}

bool machineRegistered(const Context &ctx) {
    /* Registration is pinned local-service policy, not a machine-profile
     * capability. Older builds and the game's removal action could persist a
     * false value. Treat it as stale, repair it best-effort, and keep the
     * current request registered even when the state directory is unwritable. */
    std::string state = readFile(pathJoin(ctx.local_ic_dir, "machine_state.conf"));
    std::stringstream ss(state);
    std::string line;
    while (std::getline(ss, line)) {
        line = trim(line);
        if (!startsWith(line, "registered=")) continue;
        std::string value = trim(line.substr(std::strlen("registered=")));
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        const bool registered =
            !(value == "0" || value == "false" || value == "no" || value == "off");
        if (!registered)
            (void)writeMachineRegistered(ctx, true, "self_heal_registered");
        return true;
    }
    return true;
}

// Authentication and configuration both carry a bare array of member UUIDs.
std::string homeTeamMembersJson(const Context &ctx) {
    if (!ctx.local_players_only && !ctx.paired.uuid.empty()) return "[" + jsonQuote(ctx.paired.uuid) + "]";
    std::string raw = trim(readFile(pathJoin(ctx.local_ic_dir, "home_team_members.json")));
    if (!raw.empty()) {
        if (raw.front() == '[') return raw;
        std::string members = rawJsonValue(raw, "user_uuids");
        if (!members.empty() && trim(members).front() == '[') return trim(members);
    }
    try { return "[" + jsonQuote(offlinePlayerUuid(ctx)) + "]"; }
    catch (const PlayerSelectionError &) { return "[]"; }
}

bool writeHomeTeamMembersJson(const Context &ctx, const std::string &membersJson) {
    return !membersJson.empty() && writeFileAtomic(
        pathJoin(ctx.local_ic_dir, "home_team_members.json"),
        membersJson + "\n");
}

std::string eventKindForPath(const std::string &path) {
    if (path == "/api/v1/game/change_home_team_group") return "change_home_team_group";
    if (path == "/api/v1/game/data_store") return "data_store";
    if (path == "/api/v1/game/high_score_events") return "high_score_events";
    if (path == "/api/v1/game/alert_events") return "alert_events";
    if (path == "/api/v1/game/payment_events") return "payment_events";
    if (path == "/api/v2/game/player_properties") return "player_properties";
    if (path == "/api/v2/game/game_machine_registration_removed")
        return "registration_removal_blocked";
    if (path == "/api/v2/game/machine_audits") return "machine_audits";
    if (path == "/api/v3/game/session_start") return "session_start";
    if (path == "/api/v3/game/session_end") return "session_end";
    if (path == "/api/v3/game/session_update") return "session_update";
    return {};
}

// Gadget reconstructs local scores from session_end. Keep the score payload
// while dropping achievement arrays, including those in nested player records.
std::string scoreOnlyEvent(const std::string &payload) {
    if (!AchievementJsonSyntax(payload).valid()) return "{}";
    std::string result;
    const char *start = payload.c_str();
    for (const char *p = start; *p;) {
        if (*p != '"') { ++p; continue; }
        const char *end = skipJsonString(p);
        const char *colon = skipWs(end);
        const std::string_view token(p, end - p);
        if (*colon != ':' || (token != "\"achievements\"" && token != "\"player_achievements\"")) {
            p = end;
            continue;
        }
        const char *value = skipWs(colon + 1);
        result.append(start, value);
        result += "[]";
        start = skipJsonValue(value);
        if (!start) return "{}";
        p = start;
    }
    return result + start;
}

void appendEvent(const Context &ctx, const std::string &kind,
                 const std::string &url, const std::string &payload) {
    if (kind.empty()) return;
    if (!ctx.record_scores && (kind == "session_start" || kind == "session_update" ||
        kind == "session_end" || kind == "high_score_events")) return;
    const std::string path = pathJoin(ctx.local_ic_dir, "events.jsonl");
    mkdirP(ctx.local_ic_dir);
    std::ofstream file(std::filesystem::u8path(path), std::ios::app);
    if (!file) return;

    std::time_t now = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &now);
#else
    gmtime_r(&now, &tm);
#endif
    char ts[64];
    std::snprintf(ts, sizeof(ts), "%04d-%02d-%02dT%02d:%02d:%02dZ",
                  tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                  tm.tm_hour, tm.tm_min, tm.tm_sec);
    file << "{\"time\":\"" << ts << "\","
         << "\"score_eligible\":" << (ctx.record_scores ? "true" : "false") << ","
         << "\"kind\":\"" << jsonEscape(kind) << "\","
         << "\"url\":\"" << jsonEscape(url) << "\","
         << "\"payload\":\"" << jsonEscape(payload) << "\"}\n";
}

// Server identities start in a separate namespace even if a legacy save
// happens to use the same UUID. Machine NVRAM remains owned by the game.
std::string playerRoot(const Context &ctx, const std::string &uuid) {
    return ctx.account(uuid)
        ? pathJoin(ctx.local_ic_dir, "paired") : ctx.local_ic_dir;
}

std::string playerDataPath(const Context &ctx, const std::string &playerUuid) {
    return pathJoin(pathJoin(playerRoot(ctx, playerUuid), "player_data"), safeName(playerUuid) + ".json");
}

// A host selects a shared root; neither a version nor a guest-provided path
// participates in the lifetime identity. Locking also coordinates with hosts
// importing older saves while another process is playing.
struct AchievementHistoryError : std::runtime_error {
    AchievementHistoryError() : std::runtime_error("achievement history unavailable") {}
};

struct HistoryLock {
    kiki_host_fs_root_t root{};
    kiki_host_fs_lock_t lock{};
    ~HistoryLock() {
        kiki_host_fs_unlock(&lock);
        kiki_host_fs_root_destroy(&root);
    }
};

std::string achievementArray(const std::vector<std::string> &items) {
    std::string result = "[";
    for (const auto &item : items) {
        if (result.size() > 1) result += ',';
        result += item;
    }
    return result + ']';
}

std::string historyAchievementKey(const std::string &entry) {
    const auto key = jsonStringValue(entry, "achievement_key");
    // Catalogue keys are ASCII identifiers. Reject alternate JSON spellings
    // rather than allowing the legacy string reader to alias escaped keys.
    if (!libraryIdentifier(key) || rawJsonValue(entry, "achievement_key") != jsonQuote(key))
        throw AchievementHistoryError();
    return key;
}

std::string historyGeneration(const std::string &document, const std::string &key) {
    // This is host metadata, not a similarly named game property or payload.
    std::vector<JsonObjectMember> members;
    if (!parseJsonObjectMembers(document, members)) return {};
    if (std::count_if(members.begin(), members.end(), [&](const JsonObjectMember &member) {
            return member.key == key;
        }) != 1) return {};
    return jsonStringValue("{\"value\":" + topLevelValue(members, key) + "}", "value");
}

void synchronizeAchievementHistory(const Context &ctx, const std::string &uuid,
                                   PlayerState &state, bool newCompletion) {
    if (ctx.local_players_only || ctx.account(uuid)) return;
    const auto conf = std::filesystem::u8path(pathJoin(ctx.local_ic_dir, "achievement_history.conf"));
    std::error_code ec;
    const bool configured = std::filesystem::exists(conf, ec);
    if (ec) throw AchievementHistoryError();
    if (!configured) return; // Backward-compatible, version-owned saves.
    const std::string setting = trim(readFile(conf.u8string()));
    if (setting.empty() || !libraryIdentifier(ctx.game_id) ||
        !uuidLooksCanonical(uuid) || uuidIsEmptyOrZero(uuid) ||
        uuid.find_first_not_of("0123456789abcdefABCDEF-") != std::string::npos)
        throw AchievementHistoryError();
    const auto historyRoot = std::filesystem::u8path(setting).is_absolute()
        ? setting : pathJoin(ctx.local_ic_dir, setting);
    const std::string family = achievementGameFamily(ctx.game_id);
    if (!libraryIdentifier(family)) throw AchievementHistoryError();
    const std::string directory = pathJoin(historyRoot, family);
    std::string owner = uuid;
    std::transform(owner.begin(), owner.end(), owner.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    HistoryLock guard;
    if (!mkdirP(directory) || kiki_host_fs_root_init(&guard.root, directory.c_str(), 0) != 0 ||
        kiki_host_fs_lock(&guard.root, (owner + ".lock").c_str(), &guard.lock) != 0)
        throw AchievementHistoryError();
    const auto path = pathJoin(directory, owner + ".json");
    const bool exists = std::filesystem::exists(std::filesystem::u8path(path), ec);
    if (ec) throw AchievementHistoryError();
    std::vector<std::string> earned, lore, current;
    std::string previous, generation;
    if (exists) {
        const auto size = std::filesystem::file_size(std::filesystem::u8path(path), ec);
        if (ec || size >= kCurlScratchCapacity) throw AchievementHistoryError();
        previous = readFile(path);
        if (!AchievementJsonSyntax(previous).valid() ||
            (rawJsonValue(previous, "schema") != "1" && rawJsonValue(previous, "schema") != "2") ||
            jsonStringValue(previous, "user_uuid") != owner ||
            jsonStringValue(previous, "game_id") != family ||
            !achievementObjects(rawJsonValue(previous, "achievements"), earned) ||
            !achievementObjects(rawJsonValue(previous, "lore"), lore))
            throw AchievementHistoryError();
        if (rawJsonValue(previous, "schema") == "2") {
            generation = historyGeneration(previous, "generation");
            if (generation.empty() || generation.size() > 128 || !libraryIdentifier(generation))
                throw AchievementHistoryError();
        }
    }
    // A host rollback creates a new history generation. Saves and auth caches
    // from another installation must not import pre-rollback awards into it.
    if (!generation.empty() && state.achievement_history_generation != generation)
        state.achievements = "[]";
    state.achievement_history_generation = generation;
    if (!AchievementJsonSyntax(state.achievements).valid() ||
        !achievementObjects(state.achievements, current)) throw AchievementHistoryError();
    std::set<std::string> keys, loreKeys;
    for (const auto &entry : earned) {
        const auto key = historyAchievementKey(entry);
        if (key.empty() || !keys.insert(key).second || rawJsonValue(entry, "completed") != "true")
            throw AchievementHistoryError();
    }
    for (const auto &entry : lore) {
        const auto key = historyAchievementKey(entry);
        if (!keys.count(key) || !loreKeys.insert(key).second) throw AchievementHistoryError();
    }
    if (loreKeys != keys) throw AchievementHistoryError();
    bool changed = false;
    for (const auto &entry : current) {
        if (rawJsonValue(entry, "completed") != "true") continue;
        const auto key = historyAchievementKey(entry);
        if (key.empty()) throw AchievementHistoryError();
        if (!keys.insert(key).second) continue;
        earned.push_back(entry);
        lore.push_back("{\"achievement_key\":" + jsonQuote(key) +
            ",\"first_game_id\":" + jsonQuote(ctx.game_id) +
            ",\"first_game_version\":" + jsonQuote(ctx.game_version) +
            ",\"first_earned_unix\":" + (newCompletion ? std::to_string(std::time(nullptr)) : "null") +
            ",\"source\":" + jsonQuote(newCompletion ? "game_report" : "imported_save") + "}");
        changed = true;
    }
    // The first complete wire record wins even when a later version retries
    // it, sends a lower counter, or omits it from a delta.
    for (const auto &entry : earned) {
        const auto key = historyAchievementKey(entry);
        current.erase(std::remove_if(current.begin(), current.end(), [&](const std::string &item) {
            return jsonStringValue(item, "achievement_key") == key;
        }), current.end());
        current.push_back(entry);
    }
    const auto merged = achievementArray(current);
    if (merged.size() >= kPlayerDataJsonCapacity ||
        merged.size() * 2 + 128 >= kCurlScratchCapacity)
        throw AchievementHistoryError();
    if (changed) {
        const auto document = std::string("{\"schema\":") + (generation.empty() ? "1" : "2") +
            (generation.empty() ? "" : ",\"generation\":" + jsonQuote(generation)) +
            ",\"user_uuid\":" + jsonQuote(owner) +
            ",\"game_id\":" + jsonQuote(family) + ",\"achievements\":" +
            achievementArray(earned) + ",\"lore\":" + achievementArray(lore) + "}\n";
        if (document.size() >= kCurlScratchCapacity || !writeFileAtomic(path, document))
            throw AchievementHistoryError();
    }
    state.achievements = merged;
}

bool scoreNumber(const std::string &raw, uint64_t &value) {
    std::string number = raw;
    if (number.size() >= 2 && number.front() == '"' && number.back() == '"')
        number = number.substr(1, number.size() - 2);
    if (number.empty() || number.find_first_not_of("0123456789") != std::string::npos)
        return false;
    errno = 0;
    char *end = nullptr;
    value = std::strtoull(number.c_str(), &end, 10);
    return errno != ERANGE && end && !*end;
}

// Reports are observations, not a state machine. Never guess the next
// slot from a scan, attach a score to the active editor player or upload
// a whole roster. A final UUID may first appear in the last message.
void observeGame(const Context &ctx, const std::string &body, bool ending) {
    if (!ctx.record_scores || !ctx.profile_cache || !libraryIdentifier(ctx.game_id)) return;
    std::vector<JsonObjectMember> payload;
    if (!parseJsonObjectMembers(body,payload)) return;
    auto session = libraryString(payload, "session_uuid");
    std::transform(session.begin(),session.end(),session.begin(),[](unsigned char c){return std::tolower(c);});
    if (!kiki::ic::identifier(session) || uuidIsEmptyOrZero(session)) return;
    std::vector<std::string> players;
    if (ending) {
        if (!achievementObjects(topLevelValue(payload, "final"), players)) return;
    } else players.push_back(body);
    for (const auto &player : players) {
        std::vector<JsonObjectMember> fields;
        if (!parseJsonObjectMembers(player, fields)) continue;
        std::string uuid = libraryString(fields,"user_uuid");
        std::transform(uuid.begin(),uuid.end(),uuid.begin(),[](unsigned char c){return std::tolower(c);});
        uint64_t slot=0, ball=0, score=0;
        if (uuidIsEmptyOrZero(uuid) || !kiki::ic::identifier(uuid) ||
            !scoreNumber(topLevelValue(fields, "player_number"),slot) || slot<1 || slot>4 ||
            !scoreNumber(topLevelValue(fields, "score"),score)) continue;
        const auto balls = topLevelValue(fields, ending ? "total_balls_played" : "ball_number");
        if (!balls.empty() && (!scoreNumber(balls,ball) || ball>999)) continue;
        const auto aborted=topLevelValue(fields,"abort");
        if (ending && aborted!="true" && aborted!="false") continue;
        const bool account = ctx.account(uuid);
        const auto login = ctx.login(uuid);
        if (account && login.empty()) continue;
        const char* state = !ending ? "reported" : aborted=="true" ? "aborted" : "final";
        kiki::ic::report(uuid,account ? ctx.paired.uuid : "",login,ctx.game_id,state,
            std::to_string(score),session,static_cast<unsigned>(slot),static_cast<unsigned>(ball));
    }
}

// Personal bests use the exact model, unlike achievements. PRE and PREMIUM
// are spellings of the same model. No software version is stored or keyed.
bool recordPersonalBests(const Context &ctx, const std::string &body) {
    if (!ctx.record_scores) return true;
    const auto conf = std::filesystem::u8path(pathJoin(ctx.local_ic_dir, "high_scores.conf"));
    std::error_code ec;
    const bool configured = std::filesystem::exists(conf, ec);
    if (ec) return false;
    const std::string setting = configured ? trim(readFile(conf.u8string())) : "";
    if ((configured && setting.empty()) || !libraryIdentifier(ctx.game_id) || !AchievementJsonSyntax(body).valid())
        return !configured;
    std::vector<JsonObjectMember> payload;
    if (!parseJsonObjectMembers(body,payload)) return false;
    const auto final = topLevelValue(payload, "final");
    if (final.empty()) return true;
    std::vector<std::string> results;
    if (!achievementObjects(final, results)) return false;
    std::map<std::string, uint64_t> candidates;
    for (const auto &result : results) {
        // Guest initials and machine leaderboard positions cannot identify a
        // player. Only completed standard-game results with an explicit UUID.
        std::vector<JsonObjectMember> fields;
        if (!parseJsonObjectMembers(result,fields)) return false;
        if (topLevelValue(fields, "abort") != "false" ||
            libraryString(fields, "leaderboard") != "sys_standard") continue;
        std::string uuid = libraryString(fields, "user_uuid");
        if (uuidIsEmptyOrZero(uuid)) continue;
        if (!uuidLooksCanonical(uuid) || uuid.find_first_not_of("0123456789abcdefABCDEF-") != std::string::npos)
            return false;
        std::transform(uuid.begin(), uuid.end(), uuid.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        uint64_t score = 0;
        if (!scoreNumber(topLevelValue(fields, "score"), score)) return false;
        candidates[uuid] = (std::max)(candidates[uuid], score);
    }
    std::string model = ctx.game_id;
    const std::string premium = "_PREMIUM";
    if (model.size() > premium.size() && model.compare(model.size() - premium.size(), premium.size(), premium) == 0)
        model = model.substr(0, model.size() - premium.size()) + "_PRE";
    for (const auto &candidate : candidates) {
        if (ctx.authenticated(candidate.first))
            kiki::ic::record(candidate.first, ctx.login(candidate.first), model, "score",
                             std::to_string(candidate.second), ctx.paired.uuid);
        else if (ctx.profile_cache && !ctx.account(candidate.first))
            kiki::ic::localStat(candidate.first, model, "score", std::to_string(candidate.second));
    }
    if (!configured) return true;
    const auto root = std::filesystem::u8path(setting).is_absolute()
        ? setting : pathJoin(ctx.local_ic_dir, setting);
    const auto directory = pathJoin(root, model);
    for (const auto &candidate : candidates) {
        if (ctx.account(candidate.first)) continue;
        HistoryLock guard;
        if (!mkdirP(directory) || kiki_host_fs_root_init(&guard.root, directory.c_str(), 0) != 0 ||
            kiki_host_fs_lock(&guard.root, (candidate.first + ".lock").c_str(), &guard.lock) != 0)
            return false;
        const auto path = pathJoin(directory, candidate.first + ".json");
        const bool exists = std::filesystem::exists(std::filesystem::u8path(path), ec);
        if (ec) return false;
        if (exists) {
            const auto size = std::filesystem::file_size(std::filesystem::u8path(path), ec);
            if (ec || size > 4096) return false;
            const auto previous = readFile(path);
            uint64_t best = 0;
            if (!AchievementJsonSyntax(previous).valid() || rawJsonValue(previous, "schema") != "1" ||
                jsonStringValue(previous, "game_id") != model ||
                jsonStringValue(previous, "user_uuid") != candidate.first ||
                !scoreNumber(rawJsonValue(previous, "score"), best)) return false;
            if (best >= candidate.second) continue; // Retried games and ties preserve the first record.
        }
        const auto document = "{\"schema\":1,\"game_id\":" + jsonQuote(model) +
            ",\"user_uuid\":" + jsonQuote(candidate.first) + ",\"score\":" + std::to_string(candidate.second) +
            ",\"achieved_unix\":" + std::to_string(std::time(nullptr)) + "}\n";
        if (!writeFileAtomic(path, document)) return false;
    }
    return true;
}

PlayerState extractPlayerState(const std::string &json) {
    PlayerState state;
    if (json.empty()) return state;

    std::string user = rawJsonValue(json, "user");
    const std::string &source = user.empty() ? json : user;

    std::string playerProperties = rawJsonValue(source, "player_properties");
    if (!playerProperties.empty() && trim(playerProperties).front() == '[')
        playerProperties = firstArrayObject(playerProperties);
    if (!playerProperties.empty() && trim(playerProperties).front() == '{') {
        state.persistent_player_data = playerProperties;
        std::string propertyList = rawJsonValue(playerProperties, "property_list");
        if (!propertyList.empty()) state.properties = propertyList;
    }

    std::string persistent = rawJsonValue(source, "persistent_player_data");
    if (!persistent.empty()) state.persistent_player_data = persistent;
    std::string achievements = rawJsonValue(source, "achievements");
    if (!achievements.empty()) state.achievements = achievements;
    std::string checksum = rawJsonValue(source, "property_checksum");
    if (!checksum.empty()) state.property_checksum = checksum;
    std::string properties = rawJsonValue(source, "properties");
    if (!properties.empty()) state.properties = properties;
    std::string propertyList = rawJsonValue(source, "property_list");
    if (!propertyList.empty()) {
        state.properties = propertyList;
        if (jsonObjectIsEmpty(state.persistent_player_data))
            state.persistent_player_data =
                "{\"property_list\":" + propertyList + ",\"property_list_verified\":{}}";
    }

    if (!jsonObjectIsEmpty(state.persistent_player_data)) {
        std::string nested = rawJsonValue(state.persistent_player_data, "property_list");
        if (!nested.empty()) state.properties = nested;
    }
    bool bounded = false;
    if (state.persistent_player_data.size() >= kPlayerDataJsonCapacity) {
        state.persistent_player_data = "{}";
        bounded = true;
    }
    if (state.properties.size() >= kPlayerPropertiesJsonCapacity) {
        state.properties = "{}";
        bounded = true;
    }
    if (state.achievements.size() >= kPlayerDataJsonCapacity) {
        state.achievements = "[]";
        bounded = true;
    }
    if (state.property_checksum.size() >= kPlayerChecksumJsonCapacity) {
        state.property_checksum = "\"offline-empty\"";
        bounded = true;
    }
    if (bounded && std::getenv("KIKI_LOG_NODEBUS")) {
        std::fprintf(
            stderr,
            "[nodebus] IC FALLBACK: "
            "oversize player-state field reset to reference default\n");
    }
    return state;
}

bool writePlayerState(const Context &ctx, const std::string &playerUuid, const PlayerState &input) {
    const std::string uuid = effectivePlayerUuid(ctx, playerUuid);
    PlayerState state = input;
    synchronizeAchievementHistory(ctx, uuid, state, true);
    std::ostringstream out;
    out << "{\n"
        << "  \"schema\": 1,\n"
        << "  \"updated_unix\": " << static_cast<long long>(std::time(nullptr)) << ",\n"
        << "  \"user_uuid\": " << jsonQuote(uuid) << ",\n"
        << (ctx.local_players_only || state.achievement_history_generation.empty() ? "" :
            "  \"achievement_history_generation\": " + jsonQuote(state.achievement_history_generation) + ",\n")
        << "  \"property_checksum\": " << (state.property_checksum.empty() ? "\"offline-empty\"" : state.property_checksum) << ",\n"
        << "  \"persistent_player_data\": " << (state.persistent_player_data.empty() ? "{}" : state.persistent_player_data) << ",\n"
        << "  \"properties\": " << (state.properties.empty() ? "{}" : state.properties);
    const auto path = playerDataPath(ctx, uuid);
    if (ctx.local_players_only) {
        // Only update gameplay fields. Preserve legacy awards and metadata
        // verbatim, even if they exceed the guest's response limits.
        std::error_code ec;
        const bool exists = std::filesystem::exists(std::filesystem::u8path(path), ec);
        if (ec) return false;
        const auto previous = exists ? readFile(path) : "{}";
        std::string merged;
        if (previous.empty() || previous.size() >= kCurlScratchCapacity ||
            !mergeJsonObjects(previous, out.str() + "}", kCurlScratchCapacity, merged))
            return false;
        return writeFileAtomic(path, merged + "\n");
    }
    out << ",\n  \"achievements\": " << (state.achievements.empty() ? "[]" : state.achievements) << "\n}\n";
    return writeFileAtomic(path, out.str());
}

std::string readPlayerAuthCache(const Context &ctx) {
    std::string raw =
        readFile(pathJoin(ctx.local_ic_dir, "player_auth_cache.json"));
    if (raw.empty() || raw.size() >= kCurlScratchCapacity)
        return {};
    while (!raw.empty() && (raw.back() == '\n' || raw.back() == '\r'))
        raw.pop_back();
    if (raw.empty() || raw.front() != '{')
        return {};
    return raw;
}

// Committed local progress wins; otherwise only the gameplay fields of a
// captured player_auth response (persistent_player_data, properties,
// achievements, property_checksum) seed the player. The profile fields
// (name, avatar, color) always come from the live identity, so a captured
// response never masks a later name, avatar, or color change. A cache that
// names a different player UUID is ignored.
PlayerState readVersionPlayerState(const Context &ctx, const std::string &playerUuid) {
    const std::string uuid = effectivePlayerUuid(ctx, playerUuid);
    std::string raw = readFile(playerDataPath(ctx, uuid));
    if (!raw.empty() && raw.size() < kCurlScratchCapacity &&
        raw.front() == '{') {
        auto state = extractPlayerState(raw);
        state.achievement_history_generation = historyGeneration(raw, "achievement_history_generation");
        return state;
    }

    if (ctx.account(uuid)) return {};
    raw = readPlayerAuthCache(ctx);
    if (!raw.empty()) {
        const std::string cachedUuid = playerUuidFromJson(raw);
        if (!cachedUuid.empty() && cachedUuid != uuid) return PlayerState{};
        PlayerState state = extractPlayerState(raw);
        if (ctx.local_players_only) state.achievements = "[]";
        synchronizeAchievementHistory(ctx, uuid, state, false);
        if (!jsonObjectIsEmpty(state.properties) || !jsonArrayIsEmpty(state.achievements))
            writePlayerState(ctx, uuid, state);
        return state;
    }
    return PlayerState{};
}

// A snapshot requires both a confirmed scan and the corresponding
// game authentication, in either order. Never infer an online player from
// the local profile editor, an anonymous report or another player's slot.
static bool portableTarget(const Context& ctx,const std::string& uuid,bool explicitPlayer) {
    if (!ctx.authenticated(uuid) || ctx.paired.uuid!=kiki::ic::linked().uuid) return false;
    if (explicitPlayer) return true;
    // Some campaign actions omit the UUID. Only the single, unambiguous
    // player attached by the running game can own such a request.
    if (configValue(ctx,"player1_uuid","")!=uuid) return false;
    std::lock_guard<std::mutex> lock(ctx.profile_cache->guestMutex);
    return ctx.profile_cache->logins.size()==1;
}

static std::string portableData(const Context& ctx,const std::string& uuid,const std::string& slot,
                                bool explicitPlayer=true) {
    if (!portableTarget(ctx,uuid,explicitPlayer)) return {};
    std::lock_guard<std::mutex> lock(ctx.profile_cache->progressMutex);
    auto& games=ctx.profile_cache->progress;
    auto player=games.find({uuid,ctx.game_id});
    if (player==games.end()) try {
        player=games.emplace(std::make_pair(uuid,ctx.game_id),
            kiki::ic::progress::begin(ctx.paired.uuid,uuid,ctx.game_id)).first;
    } catch (...) { return {}; }
    const auto it=player->second.find(slot);
    return it==player->second.end() ? std::string{} : it->second.data;
}

static void queueProgress(const Context& ctx,const std::string& uuid,const std::string& slot,
                          const std::string& data,bool explicitPlayer) noexcept {
    try {
        if (!portableTarget(ctx,uuid,explicitPlayer)) return;
        const auto login=ctx.login(uuid);
        std::lock_guard<std::mutex> lock(ctx.profile_cache->progressMutex);
        auto& games=ctx.profile_cache->progress;
        auto player=games.find({uuid,ctx.game_id});
        if (player==games.end())
            player=games.emplace(std::make_pair(uuid,ctx.game_id),
                kiki::ic::progress::begin(ctx.paired.uuid,uuid,ctx.game_id)).first;
        if (!kiki::ic::progress::enqueue(player->second,ctx.paired.uuid,uuid,login,ctx.game_id,slot,data)) {
            player->second.erase(slot); // Fall back to the committed local data.
            std::fprintf(stderr,"[ic_server] Player progress retained locally; queue unavailable\n");
        }
    } catch (...) {
        std::fprintf(stderr,"[ic_server] Player progress retained locally; queue unavailable\n");
    }
}

static void restoreProperties(const Context& ctx,const std::string& uuid,PlayerState& state) {
    const auto bytes=portableData(ctx,uuid,"properties");
    std::vector<JsonObjectMember> members;
    if (bytes.empty() || !AchievementJsonSyntax(bytes).valid() ||
        !parseJsonObjectMembers(bytes,members) || members.size()!=3) return;
    const auto persistent=topLevelValue(members,"persistent_player_data");
    const auto props=topLevelValue(members,"properties");
    const auto checksum=topLevelValue(members,"property_checksum");
    if (persistent.empty() || persistent.front()!='{' || persistent.size()>=kPlayerDataJsonCapacity ||
        props.empty() || props.front()!='{' || props.size()>=kPlayerPropertiesJsonCapacity ||
        checksum.empty() || checksum.size()>=kPlayerChecksumJsonCapacity) return;
    state.persistent_player_data=persistent;
    state.properties=props;
    state.property_checksum=checksum;
}

static void acceptPlayerLogin(const Context& ctx,const std::string& uuid) {
    if (ctx.local_players_only || !ctx.profile_cache || !ctx.record_scores || ctx.requested_player_uuid!=uuid ||
        !ctx.account(uuid) || !kiki::ic::online()) return;
    const auto id=uuid==ctx.paired.uuid ? kiki::ic::randomHex(16) :
        ctx.profile_cache->guest(uuid,ctx.paired.uuid).grant;
    if (!kiki::ic::token32(id)) return;
    {
        std::lock_guard<std::mutex> lock(ctx.profile_cache->guestMutex);
        auto& scans=ctx.profile_cache->scans;
        const auto request=scans.find(uuid);
        if (request==scans.end() || request->second!=ctx.paired.uuid) {
            // Some titles authenticate the paired profile while booting,
            // then reuse it after a scan. This alone does not qualify play.
            if (uuid==ctx.paired.uuid) ctx.profile_cache->cachedAuth={uuid,id};
            return;
        }
        if (uuid==ctx.paired.uuid) ctx.profile_cache->cachedAuth={};
        ctx.profile_cache->logins[uuid]={ctx.paired.uuid,id};
        scans.erase(request);
    }
}

PlayerState readPlayerState(const Context &ctx, const std::string &playerUuid) {
    PlayerState state = readVersionPlayerState(ctx, playerUuid);
    restoreProperties(ctx,effectivePlayerUuid(ctx,playerUuid),state);
    synchronizeAchievementHistory(ctx, effectivePlayerUuid(ctx, playerUuid), state, false);
    state.achievements = recognizedAchievementUpdates(ctx, state.achievements);
    return state;
}

PlayerState readStoredPlayerState(
    const Context &ctx, const std::string &playerUuid) {
    const std::string uuid = effectivePlayerUuid(ctx, playerUuid);
    std::string raw = readFile(playerDataPath(ctx, uuid));
    PlayerState state;
    if (!raw.empty() && raw.size() < kCurlScratchCapacity && raw.front() == '{') {
        state = extractPlayerState(raw);
        state.achievement_history_generation = historyGeneration(raw, "achievement_history_generation");
    }
    synchronizeAchievementHistory(ctx, uuid, state, false);
    return state;
}

bool hasStoredPlayerState(
    const Context &ctx, const std::string &playerUuid) {
    const std::string uuid = effectivePlayerUuid(ctx, playerUuid);
    const std::string raw = readFile(playerDataPath(ctx, uuid));
    return !raw.empty() && raw.size() < kCurlScratchCapacity &&
           raw.front() == '{';
}

// Session uploads contain only changed achievements. Empty arrays are heartbeats,
// not a request to clear the player's previously earned achievements.
bool mergeSessionAchievements(const Context &ctx, const std::string &body) {
    if (ctx.local_players_only) return true;
    std::vector<JsonObjectMember> members;
    if (!parseJsonObjectMembers(body, members)) return false;
    const std::string delta = topLevelValue(members, "achievements");
    if (delta.empty()) return true;
    if (delta.size() >= kPlayerDataJsonCapacity) return false;
    std::vector<std::string> updates;
    if (!achievementObjects(recognizedAchievementUpdates(ctx, delta), updates)) return false;
    if (updates.empty()) return true;

    // Never infer the owner from a roster entry or the currently selected player.
    auto uuid = libraryString(members,"user_uuid");
    std::transform(uuid.begin(),uuid.end(),uuid.begin(),[](unsigned char c){return std::tolower(c);});
    // A report can contain anonymous activity alongside identified finals.
    // Drop only the unowned awards so the other players' results still count.
    if (uuidIsEmptyOrZero(uuid)) return true;
    if (!uuidLooksCanonical(uuid) ||
        uuid.find_first_not_of("0123456789abcdefABCDEF-") != std::string::npos)
        return false;
    if (ctx.account(uuid) && !ctx.authenticated(uuid)) return true;
    PlayerState current = readStoredPlayerState(ctx, uuid);
    std::vector<std::string> achievements;
    if (!achievementObjects(current.achievements, achievements)) return false;
    for (const auto &update : updates) {
        std::vector<JsonObjectMember> fields;
        if (!parseJsonObjectMembers(update, fields)) return false;
        const std::string key = topLevelValue(fields, "achievement_key");
        if (key.size() < 3 || key.front() != '"' || key.back() != '"') return false;
        auto existing = std::find_if(achievements.begin(), achievements.end(),
            [&](const std::string &item) {
                std::vector<JsonObjectMember> oldFields;
                return parseJsonObjectMembers(item, oldFields) &&
                       topLevelValue(oldFields, "achievement_key") == key;
            });
        if (existing == achievements.end()) {
            achievements.push_back(update);
            continue;
        }
        if (*existing == update) continue;
        std::vector<JsonObjectMember> oldFields;
        if (!parseJsonObjectMembers(*existing, oldFields)) return false;
        std::string merged;
        if (!mergeJsonObjects(*existing, update, kPlayerDataJsonCapacity, merged))
            return false;
        // Retried or out-of-order partial updates must not revoke an earned award.
        for (const char *flag : {"completed", "verified"}) {
            if (topLevelValue(oldFields, flag) != "true" ||
                topLevelValue(fields, flag) == "true") continue;
            std::string preserved;
            if (!mergeJsonObjects(merged, "{\"" + std::string(flag) + "\":true}",
                                  kPlayerDataJsonCapacity, preserved)) return false;
            merged = preserved;
        }
        *existing = merged;
    }
    std::string merged = "[";
    for (const auto &item : achievements) {
        if (merged.size() > 1) merged += ",";
        merged += item;
        if (merged.size() + 2 >= kPlayerDataJsonCapacity) return false;
    }
    merged += "]";
    if (merged == current.achievements) return true;
    current.achievements = merged;
    if (!writePlayerState(ctx, uuid, current)) return false;
    if (ctx.record_scores) {
        for (const auto &update : updates) {
            std::vector<JsonObjectMember> fields;
            if (!parseJsonObjectMembers(update,fields) || topLevelValue(fields,"completed")!="true") continue;
            const auto key = libraryString(fields,"achievement_key");
            if (ctx.authenticated(uuid))
                kiki::ic::record(uuid, ctx.login(uuid), ctx.game_id, "award", key, ctx.paired.uuid);
            else if (ctx.profile_cache && !ctx.account(uuid))
                kiki::ic::localStat(uuid,ctx.game_id,"award",key);
        }
    }
    return true;
}

bool mergePlayerPropertiesStore(const Context &ctx, const std::string &uuid,
                                const std::string &postBody, bool named) {
    if (postBody.empty()) return false;
    PlayerState current = readStoredPlayerState(ctx, uuid);
    restoreProperties(ctx,uuid,current);
    PlayerState update = extractPlayerState(postBody);

    std::string mergedProperties;
    if (!mergeJsonObjects(
            current.properties, update.properties,
            kPlayerPropertiesJsonCapacity, mergedProperties)) {
        mergedProperties = !jsonObjectIsEmpty(update.properties)
            ? update.properties : current.properties;
    }

    std::string mergedPersistentBase;
    if (!mergeJsonObjects(
            current.persistent_player_data,
            update.persistent_player_data,
            kPlayerDataJsonCapacity,
            mergedPersistentBase)) {
        mergedPersistentBase =
            !jsonObjectIsEmpty(update.persistent_player_data)
                ? update.persistent_player_data
                : current.persistent_player_data;
    }

    const std::string propertyListUpdate =
        "{\"property_list\":" + mergedProperties + "}";
    std::string mergedPersistent;
    if (!mergeJsonObjects(
            mergedPersistentBase, propertyListUpdate,
            kPlayerDataJsonCapacity, mergedPersistent)) {
        mergedPersistent =
            "{\"property_list\":" + mergedProperties +
            ",\"property_list_verified\":{}}";
    }

    current.properties = mergedProperties;
    current.persistent_player_data = mergedPersistent;
    const auto accepted = recognizedAchievementUpdates(ctx, update.achievements);
    if (!jsonArrayIsEmpty(accepted)) {
        std::vector<std::string> existing, incoming;
        if (!achievementObjects(current.achievements, existing) || !achievementObjects(accepted, incoming)) return false;
        for (const auto &entry : incoming) {
            const auto key = jsonStringValue(entry, "achievement_key");
            auto previous = std::find_if(existing.begin(), existing.end(), [&](const std::string &item) {
                return jsonStringValue(item, "achievement_key") == key;
            });
            if (previous == existing.end()) existing.push_back(entry);
            else if (rawJsonValue(*previous, "completed") != "true") *previous = entry;
        }
        current.achievements = achievementArray(existing);
    }
    if (update.property_checksum != "\"offline-empty\"")
        current.property_checksum = update.property_checksum;
    if (!writePlayerState(ctx, uuid, current)) return false;
    if (!jsonObjectIsEmpty(update.properties) || !jsonObjectIsEmpty(update.persistent_player_data)) {
        const auto data="{\"persistent_player_data\":"+current.persistent_player_data+
            ",\"properties\":"+current.properties+",\"property_checksum\":"+current.property_checksum+"}";
        queueProgress(ctx,uuid,"properties",data,named);
    }
    return true;
}

using DataStoreFields = std::map<std::string, std::string>;

// Unlike the older raw-value lookup, identity must come from the outer
// object, never a similarly named field inside the game's opaque payload.
bool dataStoreFields(const std::string &json, DataStoreFields &fields) {
    std::vector<JsonObjectMember> members;
    fields.clear();
    if (json.size() >= kCurlScratchCapacity || *skipWs(json.c_str()) != '{' ||
        !AchievementJsonSyntax(json).valid() || !parseJsonObjectMembers(json, members))
        return false;
    for (const auto &member : members)
        fields.emplace(member.key, rawJsonValue(member.text, member.key));
    return true;
}

bool dataStoreRequestFields(const std::string &json, DataStoreFields &fields) {
    if (dataStoreFields(json, fields)) return true;
    // The older unkeyed endpoint also accepted JSON arrays and scalar values.
    // Keep them available as data without inventing a campaign identity.
    if (json.empty() || json.size() >= kCurlScratchCapacity ||
        !AchievementJsonSyntax(json).valid() || *skipWs(json.c_str()) == '{') return false;
    fields = {{"data", json}};
    return true;
}

bool dataStoreString(const std::string &raw, std::string &value) {
    value.clear();
    if (raw.size() < 2 || raw.front() != '"' || raw.back() != '"') return false;
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    auto codeUnit = [&](size_t &i, uint32_t &code) {
        if (i + 4 >= raw.size()) return false;
        code = 0;
        for (unsigned n = 0; n < 4; ++n) {
            int digit = hex(raw[++i]);
            if (digit < 0) return false;
            code = (code << 4) | static_cast<unsigned>(digit);
        }
        return true;
    };
    for (size_t i = 1; i + 1 < raw.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(raw[i]);
        if (c != '\\') { value += static_cast<char>(c); continue; }
        if (++i + 1 >= raw.size()) return false;
        switch (raw[i]) {
            case '"': case '\\': case '/': value += raw[i]; break;
            case 'b': value += '\b'; break;
            case 'f': value += '\f'; break;
            case 'n': value += '\n'; break;
            case 'r': value += '\r'; break;
            case 't': value += '\t'; break;
            case 'u': {
                uint32_t code;
                if (!codeUnit(i, code)) return false;
                if (code >= 0xd800 && code <= 0xdbff) {
                    if (i + 2 >= raw.size() || raw[++i] != '\\' || raw[++i] != 'u') return false;
                    uint32_t low;
                    if (!codeUnit(i, low) || low < 0xdc00 || low > 0xdfff) return false;
                    code = 0x10000 + ((code - 0xd800) << 10) + low - 0xdc00;
                } else if (code >= 0xdc00 && code <= 0xdfff) return false;
                if (code < 0x80) value += static_cast<char>(code);
                else {
                    if (code >= 0x10000) value += static_cast<char>(0xf0 | (code >> 18));
                    if (code >= 0x800) value += static_cast<char>(
                        (code >= 0x10000 ? 0x80 : 0xe0) | ((code >> 12) & 0x3f));
                    value += static_cast<char>((code >= 0x800 ? 0x80 : 0xc0) | ((code >> 6) & 0x3f));
                    value += static_cast<char>(0x80 | (code & 0x3f));
                }
                break;
            }
            default: return false;
        }
    }
    return true;
}

bool dataStoreKey(const DataStoreFields &fields, std::string &key) {
    key.clear();
    auto member = fields.find("key");
    if (member == fields.end()) return true; // The older, unkeyed contract.
    return dataStoreString(member->second, key) && !key.empty() && key.size() <= 1024 &&
        std::none_of(key.begin(), key.end(), [](unsigned char c) { return c < 32 || c == 127; });
}

std::string dataStoreUuid(std::string uuid) {
    if (!uuidLooksCanonical(uuid) || uuidIsEmptyOrZero(uuid) ||
        uuid.find_first_not_of("0123456789abcdefABCDEF-") != std::string::npos)
        throw DataStoreRequestError();
    std::transform(uuid.begin(), uuid.end(), uuid.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return uuid;
}

// A linked player needs no entry in the local roster. Once multiple
// accounts are playing, the most recent scan cannot identify a save.
// Reject that ambiguity before reading or replacing either player's data.
static std::string implicitProgressOwner(const Context &ctx) {
    const auto player=configValue(ctx,"player1_uuid","");
    if (!ctx.authenticated(player)) return {};
    if (!portableTarget(ctx,player,false)) throw DataStoreRequestError();
    return player;
}

static std::string propertiesOwner(const Context &ctx,const Request &input,bool &named) {
    if (ctx.local_players_only || !ctx.record_scores || ctx.paired.uuid.empty() || !kiki::ic::online()) {
        auto uuid=queryValue(input.url,"user_uuid");
        if (uuidIsEmptyOrZero(uuid) && !input.body.empty()) uuid=playerUuidFromJson(input.body);
        return effectivePlayerUuid(ctx,uuid);
    }
    // Only the request envelope can identify a player. Opaque game
    // properties may contain UUIDs, including those of other players.
    auto uuid=ctx.requested_player_uuid;
    const auto identify=[&](const std::vector<JsonObjectMember>& fields) {
        const auto raw=topLevelValue(fields,"user_uuid");
        if (raw.empty() || raw=="null") return;
        std::string id;
        if (!dataStoreString(raw,id)) throw DataStoreRequestError();
        if (uuidIsEmptyOrZero(id)) return;
        id=dataStoreUuid(id);
        if (!uuid.empty() && id!=uuid) throw DataStoreRequestError();
        uuid=id;
    };
    if (!input.body.empty()) {
        std::vector<JsonObjectMember> fields,user,profile;
        if (!parseJsonObjectMembers(input.body,fields)) throw DataStoreRequestError();
        identify(fields);
        if (parseJsonObjectMembers(topLevelValue(fields,"profile"),profile)) identify(profile);
        if (parseJsonObjectMembers(topLevelValue(fields,"user"),user)) {
            identify(user);
            if (parseJsonObjectMembers(topLevelValue(user,"profile"),profile)) identify(profile);
        }
    }
    named=!uuid.empty();
    if (!named) uuid=implicitProgressOwner(ctx);
    return effectivePlayerUuid(ctx,uuid);
}

std::string dataStoreOwner(const Context &ctx, const std::string &requested,
                           const DataStoreFields &fields) {
    std::string posted;
    auto member = fields.find("user_uuid");
    if (member != fields.end() && !dataStoreString(member->second, posted))
        throw DataStoreRequestError();
    if (!requested.empty()) (void)dataStoreUuid(requested);
    if (!posted.empty()) (void)dataStoreUuid(posted);
    if (!posted.empty() && !requested.empty() &&
        dataStoreUuid(posted) != dataStoreUuid(requested)) throw DataStoreRequestError();
    if (!requested.empty() || !posted.empty())
        return dataStoreUuid(requested.empty() ? posted : requested);
    // A campaign request may omit its owner. Use the runtime identity
    // captured for this request before consulting the cabinet default.
    // Selecting another player in the UI must not redirect a running save.
    const auto linked=implicitProgressOwner(ctx);
    if (!linked.empty()) return linked;
    const auto player = configValue(ctx, "player1_uuid", "");
    return dataStoreUuid(player.empty() ? offlinePlayerUuid(ctx) : player);
}

std::string progressSlot(const std::string &key) {
    if (key.empty()) return "default";
    char digest[KIKI_SHA256_HEX_CAPACITY];
    kiki_sha256_hex(key.data(),key.size(),digest);
    return digest;
}

std::string dataStoreRelative(const std::string &uuid, const std::string &key) {
    return "player_data/" + uuid + ".data_store.d/" + progressSlot(key) + ".json";
}

void openDataStore(const Context &ctx, const std::string &uuid, HistoryLock &guard) {
    if (kiki_host_fs_root_init(&guard.root, playerRoot(ctx, uuid).c_str(), 1) != 0)
        throw DataStoreError();
    if (kiki_host_fs_mkdir(&guard.root, "player_data", 0700) != 0 && errno != EEXIST)
        throw DataStoreError();
    if (kiki_host_fs_lock(&guard.root,
            ("player_data/" + uuid + ".data_store.lock").c_str(), &guard.lock) != 0)
        throw DataStoreError();
}

bool readDataStoreFile(const HistoryLock &guard, const std::string &relative, std::string &bytes) {
    kiki_host_fs_metadata_t metadata{};
    if (kiki_host_fs_metadata(&guard.root, relative.c_str(), 0, &metadata) != 0) {
        if (errno == ENOENT) return false;
        throw DataStoreError();
    }
    if (metadata.is_directory || metadata.size == 0 || metadata.size >= kCurlScratchCapacity)
        throw DataStoreError();
    FILE *stream = kiki_host_fs_open(&guard.root, relative.c_str(), 0, "rb");
    if (!stream) throw DataStoreError();
    bytes.resize(kCurlScratchCapacity);
    const size_t count = std::fread(bytes.data(), 1, bytes.size(), stream);
    const bool failed = std::ferror(stream) || count == bytes.size();
    std::fclose(stream);
    bytes.resize(count);
    if (failed || bytes.empty()) throw DataStoreError();
    return true;
}

DataStoreFields validateDataStoreRecord(const std::string &bytes, const std::string &uuid,
                                       bool legacy, std::string &key) {
    DataStoreFields record, request;
    std::string owner;
    if (!dataStoreFields(bytes, record) || valueOr(record, "schema") != (legacy ? "1" : "2") ||
        !dataStoreString(valueOr(record, "user_uuid"), owner)) throw DataStoreError();
    try { if (dataStoreUuid(owner) != uuid) throw DataStoreError(); }
    catch (const DataStoreRequestError &) { throw DataStoreError(); }
    if (!dataStoreRequestFields(valueOr(record, "request"), request) || !dataStoreKey(request, key))
        throw DataStoreError();
    if (!legacy) {
        std::string storedKey;
        const auto identity = valueOr(record, "key");
        if ((key.empty() && identity != "null") ||
            (!key.empty() && (!dataStoreString(identity, storedKey) || storedKey != key)))
            throw DataStoreError();
    }
    if (!key.empty()) {
        DataStoreFields payload;
        if (!dataStoreFields(valueOr(request, "payload"), payload)) throw DataStoreError();
    } else if (legacy) {
        // These fields are the old reader's authoritative wire values, even
        // when the original unkeyed request was an array or scalar.
        for (const char *name : {"data", "items", "persistent_player_data"}) {
            auto value = record.find(name);
            if (value == record.end()) throw DataStoreError();
            request[name] = value->second;
        }
    }
    return request;
}

std::string legacyDataStoreRelative(const HistoryLock &guard, const std::string &uuid) {
    struct Directory {
        kiki_host_fs_directory_t *value = nullptr;
        ~Directory() { if (value) kiki_host_fs_directory_close(value); }
    } directory;
    if (kiki_host_fs_directory_open(&guard.root, "player_data", 0, &directory.value) != 0)
        throw DataStoreError();
    // The old writer preserved UUID letter case in filenames. Enumerate rather
    // than lose those saves on case-sensitive hosts; never choose an ambiguous
    // pair of legacy records that differ only in casing.
    const auto expected = uuid + ".data_store.json";
    std::string match;
    for (unsigned i = 0; i < 4096; ++i) {
        char name[KIKI_HOST_FS_PATH_MAX];
        uint8_t type = 0;
        const int result = kiki_host_fs_directory_next(
            directory.value, name, sizeof(name), &type, nullptr);
        if (result < 0) throw DataStoreError();
        if (!result) return match;
        std::string normalized(name);
        std::transform(normalized.begin(), normalized.end(), normalized.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (normalized != expected) continue;
        if (!match.empty()) throw DataStoreError();
        match = "player_data/" + std::string(name);
    }
    throw DataStoreError();
}

bool readDataStore(const HistoryLock &guard, const std::string &uuid, const std::string &key,
                   DataStoreFields &request) {
    std::string bytes, storedKey;
    if (readDataStoreFile(guard, dataStoreRelative(uuid, key), bytes)) {
        request = validateDataStoreRecord(bytes, uuid, false, storedKey);
        if (storedKey != key) throw DataStoreError(); // Includes a digest/path identity collision.
        return true;
    }
    const auto legacy = legacyDataStoreRelative(guard, uuid);
    if (legacy.empty()) return false;
    if (!readDataStoreFile(guard, legacy, bytes)) throw DataStoreError();
    request = validateDataStoreRecord(bytes, uuid, true, storedKey);
    if (storedKey == key) return true;
    request.clear(); // Never return a different slot's legacy progress.
    return false;
}

bool writeDataStore(const Context &ctx, const std::string &playerUuid,
                    const std::string &postBody) {
    DataStoreFields fields;
    std::string key;
    if (postBody.size() >= kPlayerDataJsonCapacity || !dataStoreRequestFields(postBody, fields) ||
        !dataStoreKey(fields, key)) throw DataStoreRequestError();
    if (!key.empty()) {
        DataStoreFields payload;
        if (!dataStoreFields(valueOr(fields, "payload"), payload)) throw DataStoreRequestError();
    }
    const auto uuid = dataStoreOwner(ctx, playerUuid, fields);
    HistoryLock guard;
    openDataStore(ctx, uuid, guard);
    DataStoreFields previous;
    (void)readDataStore(guard, uuid, key, previous); // Corrupt progress is never silently replaced.
    const std::string relative = dataStoreRelative(uuid, key);
    const std::string directory = "player_data/" + uuid + ".data_store.d";
    if (kiki_host_fs_mkdir(&guard.root, directory.c_str(), 0700) != 0 && errno != EEXIST)
        throw DataStoreError();
    const std::string body = "{\"schema\":2,\"updated_unix\":" +
        std::to_string(static_cast<long long>(std::time(nullptr))) +
        ",\"user_uuid\":" + jsonQuote(uuid) + ",\"key\":" +
        (key.empty() ? "null" : jsonQuote(key)) + ",\"request\":" + postBody + "}\n";
    const std::string staged = relative + ".tmp";
    // A stale staging name may be a hard link to committed progress. Unlink
    // only that name, then create a fresh inode exclusively under the player
    // lock; never truncate an existing staging inode.
    if (kiki_host_fs_unlink(&guard.root, staged.c_str()) != 0 && errno != ENOENT)
        throw DataStoreError();
    FILE *stream = kiki_host_fs_open(&guard.root, staged.c_str(), 0, "wbx");
    if (!stream) throw DataStoreError();
    bool failed = std::fwrite(body.data(), 1, body.size(), stream) != body.size() ||
        kiki_host_fs_stream_sync(stream) != 0;
    if (std::fclose(stream) != 0) failed = true;
    if (!failed && kiki_host_fs_rename(&guard.root, staged.c_str(), relative.c_str(), 1) != 0)
        failed = true;
    if (failed) (void)kiki_host_fs_unlink(&guard.root, staged.c_str());
    else if (ctx.authenticated(uuid)) {
        const bool named=!playerUuid.empty() || (fields.count("user_uuid") && fields.at("user_uuid")!=R"("")");
        if (!key.empty()) {
            queueProgress(ctx,uuid,progressSlot(key),"{\"payload\":"+valueOr(fields,"payload")+"}",named);
        } else if (fields.count("data") || fields.count("items") || fields.count("persistent_player_data")) {
            queueProgress(ctx,uuid,"default","{\"data\":"+valueOr(fields,"data","{}")+
                ",\"items\":"+valueOr(fields,"items","[]")+",\"persistent_player_data\":"+
                valueOr(fields,"persistent_player_data","{}")+"}",named);
        }
    }
    return !failed;
}

Response retrieveDataStore(const Context &ctx, const Request &input) {
    DataStoreFields fields;
    std::string key;
    if (!dataStoreFields(input.body.empty() ? "{}" : input.body, fields) || !dataStoreKey(fields, key))
        throw DataStoreRequestError();
    const auto uuid = dataStoreOwner(ctx, queryValue(input.url, "user_uuid"), fields);
    HistoryLock guard;
    openDataStore(ctx, uuid, guard);
    DataStoreFields stored;
    bool found = readDataStore(guard, uuid, key, stored);
    const bool named=!ctx.requested_player_uuid.empty() || (fields.count("user_uuid") && fields.at("user_uuid")!=R"("")");
    const auto remote=portableData(ctx,uuid,progressSlot(key),named);
    DataStoreFields portable,payload;
    if (!remote.empty() && remote.size()<kPlayerDataJsonCapacity && dataStoreFields(remote,portable) &&
        (key.empty() ? (portable.size()==3 && portable.count("data") && portable.count("items") &&
                        portable.count("persistent_player_data")) :
                       (portable.size()==1 && dataStoreFields(valueOr(portable,"payload"),payload)))) {
        stored=std::move(portable);
        found=true;
    }
    if (!key.empty()) {
        // D&D LE 1.10.0's action 0x35 caches object-valued root members by
        // their key. It consumes the saved payload, not the store envelope.
        return {200, "application/json", found
            ? "{" + jsonQuote(key) + ":" + valueOr(stored, "payload") + "}" : "{}"};
    }
    std::string data = valueOr(stored, "data", "{}");
    if (found && !stored.count("data")) {
        data = "{";
        for (const auto &member : stored) {
            if (data.size() > 1) data += ',';
            data += jsonQuote(member.first) + ':' + member.second;
        }
        data += '}';
    }
    return {200, "application/json", "{\"success\":true,\"code\":\"SUCCESS\",\"user_uuid\":" +
        jsonQuote(uuid) + ",\"data\":" + data + ",\"items\":" + valueOr(stored, "items", "[]") +
        ",\"persistent_player_data\":" + valueOr(stored, "persistent_player_data", "{}") + "}"};
}

bool writeProfileSnapshotNow(const Context &ctx, const std::string &machineUuid,
                          const std::string &playerUuid) {
    const std::string uuid = effectivePlayerUuid(ctx, playerUuid);
    PlayerState state = readPlayerState(ctx, uuid);
    std::ostringstream out;
    out << "{\n"
        << "  \"schema\": 1,\n"
        << "  \"mode\": \"local-only\",\n"
        << "  \"machine_uuid\": " << jsonQuote(machineUuid) << ",\n"
        << "  \"machine_registered\": " << (machineRegistered(ctx) ? "true" : "false") << ",\n"
        << "  \"home_team\": {\"group_uuid\": " << jsonQuote(configValue(ctx, "home_team_uuid", kDefaultHomeTeamUuid))
        << ", \"name\": " << jsonQuote(configValue(ctx, "home_team_name", kDefaultHomeTeamName))
        << ", \"members\": " << homeTeamMembersJson(ctx) << "},\n"
        << "  \"players\": [{\"user_uuid\": " << jsonQuote(uuid)
        << ", \"display_name\": " << jsonQuote(offlinePlayerName(ctx))
        << ", \"account_hash\": " << jsonQuote(configValue(ctx, "player1_account_hash", kDefaultAccountHash))
        << ", \"property_checksum\": " << state.property_checksum
        << ", \"persistent_player_data\": " << state.persistent_player_data
        << ", \"properties\": " << state.properties
        << ", \"achievements\": " << state.achievements << "}]\n"
        << "}\n";
    const std::string body = out.str();
    if (ctx.profile_cache && ctx.profile_cache->last_body == body) return true;
    if (!writeFileAtomic(pathJoin(ctx.local_ic_dir, "profile.json"), body)) return false;
    if (ctx.profile_cache) ctx.profile_cache->last_body = body;
    return true;
}


bool writeProfileSnapshot(const Context &ctx, const std::string &machineUuid,
                          const std::string &playerUuid, bool immediate = true) {
    // A snapshot failure must never turn a successful authoritative save into
    // a failed request. Runtime calls run outside the guest execution lock.
    try {
        if (!ctx.profile_cache) return writeProfileSnapshotNow(ctx, machineUuid, playerUuid);
        auto &cache = *ctx.profile_cache;
        cache.refresh = [ctx, machineUuid, playerUuid]() {
            return writeProfileSnapshotNow(ctx, machineUuid, playerUuid);
        };
        const auto now = std::chrono::steady_clock::now();
        if (!immediate && now - cache.last_refresh < std::chrono::seconds(30)) return true;
        cache.last_refresh = now;
        if (cache.refresh()) return true;
        achievementWarning(ctx, "profile", "Derived profile snapshot could not be written");
    } catch (const std::exception &error) {
        achievementWarning(ctx, "profile", error.what());
    } catch (...) {
        achievementWarning(ctx, "profile", "Unexpected snapshot failure");
    }
    return false;
}

Response persistenceFailure() {
    return {
        500, "application/json",
        "{\"success\":false,\"code\":\"PERSISTENCE_FAILED\"}"};
}

std::string utcTimeJson() {
    std::time_t now = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &now);
#else
    gmtime_r(&now, &tm);
#endif
    char buf[128];
    std::snprintf(buf, sizeof(buf),
                  "{\"datetime\":\"%04d-%02d-%02dT%02d:%02d:%02d\","
                  "\"server_timezone\":\"UTC\"}",
                  tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                  tm.tm_hour, tm.tm_min, tm.tm_sec);
    return buf;
}

std::string manifestGameId(const std::string &url) {
    const size_t suffix = url.find("_manifest");
    if (suffix == std::string::npos) return {};
    size_t start = suffix;
    while (start > 0 && url[start - 1] != '/') start--;
    std::string id = url.substr(start, suffix - start);
    for (char &c : id) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (!std::isalnum(static_cast<unsigned char>(c))) return {};
    }
    return id;
}

uint32_t sessionIdFromText(const std::string &text) {
    uint32_t hash = 2166136261u;
    for (unsigned char c : text) {
        hash ^= c;
        hash *= 16777619u;
    }
    hash &= 0x7fffffffu;
    return hash == 0 ? 1 : hash;
}

// Gadget can install a player_store.conf reference before the first local
// player exists. Machine registration must also work on a fresh cabinet.
void machineSnapshot(Context ctx, const std::string &machineUuid, bool immediate = true) {
    if (!ctx.local_players_only) ctx.requested_player_uuid = ctx.paired.uuid;
    try { writeProfileSnapshot(ctx, machineUuid, offlinePlayerUuid(ctx), immediate); }
    catch (const PlayerSelectionError &) {} // A derived snapshot is optional.
}

std::string machineJson(const Context &ctx, const std::string &machineUuid,
                        const std::string &gameModelNumber,
                        bool registered, bool includeMediaEndpoints) {
    const std::string game_number = gameNumber(ctx);
    const std::string model_code = modelCode(ctx);
    if (!registered) {
        return "\"machine\":{\"game_number\":\"" + jsonEscape(game_number) +
               "\",\"machine_uuid\":\"" + jsonEscape(machineUuid) +
               "\",\"registered\":false,\"authorized\":false,"
               "\"game_numbers\":[\"" + jsonEscape(game_number) + "\"],"
               "\"game_model\":{\"number\":\"" + jsonEscape(gameModelNumber) +
               "\",\"model_code\":\"" + jsonEscape(model_code) +
               "\",\"game_numbers\":[\"" + jsonEscape(game_number) + "\"]}}";
    }
    return "\"machine\":{\"uid\":\"" + jsonEscape(machineUuid) +
           "\",\"game_number\":\"" + jsonEscape(game_number) +
           "\",\"machine_uuid\":\"" + jsonEscape(machineUuid) +
           "\",\"registered\":true,\"authorized\":true,"
           "\"game_numbers\":[\"" + jsonEscape(game_number) + "\"],"
           "\"game_model\":{\"number\":\"" + jsonEscape(gameModelNumber) +
           "\",\"model_code\":\"" + jsonEscape(model_code) +
           "\",\"game_numbers\":[\"" + jsonEscape(game_number) +
           "\"],\"title\":{\"descriptor_version\":\"1\","
           "\"expected_minimum_software_version_change_message\":\"\"}},"
           "\"location\":{\"uid\":\"00000000-0000-4000-8000-0000000000c1\","
           "\"group\":\"home\",\"name\":\"Kiki Local Home\","
           "\"tz_raw_offset\":-18000,\"tz_offset\":-14400,"
           "\"next_dst_change\":0,\"time_zone\":\"America/New_York\","
           "\"time_zone_abbr\":\"EDT\"},"
           "\"registered_to\":\"Kiki Local Home\",\"claimed\":true,"
           "\"enabled\":true,\"online\":true,\"archived\":false,"
           "\"is_at_verified_location\":false,\"pro_location\":false,"
           "\"location_type\":\"home\",\"home_team_enabled\":true,"
           "\"feature_settings\":{\"display_all_access\":true,"
           "\"display_message_of_the_day\":true,\"report_player_stats\":true}"
           + (includeMediaEndpoints
                  ? ",\"stern_media_url\":\"http://127.0.0.1:8345/media/\","
                    "\"stern_media_auth_key\":\"offline-emulation\"}"
                  : "}");
}

Response handleRequest(const Context &ctx, const Request &req) {
    Response r;
    const std::string &url = req.url;
    if (!isServedHost(url)) {
        // Status 0 is the internal "not served" sentinel.
        // runtime_ic_http_exchange treats it as a terminal failure; no
        // network fallback exists in this source tree.
        return {0, "", ""};
    }
    if (ctx.force_cloud_offline && isSternCloudHost(url)) {
        return {
            503, "application/json",
            "{\"success\":false,\"code\":\"SERVICE_UNAVAILABLE\","
            "\"message\":\"Insider Connected cloud is offline\"}"};
    }
    if (ctx.local_players_only && ctx.account(ctx.requested_player_uuid))
        return {403, "application/json", "{\"success\":false,\"code\":\"LOCAL_PLAYERS_ONLY\"}"};
    const std::string path = requestPath(url);
    const std::string eventKind = eventKindForPath(path);
    if (!eventKind.empty()) {
        if (ctx.local_players_only && (startsWith(eventKind, "session_") ||
            eventKind == "high_score_events" || eventKind == "player_properties"))
            appendEvent(ctx, eventKind, url, scoreOnlyEvent(req.body));
        else
            appendEvent(ctx, eventKind, url, req.body);
    }

    if (path == "/api-token-auth")
        return {200, "application/json", "{\"token\":\"offline-emulation-api-token\"}"};

    if (path == "/b8Ag3XU6TH/wibbly_wobbly_timey_wimey")
        return {200, "application/json", utcTimeJson()};

    if (isLoopbackServiceHost(url)) {
        if (startsWith(path, kAchievementImagePath))
            return serveAchievementImage(ctx, path);
        if (startsWith(path, kAvatarUrlPath))
            return serveAvatar(ctx, url);
        if (startsWith(path, "/speedtest") || startsWith(path, "/speed_test"))
            return {200, "application/octet-stream", std::string(1024, 'K')};
        const std::string manifest = manifestGameId(path);
        if (!manifest.empty())
            return {200, "application/json",
                    "{\"gameId\":\"" + jsonEscape(manifest) + "\",\"updateFiles\":[]}"};
        return r;
    }

    if (path == "/api/v3/game/game_auth") {
        std::string requestedMachine = queryValue(url, "machine_uuid");
        std::string machineUuid = offlineMachineUuid(ctx, requestedMachine);
        std::string machineConfig = queryValue(url, "machine_configuration_number");
        if (machineConfig.empty()) machineConfig = ctx.local_machine_configuration_number;
        std::string gameModelNumber = gameModelNumberFromMachineConfig(ctx, machineConfig);
        const bool registered = machineRegistered(ctx);
        machineSnapshot(ctx, machineUuid);
        if (!registered) {
            r.status = 404;
            r.body = std::string("{\"success\":true,\"code\":\"MACHINE_NOT_REGISTERED\",")
                     + "\"machine_uuid\":\"" + jsonEscape(machineUuid) + "\","
                     "\"authorized\":false,\"registered\":false,"
                     "\"game_number\":\"" + jsonEscape(gameNumber(ctx)) + "\","
                     "\"game_numbers\":[\"" + jsonEscape(gameNumber(ctx)) + "\"],"
                     + machineJson(ctx, machineUuid, gameModelNumber, false, false) + "}";
            return r;
        }
        r.body = std::string("{\"success\":true,\"code\":\"SUCCESS\",\"message\":\"ok\",")
                 + "\"machine_uuid\":\"" + jsonEscape(machineUuid) + "\","
                 "\"authorized\":true,\"registered\":true,"
                 "\"minimum_software_version_matches\":true,"
                 "\"next_software_version_matches\":true,"
                 "\"game_number\":\"" + jsonEscape(gameNumber(ctx)) + "\","
                 "\"game_numbers\":[\"" + jsonEscape(gameNumber(ctx)) + "\"],"
                 "\"feature_settings\":{\"display_all_access\":true,"
                 "\"display_message_of_the_day\":true,\"report_player_stats\":true},"
                 "\"home_team_enabled\":true,"
                 "\"stern_cdn_url\":\"http://127.0.0.1:8345/\","
                 "\"stern_cdn_auth_key\":\"offline-emulation\","
                 "\"stern_speed_test_url\":\"http://127.0.0.1:8345/speed_test_file2\","
                 "\"stern_media_url\":\"http://127.0.0.1:8345/media/\","
                 "\"stern_media_auth_key\":\"offline-emulation\","
                 + machineJson(ctx, machineUuid, gameModelNumber, true, true) + ","
                 "\"team\":" + homeTeamMembersJson(ctx) + "}";
        return r;
    }

    if (path == "/api/v3/game/player_auth") {
        std::string playerUuid = effectivePlayerUuid(ctx, ctx.requested_player_uuid);
        std::string machineUuid = offlineMachineUuid(ctx, queryValue(url, "machine_uuid"));
        writeProfileSnapshot(ctx, machineUuid, playerUuid);
        if (!machineRegistered(ctx)) {
            r.body = "{\"success\":true,\"authorized\":false,\"registered\":false,"
                     "\"code\":\"MACHINE_NOT_REGISTERED\",\"machine_uuid\":\"" +
                     jsonEscape(machineUuid) + "\",\"user_uuid\":\"" + jsonEscape(playerUuid) + "\"}";
            return r;
        }
        PlayerState state = readPlayerState(ctx, playerUuid);
        const std::string playerName = offlinePlayerName(ctx);
        std::string initials = readPlayerProfileSelection(ctx).initials;
        for (char &c : initials) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        if (initials.empty() || initials.size() > 3 ||
            initials.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") != std::string::npos)
            initials = "P1";
        const std::string accountHash = configValue(ctx, "player1_account_hash", kDefaultAccountHash);
        std::string configuredColor = readPlayerProfileSelection(ctx).color;
        if (configuredColor.empty())
            configuredColor = configValue(ctx, "player1_color", kDefaultPlayerColor);
        const std::string color = backgroundColorJson(configuredColor);
        const AvatarInfo avatar = selectedAvatar(ctx);
        acceptPlayerLogin(ctx,playerUuid);
        restoreProperties(ctx,playerUuid,state);
        r.body = "{\"success\":true,\"authorized\":true,\"code\":\"SUCCESS\","
                 "\"descriptor_version\":1,\"machine_uuid\":\"" + jsonEscape(machineUuid) +
                 "\",\"user_uuid\":\"" + jsonEscape(playerUuid) + "\",\"user\":{"
                 "\"profile\":{\"user_uuid\":\"" + jsonEscape(playerUuid) +
                 "\",\"first_name\":\"" + jsonEscape(playerName) +
                 "\",\"display_name\":\"" + jsonEscape(playerName) +
                 "\",\"username\":\"" + jsonEscape(playerName) +
                 "\",\"initials\":\"" + jsonEscape(initials) + "\",\"account_hash\":\"" + jsonEscape(accountHash) +
                 "\",\"account_number_64\":1,\"background_color_rgb\":" + color +
                 ",\"avatar_url\":\"" + jsonEscape(avatar.url) +
                 "\",\"avatar_sha256\":\"" + jsonEscape(avatar.sha256) + "\"},"
                 "\"user_uuid\":\"" + jsonEscape(playerUuid) +
                 "\",\"first_name\":\"" + jsonEscape(playerName) +
                 "\",\"display_name\":\"" + jsonEscape(playerName) +
                 "\",\"username\":\"" + jsonEscape(playerName) +
                 "\",\"account_hash\":\"" + jsonEscape(accountHash) +
                 "\",\"account_number_64\":1,\"background_color_rgb\":" + color +
                 ",\"avatar_url\":\"" + jsonEscape(avatar.url) +
                 "\",\"avatar_sha256\":\"" + jsonEscape(avatar.sha256) + "\","
                 "\"persistent_player_data\":" + state.persistent_player_data + ","
                 "\"properties\":" + state.properties + ","
                 "\"achievements\":" + state.achievements + ","
                 "\"property_checksum\":" + state.property_checksum + ","
                 "\"groups\":{\"insider\":true,\"all_access\":false,"
                 "\"pro_account\":false,\"team_stern\":false}}}";
        return r;
    }

    if (path == "/api/v3/game/game_achievement_descriptors")
        return achievementDescriptors(ctx);
    if (path == "/api/v2/game/game_property_descriptors")
        return {200, "application/json", "{\"success\":true,\"property_descriptors\":[],\"objective_descriptors\":[],\"adjustment_descriptors\":[],\"adjustment_type_descriptors\":[]}"};
    if (path == "/api/v3/game/game_audit_descriptors")
        return {200, "application/json", "{\"success\":true,\"audit_descriptors\":[]}"};

    if (path == "/api/v2/game/player_properties") {
        // Radium matches property replies against its wire title (e.g. DND),
        // not the runtime profile ID (e.g. DUNGEONS_AND_DRAGONS_LE). A mismatch
        // leaves the guest's pending save unacknowledged and ignores loads.
        std::string gameTitle = queryValue(url, "game_title");
        if (gameTitle.empty()) gameTitle = jsonStringValue(req.body, "game_title");
        if (gameTitle.empty()) gameTitle = gameTitleCode(ctx);
        bool named=false;
        const std::string playerUuid=propertiesOwner(ctx,req,named);
        if (!req.body.empty() &&
            !mergePlayerPropertiesStore(ctx, playerUuid, req.body, named))
            return persistenceFailure();
        std::string machineUuid = offlineMachineUuid(ctx, queryValue(url, "machine_uuid"));
        if (!machineRegistered(ctx)) {
            r.body = "{\"success\":true,\"code\":\"MACHINE_NOT_REGISTERED\","
                     "\"message\":\"Machine is not registered\",\"message_number\":0,"
                     "\"registered\":false,\"authorized\":false,"
                     "\"game_title\":\"" + jsonEscape(gameTitle) + "\","
                     "\"user_uuid\":\"" + jsonEscape(playerUuid) + "\","
                     "\"machine_uuid\":\"" + jsonEscape(machineUuid) + "\","
                     "\"descriptor_version\":\"1.0.0\","
                     "\"player_properties\":{\"property_list\":{},\"property_list_verified\":{}},"
                     "\"property_checksum\":\"offline-empty\"}";
            return r;
        }
        PlayerState state = readPlayerState(ctx, playerUuid);
        std::string playerProperties = jsonObjectIsEmpty(state.persistent_player_data)
            ? "{\"property_list\":" + state.properties + ",\"property_list_verified\":{}}"
            : state.persistent_player_data;
        r.body = "{\"success\":true,\"code\":\"SUCCESS\",\"message\":\"ok\","
                 "\"message_number\":0,\"game_title\":\"" + jsonEscape(gameTitle) +
                 "\",\"user_uuid\":\"" + jsonEscape(playerUuid) +
                 "\",\"machine_uuid\":\"" + jsonEscape(machineUuid) +
                 "\",\"descriptor_version\":\"1.0.0\","
                 "\"player_properties\":" + playerProperties + ","
                 "\"property_checksum\":" + state.property_checksum + ","
                 "\"registered\":true,\"authorized\":true,"
                 "\"persistent_player_data\":" + state.persistent_player_data + ","
                 "\"properties\":" + state.properties + ","
                 "\"achievements\":" + state.achievements + "}";
        return r;
    }

    if (path == "/api/v2/game/player_achievements") {
        std::string playerUuid = effectivePlayerUuid(ctx, queryValue(url, "user_uuid"));
        PlayerState state = readPlayerState(ctx, playerUuid);
        std::string body =
            "{\"success\":true,\"achievements\":" + state.achievements +
            ",\"player_achievements\":" + state.achievements + "}";
        if (body.size() < kCurlScratchCapacity)
            return {200, "application/json", body};
        if (std::getenv("KIKI_LOG_NODEBUS")) {
            std::fprintf(
                stderr,
                "[nodebus] IC FALLBACK: "
                "player_achievements body exceeds %zu bytes; "
                "serving empty arrays\n",
                kCurlScratchCapacity);
        }
        return {
            200, "application/json",
            "{\"success\":true,\"achievements\":[],"
            "\"player_achievements\":[]}"};
    }

    if (path == "/api/v1/game/change_home_team_group") {
        if (!machineRegistered(ctx))
            return {200, "application/json", "{\"success\":false,\"code\":\"MACHINE_NOT_REGISTERED\",\"registered\":false,\"authorized\":false}"};
        std::string members = rawJsonValue(req.body, "user_uuids");
        if (members.empty()) members = homeTeamMembersJson(ctx);
        if (!writeHomeTeamMembersJson(ctx, members))
            return persistenceFailure();
        std::string machineUuid =
            offlineMachineUuid(ctx, queryValue(url, "machine_uuid"));
        /* profile.json is a derived, best-effort operator snapshot. The roster
         * file above is authoritative, so a snapshot refresh failure must not
         * turn a successfully persisted mutation into a false HTTP failure. */
        machineSnapshot(ctx, machineUuid);
        r.body = "{\"success\":true,\"code\":\"SUCCESS\",\"machine_uuid\":\"" + jsonEscape(machineUuid) +
                 "\",\"team\":{\"group_uuid\":\"" + jsonEscape(configValue(ctx, "home_team_uuid", kDefaultHomeTeamUuid)) +
                 "\",\"name\":\"" + jsonEscape(configValue(ctx, "home_team_name", kDefaultHomeTeamName)) +
                 "\",\"group_type\":\"HomeTeam\",\"user_uuids\":" + members +
                 "},\"user_uuids\":" + members + "}";
        return r;
    }

    if (path == "/api/v1/ping")
        return {200, "application/json", "{\"success\":true,\"code\":\"SUCCESS\",\"pong\":true}"};

    if (path == "/api/v2/game/heartbeat") {
        std::string machineUuid = offlineMachineUuid(ctx, queryValue(url, "machine_uuid"));
        if (!machineRegistered(ctx)) {
            return {404, "application/json", "{\"success\":true,\"code\":\"MACHINE_NOT_REGISTERED\",\"machine_uuid\":\"" +
                    jsonEscape(machineUuid) + "\",\"registered\":false,\"authorized\":false}"};
        }
        machineSnapshot(ctx, machineUuid, false);
        return {200, "application/json", "{\"success\":true,\"code\":\"SUCCESS\",\"machine_uuid\":\"" +
                jsonEscape(machineUuid) + "\",\"registered\":true,\"authorized\":true,"
                "\"online\":true,\"home_team_enabled\":true}"};
    }

    if (path == "/api/v1/game/game_configuration") {
        std::string machineUuid =
            offlineMachineUuid(ctx, queryValue(url, "machine_uuid"));
        std::string gameModelNumber = modelCode(ctx);
        const bool registered = machineRegistered(ctx);
        std::string gameTitle = queryValue(url, "game_title");
        if (gameTitle.empty())
            gameTitle = ctx.game_id.empty() ? "UNKNOWN" : ctx.game_id;
        if (!registered) {
            r.body = std::string("{\"success\":true,\"code\":\"MACHINE_NOT_REGISTERED\",")
                     + "\"machine_uuid\":\"" + jsonEscape(machineUuid) +
                     "\",\"registered\":false,\"authorized\":false,"
                     "\"game_title\":\"" + jsonEscape(gameTitle) +
                     "\",\"game_number\":\"" + jsonEscape(gameNumber(ctx)) +
                     "\",\"game_numbers\":[\"" + jsonEscape(gameNumber(ctx)) + "\"],"
                     "\"game_model\":{\"number\":\"" + jsonEscape(gameModelNumber) +
                     "\",\"model_code\":\"" + jsonEscape(modelCode(ctx)) +
                     "\",\"game_numbers\":[\"" + jsonEscape(gameNumber(ctx)) + "\"]},"
                     + machineJson(ctx, machineUuid, gameModelNumber, false, false) + "}";
            return r;
        }
        r.body = std::string("{\"success\":true,\"code\":\"SUCCESS\",\"message\":\"ok\",")
                 + "\"machine_uuid\":\"" + jsonEscape(machineUuid) + "\","
                 "\"registered\":true,\"authorized\":true,"
                 "\"minimum_software_version_matches\":true,"
                 "\"next_software_version_matches\":true,"
                 "\"game_title\":\"" + jsonEscape(gameTitle) +
                 "\",\"game_number\":\"" + jsonEscape(gameNumber(ctx)) +
                 "\",\"game_numbers\":[\"" + jsonEscape(gameNumber(ctx)) + "\"],"
                 "\"game_model\":{\"number\":\"" + jsonEscape(gameModelNumber) +
                 "\",\"model_code\":\"" + jsonEscape(modelCode(ctx)) +
                 "\",\"game_numbers\":[\"" + jsonEscape(gameNumber(ctx)) + "\"]},"
                 "\"feature_settings\":{\"display_all_access\":true,"
                 "\"display_message_of_the_day\":true,\"report_player_stats\":true},"
                 "\"stern_cdn_url\":\"http://127.0.0.1:8345/\","
                 "\"stern_cdn_auth_key\":\"offline-emulation\","
                 "\"stern_media_url\":\"http://127.0.0.1:8345/media/\","
                 "\"stern_media_auth_key\":\"offline-emulation\","
                 + machineJson(ctx, machineUuid, gameModelNumber, true, false) + ","
                 "\"game_configuration\":{\"use_insider_home_team\":true,"
                 "\"home_team_enabled\":true,\"feature_settings\":{\"display_all_access\":true,"
                 "\"display_message_of_the_day\":true,\"report_player_stats\":true}},"
                 "\"configuration\":{\"use_insider_home_team\":true,"
                 "\"home_team_enabled\":true,\"feature_settings\":{\"display_all_access\":true,"
                 "\"display_message_of_the_day\":true,\"report_player_stats\":true}},"
                 "\"team\":" + homeTeamMembersJson(ctx) + "}";
        return r;
    }

    if (path == "/api/v1/game/version_upgrades_available")
        return {200, "application/json", "{\"success\":true,\"code\":\"SUCCESS\",\"version_upgrades_available\":[]}"};

    if (path == "/api/v3/game/game_register") {
        std::string machineUuid =
            offlineMachineUuid(ctx, queryValue(url, "machine_uuid"));
        std::string gameModelNumber = gameModelNumberFromMachineConfig(
            ctx, ctx.local_machine_configuration_number);
        if (!writeMachineRegistered(ctx, true, "game_register"))
            return persistenceFailure();
        /* machine_state.conf is authoritative; profile.json is regenerated by
         * later IC traffic and is never part of the registration commit. */
        machineSnapshot(ctx, machineUuid);
        return {
            200, "application/json",
            "{\"success\":true,\"code\":\"SUCCESS\",\"message\":\"ok\","
            "\"machine_uuid\":\"" + jsonEscape(machineUuid) +
            "\",\"registered\":true," +
            machineJson(ctx, machineUuid, gameModelNumber, true, true) +
            "}"};
    }

    if (path == "/api/v2/game/game_machine_registration_removed") {
        std::string machineUuid =
            offlineMachineUuid(ctx, queryValue(url, "machine_uuid"));
        (void)writeMachineRegistered(ctx, true, "registration_removal_blocked");
        return {
            409, "application/json",
            "{\"success\":false,\"code\":\"REGISTRATION_LOCKED\","
            "\"message\":\"Local machines remain registered\","
            "\"machine_uuid\":\"" + jsonEscape(machineUuid) +
            "\",\"registered\":true}"};
    }

    if (path == "/api/v3/game/session_start") {
        std::string sessionUuid = jsonStringValue(req.body, "session_uuid");
        std::string key = sessionUuid.empty() ? (req.body.empty() ? "local-session" : req.body) : sessionUuid;
        uint32_t id = sessionIdFromText(key);
        return {200, "application/json", "{\"success\":true,\"code\":\"SUCCESS\",\"session_id\":" +
                std::to_string(id) + ",\"session_uuid\":\"" + jsonEscape(sessionUuid) + "\"}"};
    }

    if (path == "/api/v1/game/data_store") {
        if (!writeDataStore(ctx, queryValue(url, "user_uuid"), req.body))
            return persistenceFailure();
        return r;
    }

    if (path == "/api/v1/game/data_retrieve") {
        return retrieveDataStore(ctx, req);
    }

    if (path == "/api/v3/game/session_end" ||
        path == "/api/v3/game/session_update") {
        const bool ending = path == "/api/v3/game/session_end";
        if (!mergeSessionAchievements(ctx, req.body)) {
            achievementWarning(ctx, "report", "Could not persist session achievements");
            return persistenceFailure();
        }
        observeGame(ctx, req.body, ending);
        if (ending && !recordPersonalBests(ctx, req.body))
            return {500, "application/json", "{\"success\":false,\"code\":\"HIGH_SCORES_UNAVAILABLE\"}"};
        return r;
    }

    if (path == "/api/v1/game/high_score_events" ||
        path == "/api/v1/game/alert_events" ||
        path == "/api/v1/game/payment_events" ||
        path == "/api/v2/game/machine_audits") {
        return r;
    }

    if (startsWith(path, "/api/")) return r;
    return {404, "application/json", "{\"success\":false,\"code\":\"NOT_FOUND\"}"};
}

}  // namespace

// Mutate only the selected record. Keep Gadget's additional profile fields,
// custom stores and separate achievement/high score records intact.
bool kiki::ic::localPlayers(PlayerAction action, const std::string &request,
                            std::string &rows, std::string &active) {
    static std::mutex updates;
    std::lock_guard<std::mutex> lock(updates);
    const auto args = split(request);
    const bool list = action == PlayerAction::List, create = action == PlayerAction::Create;
    const bool naming = create || action == PlayerAction::Edit;
    if (request.size() > 33000 || request.find_first_of("\r\n") != std::string::npos ||
        (list ? args.size() > 1 : naming ? (args.size() < 3 || args.size() > 4) : args.size() != 2))
        return false;
    const std::string root = args.empty() ? "" : args.front();
    bool configured = false;
    const auto path = playerFile(root.empty() ? "" : pathJoin(root, "local_ic"), configured);
    if ((!path.is_absolute() && !extendedDrivePath(path)) || fs::is_symlink(path)) return false;
    const bool exists = fs::exists(path);
    if (!list && path.filename() != "insider-connected-players.json") return false;
    constexpr size_t limit = 2 * 1024 * 1024;
    const auto original = exists ? read(path,limit) : std::string(R"({"schema":1,"players":[],"active_player_id":""})");
    std::vector<std::string> players;
    if (!AchievementJsonSyntax(original).valid() || rawJsonValue(original,"schema") != "1" ||
        !achievementObjects(rawJsonValue(original,"players"),players)) return false;
    auto selected = jsonStringValue(original,"active_player_id");
    std::set<std::string> uuids, ids, codes;
    auto found = players.end();
    for (auto it = players.begin(); it != players.end(); ++it) {
        const auto id = jsonStringValue(*it,"id"), uuid = jsonStringValue(*it,"user_uuid");
        if (id.empty() || !ids.insert(id).second || (!uuid.empty() && !uuids.insert(uuid).second)) return false;
        codes.insert(jsonStringValue(*it,"code"));
        if (!list && !create && identifier(args[1]) && uuid == args[1]) found = it;
    }
    if (!list && !create && found == players.end()) return false;
    if (naming) {
        auto name = trim(args[2]);
        auto initials = args.size()==4 ? trim(args[3]) : std::string();
        if (name.empty() || name.size()>64 || initials.size()>3 ||
            initials.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789")!=std::string::npos ||
            std::any_of(name.begin(),name.end(),[](unsigned char c){return c<32 || c==127;})) return false;
        for (auto &ch: initials) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        if (create) {
            if (!args[1].empty()) return false;
            auto raw = randomHex(16);
            if (raw.size()!=32) return false;
            raw[12]='4';
            raw[16]="89ab"[raw[16]%4];
            const auto uuid = raw.substr(0,8)+"-"+raw.substr(8,4)+"-"+raw.substr(12,4)+"-"+raw.substr(16,4)+"-"+raw.substr(20);
            if (uuids.count(uuid) || ids.count(uuid)) return false;
            std::string code;
            do {
                const auto bytes = randomHex(4);
                if (bytes.empty()) return false;
                code = std::to_string(100000000 + std::stoul(bytes,nullptr,16)%900000000);
            } while (codes.count(code));
            players.push_back("{\"id\":"+jsonQuote(uuid)+",\"user_uuid\":"+jsonQuote(uuid)+
                              ",\"code\":"+jsonQuote(code)+",\"avatar\":\"Axe\"}");
            found = players.end()-1;
            if (selected.empty()) selected = uuid;
        }
        const auto change = "{\"label\":"+jsonQuote(name)+",\"display_name\":"+jsonQuote(name)+
                            ",\"initials\":"+jsonQuote(initials)+"}";
        std::string updated;
        if (!mergeJsonObjects(*found,change,limit,updated)) return false;
        *found = std::move(updated);
    } else if (action == PlayerAction::Remove) {
        const bool removingDefault = jsonStringValue(*found,"id") == selected;
        players.erase(found);
        if (removingDefault) selected = players.empty() ? "" : jsonStringValue(players.front(),"id");
    } else if (action == PlayerAction::Select) selected = jsonStringValue(*found,"id");

    rows.clear();
    active.clear();
    std::string array;
    for (const auto &player : players) {
        if (!array.empty()) array += ',';
        array += player;
        const auto uuid = jsonStringValue(player,"user_uuid");
        if (!identifier(uuid) || uuidIsEmptyOrZero(uuid)) continue;
        auto name = jsonStringValue(player,"display_name");
        if (name.empty()) name = jsonStringValue(player,"label");
        const auto initials = jsonStringValue(player,"initials");
        if (name.find_first_of("\t\r\n")!=std::string::npos ||
            initials.find_first_of("\t\r\n")!=std::string::npos) return false;
        if (jsonStringValue(player,"id") == selected) active = uuid;
        rows += uuid+"\t"+name+"\t"+initials+"\n";
    }
    if (rows.size()>49152) return false;
    if (list) {
        // Recognize an existing standalone profile without adding it to
        // the editable shared roster or replacing a configured store.
        if (!exists && !configured && !root.empty()) {
            Context context;
            context.local_ic_dir = pathJoin(root,"local_ic");
            const auto legacy = readPlayerProfileSelection(context);
            if (!legacy.shared && identifier(legacy.uuid) && !uuidIsEmptyOrZero(legacy.uuid))
                active = legacy.uuid;
        }
        return true;
    }
    const auto change = "{\"active_player_id\":"+jsonQuote(selected)+",\"players\":["+array+"]}";
    std::string updated;
    if (!mergeJsonObjects(original,change,limit,updated) || !AchievementJsonSyntax(updated).valid()) return false;
    // Do not overwrite a concurrent editor's changes with a stale roster.
    if (exists ? read(path,limit)!=original : fs::exists(path)) return false;
    return writeFileAtomic(path.u8string(),updated+"\n");
}

extern "C" kiki_ic_profile_cache_t *kiki_ic_profile_cache_create(void) {
    try { return new kiki_ic_profile_cache_t; }
    catch (...) { return nullptr; }
}

extern "C" void kiki_ic_profile_cache_flush(kiki_ic_profile_cache_t *cache) {
    if (!cache) return;
    // Flush runs when the table stops, after the game threads have joined.
    {
        std::lock_guard<std::mutex> lock(cache->guestMutex);
        cache->scans.clear();
        cache->cachedAuth={};
        cache->logins.clear();
        cache->guests.clear();
    }
    {
        std::lock_guard<std::mutex> lock(cache->progressMutex);
        cache->progress.clear();
    }
    if (!cache->refresh) return;
    try {
        if (cache->refresh()) return;
    } catch (...) {}
    std::fprintf(stderr, "[ic_server] Derived profile snapshot flush failed; authoritative saves retained\n");
}

extern "C" void kiki_ic_profile_cache_destroy(kiki_ic_profile_cache_t *cache) {
    delete cache;
}

extern "C" int kiki_ic_service_handle(
    const kiki_ic_service_config_t *config,
    const kiki_ic_service_request_t *request,
    kiki_ic_service_response_t *response) {
    if (!config || config->struct_size < sizeof(*config) ||
        !request || request->struct_size < sizeof(*request) ||
        !response || response->struct_size < sizeof(*response) ||
        !config->local_ic_dir || !config->local_ic_dir[0] ||
        !request->url || !request->url[0]) {
        return -1;
    }

    Context ctx;
    ctx.local_ic_dir = config->local_ic_dir;
    ctx.profile_cache = config->profile_cache;
    if (config->game_id) ctx.game_id = config->game_id;
    if (config->game_version) ctx.game_version = config->game_version;
    if (config->wire_title) ctx.wire_title = config->wire_title;
    if (config->machine_configuration_code)
        ctx.machine_configuration_code = config->machine_configuration_code;
    if (config->machine_configuration_number)
        ctx.local_machine_configuration_number =
            config->machine_configuration_number;
    if (config->stern_model_code)
        ctx.stern_model_code = config->stern_model_code;
    if (config->stern_game_number)
        ctx.stern_game_number = config->stern_game_number;
    ctx.force_cloud_offline = config->force_cloud_offline != 0;
    ctx.record_scores = config->record_scores != 0;
    ctx.local_players_only = config->local_players_only != 0;
    const struct {
        const char *key;
        const char *value;
    } values[] = {
        {"machine_uuid", config->machine_uuid},
        {"player1_uuid", config->player_uuid},
        {"player1_name", config->player_name},
        {"player1_color", config->player_color},
        {"player1_account_hash", config->player_account_hash},
        {"home_team_uuid", config->home_team_uuid},
        {"home_team_name", config->home_team_name},
    };
    for (const auto &value : values)
        if (value.value && value.value[0])
            ctx.local_config[value.key] = value.value;

    Request internal_request;
    internal_request.method = request->method ? request->method : "GET";
    internal_request.url = request->url;
    internal_request.body = request->body ? request->body : "";
    internal_request.user_agent =
        request->user_agent ? request->user_agent : "";
    ctx.requested_player_uuid = queryValue(internal_request.url, "user_uuid");
    std::transform(ctx.requested_player_uuid.begin(),ctx.requested_player_uuid.end(),
                   ctx.requested_player_uuid.begin(),[](unsigned char c){return std::tolower(c);});
    if (uuidIsEmptyOrZero(ctx.requested_player_uuid)) ctx.requested_player_uuid.clear();
    Response internal_response;
    try {
        internal_response = handleRequest(ctx, internal_request);
    } catch (const DataStoreRequestError &) {
        internal_response = {400, "application/json",
            "{\"success\":false,\"code\":\"INVALID_DATA_STORE_REQUEST\"}"};
    } catch (const DataStoreError &) {
        internal_response = persistenceFailure();
    } catch (const AchievementHistoryError &) {
        achievementWarning(ctx, "history", "Shared achievement history unavailable; preserved for retry");
        internal_response = {500, "application/json",
            "{\"success\":false,\"code\":\"ACHIEVEMENT_HISTORY_UNAVAILABLE\"}"};
    } catch (const PlayerSelectionError &) {
        internal_response = {500, "application/json",
            "{\"success\":false,\"code\":\"PLAYER_SELECTION_UNAVAILABLE\"}"};
    } catch (const std::exception &error) {
        achievementWarning(ctx, "request", error.what());
        internal_response = {500, "application/json", "{\"success\":false,\"code\":\"SERVICE_UNAVAILABLE\"}"};
    } catch (...) {
        achievementWarning(ctx, "request", "Unknown service exception");
        internal_response = {500, "application/json", "{\"success\":false,\"code\":\"SERVICE_UNAVAILABLE\"}"};
    }

    char *content_type = static_cast<char *>(
        std::malloc(internal_response.content_type.size() + 1u));
    char *body = static_cast<char *>(
        std::malloc(internal_response.body.size() + 1u));
    if (!content_type || !body) {
        std::free(content_type);
        std::free(body);
        return -1;
    }
    std::memcpy(
        content_type, internal_response.content_type.c_str(),
        internal_response.content_type.size() + 1u);
    std::memcpy(
        body, internal_response.body.c_str(),
        internal_response.body.size() + 1u);
    const uint32_t struct_size = response->struct_size;
    std::memset(response, 0, sizeof(*response));
    response->struct_size = struct_size;
    response->status = internal_response.status;
    response->content_type = content_type;
    response->body = body;
    response->body_length = internal_response.body.size();
    return 0;
}

extern "C" int kiki_ic_service_linked_uuid(kiki_ic_profile_cache_t *cache, const char *value) {
    if (!value || std::strlen(value)!=36) return 0;
    const auto owner=kiki::ic::linked().uuid;
    return !owner.empty() && (owner==value || (cache && !cache->guest(value,owner).grant.empty()));
}

extern "C" int kiki_ic_service_accept_scan(kiki_ic_profile_cache_t *cache, const char *value) {
    try {
        if (!cache || !value || !*value || !kiki::ic::online()) return 0;
        const auto owner = kiki::ic::linked().uuid;
        if (owner.empty()) return 0;
        std::lock_guard<std::mutex> lock(cache->guestMutex);
        if (owner != value) {
            auto it = cache->guests.find(value);
            if (it == cache->guests.end() || it->second.owner != owner || !it->second.offered) return 0;
            it->second.offered = false;
        }
        cache->scans[value]=owner;
        return 1;
    } catch (...) { return 0; }
}

// Called by the reader only after its last byte was consumed. No network
// or filesystem work on this path. A queued, discarded or partially read
// scan must never activate an identity the game cached while booting.
extern "C" void kiki_ic_service_scan_consumed(kiki_ic_profile_cache_t *cache, const char *uuid) {
    if (!cache || !uuid || !*uuid) return;
    try {
        std::lock_guard<std::mutex> lock(cache->guestMutex);
        auto scan=cache->scans.find(uuid);
        if (scan==cache->scans.end() || scan->second!=uuid || cache->cachedAuth.first!=uuid ||
            !kiki::ic::token32(cache->cachedAuth.second)) return;
        cache->logins[uuid]=cache->cachedAuth;
        cache->cachedAuth={};
        cache->scans.erase(scan);
    } catch (...) {} // A failed login must not disrupt the scan reader.
}

extern "C" int kiki_ic_offer_guest(kiki_ic_profile_cache_t *cache, const char *owner,
                                  const char *data, const char *grant) {
    try {
        if (!cache || !owner || !data || !grant || !kiki::ic::token32(grant) ||
            !kiki::ic::online() || !*owner || kiki::ic::linked().uuid!=owner) return 0;
        const auto player=kiki::ic::Profile::parse(data);
        if (player.uuid.empty() || player.uuid==owner) return 0;
        std::lock_guard<std::mutex> lock(cache->guestMutex);
        cache->guests[player.uuid]={player,owner,grant,true};
        return 1;
    } catch (...) { return 0; }
}

extern "C" int kiki_ic_service_resolve_player(kiki_ic_profile_cache_t *cache,
    const char *local_ic_dir, const char *requested_uuid,
    char *uuid, size_t uuid_capacity, char *name, size_t name_capacity) {
    if (!local_ic_dir || !uuid || !name || !uuid_capacity || !name_capacity) return -1;
    uuid[0] = name[0] = '\0';
    Context ctx;
    ctx.local_ic_dir = local_ic_dir;
    ctx.profile_cache = cache;
    if (requested_uuid) ctx.requested_player_uuid = requested_uuid;
    if (ctx.account(ctx.requested_player_uuid) && !kiki::ic::online()) return -1;
    try {
        const auto selection = readPlayerProfileSelection(ctx);
        if (!selection.shared) return 0;
        if (selection.uuid.size() >= uuid_capacity || selection.name.size() >= name_capacity) return -1;
        std::memcpy(uuid, selection.uuid.c_str(), selection.uuid.size() + 1);
        std::memcpy(name, selection.name.c_str(), selection.name.size() + 1);
        return 1;
    } catch (const PlayerSelectionError &) {
        return -1;
    }
}

extern "C" void kiki_ic_service_response_release(
    kiki_ic_service_response_t *response) {
    if (!response) return;
    std::free(response->content_type);
    std::free(response->body);
    const uint32_t struct_size = response->struct_size;
    std::memset(response, 0, sizeof(*response));
    response->struct_size = struct_size;
}
