// imamura_models: shows the logo of the title screen, from the folder imamura_extract made.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

#include "assets/extract.h"
#include "imamura/graphics.h"
#include "imamura/input.h"
#include "imamura/os.h"
#include "imamura/video.h"
#include "models/viewer.h"

namespace {

int frameLimit = 0;

void Run(void* viewer) {
    for (int count = 0; frameLimit == 0 || count < frameLimit; count++) {
        Imamura::WaitForNextFrame();
        if (!static_cast<Models::Viewer*>(viewer)->RunFrame()) {
            Imamura::ExitProgram(1);
        }
    }
}

void UpdateHost() {
    if (!Imamura::UpdateWindow()) {
        Imamura::ExitProgram(0);
    }
}

int Usage() {
    std::fputs("usage: imamura_models [--game FOLDER] [--frames COUNT]\n"
               "  --game FOLDER   the folder imamura_extract made, if not the usual one or the one IMAMURA_GAME names\n"
               "  --frames COUNT  end after so many frames\n", stderr);
    return 2;
}

int Show(const std::filesystem::path& folder) {
    Models::Viewer viewer;
    if (const std::string error = viewer.Load(Assets::GetFilesFolder(folder)); !error.empty()) {
        std::fprintf(stderr, "The logo cannot be shown: %s.\n", error.c_str());
        return 1;
    }
    const Assets::Model& model = viewer.GetModel();
    std::printf("%zu draws, %zu materials, %zu textures, %zu bones\n", model.meshes.size(), model.materials.size(),
                model.textures.size(), model.bones.size());
    if (!Imamura::OpenWindow("Imamura models")) {
        return 1;
    }
    Imamura::OpenInput(); // the keyboard works without controllers
    const int code = Imamura::RunProgram(Run, &viewer, 48, UpdateHost);
    Imamura::CloseInput();
    Imamura::CloseWindow();
    return code;
}

} // namespace

int main(int argc, char** argv) {
    const char* folderName = std::getenv("IMAMURA_GAME");
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--game") == 0 && i + 1 < argc) {
            folderName = argv[++i];
        } else if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc && std::atoi(argv[i + 1]) > 0) {
            frameLimit = std::atoi(argv[++i]);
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
    if (!Imamura::OpenGraphics()) {
        return 1;
    }
    const int code = Show(folder);
    Imamura::CloseGraphics();
    return code;
}
