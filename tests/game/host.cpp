#include "host.h"

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <SDL3/SDL.h>

#include "imamura/input.h"
#include "imamura/os.h"
#include "imamura/video.h"

void Fail(const char* file, int line, const char* condition) {
    std::fprintf(stderr, "%s:%d: failed: %s\n", file, line, condition);
    std::_Exit(1);
}

int RunCase(const TestCase* cases, int count, int argc, char** argv) {
    for (int i = 0; i < count; i++) {
        if (argc == 2 && std::strcmp(argv[1], cases[i].name) == 0) {
            cases[i].run();
            return 0;
        }
    }
    std::fprintf(stderr, "no such case\n");
    return 2;
}

void AllowStop() {
    std::signal(SIGABRT, [](int) { std::_Exit(0); });
}

void RunOnThread(void (*run)()) {
    static void (*code)();
    code = run;
    CHECK(Imamura::RunProgram([](void*) { code(); }, nullptr, 32, nullptr) == 0);
}

void OpenInputs() {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    CHECK(Imamura::OpenWindow("test") && Imamura::OpenInput());
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    CHECK(count == 1);
    // At this size a pixel of the 3DS is a pixel of the window, and the touch screen starts at 40, 240.
    CHECK(SDL_SetWindowSize(windows[0], 400, 480));
    SDL_free(windows);
    CHECK(Imamura::UpdateWindow());
}

void MoveStylus(int x, int y, bool isDown) {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.x = static_cast<float>(40 + x);
    event.motion.y = static_cast<float>(240 + y);
    CHECK(SDL_PushEvent(&event));
    event = {};
    event.type = isDown ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.down = isDown;
    event.button.x = static_cast<float>(40 + x);
    event.button.y = static_cast<float>(240 + y);
    CHECK(SDL_PushEvent(&event));
    CHECK(Imamura::UpdateWindow());
}

void MoveKey(const char* name, bool isDown) {
    SDL_Event event{};
    event.type = isDown ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.scancode = SDL_GetScancodeFromName(name);
    event.key.down = isDown;
    CHECK(event.key.scancode != SDL_SCANCODE_UNKNOWN && SDL_PushEvent(&event));
    CHECK(Imamura::UpdateWindow());
}

void SetPreferredLanguages(const char* languages) {
    CHECK(SDL_SetHint(SDL_HINT_PREFERRED_LOCALES, languages));
}

void TurnRight(int pixels) {
    MoveKey("Left Shift", true);
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.xrel = static_cast<float>(pixels);
    CHECK(SDL_PushEvent(&event));
    CHECK(Imamura::UpdateWindow());
    MoveKey("Left Shift", false);
}
