#include <kiki/kiki_game_formats.h>
#include <cstdio>
#include <cstring>

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "failed at line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)

int main()
{
    using namespace kiki::spike2;
    for (const auto &title : kTitleStems) {
        std::string set;
        SetName name;
        CHECK(setNameForGame(title.gameDirectory, "1.25.3", &set));
        CHECK(parseSetName(set + "_alternate", &name));
        CHECK(name.gameDirectory == title.gameDirectory && name.version == "1.25.3");
    }
    SetName name;
    CHECK(parseSetName(baseName("C:\\roms\\Stle_113h_Cab.ZIP"), &name));
    CHECK(name.gameDirectory == "stranger_things_le" && name.version == "1.13.0");
    CHECK(parseSetName("uxm_098ch", &name) && name.gameDirectory == "uncanny_xmen_le");
    CHECK(parseSetName("uxm_098c", &name) && name.gameDirectory == "uncanny_xmen_pro");
    CHECK(parseSetName("aero_199", &name) && name.profileGame == "aerosmith_pro");
    CHECK(!parseSetName("something_else", &name));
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
    CHECK(gameDirectory(read) == "deadpool_le");
    elf[32] = 254;
    CHECK(gameDirectory(read).empty());
    return 0;
}
