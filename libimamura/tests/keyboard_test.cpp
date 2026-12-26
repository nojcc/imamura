// Enters text with the events of a keyboard and a mouse and SDL's virtual controller, and through the 3DS's requests.
#include <algorithm>
#include <cstring>
#include <iterator>
#include <string>

#include <SDL3/SDL.h>

#include "imamura/applet_requests.h"
#include "imamura/input.h"
#include "imamura/time.h"
#include "imamura/video.h"
#include "keyboard/keyboard.h"
#include "test.h"
#include "video/window.h"

using namespace Imamura;
using namespace Imamura::Keyboard;

constexpr Nanoseconds kMillisecond = 1000000;

static Panel MakePanel(int length = 8, Rule rule = Rule::NotEmptyOrBlank) {
    return Panel({u"Name", length, rule, {}, {}});
}

static void Rules() {
    const struct {
        Rule rule;
        const char16_t* text;
        bool isAllowed;
    } cases[] = {
        {Rule::Anything, u"", true},         {Rule::Anything, u"  ", true},     {Rule::NotEmpty, u"", false},
        {Rule::NotEmpty, u" ", true},        {Rule::NotEmptyOrBlank, u"", false}, {Rule::NotEmptyOrBlank, u"  ", false},
        {Rule::NotEmptyOrBlank, u" a", true}, {Rule::NotBlank, u"", true},       {Rule::NotBlank, u" ", false},
        {Rule::NotBlank, u"a ", true},       {Rule::FullLength, u"ab", false},  {Rule::FullLength, u"abc", true},
    };
    for (const auto& [rule, text, isAllowed] : cases) {
        Panel panel = MakePanel(3, rule);
        for (const char16_t* next = text; *next; next++) {
            panel.Type(*next);
        }
        panel.Accept();
        CHECK(panel.GetText() == text && panel.GetOutcome() == (isAllowed ? Outcome::Accepted : Outcome::Open));
    }
}

static void Text() {
    Panel panel = MakePanel(3);
    panel.Delete();
    for (const char16_t character : u"\na\u00E9\u3042\u0131b") { // two of them have no letter, and the last is 0
        panel.Type(character);
    }
    CHECK(panel.GetText() == u"a\u00E9b");
    panel.Type(u'c');
    CHECK(panel.GetText() == u"a\u00E9b");
    panel.Delete();
    CHECK(panel.GetText() == u"a\u00E9");
    panel.Cancel();
    CHECK(panel.GetOutcome() == Outcome::Cancelled);
}

// The middle of a key: 10 across and 4 down, then a row of four and one of three
static void PressKey(Panel& panel, int column, int row) {
    panel.PressAt(11 + column * 30 + 14, 66 + row * 28 + 13);
}
constexpr int kUpperRow = 192;
constexpr int kLowerRow = 221;

