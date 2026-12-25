// Reads and writes the game's archives, which start with GAR\2.
#pragma once

#include <cstddef>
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
        std::size_t offset = 0; // of the data in the archive it was read from; WriteArchive does not use it
    };
    std::vector<Type> types;
    std::vector<File> files;
};

bool IsArchive(std::string_view data);

// Returns why it failed, or an empty string.
std::string ReadArchive(std::string_view data, Archive& archive);

// One of the files of a type, by the number the game knows it by. Null when there is none
const Archive::File* FindFile(const Archive& archive, std::string_view type, std::size_t number);

// Lays everything out as the game's own archives are, so one that was read is written with the same bytes.
std::string WriteArchive(const Archive& archive);

} // namespace Assets
