// Unpacks the game's compressed files, which start with LzS\1.
#pragma once

#include <string>
#include <string_view>

namespace Assets {

bool IsPacked(std::string_view data);

// Returns why it failed, or an empty string.
std::string Unpack(std::string_view data, std::string& result);

} // namespace Assets