static void Touches() {
    Panel panel = MakePanel(16);
    PressKey(panel, 0, 0);
    panel.PressAt(40, kUpperRow); // capitals off
    PressKey(panel, 9, 1);
    panel.HoldShift(true);
    PressKey(panel, 1, 2);
    panel.HoldShift(false);
    PressKey(panel, 9, 3);
    panel.PressAt(280, kUpperRow); // a space
    CHECK(panel.GetText() == u"AtV0 ");
    panel.PressAt(120, kUpperRow); // symbols
    PressKey(panel, 6, 2);
    PressKey(panel, 9, 3); // nothing there
    panel.PressAt(200, kUpperRow); // accents
    PressKey(panel, 9, 0);
    panel.PressAt(40, kUpperRow);
    PressKey(panel, 3, 2);
    PressKey(panel, 9, 2); // has no capital
    panel.PressAt(200, kUpperRow); // letters again
    PressKey(panel, 2, 0);
    CHECK(panel.GetText() == u"AtV0 @\u00E9\u0152\u00FFC");
    panel.PressAt(60, kLowerRow);
    CHECK(panel.GetText() == u"AtV0 @\u00E9\u0152\u00FF");
    for (const auto [x, y] : {std::pair{5, 5}, {319, 239}, {39, 70}, {25, 64}, {25, 92}}) {
        panel.PressAt(x, y); // beside the keys
    }
    CHECK(panel.GetText().size() == 9 && panel.GetOutcome() == Outcome::Open);
    panel.PressAt(260, kLowerRow);
    CHECK(panel.GetOutcome() == Outcome::Accepted);
    // A touch takes the mark of a controller away.
    panel.Move(0, 0);
    panel.TakeChange();
    panel.PressAt(5, 5);
    CHECK(panel.TakeChange());
    panel.PressMarked();
    CHECK(panel.GetText().size() == 9);
    panel.TakeChange();
    panel.HoldShift(true);
    CHECK(panel.TakeChange());
    panel.HoldShift(true);
    CHECK(!panel.TakeChange());
    Panel other = MakePanel();
    other.PressAt(260, kLowerRow); // still empty
    CHECK(other.GetOutcome() == Outcome::Open);
    other.PressAt(160, kLowerRow);
    CHECK(other.GetOutcome() == Outcome::Cancelled);
}

static void Marks() {
    Panel panel = MakePanel(16);
    panel.PressMarked(); // the first one only shows it
    CHECK(panel.GetText().empty());
    panel.PressMarked();
    panel.Move(1, 0);
    panel.PressMarked();
    panel.Move(0, 1);
    panel.PressMarked();
    panel.Move(-1, 0);
    panel.Move(-1, 0); // around the edge, in the same row
    panel.PressMarked();
    panel.Move(1, 0);
    panel.Move(0, -1);
    panel.PressMarked();
    CHECK(panel.GetText() == u"ABLTA");
    panel.Move(0, -1); // around, to the lowest row
    panel.PressMarked();
    CHECK(panel.GetText() == u"ABLT");
    panel.Move(1, 0);
    panel.Move(1, 0);
    panel.Move(1, 0);
    panel.PressMarked();
    CHECK(panel.GetText() == u"ABL");
    panel.Move(0, 1);
    panel.Move(0, -1);
    panel.Move(0, -1);
    panel.Move(1, 0);
    panel.PressMarked(); // turns to the symbols, and stays on that key
    panel.PressMarked(); // and back
    panel.Move(0, -1);
    panel.PressMarked();
    CHECK(panel.GetText().size() == 4 && panel.GetText()[3] >= u'0' && panel.GetText()[3] <= u'9');
}

// Every key of every page can be reached, and enters what the panel can draw.
static void Characters() {
    std::u16string all;
    for (int page = 0; page < 3; page++) {
        for (int i = 0; i < 80; i++) {
            Panel panel = MakePanel(1, Rule::Anything);
            if (page > 0) {
                panel.PressAt(page == 1 ? 120 : 200, kUpperRow);
            }
            if (i >= 40) {
                panel.SwitchCapitals();
            }
            PressKey(panel, i % 10, i / 10 % 4);
            all += panel.GetText();
        }
    }
    for (int i = 0; i < 0x10000; i++) {
        const auto character = static_cast<char16_t>(i);
        const bool isAscii = i > 0x20 && i < 0x7F;
        const bool isThere = all.find(character) != std::u16string::npos;
        CHECK(CanEnterCharacter(character) == (isThere || i == ' '));
        CHECK(!isAscii || isThere);
    }
    constexpr std::u16string_view kSome = u"\u00C9\u00E8\u00D1\u00F1\u00DC\u00E7\u0152\u0153\u00BF\u00A1";
    for (const char16_t character : kSome) {
        CHECK(all.find(character) != std::u16string::npos);
    }
}

static int CountDifferent(const Image& a, const Image& b, int left, int top, int right, int bottom) {
    int count = 0;
    for (int y = top; y < bottom; y++) {
        for (int x = left; x < right; x++) {
            count += std::memcmp(&a.pixels[(y * a.width + x) * 4], &b.pixels[(y * a.width + x) * 4], 4) != 0;
        }
    }
    return count;
}

