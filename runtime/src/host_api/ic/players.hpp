#pragma once
#include <filesystem>
#include <string>

namespace kiki::ic {
#ifdef _WIN32
std::filesystem::path windowsPlayerFile(const std::filesystem::path &shared);
#endif

// Local roster operations share the same schema and reference resolution as
// game scans. No caller needs to open or reconstruct the player JSON.
enum class PlayerAction { List, Create, Edit, Remove, Select };
bool localPlayers(PlayerAction, const std::string &request, std::string &rows, std::string &active);
}
