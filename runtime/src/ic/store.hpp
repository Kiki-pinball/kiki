// Cabinet-local data shared by both hosts and editions. No network I/O here.
#pragma once
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shlobj.h>
#include <bcrypt.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#endif

namespace kiki::ic {
namespace fs = std::filesystem;

#ifdef KIKI_IC_FIXTURE
fs::path fixtureDirectory();
#endif

inline fs::path directory() {
#ifdef KIKI_IC_FIXTURE
    return fixtureDirectory();
#elif defined(_WIN32)
    PWSTR raw = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw))) return {};
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> root(raw, CoTaskMemFree);
    return fs::path(raw) / L"Kiki" / L"IC" / L"shared";
#else
    const char* config = std::getenv("XDG_CONFIG_HOME");
    const char* home = std::getenv("HOME");
    if (config && fs::path(config).is_absolute()) return fs::path(config) / "kiki/ic/shared";
    if (home && fs::path(home).is_absolute()) return fs::path(home) / ".config/kiki/ic/shared";
    return {};
#endif
}

inline bool prepare(const fs::path& dir) {
    if (!dir.is_absolute()) return false;
    fs::create_directories(dir);
#ifndef _WIN32
    struct stat s{};
    if (lstat(dir.c_str(), &s) || !S_ISDIR(s.st_mode) || s.st_uid != geteuid() ||
        chmod(dir.c_str(), 0700)) return false;
#endif
    return !fs::is_symlink(dir);
}

inline std::string randomHex(unsigned size) {
    unsigned char bytes[32];
    if (!size || size > sizeof(bytes)) return {};
#ifdef _WIN32
    if (BCryptGenRandom(nullptr, bytes, size, BCRYPT_USE_SYSTEM_PREFERRED_RNG)) return {};
#else
    std::ifstream source("/dev/urandom", std::ios::binary);
    if (!source.read(reinterpret_cast<char*>(bytes), size)) return {};
#endif
    constexpr char hex[] = "0123456789abcdef";
    std::string out;
    for (unsigned i = 0; i < size; ++i) {
        out.push_back(hex[bytes[i] >> 4]);
        out.push_back(hex[bytes[i] & 15]);
    }
    return out;
}

inline std::string read(const fs::path& file, size_t cap = 52000) {
    std::error_code ec;
    if (!file.is_absolute() || fs::is_symlink(file, ec) || !fs::is_regular_file(file, ec)) return {};
    const auto size = fs::file_size(file, ec);
    if (ec || !size || size > cap) return {};
    std::ifstream in(file, std::ios::binary);
    std::string value(size, '\0');
    if (!in.read(value.data(), size) || in.peek() != EOF || in.bad()) return {};
    return value;
}

// Publish complete files only, including when two processes start pairing together.
inline bool save(const fs::path& file, const std::string& value, bool replace = true) {
    if (!prepare(file.parent_path()) || value.empty()) return false;
    auto nonce = randomHex(16);
    if (nonce.empty()) return false;
    const auto temp = file.parent_path() / (nonce + ".tmp");
    std::error_code ec;
    std::ofstream out(temp, std::ios::binary);
    out.write(value.data(), value.size());
    out.close();
    bool ok = false;
    if (out) {
#ifdef _WIN32
        ok = MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_WRITE_THROUGH |
                         (replace ? MOVEFILE_REPLACE_EXISTING : 0)) != 0;
#else
        if (replace) ok = ::rename(temp.c_str(), file.c_str()) == 0;
        else ok = ::link(temp.c_str(), file.c_str()) == 0;
#endif
    }
    fs::remove(temp, ec);
    return ok;
}

inline std::vector<std::string> split(const std::string& text) {
    std::vector<std::string> parts;
    size_t pos = 0;
    while (pos < text.size() && parts.size() < 9) {
        auto next = text.find('\t', pos);
        parts.push_back(text.substr(pos, next - pos));
        if (next == std::string::npos) break;
        pos = next + 1;
    }
    return parts;
}

inline bool identifier(const std::string& s) {
    if (s.size() != 36) return false;
    for (size_t i = 0; i < s.size(); ++i)
        if (i == 8 || i == 13 || i == 18 || i == 23 ? s[i] != '-' :
            (s[i] < '0' || s[i] > '9') && (s[i] < 'a' || s[i] > 'f')) return false;
    return true;
}

struct Profile {
    std::string uuid, name, initials, avatar, username;
    static Profile parse(const std::string& data) {
        auto f = split(data);
        if (f.size() != 5 || !identifier(f[0]) || f[1].empty() || f[1].size()>96 ||
            f[2].empty() || f[2].size()>3 || f[3].size()>49152 || f[4].empty() ||
            f[4].size()>20 || data.find_first_of("\r\n") != std::string::npos ||
            data.find('\0') != std::string::npos) return {};
        return {f[0],f[1],f[2],f[3],f[4]};
    }
};

inline Profile linked() noexcept {
    try { return Profile::parse(read(directory() / "profile")); }
    catch (...) { return {}; }
}

// Persist only explicitly attributed game events. Server merges maxima and award
// keys, so retrying after a lost acknowledgement cannot double-count progress.
inline void record(const std::string& uuid, const std::string& game,
                   const std::string& kind, const std::string& value) noexcept {
    try {
        if (uuid.empty() || game.empty() || value.empty() || game.size()>100 || value.size()>640 ||
            value.find_first_of("\r\n\t") != std::string::npos || linked().uuid != uuid) return;
        const auto name = randomHex(16);
        if (!name.empty()) save(directory() / "outbox" / (name + ".event"),
                               uuid + "\t" + game + "\t" + kind + "\t" + value, false);
    } catch (...) {} // A local game can still save when online sync is unavailable.
}
} // namespace kiki::ic