static Image DrawPanel(const Panel& panel, int width) {
    Image image{width, width * 3 / 4, std::vector<unsigned char>(width * (width * 3 / 4) * 4)};
    panel.Draw(image);
    return image;
}

static void Pictures() {
    Panel panel = MakePanel();
    CHECK(panel.TakeChange() && !panel.TakeChange());
    const Image empty = DrawPanel(panel, 640);
    CHECK(empty.pixels[0] == 24 && empty.pixels[1] == 38 && empty.pixels[2] == 44); // the background, undiluted
    panel.Type(u'A');
    CHECK(panel.TakeChange());
    const Image one = DrawPanel(panel, 640);
    // The first two places and the name of the button for OK, which is grey before, and nothing else.
    CHECK(CountDifferent(empty, one, 80, 60, 140, 120) > 100 && CountDifferent(empty, one, 140, 60, 200, 120) > 50);
    CHECK(CountDifferent(empty, one, 422, 418, 618, 468) > 50);
    CHECK(CountDifferent(empty, one, 0, 0, 640, 480) ==
          CountDifferent(empty, one, 80, 60, 200, 120) + CountDifferent(empty, one, 422, 418, 618, 468));
    // The capital A: its strokes meet on top and leave the lower middle free.
    Image letter{100, 100, std::vector<unsigned char>(40000)};
    DrawText(letter, 20, 80, 60, u"A", {255, 0, 0});
    const auto getRed = [&](int x, int y) { return letter.pixels[(y * 100 + x) * 4]; };
    CHECK(getRed(41, 22) == 255 && getRed(41, 60) == 255 && getRed(41, 75) == 0 && getRed(21, 79) == 255);
    CHECK(getRed(22, 22) == 0 && getRed(62, 79) == 255 && getRed(41, 10) == 0 && getRed(41, 90) == 0);
    // Strokes that meet don't cover each other: just below the middle bar of an E, next to its long one.
    Image other{100, 100, std::vector<unsigned char>(40000)};
    DrawText(other, 20, 80, 60, u"E", {255, 0, 0});
    CHECK(other.pixels[(54 * 100 + 20) * 4] == 255);
    // Letters without strokes of their own, letters at the edge, and one outside
    DrawText(letter, -10, 5, 60, u"\u3042\u00C9g", {0, 255, 0});
    DrawText(letter, 500, 500, 60, u"A", {0, 255, 0});
    CHECK(GetTextWidth(u"", 6) == 0 && GetTextWidth(u"AA", 6) > 2 * GetTextWidth(u"A", 6));
    // A long hint is made smaller and stays inside.
    Panel longer({std::u16string(64, u'W'), 16, Rule::Anything, u"No", u"Yes"});
    const Image wide = DrawPanel(longer, 640);
    CHECK(CountDifferent(empty, wide, 0, 0, 16, 60) == 0 && CountDifferent(empty, wide, 624, 0, 640, 60) == 0);
    CHECK(CountDifferent(empty, wide, 24, 0, 100, 60) > 50 && CountDifferent(empty, wide, 540, 0, 616, 60) > 50);
    CHECK(CountDifferent(empty, wide, 222, 418, 418, 468) > 50); // the other name for the button
    // A small window works as well.
    CHECK(DrawPanel(panel, 320).pixels != DrawPanel(longer, 320).pixels);
}

// The devices

static bool isAccepted;
static std::u16string result;
static int ends;

static void Ask() {
    CHECK(Keyboard::Open({u"Name", 8, Rule::NotEmptyOrBlank, {}, {}}, [](bool accepted, const std::u16string& text) {
        CHECK(!Keyboard::IsOpen());
        isAccepted = accepted;
        result = text;
        ends++;
    }));
    CHECK(Keyboard::IsOpen());
}

