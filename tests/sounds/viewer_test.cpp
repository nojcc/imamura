// The list of streams, and the program's screens and keys in a window of SDL's dummy video driver.
#include "sounds/viewer.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

#include <SDL3/SDL.h>

#include "assets/version.h"
#include "audio/requests.h"
#include "imamura/audio.h"
#include "imamura/time.h"
#include "imamura/video.h"
#include "sounds/player.h"
#include "sounds/playlist.h"
#include "stream_builder.h"
#include "test.h"

using namespace Imamura;
namespace fs = std::filesystem;

constexpr unsigned kRate = 16000;
constexpr unsigned kBlock = 24 * kGroup;

static MadeStream Make(unsigned blocks, bool loops, unsigned channels = 2) {
    MadeStream made;
    made.rate = kRate;
    made.length = blocks * kBlock;
    made.loops = loops;
    made.loopBlock = loops ? 1 : 0;
    made.channels = channels;
    return made;
}

static void WriteFile(const fs::path& path, const std::string& data) {
    fs::create_directories(path.parent_path());
    CHECK(std::ofstream(path, std::ios::binary) << data);
}

// Each case has a folder of its own, because they run at the same time.
static fs::path MakeFolder(const std::string& name) {
    const fs::path folder = "made_up_sounds_" + name;
    fs::remove_all(folder);
    std::pair<std::string, std::string> files[24] = {
        {"stream/a_LOOP.dspadpcm.bcstm", MakeStream(Make(300, true))}, // 6.3 seconds
        {"stream/b_once.bcstm", MakeStream(Make(4, false, 1))},
        {"stream/damaged.bcstm", MakeStream({}).substr(0, 900)},
        {"other/c_long.bcstm", MakeStream(Make(300, false))},
        {"other/text.txt", "no stream"},
    };
    for (int i = 5; i < 24; i++) {
        files[i] = {"stream/d" + std::to_string(100 + i) + ".bcstm", MakeStream(Make(300, false))};
    }
    std::string manifest = std::string("imamura-game 2\n") + Assets::kUsa11.id + "\n";
    for (const auto& [path, data] : files) {
        WriteFile(folder / "romfs" / path, data);
        manifest += std::to_string(data.size()) + " /" + path + "\n";
    }
    WriteFile(folder / "manifest.txt", manifest);
    return folder;
}

static void Lists() {
    const Sounds::Playlist list(MakeFolder("lists") / "romfs");
    CHECK(list.GetCount() == 22);
    CHECK(list.Get(0).name == "a_LOOP" && list.Get(1).name == "b_once" && list.Get(2).name == "c_long");
    CHECK(list.Get(0).loops && list.Get(0).loopStart == kBlock && list.Get(0).length == 300 * kBlock);
    CHECK(list.Get(0).rate == kRate && list.Get(0).channelCount == 2 && list.Get(1).channelCount == 1);
    CHECK(!list.Get(1).loops && list.Get(21).name == "d123");
    CHECK(list.Find("LONG") == 2 && list.Find("loop") == 0 && list.Find("") == 0 && list.Find("damaged") == -1);
    // Reading past the end fails, and what comes after that does not.
    const Assets::StreamSource source = Sounds::OpenSource(list.Get(1).path);
    char start[4];
    CHECK(!source.read(source.size - 2, start, 4) && source.read(0, start, 4) && std::string(start, 4) == "CSTM");
    CHECK(Sounds::Playlist("no such folder").GetCount() == 0);
    CHECK(Sounds::FormatTime(0) == "0:00.0" && Sounds::FormatTime(62.38f) == "1:02.3");
    CHECK(Sounds::FormatTime(754.99f) == "12:34.9");
}

// Comes before the player, which would start the chip's thread if the clock was not manual.
struct Screens {
    Screens() {
        UseManualClock();
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
        CHECK(OpenWindow("test"));
    }
};

