// Cabinet-local data shared by both hosts and editions. No network I/O here.
#pragma once
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>
#include <ctime>
#include <sstream>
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

// MinGW treats an extended drive path as relative. Calling absolute() on
// it would prepend the current drive to a path that already has one.
inline bool extendedDrivePath(const fs::path& file) {
#ifdef _WIN32
    const auto& path = file.native();
    return path.compare(0, 4, L"\\\\?\\") == 0 && fs::path(path.substr(4)).is_absolute();
#else
    (void)file;
    return false;
#endif
}

inline std::string read(const fs::path& file, size_t cap = 52000) {
    std::error_code ec;
    if ((!file.is_absolute() && !extendedDrivePath(file)) || fs::is_symlink(file, ec) ||
        !fs::is_regular_file(file, ec)) return {};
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

inline std::vector<std::string> split(const std::string& text, size_t limit=9) {
    std::vector<std::string> parts;
    size_t pos = 0;
    while (pos < text.size() && parts.size() < limit) {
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

// This is a cabinet preference, separate from the emulated machine's IC switch.
// No preference means offline on a new installation, online on an existing pair.
inline bool online() noexcept {
    try {
        const auto path = directory() / "mode";
        const auto mode = read(path, 16);
        if (mode == "online") return true;
        return mode.empty() && !fs::exists(path) && !linked().uuid.empty();
    } catch (...) { return false; }
}

inline bool token32(const std::string& s) {
    return s.size() == 32 && s.find_first_not_of("0123456789abcdef") == std::string::npos;
}

// One local snapshot per player and game session. A missing roster is normal.
// Keep account and local history apart even when a legacy UUID collides.
inline fs::path history(const std::string& uuid, bool account) {
    return directory() / (account ? "online-results" : "local-results") / uuid;
}

// A small display index for hosts without Gadget's game library. Only
// confirmed personal bests and earned keys go here. Never scan this store
// when building a Kiki IC upload.
inline void localStat(const std::string& uuid, const std::string& game,
                      const std::string& kind, const std::string& value,
                      bool account=false,const std::string& stamp={}) noexcept {
    try {
        if (!identifier(uuid) || game.empty() || game.size()>100 ||
            game.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")!=std::string::npos ||
            value.empty() || value.size()>640 || value.find_first_of("\r\n\t")!=std::string::npos ||
            value.find('\0')!=std::string::npos) return;
        const auto file=history(uuid,account)/("game-"+game+".stats");
        const auto stored=read(file,49152);
        const auto row=game+"\t"+kind+"\t"+value;
        const auto entry=row+(stamp.empty()?"":"\t"+stamp)+"\n";
        std::string updated;
        if (kind=="score") {
            const auto end=stored.find('\n');
            const auto old=split(stored.substr(0,end));
            if (old.size()==3 && old[1]=="score") {
                if (old[2].size()>value.size() || (old[2].size()==value.size() && old[2]>=value)) return;
                updated=entry;
                if (end!=std::string::npos) updated+=stored.substr(end+1);
            } else updated=entry+stored;
        } else if (kind=="award" && stored.find(row+"\n")==std::string::npos &&
                   stored.find(row+"\t")==std::string::npos) updated=stored+entry;
        if (!updated.empty() && updated.size()<=49152) save(file,updated);
    } catch (...) {}
}

// The device owner partitions retries. A guest grant can only authorize
// the matching guest's own results, never a different account or cabinet.
inline void record(const std::string& uuid, const std::string& login, const std::string& game,
                   const std::string& kind, const std::string& value,
                   const std::string& owner = {}, const std::string& detail = {}) noexcept {
    try {
        const auto& deviceOwner = owner.empty() ? uuid : owner;
        if (!identifier(uuid) || !token32(login) || game.empty() || value.empty() ||
            game.size()>100 || value.size()>640 || game.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") != std::string::npos ||
            value.find_first_of("\r\n\t") != std::string::npos || value.find('\0') != std::string::npos ||
            !online() || linked().uuid != deviceOwner) return;
        const auto nonce = randomHex(16);
        const auto stamp=kind=="award"?std::to_string(std::time(nullptr)):std::string{};
        if (kind=="score" || kind=="award") localStat(uuid,game,kind,value,true,stamp);
        if (!nonce.empty()) save(directory() / "outbox" / (deviceOwner + "-" + nonce + ".result"),
            uuid + "\t" + login + "\t" + game + "\t" + kind + "\t" + value + detail +
            (stamp.empty() ? "" : "\t"+stamp), false);
    } catch (...) {} // An unavailable sync queue must not stop the emulated game.
}

inline void report(const std::string& uuid, const std::string& owner, const std::string& login,
                   const std::string& game, const std::string& state, const std::string& score,
                   const std::string& session, unsigned slot, unsigned ball) noexcept {
    try {
        if (!identifier(uuid) || !identifier(session) || slot<1 || slot>4 || ball>999 ||
            game.empty() || game.size()>100 || game.find_first_not_of(
            "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")!=std::string::npos) return;
        const auto path=history(uuid,!owner.empty()) / (session+"-"+std::to_string(slot)+".tsv");
        const auto previous=split(read(path,512));
        if (previous.size()==7 && previous[1]!="reported" && state=="reported") return;
        const auto detail="\t"+session+"\t"+std::to_string(slot)+"\t"+std::to_string(ball)+
                          "\t"+std::to_string(std::time(nullptr));
        save(path, game+"\t"+state+"\t"+score+detail);
        if (!owner.empty()) record(uuid,login,game,state,score,owner,detail);
    } catch (...) {}
}

inline std::string recent(const std::string& uuid, bool account,
                          bool (*allowed)(const std::string&) = nullptr, bool accountStats=false) {
    if (!identifier(uuid)) return {};
    std::error_code ec;
    std::vector<std::string> rows, stats;
    for (const auto& entry: fs::directory_iterator(history(uuid,account),ec)) {
        if ((!account || accountStats) && entry.path().extension()==".stats") stats.push_back(read(entry.path(),49152));
        if (entry.path().extension()!=".tsv") continue;
        auto row=read(entry.path(),512);
        auto fields=split(row);
        if (fields.size()!=7 || !identifier(fields[3]) ||
            row.find_first_of("\r\n")!=std::string::npos || row.find('\0')!=std::string::npos) continue;
        if (account && allowed && !allowed(fields[0])) continue;
        rows.push_back(std::move(row));
    }
    std::sort(rows.begin(),rows.end(),[](const auto& a,const auto& b){
        return a.compare(a.rfind('\t'),std::string::npos,b,b.rfind('\t'),std::string::npos)>0;
    });
    std::string result;
    for (size_t i=0;i<rows.size() && i<32;++i) result+=rows[i]+"\n";
    std::sort(stats.begin(),stats.end());
    for (const auto& game : stats) {
        std::istringstream records(game);
        std::string row;
        while (std::getline(records,row)) {
            // A legacy file may contain both a best and obsolete awards.
            // Exclude hidden rows before they can consume the reply budget.
            if (allowed) {
                const auto fields=split(row,4);
                if (fields.size()>=2 && (account || fields[1]=="award") && !allowed(fields[0])) continue;
            }
            if (result.size()+row.size()+1>49152) return result;
            result+=row+"\n";
        }
    }
    return result;
}
} // namespace kiki::ic
