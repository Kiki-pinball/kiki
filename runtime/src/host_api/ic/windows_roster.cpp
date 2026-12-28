#include "players.hpp"

namespace kiki::ic {
// The cabinet connection is shared. Each Windows host has its own local roster.
std::filesystem::path windowsPlayerFile(const std::filesystem::path &shared) {
    const auto data = shared.parent_path().parent_path();
#ifdef KIKI_IC_MEMBERS_STORE
    const auto edition = data.parent_path() / L"Kiki Private";
#else
    const auto &edition = data;
#endif
    return edition / "KikiData" / "config" / "insider-connected-players.json";
}
}