static void OpenAll() {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    for (const char* hint : {SDL_HINT_JOYSTICK_HIDAPI, SDL_HINT_JOYSTICK_MFI, SDL_HINT_JOYSTICK_IOKIT,
                             SDL_HINT_JOYSTICK_RAWINPUT, SDL_HINT_JOYSTICK_WGI, SDL_HINT_XINPUT_ENABLED}) {
        SDL_SetHint(hint, "0");
    }
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    UseManualClock();
    CHECK(OpenWindow("test") && OpenInput());
    CHECK(SDL_SetWindowSize(Video::GetWindow(), 400, 480));
    CHECK(UpdateWindow());
}

static void SendKey(SDL_Scancode key, bool isDown, bool isRepeat = false) {
    SDL_Event event{};
    event.type = isDown ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.scancode = key;
    event.key.down = isDown;
    event.key.repeat = isRepeat;
    CHECK(SDL_PushEvent(&event));
}

static void SendText(const char* text) {
    SDL_Event event{};
    event.type = SDL_EVENT_TEXT_INPUT;
    event.text.text = text;
    CHECK(SDL_PushEvent(&event));
}

static void Tap(SDL_Scancode key) {
    SendKey(key, true);
    SendKey(key, false);
    CHECK(UpdateWindow());
}

static void Click(bool isDown, float x, float y) {
    SDL_Event event{};
    event.type = isDown ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.down = isDown;
    event.button.x = 40 + x;
    event.button.y = 240 + y;
    CHECK(SDL_PushEvent(&event) && UpdateWindow());
}

static unsigned int GetHeld() {
    PadState pad;
    ReadPad(&pad);
    return pad.held;
}

static void Keys() {
    OpenAll();
    SendText("before");
    SendKey(SDL_SCANCODE_K, true); // the button A
    CHECK(UpdateWindow() && GetHeld() == kPadA);
    Ask();
    CHECK(!Keyboard::Open({u"", 8, Rule::Anything, {}, {}}, nullptr));
    CHECK(UpdateWindow() && GetHeld() == 0 && SDL_TextInputActive(Video::GetWindow()));
    SendKey(SDL_SCANCODE_K, true, true); // still held, which is no text
    SendText("k");
    SendKey(SDL_SCANCODE_K, false);
    SendKey(SDL_SCANCODE_K, true);
    SendText("K\xC3\xA9\xE3\x81\x82\xF0\x90\x81\x81"); // the last would be an A in 16 bits
    SendKey(SDL_SCANCODE_K, true, true);
    SendText("k");
    SendKey(SDL_SCANCODE_K, false);
    SendText("xy");
    SendKey(SDL_SCANCODE_BACKSPACE, true);
    SendKey(SDL_SCANCODE_BACKSPACE, true, true);
    SendKey(SDL_SCANCODE_BACKSPACE, false);
    CHECK(UpdateWindow() && GetHeld() == 0 && ends == 0);
    // The keys that stand for buttons do nothing else here.
    for (int i = 0; i < 2; i++) {
        SendKey(SDL_SCANCODE_K, true);
        CHECK(UpdateWindow());
        SendKey(SDL_SCANCODE_K, false);
        CHECK(UpdateWindow());
    }
    // The key that ends it is Start for the program, which sees it only after it was let go.
    SendKey(SDL_SCANCODE_RETURN, true);
    CHECK(UpdateWindow() && ends == 1 && isAccepted && result == u"K\u00E9k");
    CHECK(!SDL_TextInputActive(Video::GetWindow()) && UpdateWindow() && GetHeld() == 0);
    SendKey(SDL_SCANCODE_J, true);
    CHECK(UpdateWindow() && GetHeld() == kPadB);
    SendKey(SDL_SCANCODE_RETURN, false);
    SendKey(SDL_SCANCODE_J, false);
    CHECK(UpdateWindow() && GetHeld() == 0);
    SendKey(SDL_SCANCODE_RETURN, true);
    CHECK(UpdateWindow() && GetHeld() == kPadStart);
    // Held since before it opened, it does not end it.
    Ask();
    SendText("a");
    CHECK(UpdateWindow());
    SendText("a");
    SendKey(SDL_SCANCODE_RETURN, true, true);
    CHECK(UpdateWindow() && ends == 1);
    SendKey(SDL_SCANCODE_RETURN, false);
    Tap(SDL_SCANCODE_ESCAPE);
    CHECK(ends == 2 && !isAccepted && GetHeld() == 0);
    // Neither does Backspace delete then.
    SendKey(SDL_SCANCODE_BACKSPACE, true);
    CHECK(UpdateWindow());
    Ask();
    SendText("before");
    CHECK(UpdateWindow());
    SendText("b");
    SendKey(SDL_SCANCODE_BACKSPACE, true, true);
    SendKey(SDL_SCANCODE_BACKSPACE, false);
    Tap(SDL_SCANCODE_RETURN);
    CHECK(ends == 3 && isAccepted && result == u"b");
    // An empty text is not accepted, and a repeated Enter does not count.
    Ask();
    CHECK(UpdateWindow());
    SendKey(SDL_SCANCODE_KP_ENTER, true);
    CHECK(UpdateWindow());
    SendText("a");
    SendKey(SDL_SCANCODE_KP_ENTER, true, true);
    CHECK(UpdateWindow() && ends == 3);
    SendKey(SDL_SCANCODE_KP_ENTER, false);
    Tap(SDL_SCANCODE_KP_ENTER);
    CHECK(ends == 4 && isAccepted && result == u"a");
}

