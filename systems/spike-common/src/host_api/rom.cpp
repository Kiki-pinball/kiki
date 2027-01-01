#include "api/kiki_runtime_profile.h"
#include "include/kiki/kiki_game_formats.h"
extern "C" {
#include "host/host_archive.h"
}
#include <cstring>
#include <memory>

namespace {
using namespace kiki::spike2;

struct Hint {
    std::string title, version;
};

Hint identify(const std::string &text)
{
    SetName name;
    if (parseRomName(text, &name)) return {name.gameDirectory, name.version};
    // An extracted game id or an older installation name can also be a hint.
    auto slash = text.find('/');
    if (slash != std::string::npos && text.find('/', slash + 1) == std::string::npos &&
        text.find('\\') == std::string::npos && text.find(':') == std::string::npos)
        return {lower(text.substr(0, slash)), text.substr(slash + 1)};
    auto base = lower(text);
    auto dash = base.find('-');
    return {base.substr(0, dash), dash == std::string::npos ? "" : base.substr(dash + 1)};
}

bool matches(const machine_profile_t *p, const Hint &hint)
{
    return !hint.title.empty() && (hint.title == p->game_dir_name || hint.title == lower(p->game_id));
}

const machine_profile_t *nearest(const Hint &hint, bool exact)
{
    if (hint.title.empty()) return nullptr;
    unsigned target = versionNumber(hint.version);
    const machine_profile_t *best = nullptr;
    unsigned bestDistance = ~0u, bestVersion = 0;
    for (size_t i = 0; i < shim_machine_profile_count(); ++i) {
        const auto *p = shim_machine_profile_at(i);
        if (!p || !p->patches || !p->game_dir_name ||
            kiki_runtime_profile_platform(p) != KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF ||
            !matches(p, hint)) continue;
        unsigned v = versionNumber(p->game_version);
        if (!hint.version.empty() && v == target) return p;
        if (exact) continue;
        unsigned distance = hint.version.empty() ? 0 : (v > target ? v - target : target - v);
        if (!best || distance < bestDistance || (distance == bestDistance && v > bestVersion)) {
            best = p;
            bestDistance = distance;
            bestVersion = v;
        }
    }
    return best;
}

// Filename hints handle the usual case without reading a byte of the set.
// For renamed images use a few existing display/startup landmarks. Nothing
// here is an acceptance check: modified words simply contribute no evidence.
const machine_profile_t *fromImage(const char *path, const Hint &named, const Hint &hint)
{
    kiki_host_archive_t *archive = nullptr;
    if (kiki_host_archive_open(path, &archive)) return nullptr;
    std::unique_ptr<kiki_host_archive_t, decltype(&kiki_host_archive_close)>
        owner(archive, kiki_host_archive_close);
    const auto *game = kiki_host_archive_lookup(archive, "game");
    if (!game || game->kind != KIKI_HOST_ARCHIVE_FILE) return nullptr;
    const auto read = [&](uint64_t offset, void *out, size_t bytes) {
        size_t count = 0;
        return offset <= game->size && bytes <= game->size - offset &&
            !kiki_host_archive_read(archive, game, offset, out, bytes, &count) && count == bytes;
    };
    unsigned char head[512];
    if (!read(0, head, sizeof(head)) || std::memcmp(head, "\177ELF\1\1", 6) || head[18] != 40)
        return nullptr;
    const auto word = [](const unsigned char *p) {
        return unsigned(p[0]) | (unsigned(p[1]) << 8) |
               (unsigned(p[2]) << 16) | (unsigned(p[3]) << 24);
    };
    const unsigned count = head[44] | (unsigned(head[45]) << 8);
    unsigned base = 0, extent = 0;
    size_t ph = word(head + 28);
    for (unsigned i = 0; i < count && ph <= sizeof(head) - 32; ++i, ph += 32) {
        if (word(head + ph) == 1 && word(head + ph + 4) == 0 && (word(head + ph + 24) & 1)) {
            base = word(head + ph + 8);
            extent = word(head + ph + 16);
            break;
        }
    }
    const auto at = [&](uintptr_t addr, uint32_t expected) {
        unsigned char value[4];
        return expected && addr >= base && addr - base < extent &&
            read(addr - base, value, sizeof(value)) && word(value) == expected;
    };
    const machine_profile_t *best = nullptr;
    unsigned bestScore = 0;
    for (size_t i = 0; extent && i < shim_machine_profile_count(); ++i) {
        const auto *p = shim_machine_profile_at(i);
        if (!p || !p->patches || !p->startup ||
            kiki_runtime_profile_platform(p) != KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF) continue;
        const auto &s = *p->startup;
        unsigned score = at(s.root_entry_va, s.root_entry_instruction) +
                         at(s.root_continuation_va, s.root_continuation_instruction);
        if (!score) continue;
        score += at(s.node_initialization_entry_va, s.node_initialization_entry_instruction) +
                 at(s.initialization_entry_va, s.initialization_entry_instruction);
        if (score >= 2 && (score > bestScore ||
            (score == bestScore && (matches(p, named) || matches(p, hint))))) {
            best = p;
            bestScore = score;
        }
    }
    if (best) return best;
    const auto directory = gameDirectory(read);
    if (directory.empty()) return nullptr;
    return nearest({directory, named.version.empty() ? hint.version : named.version}, false);
}
}

extern "C" const machine_profile_t *kiki_spike2_rom_profile(const char *path, const char *hint)
{
    if (!path || !*path) return nullptr;
    try {
        auto named = identify(baseName(path));
        if (auto *p = nearest(named, true)) return p;
        auto suggested = identify(hint ? hint : "");
        if (auto *p = fromImage(path, named, suggested)) return p;
        if (auto *p = nearest(named, false)) return p;
        return nearest(suggested, false);
    } catch (...) {
        return nullptr;
    }
}
