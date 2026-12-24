// The textures in all files of a folder.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "assets/textures.h"

namespace Textures {

class Collection {
  public:
    struct File {
        std::string path; // from the folder, with slashes
        int first;        // its first texture
        int count;
    };
    struct Entry {
        int file;
        Assets::Texture texture;
    };

    // Lists the textures of every file in the folder and the ones below it, in the order of their paths. Files without
    // textures are left out. So are damaged ones, which are named on the error output.
    explicit Collection(const std::filesystem::path& folder);

    int GetCount() const { return static_cast<int>(entries.size()); }
    const Entry& Get(int index) const { return entries[index]; }
    const File& GetFile(int index) const { return files[index]; }
    int GetFileCount() const { return static_cast<int>(files.size()); }

    // The path of the file and the names that lead to the texture in it, with a slash between them.
    std::string GetName(int index) const;

    // The first texture with that text in its name, or -1.
    int Find(const std::string& text) const;

    // A level of a texture, 4 bytes a pixel. Empty when the file has changed since. Keeps the last file it read.
    std::vector<unsigned char> Decode(int index, int level);

  private:
    std::filesystem::path folder;
    std::vector<File> files;
    std::vector<Entry> entries;
    int loadedFile = -1;
    std::string data;
};

} // namespace Textures
