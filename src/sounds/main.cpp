// imamura_sounds: plays the recorded music in the folder imamura_extract made.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

#include "assets/extract.h"
#include "imamura/audio.h"
#include "imamura/input.h"
#include "imamura/os.h"
#include "imamura/video.h"
#include "sounds/player.h"
#include "sounds/playlist.h"
#include "sounds/viewer.h"

namespace {

// The thread that talks to the sound chip comes before the one that draws, or the chip would have to wait for it.
constexpr int kSoundPriority = 20;
constexpr int kViewerPriority = 48;

int frameLimit = 0;

struct Session {
    const Sounds::Playlist& list;
    Sounds::Player& player;
    int first;
};

void RunSound(void* argument) {
    Sounds::Player& player = *static_cast<Sounds::Player*>(argument);
    while (true) {
        Imamura::Wait(player.GetEvent(), Imamura::kForever);
        player.RunTurn();
    }
}

void Run(void* argument) {
    const Session& session = *static_cast<Session*>(argument);
    Sounds::Viewer viewer(session.list, session.player, session.first);
    Imamura::StartThread("sound", RunSound, &session.player, kSoundPriority);
    for (int count = 0; frameLimit == 0 || count < frameLimit; count++) {
        Imamura::WaitForNextFrame();
        viewer.RunFrame();
    }
}

void UpdateHost() {
    if (!Imamura::UpdateWindow()) {
        Imamura::ExitProgram(0);
    }
}

int Usage() {
    std::fputs("usage: imamura_sounds [--game FOLDER] [--list] [--frames COUNT] [NAME]\n"
               "  NAME            start with the first stream with this in its name\n"
               "  --game FOLDER   the folder imamura_extract made, if not the usual one or the one IMAMURA_GAME names\n"
               "  --list          print the streams and end\n"
               "  --frames COUNT  end after so many frames\n", stderr);
    return 2;
}

void Print(const Sounds::Playlist& list) {
    for (int i = 0; i < list.GetCount(); i++) {
        const Sounds::Playlist::Entry& entry = list.Get(i);
        const auto format = [&](unsigned samples) {
            return Sounds::FormatTime(static_cast<float>(samples) / static_cast<float>(entry.rate));
        };
        std::printf("%-40s %8s  %u Hz  %u ch%s\n", entry.name.c_str(), format(entry.length).c_str(), entry.rate,
                    entry.channelCount, entry.loops ? ("  loops to " + format(entry.loopStart)).c_str() : "");
    }
}

} // namespace

int main(int argc, char** argv) {
    const char* folderName = nullptr;
    const char* name = nullptr;
    bool prints = false;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--game") == 0 && i + 1 < argc) {
            folderName = argv[++i];
        } else if (std::strcmp(argv[i], "--list") == 0) {
            prints = true;
        } else if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc && std::atoi(argv[i + 1]) > 0) {
            frameLimit = std::atoi(argv[++i]);
        } else if (argv[i][0] != '-' && !name) {
            name = argv[i];
        } else {
            return Usage();
        }
    }

    std::filesystem::path folder;
    if (const std::string error = Assets::FindFolder(folderName, Assets::kUsa11, folder); !error.empty()) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    const Sounds::Playlist list(Assets::GetFilesFolder(folder));
    const int first = name ? list.Find(name) : 0;
    if (list.GetCount() == 0 || first < 0) {
        std::fprintf(stderr, "There is no stream%s%s.\n", name ? " with this in its name: " : "", name ? name : "");
        return 1;
    }
    if (prints) {
        Print(list);
        return 0;
    }

    if (!Imamura::OpenWindow("Imamura sounds")) {
        return 1;
    }
    if (!Imamura::OpenSound()) {
        Imamura::CloseWindow();
        return 1;
    }
    Imamura::OpenInput(); // the keyboard works without controllers
    int code = 0;
    {
        Sounds::Player player;
        Session session{list, player, first};
        code = Imamura::RunProgram(Run, &session, kViewerPriority, UpdateHost);
    }
    Imamura::CloseSound();
    Imamura::CloseInput();
    Imamura::CloseWindow();
    return code;
}
