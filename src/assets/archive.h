// Reads and writes the game's archives, which start with GAR\2.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace Assets {

struct Archive {
    struct Type {
        std::string name;
        std::vector<unsigned> files; // indices into Archive::files, in the order the game counts them
    };
    struct File {
        std::string name;
        std::string path; // the name with its extension
        std::string data;
    };
    std::vector<Type> types;
    std::vector<File> files;
};

bool IsArchive(std::string_view data);

// Returns why it failed, or an empty string.
std::string ReadArchive(std::string_view data, Archive& archive);

// Lays everything out as the game's own archives are, so one that was read is written with the same bytes.
std::string WriteArchive(const Archive& archive);

} // namespace Assets
