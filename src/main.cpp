// imamura: the game. It finds the player's copy, and does not run it yet.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

#include "assets/extract.h"
#include "imamura/file.h"
#include "platform/platform.h"

static int Usage() {
    std::fputs("usage: imamura [--game FOLDER]\n"
               "       imamura --version\n"
               "  --game FOLDER   the folder imamura_extract made, if not the usual one or the one IMAMURA_GAME names\n"
               "It does not run the game yet.\n", stderr);
    return 2;
}

int main(int argc, char** argv) {
    const char* folderName = nullptr;
    if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
        std::printf("Imamura %s (%s)\n", IMAMURA_VERSION, Platform::GetName());
        return 0;
    }
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--game") == 0 && i + 1 < argc) {
            folderName = argv[++i];
        } else {
            return Usage();
        }
    }

    std::filesystem::path folder;
    if (const std::string error = Assets::FindFolder(folderName, Assets::kUsa11, folder); !error.empty()) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    // The game asks for its files by names such as rom:/scenes/z2_town_info.zsi.
    const std::u8string files = Assets::GetFilesFolder(folder).u8string();
    if (!Imamura::MountFolder("rom", reinterpret_cast<const char*>(files.c_str()))) {
        std::fprintf(stderr, "The folder \"%s\" cannot be read.\n", folder.string().c_str());
        return 1;
    }
    std::fprintf(stderr, "The game's files are there, but Imamura %s does not run the game yet.\n", IMAMURA_VERSION);
    return 1;
}
