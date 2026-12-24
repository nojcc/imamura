// Finds the textures in the game's files. docs/textures.md describes where they are.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "imamura/texture.h"

namespace Assets {

struct Texture {
    // The names that lead to it, with a slash between them: of the file in an archive, then its own. Empty when it has
    // none.
    std::string name;
    Imamura::TextureFormat format;
    int width;
    int height;
    int levels;         // the texture itself and the smaller ones after it, each half as wide and as high
    std::size_t offset; // of its pixels, from the start of the file
    std::size_t size;   // of all levels
};

// Whether a file that starts so has a format that can hold textures. 4 bytes are enough.
bool CanHoldTextures(std::string_view start);

// Lists the textures in a file, which must not be packed. A file of a format that holds none has an empty list. Returns
// why it failed, or an empty string. Every texture listed is inside the file and can be decoded.
std::string ListTextures(std::string_view data, std::vector<Texture>& textures);

// Decodes a level of a texture of the file, 0 for the largest, into 4 bytes a pixel. Its sides are those of the texture
// divided by 2 for each level.
std::vector<unsigned char> DecodeLevel(std::string_view data, const Texture& texture, int level);

} // namespace Assets