static void Mouse() {
    OpenAll();
    Click(true, 25, 79); // held since before
    Ask();
    CHECK(UpdateWindow() && UpdateWindow());
    TouchState touch;
    ReadTouch(&touch);
    CHECK(!touch.isTouched);
    Click(false, 25, 79);
    Click(true, 25, 79);
    CHECK(UpdateWindow() && UpdateWindow()); // once, however long it lasts
    Click(false, 25, 79);
    SendKey(SDL_SCANCODE_LSHIFT, true);
    CHECK(UpdateWindow());
    Click(true, 55, 79);
    Click(false, 55, 79);
    SendKey(SDL_SCANCODE_LSHIFT, false);
    CHECK(UpdateWindow());
    Click(true, 260, 221);
    CHECK(ends == 1 && isAccepted && result == u"Ab");
    ReadTouch(&touch);
    CHECK(!touch.isTouched && UpdateWindow());
    ReadTouch(&touch);
    CHECK(!touch.isTouched);
    Click(false, 260, 221);
    Click(true, 260, 221);
    ReadTouch(&touch);
    CHECK(touch.isTouched && touch.x == 260 && touch.y == 221);
}

static SDL_Joystick* joystick;

static void AddVirtual() {
    SDL_VirtualJoystickDesc description;
    SDL_INIT_INTERFACE(&description);
    description.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    description.naxes = SDL_GAMEPAD_AXIS_COUNT;
    description.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&description);
    CHECK(id != 0 && UpdateWindow());
    joystick = SDL_OpenJoystick(id);
    CHECK(joystick);
}

static void SetButton(SDL_GamepadButton button, bool isDown) {
    CHECK(SDL_SetJoystickVirtualButton(joystick, button, isDown) && UpdateWindow() && UpdateWindow());
}

static void PressButton(SDL_GamepadButton button) {
    SetButton(button, true);
    SetButton(button, false);
}

