#include "imamura/file.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include <SDL3/SDL_iostream.h>

namespace fs = std::filesystem;

namespace Imamura {

struct File {
    std::unique_ptr<SDL_IOStream, decltype(&SDL_CloseIO)> stream;
    long long size;
};

namespace {

struct Place {
    fs::path folder;                   // ends in a separator
    std::map<std::string, bool> names; // of everything in it, from its first slash on, and whether that is a folder
};

std::map<std::string, Place, std::less<>>& GetPlaces() {
    static std::map<std::string, Place, std::less<>> places;
    return places;
}

fs::path ToPath(std::string_view utf8) {
    return fs::path(std::u8string(utf8.begin(), utf8.end()));
}

std::string ToUtf8(const fs::path& path) {
    const std::u8string text = path.generic_u8string();
    return std::string(text.begin(), text.end());
}

// Whether a link has led back to one of the folders on the way, so that following it would never end. The systems
// differ in what they do then: some report an error, and others leave the rest out.
bool IsCircle(const fs::path& folder, const fs::path& start) {
    std::error_code error;
    for (fs::path parent = folder; parent != start;) {
        parent = parent.parent_path();
        if (fs::equivalent(folder, parent, error)) {
            return true;
        }
    }
    return false;
}

} // namespace

bool MountFolder(const char* place, const char* folder) {
    const std::string_view name = place;
    if (name.empty() || name.find_first_of(":/") != std::string_view::npos) {
        return false;
    }
    Place mounted{ToPath(folder) / "", {{"/", true}}};
    const fs::path first = mounted.folder.parent_path();
    const std::size_t start = ToUtf8(mounted.folder).size() - 1;
    std::error_code error;
    fs::recursive_directory_iterator entry(mounted.folder, fs::directory_options::follow_directory_symlink, error);
    for (; !error && entry != end(entry); entry.increment(error)) {
        std::error_code isGone; // a link to nothing, which is listed like a file and cannot be opened
        const bool isFolder = entry->is_directory(isGone);
        if (isFolder && IsCircle(entry->path(), first)) {
            return false;
        }
        mounted.names.emplace(ToUtf8(entry->path()).substr(start), isFolder);
    }
    if (error) {
        return false;
    }
    GetPlaces().insert_or_assign(std::string(name), std::move(mounted));
    return true;
}

void UnmountFolder(const char* place) {
    GetPlaces().erase(place);
}

bool IsMounted(const char* place) {
    return GetPlaces().contains(place);
}

OpenResult OpenFile(const char* name, File** file) {
    const std::string_view text = name;
    const std::size_t colon = text.find(':');
    const auto place = GetPlaces().find(text.substr(0, colon));
    if (colon == std::string_view::npos || place == GetPlaces().end()) {
        return kNotMounted;
    }
    std::string path(text.substr(colon + 1));
    path.erase(std::unique(path.begin(), path.end(), [](char a, char b) { return a == '/' && b == '/'; }), path.end());
    const auto found = place->second.names.find(path);
    if (found == place->second.names.end()) {
        return kNotFound;
    }
    if (found->second) {
        return kIsFolder;
    }
    const std::string full = ToUtf8(place->second.folder / ToPath(path.substr(1)));
    File opened{{SDL_IOFromFile(full.c_str(), "rb"), SDL_CloseIO}, 0};
    opened.size = opened.stream ? SDL_GetIOSize(opened.stream.get()) : -1;
    if (opened.size < 0) {
        return kNotFound;
    }
    *file = new File(std::move(opened));
    return kOpened;
}

void CloseFile(File* file) {
    delete file;
}

long long GetFileSize(const File* file) {
    return file->size;
}

long long ReadFile(File* file, long long offset, void* buffer, long long size) {
    if (offset < 0 || offset >= file->size || size <= 0) {
        return 0;
    }
    const std::size_t count = static_cast<std::size_t>(std::min(size, file->size - offset));
    SDL_IOStream* stream = file->stream.get();
    const bool isRead = SDL_SeekIO(stream, offset, SDL_IO_SEEK_SET) == offset &&
                        SDL_ReadIO(stream, buffer, count) == count;
    return isRead ? static_cast<long long>(count) : -1;
}

} // namespace Imamura
