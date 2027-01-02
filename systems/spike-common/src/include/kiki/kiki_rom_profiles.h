#pragma once

#include "kiki_game_formats.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <vector>

namespace kiki { namespace spike2 {

// One editable section per ZIP. The runtime records a guess, while an
// explicit choice belongs to the player. Neither changes the installation ID.
class RomAssociation {
    using Path = std::filesystem::path;
    Path file;
    std::string section, stamp, other, extra;

    static std::string utf8(const Path &path) {
        const auto bytes = path.u8string();
        return {bytes.begin(), bytes.end()};
    }

    static std::string trim(const std::string &line) {
        const auto start = line.find_first_not_of(" \t\r");
        return start == std::string::npos ? std::string{} :
            line.substr(start, line.find_last_not_of(" \t\r") - start + 1);
    }

    bool save() const {
        if (file.empty()) return false;
        auto temp = file;
        temp += "." + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".tmp";
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << other;
        if (!detected.empty() || !selected.empty() || !extra.empty()) {
            out << section << '\n';
            if (!detected.empty()) out << "detected=" << detected << "\nmodified=" << stamp << '\n';
            if (!selected.empty()) out << "override=" << selected << '\n';
            out << extra;
        }
        out.close();
        std::error_code ec;
        if (out) {
            std::filesystem::rename(temp, file, ec);
            if (!ec) return true;
        }
        std::filesystem::remove(temp, ec);
        return false;
    }

public:
    std::string detected, selected;

    explicit RomAssociation(const Path &rom) {
        if (lower(utf8(rom.extension())) != ".zip") return;
        std::error_code ec;
        const auto time = std::filesystem::last_write_time(rom, ec);
        if (ec) return;
        // libc++ can use a wider file clock than std::to_string supports.
        stamp = std::to_string(static_cast<long long>(time.time_since_epoch().count()));
        section = "[" + utf8(rom.filename()) + "]";
        if (section.find_first_of("\r\n") != std::string::npos) return;
        file = rom.parent_path() / "kiki-profiles.ini";
        std::ifstream in(file, std::ios::binary);
        if (!in) {
            if (std::filesystem::exists(file, ec) || ec) file.clear();
            return;
        }
        bool here = false;
        std::string line, modified;
        while (std::getline(in, line)) {
            const auto text = trim(line);
            if (text.size() > 1 && text.front() == '[' && text.back() == ']') {
#ifdef _WIN32
                here = lower(text) == lower(section);
#else
                here = text == section;
#endif
                if (here) continue;
            }
            if (!here) {
                other += line + '\n';
                continue;
            }
            const auto eq = text.find('=');
            const auto key = trim(text.substr(0, eq));
            const auto value = eq == std::string::npos ? "" : trim(text.substr(eq + 1));
            if (key == "override") selected = value;
            else if (key == "detected") detected = value;
            else if (key == "modified") modified = value;
            else extra += line + '\n';
        }
        if (in.bad()) file.clear();
        if (!modified.empty() && modified != stamp) detected.clear();
    }

    void remember(const std::string &profile) {
        if (detected == profile || file.empty()) return;
        detected = profile;
        save(); // A read-only ROM folder never prevents play.
    }

    bool choose(const std::string &profile) {
        selected = profile;
        if (selected.empty()) detected.clear(); // Automatic rechecks the image.
        return save();
    }
};

// An explicit filename wins. A table that only names a profile can also
// find an old or renamed ZIP by its contents. Never walk the ZIPs when the
// exact filename was present or when no machine was requested.
template<class Identify>
inline std::filesystem::path findRomSet(const std::filesystem::path &root,
                                       const std::string &gameName, const std::string &profile,
                                       Identify identify, const std::filesystem::path &table = {}) {
    namespace fs = std::filesystem;
    const auto wanted = baseName(gameName);
    const auto slash = profile.find('/');
    auto title = lower(profile.substr(0, slash));
    auto version = slash == std::string::npos ? 0 : versionNumber(profile.substr(slash + 1));
    SetName named;
    if (title.empty() && parseRomName(wanted, &named)) {
        title = named.profileGame;
        version = versionNumber(named.version);
    }
    const auto shortHint = title.empty() ? shortVersion(wanted) : std::string{};

    std::error_code ec;
    std::vector<fs::path> files;
    // Older starter INIs explicitly set ImagesPath to kiki/images.
    // Search both standard locations together so exact names beat nearby versions.
    const auto scan = [&](const fs::path &folder) -> fs::path {
        ec.clear();
        for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
            const auto &file = it->path();
            const auto ext = file.extension().u8string();
            if (lower({ext.begin(), ext.end()}) != ".zip" || !it->is_regular_file(ec)) continue;
            const auto bytes = file.stem().u8string();
            const auto stem = lower({bytes.begin(), bytes.end()});
            if (!wanted.empty() && stem == wanted) return file;
            // Scripts can refer to an older revision of the same ZIP prefix.
            // This compares two filenames and assigns no title to the prefix.
            if (!shortHint.empty() && !shortVersion(stem).empty() &&
                wanted.substr(0, wanted.find('_')) != stem.substr(0, stem.find('_'))) continue;
            files.push_back(file);
        }
        return {};
    };
    if (auto exact = scan(root); !exact.empty()) return exact;
    if (!table.empty() && root.lexically_normal() == (table / "kiki" / "images").lexically_normal()) {
        const auto roms = table / "pinmame" / "roms";
        if (!fs::equivalent(root, roms, ec)) {
            if (auto exact = scan(roms); !exact.empty()) return exact;
        }
    }
    if (title.empty()) return files.size() == 1 ? files.front() : fs::path{};

    fs::path best;
    unsigned distance = ~0u;
    bool ambiguous = false;
    for (const auto &file : files) {
        const auto bytes = file.stem().u8string();
        const auto stem = lower({bytes.begin(), bytes.end()});
        std::string game, revision;
        if (parseRomName(stem, &named)) {
            game = named.profileGame;
            revision = named.version;
        } else {
            // A remembered cabinet is enough for folder lookup, even if
            // the player chose another execution profile for that ZIP.
            auto match = RomAssociation(file).detected;
            if (match.empty()) match = identify(file);
            const auto sep = match.find('/');
            if (sep == std::string::npos) continue;
            game = lower(match.substr(0, sep));
            revision = shortVersion(stem);
            if (revision.empty()) revision = match.substr(sep + 1);
        }
        if (game != title) continue;
        const auto candidate = versionNumber(revision);
        const auto diff = version > candidate ? version - candidate : candidate - version;
        if (best.empty() || diff < distance) {
            best = file;
            distance = diff;
            ambiguous = false;
        } else if (diff == distance) {
            ambiguous = true;
        }
    }
    return ambiguous ? fs::path{} : best;
}

}} // namespace kiki::spike2
