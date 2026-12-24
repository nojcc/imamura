// imamura_extract: reads the player's own copy of the game.
#include <cstdio>
#include <cstring>
#include <string>

#include "assets/version.h"

static int List(const char* path) {
    const char* reason = nullptr;
    Imamura::Image* image = Imamura::OpenImage(path, &reason);
    const std::string error = image ? Assets::CheckVersion(image, Assets::kUsa11) : reason;
    if (error.empty()) {
        unsigned long long total = 0;
        const int count = Imamura::GetImageFileCount(image);
        for (int i = 0; i < count; i++) {
            std::printf("%10llu  %s\n", Imamura::GetImageFileSize(image, i), Imamura::GetImageFilePath(image, i));
            total += Imamura::GetImageFileSize(image, i);
        }
        std::printf("%s: %d files, %llu bytes\n", Assets::kUsa11.name, count, total);
    } else {
        std::fprintf(stderr, "%s cannot be used: %s\n", path, error.c_str());
    }
    Imamura::CloseImage(image);
    return error.empty() ? 0 : 1;
}

int main(int argc, char** argv) {
    if (argc == 3 && std::strcmp(argv[1], "--list") == 0) {
        return List(argv[2]);
    }
    std::fprintf(stderr, "usage: imamura_extract --list IMAGE\n"
                         "IMAGE is a decrypted .3ds, .cci or .cxi image of %s.\n", Assets::kUsa11.name);
    return 2;
}
