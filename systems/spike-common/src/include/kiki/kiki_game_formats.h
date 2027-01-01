#pragma once
#include "kiki_runtime.h"

/* Optional runtime extension. A missing symbol means no advertised ROM-set
 * support. Hosts must query the format instead of inferring it from the ABI. */
#define KIKI_GAME_FORMAT_EXTRACTED (1u << 0)
#define KIKI_GAME_FORMAT_ROM_SET (1u << 1)
#ifdef __cplusplus
extern "C" {
#endif
KIKI_API uint32_t KIKI_CALL kiki_runtime_game_formats(uint32_t platform);
#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>

namespace kiki { namespace spike2 {

// Derived from the linked profile.conf files. A cabinet can have several
// releases, but only one game directory and one installation ID.
struct Machine {
    const char *directory;
    const char *game;
    const char *latest;
    std::initializer_list<const char *> profiles;
};

inline constexpr Machine machines[] = {
#include <kiki_spike2_machines.inc>
};

inline const Machine *machineFor(std::string_view id) {
    for (const auto &m : machines)
        if (id == m.directory || id == m.game) return &m;
    return nullptr;
}

inline std::string lower(std::string text) {
    for (char &c : text) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return text;
}

inline std::string baseName(const std::string &path) {
    const auto start = path.find_last_of("/\\");
    std::string base = lower(path.substr(start == std::string::npos ? 0 : start + 1));
    if (base.size() > 4 && base.compare(base.size() - 4, 4, ".zip") == 0)
        base.resize(base.size() - 4);
    return base;
}

inline unsigned versionNumber(const std::string &value) {
    unsigned number = 0, field = 0;
    for (char c : value) {
        if (c == '.') { number = number * 100 + field; field = 0; }
        else if (c >= '0' && c <= '9') field = field * 10 + (c - '0');
        else break;
    }
    return number * 100 + field;
}

inline bool validVersion(std::string_view version) {
    const auto first = version.find('.');
    const auto last = version.rfind('.');
    return first != last && first && first + 1 < last && last + 1 < version.size() &&
        version.find_first_not_of("0123456789.") == std::string_view::npos &&
        version.find('.', first + 1) == last;
}

struct SetName {
    std::string set, gameDirectory, version, profileGame;
};

// Only a profile ID or its installation directory names a machine. A
// short ZIP prefix is opaque, even when it resembles a known title.
inline bool parseRomName(const std::string &stem, SetName *name) {
    const auto dash = stem.find('-');
    if (!name || dash == std::string::npos) return false;
    const auto *machine = machineFor(lower(stem.substr(0, dash)));
    if (!machine) return false;
    const auto end = stem.find_first_not_of("0123456789.", dash + 1);
    const auto version = stem.substr(dash + 1, end - dash - 1);
    if (!validVersion(version)) return false;
    *name = {lower(stem.substr(0, end)), machine->directory, version, machine->game};
    return true;
}

// VPMU uses _Mmm[p] with optional variant and edition letters. The digits
// can distinguish revisions of a cabinet identified from the executable.
inline std::string shortVersion(const std::string &stem) {
    for (auto pos = stem.find('_'); pos != std::string::npos; pos = stem.find('_', pos + 1)) {
        const auto start = pos + 1;
        auto at = start;
        while (at < stem.size() && stem[at] >= '0' && stem[at] <= '9') ++at;
        if (at - start < 3) continue;
        const auto digits = stem.substr(start, at - start);
        if (stem[at] == 'c') ++at;
        if (stem[at] == 'h' || stem[at] == 'e') ++at;
        if (stem[at] == 'c') ++at;
        if (at < stem.size() && (at + 1 == stem.size() ||
            (stem[at] != '_' && stem[at] != '-' && stem[at] != ' '))) continue;
        return digits.substr(0, 1) + "." + digits.substr(1, 2) + "." +
               (digits.size() > 3 ? digits.substr(3) : "0");
    }
    return {};
}

inline std::string versionHint(const std::string &stem) {
    SetName named;
    return parseRomName(stem, &named) ? named.version : shortVersion(stem);
}

// A freely renamed set can still identify its cabinet. Read the ELF section
// table and a bounded prefix of the game's read-only strings. This is a hint,
// not a required signature. Large embedded videos and assets are never read.
template<class Read>
inline const Machine *gameMachine(Read read) {
    unsigned char elf[52], sh[40];
    const auto word = [](const unsigned char *p) {
        return unsigned(p[0]) | (unsigned(p[1]) << 8) |
               (unsigned(p[2]) << 16) | (unsigned(p[3]) << 24);
    };
    if (!read(0, elf, sizeof(elf)) || word(elf) != 0x464c457fu ||
        elf[4] != 1 || elf[5] != 1 || elf[46] != sizeof(sh)) return {};
    const unsigned count = elf[48] + (elf[49] << 8);
    const unsigned strings = elf[50] + (elf[51] << 8);
    const auto sections = static_cast<unsigned long long>(word(elf + 32));
    if (!count || count > 256 || strings >= count ||
        !read(sections + strings * sizeof(sh), sh, sizeof(sh))) return {};
    const unsigned length = word(sh + 20);
    if (length > 65536) return {};
    std::string names(length, '\0');
    if (!length || !read(word(sh + 16), &names[0], length)) return {};
    const auto name = names.find(".rodata\0", 0, 8);
    if (name == std::string::npos) return {};
    for (unsigned i = 0; i < count; ++i) {
        if (!read(sections + i * sizeof(sh), sh, sizeof(sh))) break;
        if (word(sh) != name) continue;
        // Some games put the cabinet string late in .rodata. Look further
        // only on a miss, with enough overlap for a name across the boundary.
        constexpr unsigned chunk = 512 * 1024;
        const unsigned length = word(sh + 20);
        const auto start = static_cast<unsigned long long>(word(sh + 16));
        for (unsigned offset = 0; offset < length && offset < 2 * chunk; offset += chunk) {
            const unsigned overlap = offset ? 64 : 0;
            const unsigned bytes = length - offset < chunk ? length - offset : chunk;
            std::string data(bytes + overlap, '\0');
            if (!read(start + offset - overlap, &data[0], data.size())) break;
            // Search for the name first. NUL padding is common enough to
            // make looking for a leading NUL expensive in modified ROMs.
            const auto findDirectory = [&](bool allowSuffix) -> const Machine * {
                const Machine *suffix = nullptr;
                for (const auto &m : machines) {
                    const auto needleSize = std::string_view(m.directory).size() + 1; // include the NUL
                    std::size_t at = 0;
                    while ((at = data.find(m.directory, at, needleSize)) != std::string::npos) {
                        if (at == 0 ? offset == 0 : data[at - 1] == '\0') return &m;
                        // A compiler may merge the string into "prefix_directory".
                        if (allowSuffix && !suffix && at && data[at - 1] == '_') suffix = &m;
                        ++at;
                    }
                }
                return suffix;
            };
            if (const auto *m = findDirectory(true)) return m;
            data = lower(std::move(data));
            if (const auto *m = findDirectory(false)) return m;
        }
        break;
    }
    return nullptr;
}

}} // namespace kiki::spike2
#endif
