#include "assets/version.h"

#include <cstdio>

namespace Assets {

const GameVersion kUsa11 = {
    "Majora's Mask 3D, USA 1.1",
    "us-1.1",
    0x0004000000125500,
    "cc25b988602785fb58cd59db4c849cb077574f20999abe817792fc991a486566",
    "36f34d14637dd28b95d95eedab061511b543949bae33fa0ff5ac2e8748723dac",
};

std::string FormatHash(const unsigned char (&hash)[Imamura::kSha256Size]) {
    std::string result;
    for (const unsigned char byte : hash) {
        char digits[3];
        std::snprintf(digits, sizeof(digits), "%02x", byte);
        result += digits;
    }
    return result;
}

std::string CheckVersion(const Imamura::Image* image, const GameVersion& version) {
    Imamura::ImageInfo info;
    Imamura::GetImageInfo(image, &info);
    if (info.titleId != version.titleId) {
        char title[17];
        std::snprintf(title, sizeof(title), "%016llX", info.titleId);
        return std::string("it is title ") + title + " (" + info.productCode + "), not " + version.name;
    }
    if (FormatHash(info.codeHash) != version.codeHash) {
        return std::string("it is another version of the game, or a changed one; only ") + version.name +
               " can be used";
    }
    return "";
}

} // namespace Assets