static void Controller() {
    OpenAll();
    AddVirtual();
    // By the 3DS's names: which of the controller's buttons is A depends on the input table.
    const auto find = [](unsigned int wanted) {
        for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; i++) {
            const auto button = static_cast<SDL_GamepadButton>(i);
            SetButton(button, true);
            const unsigned int held = GetHeld();
            SetButton(button, false);
            GetHeld();
            if (held == wanted) {
                return button;
            }
        }
        CHECK(false);
        return SDL_GAMEPAD_BUTTON_INVALID;
    };
    const SDL_GamepadButton a = find(kPadA), b = find(kPadB), x = find(kPadX), start = find(kPadStart),
                            right = find(kPadRight), down = find(kPadDown), up = find(kPadUp), left = find(kPadLeft);
    SetButton(a, true);
    Ask();
    CHECK(UpdateWindow() && UpdateWindow());
    SetButton(a, false);
    PressButton(right); // shows the mark on the first key
    PressButton(a);
    PressButton(x);
    PressButton(right);
    PressButton(down);
    PressButton(a);
    PressButton(up);
    PressButton(left);
    PressButton(a);
    PressButton(a);
    PressButton(b);
    // A direction that is held repeats: at once, after 400 ms, and then every 100 ms.
    SetButton(right, true);
    for (int i = 0; i < 399; i++) {
        AdvanceClock(kMillisecond);
        CHECK(UpdateWindow());
    }
    AdvanceClock(kMillisecond);
    CHECK(UpdateWindow() && UpdateWindow());
    AdvanceClock(100 * kMillisecond);
    CHECK(UpdateWindow());
    SetButton(right, false);
    PressButton(a); // three keys on
    // The left stick does the same.
    CHECK(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, 32767) && UpdateWindow() && UpdateWindow());
    PressButton(a);
    CHECK(GetHeld() == 0 && ends == 0);
    SetButton(start, true);
    CHECK(ends == 1 && isAccepted && result == u"Alade");
    // Both are still held.
    PadState pad;
    ReadPad(&pad);
    CHECK(pad.held == 0 && pad.x == 0);
    SetButton(start, false);
    CHECK(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, 0) && UpdateWindow() && UpdateWindow());
    CHECK(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, 32767) && UpdateWindow() && UpdateWindow());
    SetButton(start, true);
    ReadPad(&pad);
    CHECK(pad.held == (kPadStart | kCirclePadRight) && pad.x == kCirclePadRange);
}

static void Window() {
    OpenAll();
    const std::vector<unsigned char> white(kTopWidth * kTopHeight * 4, 255);
    ShowImages(white.data(), white.data());
    const auto getColor = [](int x, int y) {
        SDL_Surface* surface = Video::ReadWindow();
        Uint8 red, green, blue;
        CHECK(SDL_ReadSurfacePixel(surface, x, y, &red, &green, &blue, nullptr));
        SDL_DestroySurface(surface);
        return red << 16 | green << 8 | blue;
    };
    constexpr int kBack = 24 << 16 | 38 << 8 | 44;
    CHECK(getColor(42, 242) == 0xFFFFFF);
    Ask();
    CHECK(UpdateWindow() && getColor(42, 242) == kBack && getColor(357, 477) == kBack);
    CHECK(getColor(42, 237) == 0xFFFFFF && getColor(38, 242) == 0); // the top screen, and beside the lower one
    CHECK(SDL_SetWindowSize(Video::GetWindow(), 800, 960) && UpdateWindow() && getColor(84, 484) == kBack);
    SetScreensBlack(true);
    CHECK(getColor(84, 484) == kBack && getColor(84, 100) == 0);
    Video::ShowPointer(true, 100, 50); // for the panel, and only then on black screens
    CHECK(getColor(80 + 200, 480 + 100) == 0xFFFFFF);
    Video::ShowPointer(false, 0, 0);
    SetScreensBlack(false);
    // What was typed is drawn at the next chance.
    SendText("a");
    CHECK(UpdateWindow() && !Keyboard::NeedsDrawing());
    // New windows show it too, also at the size the last one had.
    for (int i = 0; i < 2; i++) {
        CloseWindow();
        CHECK(OpenWindow("test") && UpdateWindow());
        int width = 0, height = 0;
        CHECK(SDL_GetWindowSizeInPixels(Video::GetWindow(), &width, &height));
        const Video::Area area = Video::FitScreens(width, height).touch;
        CHECK(getColor(area.x + 2, area.y + 2) == kBack);
    }
    CHECK(SDL_SetWindowSize(Video::GetWindow(), 400, 480) && UpdateWindow() && getColor(42, 242) == kBack);
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.scancode = SDL_SCANCODE_ESCAPE;
    event.key.down = true;
    Keyboard::HandleEvent(event);
    Keyboard::Update({}, Video::GetWindow());
    CHECK(ends == 1 && Keyboard::NeedsDrawing()); // for the last time, without it
    CHECK(UpdateWindow() && !Keyboard::NeedsDrawing());
    ShowImages(white.data(), white.data());
    CHECK(getColor(42, 242) == 0xFFFFFF);
}

