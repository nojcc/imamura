// Copies the game's files from an image to a folder and unpacks the compressed ones, which keep their names.
#pragma once

#include <filesystem>
#include <functional>
#include <string>

#include "assets/version.h"

namespace Assets {

// Called with how many files are done, and how many there are.
using Progress = std::function<void(int done, int count)>;

// Makes the folder: the files under romfs/, and manifest.txt. They are written to a folder beside it, which takes its
// name once everything is there and the files have the version's hash. Replaces a folder an earlier call made, and
// refuses to touch any other that is not empty. Returns why it failed, or an empty string.
std::string Extract(Imamura::Image* image, const GameVersion& version, const std::filesystem::path& folder,
                    const Progress& progress = {});

// Why the folder does not hold every file of that version, or an empty string. Compares the files' sizes with the
// manifest.
std::string CheckFolder(const std::filesystem::path& folder, const GameVersion& version);

// The folder the programs use when they are not given one. Empty when the system has no place for data.
std::filesystem::path GetDefaultFolder();

// The folder a program reads the game's files from: the one it is given, or else the one the variable IMAMURA_GAME
// names, or else GetDefaultFolder's. Returns why that one cannot be used and the command that makes it, or an empty
// string.
std::string FindFolder(const char* given, const GameVersion& version, std::filesystem::path& folder);

// Where Extract puts the files themselves in the folder it makes.
std::filesystem::path GetFilesFolder(const std::filesystem::path& folder);

} // namespace Assets
