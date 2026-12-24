#include "viewer/collection.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <system_error>

namespace Textures {
namespace {

namespace fs = std::filesystem;

std::string ToText(const fs::path& path) {
    const std::u8string text = path.generic_u8string();
    return {text.begin(), text.end()};
}

fs::path ToPath(const std::string& text) {
    return std::u8string(text.begin(), text.end());
}

// Empty when the file cannot be read. A file that cannot hold textures is not read to its end.
std::string ReadFile(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::string data(4, '\0');
    if (!file.read(data.data(), 4) || !Assets::CanHoldTextures(data)) {
        return "";
    }
    data.append(std::istreambuf_iterator<char>(file), {});
    return data;
}

} // namespace

Collection::Collection(const fs::path& folder) : folder(folder) {
    std::vector<std::string> paths;
    std::error_code error;
    for (fs::recursive_directory_iterator entry(folder, error), end; !error && entry != end; entry.increment(error)) {
        if (entry->is_regular_file(error)) {
            paths.push_back(ToText(entry->path().lexically_relative(folder)));
        }
    }
    std::ranges::sort(paths);

    std::vector<Assets::Texture> textures;
    for (const std::string& path : paths) {
        const std::string content = ReadFile(folder / ToPath(path));
        if (const std::string reason = Assets::ListTextures(content, textures); !reason.empty()) {
            std::fprintf(stderr, "%s is left out: %s\n", path.c_str(), reason.c_str());
        }
        if (textures.empty()) {
            continue;
        }
        files.push_back({path, GetCount(), static_cast<int>(textures.size())});
        for (Assets::Texture& texture : textures) {
            entries.push_back({GetFileCount() - 1, std::move(texture)});
        }
    }
}

std::string Collection::GetName(int index) const {
    const Entry& entry = entries[index];
    return files[entry.file].path + (entry.texture.name.empty() ? "" : "/") + entry.texture.name;
}

int Collection::Find(const std::string& text) const {
    for (int i = 0; i < GetCount(); i++) {
        if (GetName(i).find(text) != std::string::npos) {
            return i;
        }
    }
    return -1;
}

std::vector<unsigned char> Collection::Decode(int index, int level) {
    const Entry& entry = entries[index];
    if (loadedFile != entry.file) {
        data = ReadFile(folder / ToPath(files[entry.file].path));
        loadedFile = entry.file;
    }
    return Assets::DecodeLevel(data, entry.texture, level);
}

} // namespace Textures
