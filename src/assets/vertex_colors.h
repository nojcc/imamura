// Reads the colours that a model's vertices get instead of their own, which start with "colb". Only the sky has some.
#pragma once

#include <string>
#include <string_view>

namespace Assets {

// Gives 4 bytes for each vertex, as the model has them. Returns why it failed, or an empty string.
std::string ReadVertexColors(std::string_view data, std::string_view& colors);

} // namespace Assets
