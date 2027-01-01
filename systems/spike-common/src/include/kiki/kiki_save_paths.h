#pragma once

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iterator>
#include <vector>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shlobj.h>
#include <memory>
#endif

namespace kiki::saves {
namespace fs = std::filesystem;

// Shared by every host and edition. Never make the current directory a save root.
inline fs::path root() {
#ifdef _WIN32
    const auto *home = _wgetenv(L"LOCALAPPDATA");
    fs::path local = home ? home : L"";
    if (!local.is_absolute()) {
        // A login shell can drop LOCALAPPDATA even for a signed-in user.
        PWSTR raw = nullptr;
        const auto result = SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw);
        const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> folder(raw, CoTaskMemFree);
        if (SUCCEEDED(result) && folder) local = folder.get();
    }
    if (local.is_absolute()) return local / "Kiki" / "Saves";
#else
#ifndef __APPLE__
    const auto *state = std::getenv("XDG_STATE_HOME");
    if (state && fs::path(state).is_absolute()) return fs::path(state) / "kiki" / "saves";
#endif
    const auto *home = std::getenv("HOME");
    if (home && fs::path(home).is_absolute()) {
#ifdef __APPLE__
        return fs::path(home) / "Library" / "Application Support" / "Kiki" / "Saves";
#else
        return fs::path(home) / ".local" / "state" / "kiki" / "saves";
#endif
    }
#endif
    throw std::runtime_error("Cannot locate this user's Kiki saves");
}

inline std::string installation(std::string profile) {
    const auto slash = profile.find('/');
    if (!slash || slash == std::string::npos || slash + 1 == profile.size() ||
        profile.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_", 0) != slash ||
        profile.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-", slash+1)
            != std::string::npos)
        throw std::runtime_error("Invalid Kiki save profile");
    for (size_t i = 0; i < slash; ++i)
        if (profile[i] >= 'A' && profile[i] <= 'Z') profile[i] += 'a' - 'A';
    profile[slash] = '-';
    return profile;
}

inline fs::path forProfile(const std::string &profile) {
    return root() / installation(profile);
}

// The generated relative INI setting was also the implicit VPX default.
// Preserve user-selected roots and redirected table storage.
inline fs::path tableRoot(const fs::path &table, const fs::path &configured = {}) {
    const auto local = table / "kiki" / "states";
    if (!configured.empty() && configured != fs::path("kiki") / "states" && configured != "kiki\\states")
        return (table / configured).lexically_normal();
    std::error_code ec;
    const auto actual = fs::weakly_canonical(local, ec);
    if (ec || (fs::exists(local) && actual != fs::weakly_canonical(table) / "kiki" / "states"))
        return local;
    return root();
}

