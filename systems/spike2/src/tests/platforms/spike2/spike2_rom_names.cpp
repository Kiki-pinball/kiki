#include <kiki/kiki_game_formats.h>
#include <cstdio>
#include <cstring>

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "failed at line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)

int main()
{
    using namespace kiki::spike2;
    SetName name;
    for (const auto &m : machines) {
        const auto stem = std::string(m.game) + "-" + m.latest;
        CHECK(parseRomName(stem, &name));
        CHECK(name.gameDirectory == m.directory && name.version == m.latest &&
              name.profileGame == m.game && name.set == stem);
        CHECK(parseRomName(std::string(m.directory) + "-1.25.3_alternate", &name));
        CHECK(name.gameDirectory == m.directory && name.version == "1.25.3");
    }
    CHECK(!parseRomName("stle_113h", &name));
    CHECK(!parseRomName("deadpool_le_113h", &name));
    CHECK(versionHint(baseName("C:\\roms\\Arbitrary_113h_Cab.ZIP")) == "1.13.0");
    CHECK(versionHint("anything_098ch") == "0.98.0");
    CHECK(versionHint("custom_098c") == "0.98.0");
    CHECK(versionHint("renamed_zip_1993e") == "1.99.3");
    CHECK(versionHint("prefix_113hmod").empty() && versionHint("prefix_113h_").empty());
    CHECK(versionHint("no-version-here").empty());
    CHECK(parseRomName("BATMAN_66-1.14.0_remix", &name));
    CHECK(name.profileGame == "batman_66" && name.gameDirectory == "batman" && name.version == "1.14.0");
    CHECK(parseRomName("turtles_le-1.40.0", &name) && name.profileGame == "tmnt_le");
    CHECK(!parseRomName("unknown-1.14.0", &name));

    // Synthetic ELF32 with a directory string and no usable filename.
    unsigned char elf[1024]{};
    std::memcpy(elf, "\177ELF\1\1", 6);
    elf[32] = 64;
    elf[46] = 40;
    elf[48] = 3;
    elf[50] = 1;
    elf[104 + 16] = 200;
    elf[104 + 20] = 16;
    std::memcpy(elf + 201, ".rodata", 8);
    elf[144] = 1;
    elf[144 + 16] = 240;
    elf[144 + 20] = 64;
    std::memcpy(elf + 241, "deadpool_le", 12);
    const auto read = [&](size_t at, void *out, size_t size) {
        if (at > sizeof(elf) || size > sizeof(elf) - at) return false;
        std::memcpy(out, elf + at, size);
        return true;
    };
    CHECK(gameMachine(read) == machineFor("deadpool_le"));
    std::memcpy(elf + 241, "prefix_guardians", 17);
    CHECK(gameMachine(read) == machineFor("guardians_pro"));
    std::memcpy(elf + 241, "xxxxxx_guardians_le", 20);
    CHECK(gameMachine(read) == machineFor("guardians_le"));
    elf[32] = 254;
    CHECK(!gameMachine(read));
    return 0;
}