struct Session : Screens {
    Session(const std::string& name, int first)
        : list(MakeFolder(name) / "romfs"), viewer(list, player, first), image(name + ".png") {
        RunFrames(1);
    }

    // About as many blocks as the chip makes in a frame
    void RunFrames(int count) {
        for (int i = 0; i < count; i++) {
            CHECK(UpdateWindow());
            viewer.RunFrame();
            for (int block = 0; block < 4; block++) {
                player.RunTurn();
                short samples[kSoundBlockLength * 2];
                Sound::MakeNextBlock(samples);
                isHeard = std::ranges::any_of(samples, [](short sample) { return sample != 0; });
            }
        }
    }
    void Hold(SDL_Scancode key, bool isDown) {
        SDL_Event event{};
        event.type = isDown ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.scancode = key;
        event.key.down = isDown;
        CHECK(SDL_PushEvent(&event));
    }
    void Press(SDL_Scancode key) {
        Hold(key, true);
        RunFrames(1);
        Hold(key, false);
        RunFrames(1);
    }
    void Click(int x, int y, int frames = 1) {
        int width = 0;
        int height = 0;
        SDL_Window** windows = SDL_GetWindows(nullptr);
        CHECK(windows && windows[0] && SDL_GetWindowSize(windows[0], &width, &height));
        SDL_free(windows);
        const int scale = std::min(width / kTopWidth, height / (kTopHeight + kTouchHeight));
        for (const bool isDown : {true, false}) {
            SDL_Event event{};
            event.type = isDown ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
            event.button.button = SDL_BUTTON_LEFT;
            event.button.down = isDown;
            event.button.x = static_cast<float>((width - kTouchWidth * scale) / 2 + x * scale);
            event.button.y = static_cast<float>(height / 2 + y * scale);
            CHECK(SDL_PushEvent(&event));
            RunFrames(frames);
        }
    }
    // How many pixels of a row of the top screen have the color
    int Count(int y, int red, int green, int blue) const {
        CHECK(SaveWindowImage(image.c_str()));
        SDL_Surface* saved = SDL_LoadPNG(image.c_str());
        CHECK(saved);
        const int scale = std::min(saved->w / kTopWidth, saved->h / (kTopHeight + kTouchHeight));
        const int left = (saved->w - kTopWidth * scale) / 2;
        const int top = (saved->h - (kTopHeight + kTouchHeight) * scale) / 2;
        int count = 0;
        for (int x = 0; x < kTopWidth; x++) {
            Uint8 r = 0, g = 0, b = 0;
            CHECK(SDL_ReadSurfacePixel(saved, left + x * scale, top + y * scale, &r, &g, &b, nullptr));
            count += r == red && g == green && b == blue;
        }
        SDL_DestroySurface(saved);
        return count;
    }
    unsigned GetPosition() const { return player.GetStatus().position; }

    Sounds::Player player;
    Sounds::Playlist list;
    Sounds::Viewer viewer;
    std::string image;
    bool isHeard = false;
};

