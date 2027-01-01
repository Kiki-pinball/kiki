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
#include <string>
#include <utility>

// Shared by the engine, VPX and both installers. These are spelling
// conventions for game directories, never a list of allowed ROMs.
namespace kiki { namespace spike2 {
struct TitleStem {
    const char *gameDirectory;
    const char *stem;
    const char *modelSuffix;
    const char *profileGame = nullptr;
};

// PinMAME stems are independent of release numbers and executable contents.
static constexpr TitleStem kTitleStems[] = {
    {"aerosmith", "aero", "", "aerosmith_pro"},
    {"aerosmith_le", "aero", "h"},
    {"avengers_infinity_le", "aiq", "h"},
    {"avengers_infinity_pro", "aiq", ""},
    {"batman", "bm66", "h", "batman_66"},
    {"beatles", "beatles", "h", "beatles_diamond"},
    {"deadpool_le", "dpool", "h"},
    {"deadpool_pro", "dpool", ""},
    {"dungeons_and_dragons_le", "dnd", "h"},
    {"dungeons_and_dragons_pro", "dnd", ""},
    {"elvira3", "ehoh", "h"},
    {"foo_fighters_le", "ff", "h"},
    {"foo_fighters_pro", "ff", ""},
    {"godzilla_le", "godzilla", "h"},
    {"godzilla_pro", "godzilla", ""},
    {"guardians", "gotg", "", "guardians_pro"},
    {"guardians_le", "gotg", "h"},
    {"iron_maiden_le", "iron", "h"},
    {"iron_maiden_pro", "iron", ""},
    {"james_bond_60th_le", "jb60", "h"},
    {"james_bond_le", "jb007", "h"},
    {"james_bond_pro", "jb007", ""},
    {"jaws_le", "jaws", "h"},
    {"jaws_pro", "jaws", ""},
    {"john_wick_le", "jw", "h"},
    {"john_wick_pro", "jw", ""},
    {"jurassic_park_le", "jpark", "h"},
    {"jurassic_park_pro", "jpark", ""},
    {"jurassic_park_the_pin", "jpark", "e"},
    {"king_kong_le", "kkong", "h"},
    {"king_kong_pro", "kkong", ""},
    {"led_zeppelin_le", "lz", "h"},
    {"led_zeppelin_pro", "lz", ""},
    {"mando_le", "mando", "h", "mandalorian_le"},
    {"mando_pro", "mando", "", "mandalorian_pro"},
    {"metallica_spike", "mtlr", "h", "metallica_remastered_le"},
    {"munsters_le", "munsters", "h"},
    {"munsters_pro", "munsters", ""},
    {"rush_le", "rush", "h"},
    {"rush_pro", "rush", ""},
    {"star_wars_elg", "swars", "e", "star_wars_elg"},
    {"star_wars_le", "swars", "h"},
    {"star_wars_pro", "swars", ""},
    {"stranger_things", "stp", "", "stranger_things_pro"},
    {"stranger_things_le", "stle", "h"},
    {"sword_of_rage_le", "bksor", "h"},
    {"sword_of_rage_pro", "bksor", ""},
    {"turtles_le", "tmnt", "h", "tmnt_le"},
    {"turtles_pro", "tmnt", "", "tmnt_pro"},
    {"uncanny_xmen_le", "uxm", "h"},
    {"uncanny_xmen_pro", "uxm", ""},
    {"venom_le", "venom", "h"},
    {"venom_pro", "venom", ""},
#ifdef KIKI_ROM_SET_CATALOG
#include KIKI_ROM_SET_CATALOG
#endif
#ifdef KIKI_ROM_SET_TEST_FIXTURES
    {"sample_le", "sample", "h"},
#endif
};

inline bool allDigits(const std::string &text) {
    if (text.empty()) return false;
    for (const char c : text)
        if (c < '0' || c > '9') return false;
    return true;
}

// M.mm.p becomes M, mm padded to two digits, and p only when it is not 0.
inline bool versionDigits(const std::string &version, std::string *digits) {
    const auto first = version.find('.');
    const auto second = first == std::string::npos
        ? std::string::npos : version.find('.', first + 1);
    if (second == std::string::npos ||
        version.find('.', second + 1) != std::string::npos)
        return false;
    const std::string major = version.substr(0, first);
    const std::string minor = version.substr(first + 1, second - first - 1);
    const std::string patch = version.substr(second + 1);
    if (!allDigits(major) || !allDigits(minor) || !allDigits(patch) ||
        minor.size() > 2)
        return false;
    *digits = major + (minor.size() == 1 ? "0" : "") + minor;
    if (patch.find_first_not_of('0') != std::string::npos) *digits += patch;
    return true;
}


inline bool setNameForGame(const std::string &gameDirectory,
                    const std::string &version, std::string *set) {
    std::string digits;
    if (!set || !versionDigits(version, &digits)) return false;
    for (const TitleStem &title : kTitleStems)
        if (gameDirectory == title.gameDirectory) {
            *set = std::string(title.stem) + "_" + digits + title.modelSuffix;
            return true;
        }
    return false;
}

struct SetName {
    std::string set, gameDirectory, version, profileGame;
};

inline std::string lower(std::string text) {
    for (char &c : text) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return text;
}

inline bool parseSetName(std::string set, SetName *name) {
    if (!name) return false;
    set = lower(std::move(set));
    const auto prefix = set.find('_');
    if (prefix == std::string::npos) return false;
    for (const auto &title : kTitleStems) {
        if (set.compare(0, prefix, title.stem)) continue;
        const auto first = prefix + 1;
        const auto end = set.find_first_not_of("0123456789", first);
        const auto digits = set.substr(first, end - first);
        if (digits.size() < 3) continue;
        // Some revisions mark a code variant with c, before or after h.
        auto at = first + digits.size();
        if (set[at] == 'c') ++at;
        std::string model;
        if (set[at] == 'h' || set[at] == 'e') model = set[at++];
        if (set[at] == 'c') ++at;
        if (model != title.modelSuffix || (at < set.size() &&
            (at + 1 == set.size() || (set[at] != '_' && set[at] != '-' && set[at] != ' ')))) continue;
        *name = {set.substr(0, at), title.gameDirectory,
                 digits.substr(0, 1) + "." + digits.substr(1, 2) + "." +
                     (digits.size() > 3 ? digits.substr(3) : "0"),
                 title.profileGame ? title.profileGame : title.gameDirectory};
        return true;
    }
    return false;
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

inline std::string baseName(const std::string &path) {
    const auto start = path.find_last_of("/\\");
    std::string base = lower(path.substr(start == std::string::npos ? 0 : start + 1));
    if (base.size() > 4 && base.compare(base.size() - 4, 4, ".zip") == 0)
        base.resize(base.size() - 4);
    return base;
}

// A compact set may still have its original Kiki installation filename.
inline bool parseRomName(const std::string &stem, SetName *name) {
    if (!name) return false;
    if (parseSetName(stem, name)) return true;
    const auto dash = stem.find('-');
    if (dash == std::string::npos) return false;
    const auto end = stem.find_first_not_of("0123456789.", dash + 1);
    const auto version = stem.substr(dash + 1, end - dash - 1);
    std::string digits;
    if (!versionDigits(version, &digits)) return false;
    const auto id = lower(stem.substr(0, dash));
    for (const auto &title : kTitleStems) {
        const auto profile = title.profileGame ? title.profileGame : title.gameDirectory;
        if (id == profile || id == title.gameDirectory) {
            *name = {lower(stem.substr(0, end)), title.gameDirectory, version, profile};
            return true;
        }
    }
    return false;
}

// A freely renamed set can still identify its cabinet. Read the ELF section
// table and a bounded prefix of the game's read-only strings. This is a hint,
// not a required signature. Large embedded videos and assets are never read.
template<class Read>
inline std::string gameDirectory(Read read) {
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
        unsigned bytes = word(sh + 20);
        if (bytes > 512 * 1024) bytes = 512 * 1024;
        std::string data(bytes, '\0');
        if (!bytes || !read(word(sh + 16), &data[0], bytes)) break;
        // Prefer the board's own lowercase directory to a display title.
        for (int pass = 0; pass < 2; ++pass) {
            if (pass) data = lower(std::move(data));
            for (const auto &title : kTitleStems) {
                const std::string token = '\0' + std::string(title.gameDirectory) + '\0';
                if (data.find(token) != std::string::npos) return title.gameDirectory;
            }
        }
        break;
    }
    return {};
}

}} // namespace kiki::spike2
#endif
