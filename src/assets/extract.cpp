#include "assets/extract.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <vector>

#include "assets/compression.h"
#include "imamura/storage.h"

namespace fs = std::filesystem;

namespace Assets {
namespace {

// The first line of manifest.txt. The number goes up when what Extract writes changes.
constexpr const char* kManifestStart = "imamura-game ";
constexpr int kFormat = 2;
constexpr const char* kManifest = "manifest.txt";
constexpr const char* kFiles = "romfs";
// In a folder that is still being written, so that a later run knows it may clear it.
constexpr const char* kUnfinished = "unfinished";

fs::path ToPath(const std::string& utf8) {
    return fs::path(std::u8string(utf8.begin(), utf8.end()));
}

fs::path AddSuffix(fs::path path, const char* suffix) {
    return path += suffix;
}

bool HasManifest(const fs::path& folder) {
    std::ifstream file(folder / kManifest, std::ios::binary);
    std::string line;
    return std::getline(file, line) && line.starts_with(kManifestStart);
}

// Whether the folder may be cleared: it is not there, is empty or was made by Extract and has nothing else in it.
bool IsReplaceable(const fs::path& folder) {
    if (!fs::exists(fs::symlink_status(folder))) {
        return true;
    }
    if (!fs::is_directory(folder)) {
        return false;
    }
    if (fs::is_empty(folder)) {
        return true;
    }
    for (const fs::directory_entry& entry : fs::directory_iterator(folder)) {
        const fs::path name = entry.path().filename();
        if (name != kFiles && name != kManifest && name != kUnfinished) {
            return false;
        }
    }
    return fs::is_regular_file(folder / kUnfinished) || HasManifest(folder);
}

bool WriteFile(const fs::path& path, const std::string& contents) {
    std::ofstream file(path, std::ios::binary);
    file.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    file.close();
    return !file.fail();
}

// Writes everything but the final name. Returns an error or an empty string.
std::string Fill(Imamura::Image* image, const GameVersion& version, const fs::path& folder, const Progress& progress) {
    const std::string cannotWrite = "the files cannot be written; the disk may be full";
    fs::create_directories(folder);
    if (!WriteFile(folder / kUnfinished, "This folder is being written.\n")) {
        return cannotWrite;
    }
    const int count = Imamura::GetImageFileCount(image);
    std::string manifest = kManifestStart + std::to_string(kFormat) + "\n" + version.id + "\n";
    Imamura::Sha256 hash;
    std::string contents, unpacked;
    for (int i = 0; i < count; i++) {
        const std::string name = Imamura::GetImageFilePath(image, i);
        contents.resize(Imamura::GetImageFileSize(image, i));
        if (!Imamura::ReadImageFile(image, i, 0, contents.data(), contents.size())) {
            return "the image cannot be read";
        }
        hash.Add(name.c_str(), name.size() + 1);
        hash.Add(contents.data(), contents.size());
        if (IsPacked(contents)) {
            if (const std::string error = Unpack(contents, unpacked); !error.empty()) {
                return "the image is damaged: " + name + " cannot be unpacked, because " + error;
            }
            contents.swap(unpacked);
        }
        const fs::path path = folder / ToPath(kFiles + name);
        fs::create_directories(path.parent_path());
        if (!WriteFile(path, contents)) {
            return cannotWrite;
        }
        manifest += std::to_string(contents.size()) + " " + name + "\n";
        if (progress) {
            progress(i + 1, count);
        }
    }
    unsigned char result[Imamura::kSha256Size];
    hash.Finish(result);
    if (FormatHash(result) != version.filesHash) {
        return "the image is damaged: its files are not those of " + std::string(version.name);
    }
    if (!WriteFile(folder / kManifest, manifest)) {
        return cannotWrite;
    }
    fs::remove(folder / kUnfinished);
    return "";
}

} // namespace

std::string Extract(Imamura::Image* image, const GameVersion& version, const fs::path& folder,
                    const Progress& progress) {
    try {
        if (const std::string error = CheckVersion(image, version); !error.empty()) {
            return error;
        }
        fs::path target = fs::weakly_canonical(fs::absolute(folder));
        if (!target.has_filename()) {
            target = target.parent_path();
        }
        if (!target.has_filename()) {
            return "a whole disk cannot be the folder";
        }
        const fs::path partial = AddSuffix(target, ".partial");
        const fs::path old = AddSuffix(target, ".old");
        for (const fs::path& path : {target, partial, old}) {
            if (!IsReplaceable(path)) {
                return path.string() + " already exists and was not made by this program, or has other files in it";
            }
        }
        fs::remove_all(partial);
        if (const std::string error = Fill(image, version, partial, progress); !error.empty()) {
            fs::remove_all(partial);
            return error;
        }
        // The folder there is keeps its place until the new one is complete, and gets it back if that cannot be moved.
        fs::remove_all(old);
        const bool isReplacing = fs::exists(target);
        if (isReplacing) {
            fs::rename(target, old);
        }
        std::error_code error;
        fs::rename(partial, target, error);
        if (error) {
            if (isReplacing) {
                fs::rename(old, target);
            }
            return target.string() + " cannot be made: " + error.message();
        }
        fs::remove_all(old);
        return "";
    } catch (const fs::filesystem_error& error) {
        return error.what();
    }
}

std::string CheckFolder(const fs::path& folder, const GameVersion& version) {
    std::ifstream manifest(folder / kManifest, std::ios::binary);
    std::string line;
    if (!std::getline(manifest, line) || !line.starts_with(kManifestStart)) {
        return "it does not hold the game's files";
    }
    if (line != kManifestStart + std::to_string(kFormat)) {
        return "it was made by another version of the program";
    }
    if (!std::getline(manifest, line) || line != version.id) {
        return std::string("it does not hold ") + version.name;
    }
    while (std::getline(manifest, line)) {
        const std::size_t space = line.find(' ');
        if (space == std::string::npos) {
            return "its manifest is damaged";
        }
        const std::string name = line.substr(space + 1);
        std::error_code error;
        const auto size = fs::file_size(folder / ToPath(kFiles + name), error);
        if (error || std::to_string(size) != line.substr(0, space)) {
            return name + " is missing or has another size";
        }
    }
    return "";
}

fs::path GetDefaultFolder() {
    char data[4096];
    if (!Imamura::GetDataFolder("Imamura", data, sizeof(data))) {
        return {};
    }
    return fs::path(reinterpret_cast<const char8_t*>(data)) / "game";
}

std::string FindFolder(const char* given, const GameVersion& version, fs::path& folder) {
    const char* named = given ? given : std::getenv("IMAMURA_GAME");
    const bool isNamed = named && *named;
    folder = isNamed ? fs::path(named) : GetDefaultFolder();
    if (folder.empty()) {
        return "The system gives no folder for data. Name the one with the game's files with --game.";
    }
    const std::string error = CheckFolder(folder, version);
    if (error.empty()) {
        return "";
    }
    const std::string quoted = '"' + folder.string() + '"';
    return "The folder " + quoted + " cannot be used: " + error + ".\nThis makes it from an image of " + version.name +
           ":\n    imamura_extract " + (isNamed ? "--output " + quoted + " " : "") + "IMAGE";
}

fs::path GetFilesFolder(const fs::path& folder) {
    return folder / kFiles;
}

} // namespace Assets
