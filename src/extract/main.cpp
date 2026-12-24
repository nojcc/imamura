// imamura_extract: copies the files in the player's own copy of the game to a folder the port can read.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

#include "assets/extract.h"
#include "imamura/storage.h"

static void List(const Imamura::Image* image) {
    unsigned long long total = 0;
    const int count = Imamura::GetImageFileCount(image);
    for (int i = 0; i < count; i++) {
        std::printf("%10llu  %s\n", Imamura::GetImageFileSize(image, i), Imamura::GetImageFilePath(image, i));
        total += Imamura::GetImageFileSize(image, i);
    }
    std::printf("%s: %d files, %llu bytes\n", Assets::kUsa11.name, count, total);
}

static void ShowProgress(int done, int count) {
    if (done % 50 == 0 || done == count) {
        std::printf("\r%d of %d files%s", done, count, done == count ? "\n" : "");
        std::fflush(stdout);
    }
}

static int Usage() {
    std::fprintf(stderr, "usage: imamura_extract [--output FOLDER] IMAGE\n"
                         "       imamura_extract --list IMAGE\n"
                         "IMAGE is a decrypted .3ds, .cci or .cxi image of %s.\n", Assets::kUsa11.name);
    return 2;
}

int main(int argc, char** argv) {
    const char* path = nullptr;
    const char* output = nullptr;
    bool isListing = false;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--list") == 0) {
            isListing = true;
        } else if (std::strcmp(argv[i], "--output") == 0 && i + 1 < argc) {
            output = argv[++i];
        } else if (argv[i][0] != '-' && !path) {
            path = argv[i];
        } else {
            return Usage();
        }
    }
    if (!path || (output && (isListing || !*output))) {
        return Usage();
    }

    const char* reason = nullptr;
    Imamura::Image* image = Imamura::OpenImage(path, &reason);
    std::string error = image ? Assets::CheckVersion(image, Assets::kUsa11) : reason;
    if (!error.empty()) {
        std::fprintf(stderr, "%s cannot be used: %s\n", path, error.c_str());
    } else if (isListing) {
        List(image);
    } else {
        std::filesystem::path folder;
        char data[4096];
        if (output) {
            folder = output;
        } else if (Imamura::GetDataFolder("Imamura", data, sizeof(data))) {
            folder = std::filesystem::path(reinterpret_cast<const char8_t*>(data)) / "game";
        } else {
            error = "the system gives no folder for data; name one with --output";
        }
        if (error.empty()) {
            error = Assets::Extract(image, Assets::kUsa11, folder, ShowProgress);
        }
        if (error.empty()) {
            std::printf("The game's files are in %s\n", folder.string().c_str());
        } else {
            std::fprintf(stderr, "\nThe files were not extracted: %s\n", error.c_str());
        }
    }
    Imamura::CloseImage(image);
    return error.empty() ? 0 : 1;
}