static void Keys() {
    Session session("keys", 0);
    session.RunFrames(20);
    CHECK(session.isHeard && session.GetPosition() > 20 * kBlock / 2);
    session.Press(SDL_SCANCODE_K);
    session.RunFrames(2);
    const unsigned position = session.GetPosition();
    CHECK(!session.isHeard && session.player.GetStatus().isPaused);
    session.RunFrames(5);
    CHECK(session.GetPosition() == position);
    session.Press(SDL_SCANCODE_K);
    session.RunFrames(2);
    CHECK(session.isHeard && session.GetPosition() > position);

    // Four seconds before the end, and round the loop
    session.Press(SDL_SCANCODE_J);
    const unsigned before = 300 * kBlock - session.GetPosition();
    CHECK(before > 3 * kRate && before <= 4 * kRate + kBlock && session.player.GetStatus().loops == 0);
    session.RunFrames(4 * 60);
    CHECK(session.player.GetStatus().loops == 1 && session.isHeard && session.player.GetStatus().gaps == 0);
    session.Press(SDL_SCANCODE_U);
    CHECK(session.GetPosition() < kRate / 4 && session.player.GetStatus().loops == 0);

    session.Press(SDL_SCANCODE_DOWN);
    CHECK(session.viewer.GetIndex() == 1);
    // At the end it is silent, and the button for pausing plays it again.
    session.RunFrames(20);
    CHECK(session.player.GetStatus().hasEnded && !session.isHeard);
    session.Press(SDL_SCANCODE_K);
    CHECK(!session.player.GetStatus().hasEnded && session.isHeard);
    // Shorter than four seconds
    session.Press(SDL_SCANCODE_J);
    CHECK(session.GetPosition() < 3 * kBlock);

    session.Press(SDL_SCANCODE_UP);
    session.Press(SDL_SCANCODE_UP);
    CHECK(session.viewer.GetIndex() == 21);
    session.Press(SDL_SCANCODE_DOWN);
    CHECK(session.viewer.GetIndex() == 0);
    session.Press(SDL_SCANCODE_RIGHT);
    CHECK(session.viewer.GetIndex() == 10);
    session.Press(SDL_SCANCODE_LEFT);
    CHECK(session.viewer.GetIndex() == 0);
    session.Hold(SDL_SCANCODE_DOWN, true);
    session.RunFrames(1 + 24 + 6);
    CHECK(session.viewer.GetIndex() == 3);
    session.Hold(SDL_SCANCODE_DOWN, false);
    session.RunFrames(1);

    // The list shows 20 of the 22, and has moved on by none yet.
    session.Click(100, 8 + 5 * 11 + 4);
    CHECK(session.viewer.GetIndex() == 5);
    // Held, it does not start again and again.
    session.Click(100, 8 + 6 * 11 + 4, 10);
    CHECK(session.viewer.GetIndex() == 6 && session.GetPosition() > 15 * kRate / 60);
    session.Click(100, 8 + 5 * 11 + 4);
    session.Click(100, 236);
    CHECK(session.viewer.GetIndex() == 5);
    session.Press(SDL_SCANCODE_LEFT);
    CHECK(session.viewer.GetIndex() == 17);
    session.Click(100, 8 + 4);
    CHECK(session.viewer.GetIndex() == 2);
}

static void Shows() {
    Session session("shows", 0);
    session.Press(SDL_SCANCODE_J);
    session.Press(SDL_SCANCODE_K);
    session.RunFrames(2);
    // The bar is 360 wide. About a third has been played. What repeats is all but the first of 300 blocks.
    const int played = static_cast<int>(360ull * session.GetPosition() / (300 * kBlock));
    CHECK(played > 110 && session.Count(115, 90, 170, 255) == played);
    CHECK(session.Count(115, 60, 64, 80) == 360 - played);
    CHECK(session.Count(127, 255, 200, 60) == 359);
    session.Press(SDL_SCANCODE_DOWN);
    CHECK(session.Count(127, 255, 200, 60) == 0);

    // A file that is damaged or gone since the list was made
    fs::remove(session.list.Get(2).path);
    session.Press(SDL_SCANCODE_DOWN);
    session.Press(SDL_SCANCODE_DOWN);
    CHECK(session.isHeard);
    session.Press(SDL_SCANCODE_UP);
    session.RunFrames(3);
    CHECK(session.viewer.GetIndex() == 2 && !session.isHeard && session.Count(115, 60, 64, 80) == 0);
    session.Press(SDL_SCANCODE_K);
    session.Press(SDL_SCANCODE_J);
    CHECK(!session.isHeard);
    session.Press(SDL_SCANCODE_DOWN);
    CHECK(session.isHeard && session.Count(115, 60, 64, 80) > 300);
}

static void MakeProgramFolder() {
    MakeFolder("program");
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"lists", Lists}, {"keys", Keys}, {"shows", Shows}, {"make", MakeProgramFolder}};
    return RunCase(cases, argc, argv);
}
