#pragma once
#include <string>

namespace kiki::ic {
// Local roster operations share the same schema and reference resolution as
// game scans. No caller needs to open or reconstruct the player JSON.
enum class PlayerAction { List, Create, Edit, Remove, Select };
bool localPlayers(PlayerAction, const std::string &request, std::string &rows, std::string &active);
}
