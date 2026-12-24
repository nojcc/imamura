// imamura_textures: shows the textures in the folder imamura_extract made.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

#include "assets/extract.h"
#include "imamura/input.h"
#include "imamura/os.h"
#include "imamura/video.h"
#include "viewer/viewer.h"

namespace {

int frameLimit = 0;

void Run(void* viewer) {
    for (int count = 0; frameLimit == 0 || count < frameLimit; count++) {
        Imamura::WaitForNextFrame();
        static_cast<Textures::Viewer*>(viewer)->RunFrame();
    }
}

void UpdateHost() {
    if (!Imamura::UpdateWindow()) {
        Imamura::ExitProgram(0);
    }
}

int Usage() {
    std::fputs("usage: imamura_textures [--game FOLDER] [--frames COUNT] [NAME]\n"
               "  NAME            start at the first texture with this in its path or name\n"
               "  --game FOLDER   the folder imamura_extract made, if not the usual one or the one IMAMURA_GAME names\n"
               "  --frames COUNT  end after so many frames\n", stderr);
    return 2;
}

} // namespace

int main(int argc, char** argv) {
    const char* folderName = std::getenv("IMAMURA_GAME");
    const char* name = nullptr;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--game") == 0 && i + 1 < argc) {
            folderName = argv[++i];
        } else if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc && std::atoi(argv[i + 1]) > 0) {
            frameLimit = std::atoi(argv[++i]);
        } else if (argv[i][0] != '-' && !name) {
            name = argv[i];
        } else {
            return Usage();
        }
    }

    const std::filesystem::path folder = folderName && *folderName ? folderName : Assets::GetDefaultFolder();
    if (const std::string error = Assets::CheckFolder(folder, Assets::kUsa11); !error.empty()) {
        std::fprintf(stderr, "The folder \"%s\" cannot be used: %s.\n"
                             "imamura_extract makes it from an image of the game.\n",
                     folder.string().c_str(), error.c_str());
        return 1;
    }
    Textures::Collection collection(Assets::GetFilesFolder(folder));
    const int first = name ? collection.Find(name) : 0;
    if (collection.GetCount() == 0 || first < 0) {
        std::fprintf(stderr, "There is no texture%s%s.\n", name ? " with this in its name: " : "", name ? name : "");
        return 1;
    }
    std::printf("%d textures in %d files\n", collection.GetCount(), collection.GetFileCount());

    if (!Imamura::OpenWindow("Imamura textures")) {
        return 1;
    }
    Imamura::OpenInput(); // the keyboard works without controllers
    Textures::Viewer viewer(collection, first);
    const int code = Imamura::RunProgram(Run, &viewer, 48, UpdateHost);
    Imamura::CloseInput();
    Imamura::CloseWindow();
    return code;
}