// The requests

alignas(0x1000) static char16_t memory[0x800];
static Handle notification, message, shared;

static SwkbdState MakeState() {
    SwkbdState state{};
    state.num_buttons_m1 = 1;
    state.valid_input = 2;
    state.filter_flags = 1u << 4;
    state.max_text_len = 8;
    state.initial_text_offset = -1;
    state.result = -1;
    state.version = 5;
    return state;
}

static SwkbdState RunKeyboard(const SwkbdState& state, Handle handle) {
    CHECK(APT_PrepareToStartLibraryApplet(APPID_SOFTWARE_KEYBOARD) == 0);
    CHECK(APT_StartLibraryApplet(APPID_SOFTWARE_KEYBOARD, &state, sizeof(state), handle) == 0);
    CHECK(Wait(message, kForever) == kSignalled);
    SwkbdState answer;
    unsigned int sender = 0, command = 0, size = 0;
    Handle none = 5;
    CHECK(APT_GlanceParameter(APPID_APPLICATION, &answer, sizeof(answer), &sender, &command, &size, &none) == 0);
    CHECK(sender == APPID_SOFTWARE_KEYBOARD && command == APTCMD_WAKEUP_EXIT && size == sizeof(answer) && none == 0);
    CHECK(APT_PrepareToStartLibraryApplet(APPID_SOFTWARE_KEYBOARD) == kMessageWaiting);
    CHECK(APT_StartLibraryApplet(APPID_SOFTWARE_KEYBOARD, &state, sizeof(state), handle) == kMessageWaiting);
    CHECK(APT_ReceiveParameter(0x101, &answer, sizeof(answer), nullptr, nullptr, nullptr, nullptr) == kMessageForOther);
    std::memset(&answer, 0, sizeof(answer));
    CHECK(APT_ReceiveParameter(APPID_APPLICATION, &answer, sizeof(answer), nullptr, nullptr, nullptr, nullptr) == 0);
    CHECK(APT_ReceiveParameter(APPID_APPLICATION, &answer, sizeof(answer), nullptr, nullptr, nullptr, nullptr) ==
          kNoMessage);
    return answer;
}

static int hostStep;

static void PlayRequests() {
    CHECK(UpdateWindow());
    if (!Keyboard::IsOpen()) {
        return;
    }
    CHECK(UpdateWindow()); // it may have been asked for just after the last one
    if (hostStep++ == 0) {
        SendText("Link");
        SendKey(SDL_SCANCODE_RETURN, true);
        SendKey(SDL_SCANCODE_RETURN, false);
    } else if (hostStep == 3) {
        SendText("Tatl");
        SendKey(SDL_SCANCODE_ESCAPE, true);
        SendKey(SDL_SCANCODE_ESCAPE, false);
    }
    CHECK(UpdateWindow());
}

