#include "keyboard/keyboard.h"

#include <algorithm>
#include <iterator>
#include <mutex>
#include <optional>
#include <utility>

#include <SDL3/SDL.h>

#include "imamura/input.h"
#include "imamura/time.h"

namespace Imamura::Keyboard {
namespace {

constexpr Nanoseconds kFirstRepeat = 400000000; // after which a direction that is held moves the mark again
constexpr Nanoseconds kNextRepeat = 100000000;

constexpr unsigned int kRight = kPadRight | kCirclePadRight;
constexpr unsigned int kLeft = kPadLeft | kCirclePadLeft;
constexpr unsigned int kUp = kPadUp | kCirclePadUp;
constexpr unsigned int kDown = kPadDown | kCirclePadDown;

struct Asked {
    Question question;
    std::function<void(bool, const std::u16string&)> onEnd;
};

// Shared by all threads, under the mutex
std::mutex& mutex = *new std::mutex;
std::optional<Asked>& asked = *new std::optional<Asked>; // from Open until the end

// Used by the window's thread only
std::optional<Panel>& panel = *new std::optional<Panel>;
bool isKeyDown[SDL_SCANCODE_COUNT] = {};
bool wasDownBefore[SDL_SCANCODE_COUNT] = {}; // since before the panel opened
bool skipsText = false;                      // because it comes from such a key, which repeats
Controls last = {};
Nanoseconds nextMove = 0;
Image& image = *new Image;
bool needsDrawing = false;

void HandleKey(const SDL_KeyboardEvent& event) {
    const SDL_Scancode key = event.scancode;
    if (key >= SDL_SCANCODE_COUNT) {
        return;
    }
    isKeyDown[key] = event.down;
    wasDownBefore[key] &= event.down;
    if (!panel) {
        return;
    }
    panel->HoldShift(isKeyDown[SDL_SCANCODE_LSHIFT] || isKeyDown[SDL_SCANCODE_RSHIFT]);
    skipsText = event.down && wasDownBefore[key];
    if (!event.down || skipsText) {
        return;
    }
    if (key == SDL_SCANCODE_BACKSPACE) {
        panel->Delete();
    } else if (event.repeat) {
        return;
    } else if (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER) {
        panel->Accept();
    } else if (key == SDL_SCANCODE_ESCAPE) {
        panel->Cancel();
    }
}

void TypeText(const char* text) {
    while (const Uint32 character = SDL_StepUTF8(&text, nullptr)) {
        if (character < 0x10000) {
            panel->Type(static_cast<char16_t>(character));
        }
    }
}

void UseControls(const Controls& controls) {
    const unsigned int pressed = controls.buttons & ~last.buttons;
    const Nanoseconds now = GetTime();
    const auto getDirection = [](unsigned int buttons) {
        const int right = ((buttons & kRight) != 0) - ((buttons & kLeft) != 0);
        const int down = ((buttons & kDown) != 0) - ((buttons & kUp) != 0);
        return std::pair{right, right != 0 ? 0 : down};
    };
    const std::pair direction = getDirection(controls.buttons);
    if (direction != std::pair{0, 0}) {
        const bool isNew = direction != getDirection(last.buttons);
        if (isNew || now >= nextMove) {
            panel->Move(direction.first, direction.second);
            nextMove = now + (isNew ? kFirstRepeat : kNextRepeat);
        }
    }
    if (pressed & kPadA) {
        panel->PressMarked();
    }
    if (pressed & kPadB) {
        panel->Delete();
    }
    if (pressed & kPadX) {
        panel->SwitchCapitals();
    }
    if (pressed & kPadStart) {
        panel->Accept();
    }
    if (controls.isTouched && !last.isTouched) {
        panel->PressAt(controls.x, controls.y);
    }
}

} // namespace

bool Open(Question question, std::function<void(bool, const std::u16string&)> onEnd) {
    const std::lock_guard lock(mutex);
    if (asked) {
        return false;
    }
    asked = Asked{std::move(question), std::move(onEnd)};
    return true;
}

bool IsOpen() {
    const std::lock_guard lock(mutex);
    return asked.has_value();
}

void HandleEvent(const SDL_Event& event) {
    if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) {
        HandleKey(event.key);
    } else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        std::fill(std::begin(isKeyDown), std::end(isKeyDown), false);
        if (panel) {
            panel->HoldShift(false);
        }
    } else if (event.type == SDL_EVENT_TEXT_INPUT && panel && !skipsText) {
        TypeText(event.text.text);
    }
}

void Update(const Controls& controls, SDL_Window* window) {
    std::unique_lock lock(mutex);
    if (asked && !panel) {
        panel.emplace(asked->question);
        std::copy(std::begin(isKeyDown), std::end(isKeyDown), std::begin(wasDownBefore));
        skipsText = false;
        if (window) {
            SDL_StartTextInput(window);
        }
    } else if (panel) {
        lock.unlock();
        UseControls(controls);
        lock.lock();
    }
    last = controls;
    if (!panel) {
        return;
    }
    needsDrawing |= panel->TakeChange();
    if (panel->GetOutcome() == Outcome::Open) {
        return;
    }
    const Asked ended = *std::exchange(asked, std::nullopt);
    const std::u16string text = panel->GetText();
    const bool isAccepted = panel->GetOutcome() == Outcome::Accepted;
    panel.reset();
    image = {};
    needsDrawing = true;
    lock.unlock();
    if (window) {
        SDL_StopTextInput(window);
    }
    ended.onEnd(isAccepted, text);
}

const Image* GetImage(int width, int height, bool* isNew) {
    const bool hasChanged = std::exchange(needsDrawing, false);
    if (!panel) {
        return nullptr;
    }
    *isNew = hasChanged || image.width != width || image.height != height;
    if (*isNew) {
        image.width = width;
        image.height = height;
        image.pixels.resize(static_cast<std::size_t>(width) * height * 4);
        panel->Draw(image);
    }
    return &image;
}

bool NeedsDrawing() {
    return needsDrawing;
}

} // namespace Imamura::Keyboard