namespace detail {
inline void plain(const fs::path &file) {
    const auto status = fs::symlink_status(file);
    if ((!fs::is_directory(status) && !fs::is_regular_file(status)) ||
        fs::canonical(file) != fs::canonical(file.parent_path()) / file.filename())
        throw std::runtime_error("Cannot migrate a redirected save");
}

inline void checkMarker(const fs::path &folder) {
    plain(folder);
    const auto file = folder / ".kiki-state-v1";
    if (!fs::exists(file)) return; // Prepared games and early releases have no marker.
    plain(file);
    std::ifstream in(file, std::ios::binary);
    if (!in || fs::file_size(file) > 4096 ||
        std::string(std::istreambuf_iterator<char>(in), {}) !=
            "format=1\ninstallation_id=" + folder.filename().string() + "\n")
        throw std::runtime_error("The save belongs to another installation");
}

inline bool transient(const fs::path &name) {
    return name == ".kiki-runtime.lock" || name == "gl-shader-cache" ||
           name == "crash-evidence" || name == "scan_request.conf" || name == "scan_request.claimed";
}

// Compare actual progress before host metadata or caches. Keep opaque databases together.
inline fs::file_time_type progressTime(const fs::path &directory) {
    auto newest = (fs::file_time_type::min)();
    for (fs::recursive_directory_iterator it(directory), end; it != end; ++it) {
        if (transient(it->path().filename())) { it.disable_recursion_pending(); continue; }
        plain(it->path());
        if (it->is_regular_file() && it->path().filename().native().find(fs::path(".kiki-").native()) != 0)
            newest = (std::max)(newest, it->last_write_time());
    }
    return newest;
}

inline void verifiedCopy(const fs::path &from, const fs::path &to) {
    const auto stamp = fs::last_write_time(from);
    fs::create_directories(to.parent_path());
    fs::copy_file(from, to);
    std::ifstream a(from, std::ios::binary), b(to, std::ios::binary);
    char x[65536], y[65536];
    do {
        a.read(x, sizeof x);
        b.read(y, sizeof y);
        if (a.bad() || b.bad() || (!a && !a.eof()) || (!b && !b.eof()) ||
            a.gcount() != b.gcount() || !std::equal(x, x+a.gcount(), y))
            throw std::runtime_error("Could not verify migrated progress");
    } while (!a.eof());
    if (stamp != fs::last_write_time(from))
        throw std::runtime_error("Save changed during migration");
    fs::last_write_time(to, stamp);
}

inline void copyTree(const fs::path &source, const fs::path &stage, bool upgrade) {
    for (fs::recursive_directory_iterator it(source), end; it != end; ++it) {
        const auto name = it->path().filename();
        if (transient(name) || (upgrade && name.native().find(fs::path(".kiki-").native()) == 0)) {
            it.disable_recursion_pending();
            continue;
        }
        plain(it->path());
        const auto target = stage / it->path().lexically_relative(source);
        if (it->is_directory()) fs::create_directories(target);
        else verifiedCopy(it->path(), target);
    }
}

inline fs::path uniqueSibling(const fs::path &folder, const char *tag) {
    auto name = folder.parent_path() / ".kiki-migration";
    return name / (folder.filename().string() + tag +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
}

inline void mergePlayers(const fs::path &older, const fs::path &stage) {
    const auto records = older / "local_ic" / "player_data";
    if (!fs::is_directory(records)) return;
    plain(older / "local_ic");
    plain(records);
    for (const auto &item : fs::recursive_directory_iterator(records)) {
        plain(item.path());
        if (!item.is_regular_file()) continue;
        const auto file = stage / item.path().lexically_relative(older);
        if (fs::exists(file)) {
            if (fs::last_write_time(file) >= item.last_write_time()) continue;
            fs::remove(file); // Only a private, unpublished staging file.
        }
        verifiedCopy(item.path(), file);
    }
}
} // namespace detail

// A host combining compatible revisions must verify ownership and identify
// the files that represent progress, independently of caches and support data.
template<class ProgressTime>
inline void adoptRelated(const fs::path &old, const fs::path &destination, ProgressTime progressTime) {
    if (old.empty() || old == destination || !fs::exists(old)) return;
    if (!old.is_absolute() || !destination.is_absolute())
        throw std::runtime_error("Mismatched save installation");
    detail::checkMarker(old);
    if (fs::is_empty(old)) return;
    fs::create_directories(destination.parent_path());
    detail::plain(destination.parent_path());
    const bool both = fs::exists(destination);
    if (both) {
        if (fs::equivalent(old, destination)) return;
        detail::checkMarker(destination);
    }
    const auto previous = progressTime(old);
    if (previous == (fs::file_time_type::min)()) return;
    if (!both) {
        std::error_code ec;
        fs::rename(old, destination, ec);
        if (!ec) return;
        if (ec != std::errc::cross_device_link) throw fs::filesystem_error("Moving saved progress", old, destination, ec);
    }
    const auto current = both ? progressTime(destination) : (fs::file_time_type::min)();
    const bool keepCurrent = both && current >= previous;
    const auto stage = detail::uniqueSibling(destination, "-new-");
    const auto retained = detail::uniqueSibling(destination, "-previous-");
    fs::create_directories(stage.parent_path());
    detail::plain(stage.parent_path());
    if (!fs::create_directory(stage)) throw std::runtime_error("Cannot stage saved progress");
    try {
        detail::copyTree(keepCurrent ? destination : old, stage, false);
        if (both) detail::mergePlayers(keepCurrent ? old : destination, stage);
        if (progressTime(old) != previous || (both && progressTime(destination) != current))
            throw std::runtime_error("Saved progress changed during migration");
        if (both) fs::rename(destination, retained);
        try { fs::rename(stage, destination); }
        catch (...) { if (both) fs::rename(retained, destination); throw; }
    } catch (...) {
        std::error_code ignored;
        fs::remove_all(stage, ignored);
        throw;
    }
    // Retire only after publication. The old bytes remain available for recovery.
    const auto retired = detail::uniqueSibling(old, "-old-");
    fs::create_directories(retired.parent_path());
    detail::plain(retired.parent_path());
    fs::rename(old, retired);
}

// Only call for a known historical default, never a custom root.
inline void adopt(const fs::path &old, const fs::path &destination) {
    if (old.filename() != destination.filename() && !old.empty() && fs::exists(old))
        throw std::runtime_error("Mismatched save installation");
    adoptRelated(old, destination, detail::progressTime);
}

// Decimal strings avoid overflow and compare 1.10 after 1.9. This orders
// releases only; the guest, not Gadget, decides save-format compatibility.
inline std::vector<std::string> versionParts(const std::string &text) {
    std::vector<std::string> parts;
    size_t start = 0;
    do {
        const auto end = text.find('.', start);
        auto part = text.substr(start, end == std::string::npos ? end : end - start);
        if (part.empty() || part.find_first_not_of("0123456789") != std::string::npos) return {};
        const auto nonzero = part.find_first_not_of('0');
        parts.push_back(nonzero == std::string::npos ? "0" : part.substr(nonzero));
        if (end == std::string::npos) break;
        start = end + 1;
    } while (true);
    while (parts.size() > 1 && parts.back() == "0") parts.pop_back();
    return parts;
}

inline int compareVersions(const std::vector<std::string> &left,
                    const std::vector<std::string> &right) {
    for (size_t index = 0; index < (std::max)(left.size(), right.size()); ++index) {
        const auto a = index < left.size() ? left[index] : "0";
        const auto b = index < right.size() ? right[index] : "0";
        if (a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
        if (a != b) return a < b ? -1 : 1;
    }
    return 0;
}

// Look only at the same machine and numerically earlier releases. A newer
// game gets its own writable data so the older executable can still be used.
inline void carryForward(const fs::path &destination) {
    if (fs::exists(destination) || !fs::is_directory(destination.parent_path())) return;
    const auto id = destination.filename().string();
    const auto dash = id.rfind('-');
    if (dash == std::string::npos) return;
    const auto prefix = id.substr(0, dash+1);
    const auto target = versionParts(id.substr(dash+1));
    if (target.empty()) return;
    fs::path source;
    std::vector<std::string> best;
    for (const auto &item : fs::directory_iterator(destination.parent_path())) {
        const auto bytes = item.path().filename().u8string();
        const std::string name(bytes.begin(), bytes.end());
        if (name.compare(0, prefix.size(), prefix) != 0 || !item.is_directory()) continue;
        const auto version = versionParts(name.substr(prefix.size()));
        if (version.empty() || compareVersions(version, target) >= 0 ||
            (!best.empty() && compareVersions(version, best) <= 0)) continue;
        if (!fs::exists(item.path()/".kiki-state-v1")) continue;
        detail::checkMarker(item.path());
        if (!fs::is_directory(item.path()/"data")) continue;
        best = version;
        source = item.path();
    }
    if (source.empty()) return;
    const auto stage = detail::uniqueSibling(destination, "-upgrade-");
    fs::create_directories(stage.parent_path());
    detail::plain(stage.parent_path());
    if (!fs::create_directory(stage)) throw std::runtime_error("Cannot stage progress for this release");
    try {
        const auto before = detail::progressTime(source);
        detail::copyTree(source, stage, true);
        if (before != detail::progressTime(source)) throw std::runtime_error("Earlier save is in use");
        std::ofstream marker(stage / ".kiki-state-v1", std::ios::binary);
        marker << "format=1\ninstallation_id=" << id << "\n";
        marker.close();
        if (!marker) throw std::runtime_error("Cannot set the new save identity");
        fs::rename(stage, destination);
    } catch (...) {
        std::error_code ignored;
        fs::remove_all(stage, ignored);
        throw;
    }
}

inline void importTable(const fs::path &table, const fs::path &destination) {
    if (table.empty() || destination.parent_path() != root()) return;
    const auto folder = table / "kiki" / "states";
    if (tableRoot(table) != destination.parent_path() || !fs::is_directory(folder)) return;
    const auto id = destination.filename().string();
    const auto prefix = id.substr(0, id.rfind('-') + 1);
    std::vector<fs::path> found;
    for (const auto &entry : fs::directory_iterator(folder)) {
        const auto bytes = entry.path().filename().u8string();
        const std::string name(bytes.begin(), bytes.end());
        if (name == id || (!prefix.empty() && name.compare(0, prefix.size(), prefix) == 0 &&
            !versionParts(name.substr(prefix.size())).empty() && fs::exists(entry.path()/".kiki-state-v1")))
            found.push_back(entry.path());
    }
    for (const auto &entry : found) adopt(entry, destination.parent_path() / entry.filename());
}

} // namespace kiki::saves