static void RequestsMain(void*) {
    unsigned int sender = 5, command = 0, size = 5;
    CHECK(APT_ReceiveParameter(APPID_APPLICATION, nullptr, 0, nullptr, nullptr, nullptr, nullptr) == kNoMessage);
    CHECK(APT_Initialize(APPID_APPLICATION, 0, &notification, &message) == 0);
    CHECK(APT_Initialize(APPID_APPLICATION, 0, &notification, &message) == kAlreadyThere);
    CHECK(Wait(message, 0) == kSignalled && Wait(message, 0) == kTimedOut && Wait(notification, 0) == kTimedOut);
    CHECK(APT_ReceiveParameter(APPID_APPLICATION, nullptr, 0, &sender, &command, &size, nullptr) == 0);
    CHECK(sender == 0 && command == APTCMD_WAKEUP && size == 0);

    // Another program gives back what it got, as much as there is room for.
    CHECK(APT_PrepareToStartLibraryApplet(0x408) == 0);
    CHECK(APT_PrepareToStartLibraryApplet(0x408) == kAlreadyThere);
    CHECK(APT_StartLibraryApplet(0x408, "abcd", 4, 0) == 0 && Wait(message, 0) == kSignalled);
    char bytes[4] = {};
    CHECK(APT_ReceiveParameter(APPID_APPLICATION, bytes, 2, &sender, &command, &size, nullptr) == 0);
    CHECK(sender == 0x408 && command == APTCMD_WAKEUP_EXIT && size == 2 && std::memcmp(bytes, "ab\0\0", 4) == 0);

    std::fill(std::begin(memory), std::end(memory), u'#');
    shared = NewSharedMemory(memory, sizeof(memory));
    SwkbdState answer = RunKeyboard(MakeState(), shared);
    CHECK(answer.result == SWKBD_D1_CLICK1 && answer.text_offset == 0 && answer.text_length == 4);
    CHECK(std::u16string(memory) == u"Link" && memory[5] == u'#');
    CHECK(answer.max_text_len == 8 && answer.version == 5); // the rest stays
    hostStep = 2;
    answer = RunKeyboard(MakeState(), shared);
    CHECK(answer.result == SWKBD_D1_CLICK0 && answer.text_length == 0 && std::u16string(memory) == u"Link");

    // What the panel can't do ends it at once.
    const auto isRefused = [&](auto change, Handle handle) {
        SwkbdState state = MakeState();
        change(state);
        return RunKeyboard(state, handle).result == SWKBD_INVALID_INPUT;
    };
    CHECK(isRefused([](SwkbdState& state) { state.type = 2; }, shared));
    CHECK(isRefused([](SwkbdState& state) { state.num_buttons_m1 = 2; }, shared));
    CHECK(isRefused([](SwkbdState& state) { state.valid_input = 5; }, shared));
    CHECK(isRefused([](SwkbdState& state) { state.password_mode = 1; }, shared));
    CHECK(isRefused([](SwkbdState& state) { state.is_parental_screen = 1; }, shared));
    CHECK(isRefused([](SwkbdState& state) { state.filter_flags |= 1; }, shared));
    CHECK(isRefused([](SwkbdState& state) { state.max_text_len = 0; }, shared));
    CHECK(isRefused([](SwkbdState& state) { state.max_text_len = 17; }, shared));
    CHECK(isRefused([](SwkbdState& state) { state.multiline = true; }, shared));
    CHECK(isRefused([](SwkbdState& state) { state.initial_text_offset = 0; }, shared));
    CHECK(isRefused([](SwkbdState&) {}, 0));
    CHECK(isRefused([](SwkbdState&) {}, NewSharedMemory(memory, 17)));
}

static void Requests() {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    CHECK(OpenWindow("test"));
    CHECK(RunProgram(RequestsMain, nullptr, 30, PlayRequests) == 0);
    CHECK(GetSharedMemory(shared, nullptr) == memory); // its own handle is closed, and not the program's
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"rules", Rules},         {"text", Text},         {"touches", Touches},
                              {"marks", Marks},         {"characters", Characters}, {"pictures", Pictures},
                              {"keys", Keys},           {"mouse", Mouse},       {"controller", Controller},
                              {"window", Window},       {"requests", Requests}};
    return RunCase(cases, argc, argv);
}
