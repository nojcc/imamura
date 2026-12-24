// The versions of the game that can be read.
#pragma once

#include <string>

#include "imamura/image.h"

namespace Assets {

struct GameVersion {
    const char* name;  // for people
    const char* id;    // for files
    unsigned long long titleId;
    const char* codeHash;  // SHA-256 of the executable as the image stores it, in hexadecimal
    const char* filesHash; // of the path, a null character and the contents of every file, sorted by path
};

extern const GameVersion kUsa11;

std::string FormatHash(const unsigned char (&hash)[Imamura::kSha256Size]);

// Why the image is not of that version, or an empty string. Does not look at the files.
std::string CheckVersion(const Imamura::Image* image, const GameVersion& version);

} // namespace Assets
