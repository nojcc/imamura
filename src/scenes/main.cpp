// imamura_scenes: shows one of the game's scenes, from the folder imamura_extract made.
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
#include "scenes/viewer.h"

namespace {

int frameLimit = 0;

void Run(void* viewer) {
    for (int count = 0; frameLimit == 0 || count < frameLimit; count++) {
        Imamura::WaitForNextFrame();
        if (!static_cast<Scenes::Viewer*>(viewer)->RunFrame()) {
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
    std::fputs("usage: imamura_scenes [--game FOLDER] [--frames COUNT] [--day DAY] [--time HOUR:MINUTE]\n"
               "                      [--setting NUMBER] SCENE\n"
               "  SCENE               such as z2_clocktower: the name of a file in scenes, without _info.zsi\n"
               "  --day DAY           1 to 3. A day starts at 6:00, so what is earlier belongs to the day before\n"
               "  --time HOUR:MINUTE  the time of day, 12:00 without it\n"
               "  --setting NUMBER    a light setting, from 0 on, for a scene that does not go by the time of day\n"
               "  --game FOLDER       the folder imamura_extract made, if not the usual one or the one that\n"
               "                      IMAMURA_GAME names\n"
               "  --frames COUNT      end after so many frames\n", stderr);
    return 2;
}

// A whole number up to a limit, or -1
int ReadNumber(const char* text, int limit) {
    char* end = nullptr;
    const long number = std::strtol(text, &end, 10);
    return end == text || *end != '\0' || number < 0 || number > limit ? -1 : static_cast<int>(number);
}

int ReadTime(const std::string& text) {
    const std::size_t middle = text.find(':');
    if (middle == std::string::npos) {
        return -1;
    }
    const int hour = ReadNumber(text.substr(0, middle).c_str(), 23);
    const int minute = ReadNumber(text.substr(middle + 1).c_str(), 59);
    return hour < 0 || minute < 0 ? -1 : hour * 60 + minute;
}

int Show(const std::filesystem::path& folder, const std::string& name, const Scenes::Start& start) {
    Scenes::Viewer viewer;
    if (const std::string error = viewer.Load(Assets::GetFilesFolder(folder), name, start); !error.empty()) {
        std::fprintf(stderr, "The scene cannot be shown: %s.\n", error.c_str());
        return 1;
    }
    std::size_t draws = 0;
    for (const Scenes::Viewer::Room& room : viewer.GetRooms()) {
        for (const Assets::Model& model : room.models) {
            draws += model.meshes.size();
        }
        if (!room.missing.empty()) {
            std::printf("%s needs %s, which this program does not have.\n", room.name.c_str(), room.missing.c_str());
        }
        if (room.waitsForActor) {
            std::printf("%s has a texture that only an actor puts in its place.\n", room.name.c_str());
        }
    }
    std::printf("%s: %zu rooms, %zu draws, light by %s\n", name.c_str(), viewer.GetRooms().size(), draws,
                viewer.GoesByTime() ? "the time of day" : "number");
    if (!Imamura::OpenWindow("Imamura scenes")) {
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
    std::string name;
    Scenes::Start start;
    for (int i = 1; i < argc; i++) {
        const bool hasValue = i + 1 < argc;
        if (std::strcmp(argv[i], "--game") == 0 && hasValue) {
            folderName = argv[++i];
        } else if (std::strcmp(argv[i], "--frames") == 0 && hasValue && ReadNumber(argv[i + 1], 1000000) > 0) {
            frameLimit = ReadNumber(argv[++i], 1000000);
        } else if (std::strcmp(argv[i], "--day") == 0 && hasValue && ReadNumber(argv[i + 1], Scenes::kDayCount) > 0) {
            start.day = ReadNumber(argv[++i], Scenes::kDayCount);
        } else if (std::strcmp(argv[i], "--time") == 0 && hasValue && ReadTime(argv[i + 1]) >= 0) {
            start.minutes = ReadTime(argv[++i]);
        } else if (std::strcmp(argv[i], "--setting") == 0 && hasValue && ReadNumber(argv[i + 1], 255) >= 0) {
            start.setting = ReadNumber(argv[++i], 255);
        } else if (argv[i][0] != '-' && name.empty()) {
            name = argv[i];
        } else {
            return Usage();
        }
    }
    if (name.empty()) {
        return Usage();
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
    const int code = Show(folder, name, start);
    Imamura::CloseGraphics();
    return code;
}
