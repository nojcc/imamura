// Sends SDL the events of a keyboard and a mouse, and uses its virtual controller, so no device is needed.
#include "imamura/input.h"

#include <cmath>
#include <string>

#include <SDL3/SDL.h>

#include "imamura/time.h"
#include "imamura/video.h"
#include "input/map.h"
#include "test.h"
#include "video/window.h"

using namespace Imamura;

constexpr Nanoseconds kMillisecond = 1000000;

// A window of 400 by 480, in which the touch screen starts at 40, 240, and a clock moved by hand.
static void Open() {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    // Controllers of the machine that runs the test must not take part.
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

static void SendKey(SDL_Scancode key, bool isDown) {
    SDL_Event event{};
    event.type = isDown ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.scancode = key;
    event.key.down = isDown;
    CHECK(SDL_PushEvent(&event));
}

static void SendButton(int button, bool isDown, float x, float y) {
    SDL_Event event{};
    event.type = isDown ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.button = static_cast<Uint8>(button);
    event.button.down = isDown;
    event.button.x = x;
    event.button.y = y;
    CHECK(SDL_PushEvent(&event));
}

static void SendMove(float x, float y, float relativeX, float relativeY) {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.x = x;
    event.motion.y = y;
    event.motion.xrel = relativeX;
    event.motion.yrel = relativeY;
    CHECK(SDL_PushEvent(&event));
}

static PadState GetPad() {
    CHECK(UpdateWindow());
    PadState pad;
    ReadPad(&pad);
    return pad;
}

static bool IsTouchedAt(int x, int y) {
    CHECK(UpdateWindow());
    TouchState touch;
    ReadTouch(&touch);
    return touch.isTouched && touch.x == x && touch.y == y;
}

static bool IsTouched() {
    CHECK(UpdateWindow());
    TouchState touch;
    ReadTouch(&touch);
    return touch.isTouched;
}

static MotionState GetMotion() {
    CHECK(UpdateWindow());
    MotionState motion;
    ReadMotion(&motion);
    return motion;
}

static bool IsNear(float value, float expected, float tolerance) {
    return std::fabs(value - expected) <= tolerance;
}

static void Keys() {
    Open();
    const std::pair<SDL_Scancode, unsigned int> keys[] = {
        {SDL_SCANCODE_K, 1u << 0},       {SDL_SCANCODE_J, 1u << 1},      {SDL_SCANCODE_BACKSPACE, 1u << 2},
        {SDL_SCANCODE_RETURN, 1u << 3},  {SDL_SCANCODE_RIGHT, 1u << 4},  {SDL_SCANCODE_LEFT, 1u << 5},
        {SDL_SCANCODE_UP, 1u << 6},      {SDL_SCANCODE_DOWN, 1u << 7},   {SDL_SCANCODE_E, 1u << 8},
        {SDL_SCANCODE_Q, 1u << 9},       {SDL_SCANCODE_I, 1u << 10},     {SDL_SCANCODE_U, 1u << 11},
        {SDL_SCANCODE_D, 1u << 28},      {SDL_SCANCODE_A, 1u << 29},     {SDL_SCANCODE_W, 1u << 30},
        {SDL_SCANCODE_S, 1u << 31},
    };
    CHECK(GetPad().held == 0);
    for (auto [key, bit] : keys) {
        SendKey(key, true);
        PadState pad = GetPad();
        CHECK(pad.held == bit && pad.pressed == bit && pad.released == 0);
        pad = GetPad();
        CHECK(pad.held == bit && pad.pressed == 0 && pad.released == 0);
        SendKey(key, false);
        pad = GetPad();
        CHECK(pad.held == 0 && pad.pressed == 0 && pad.released == bit);
    }
    SendKey(SDL_SCANCODE_K, true);
    SendKey(SDL_SCANCODE_J, true);
    CHECK(GetPad().held == (kPadA | kPadB));
}

static void Taps() {
    // A press and its end between two reads are reported once.
    Open();
    SendKey(SDL_SCANCODE_K, true);
    SendKey(SDL_SCANCODE_K, false);
    PadState pad = GetPad();
    CHECK(pad.held == kPadA && pad.pressed == kPadA);
    pad = GetPad();
    CHECK(pad.held == 0 && pad.released == kPadA);
    // One that was already reported ends at once, however often the window was updated in between.
    SendKey(SDL_SCANCODE_K, true);
    CHECK(GetPad().held == kPadA);
    CHECK(UpdateWindow() && UpdateWindow());
    SendKey(SDL_SCANCODE_K, false);
    CHECK(GetPad().held == 0);
    SendButton(SDL_BUTTON_LEFT, true, 50, 260);
    SendButton(SDL_BUTTON_LEFT, false, 50, 260);
    CHECK(IsTouchedAt(10, 20));
    CHECK(!IsTouched());
}

static void CirclePad() {
    Open();
    SendKey(SDL_SCANCODE_D, true);
    PadState pad = GetPad();
    CHECK(pad.x == 156 && pad.y == 0);
    SendKey(SDL_SCANCODE_W, true); // the corner is as far from the centre as the sides
    pad = GetPad();
    CHECK(pad.x == 110 && pad.y == 110 && pad.held == (kCirclePadRight | kCirclePadUp));
    SendKey(SDL_SCANCODE_A, true); // left and right cancel out
    pad = GetPad();
    CHECK(pad.x == 0 && pad.y == 156 && pad.held == kCirclePadUp);
}

static void DeadZones() {
    struct Case {
        DeadZone zone;
        int inner, x, y, expectedX, expectedY;
    };
    for (const Case& c : {
             // Along the way it is pushed: 46 is still nothing, and 145 is all of it.
             Case{kRoundDeadZone, 46, 0, 0, 0, 0},
             Case{kRoundDeadZone, 46, 45, 0, 0, 0},
             Case{kRoundDeadZone, 46, 46, 0, 0, 0},
             Case{kRoundDeadZone, 46, 47, 0, 1, 0},
             Case{kRoundDeadZone, 46, 0, -144, 0, -98},
             Case{kRoundDeadZone, 46, 145, 0, 99, 0},
             Case{kRoundDeadZone, 46, -156, 0, -99, 0},
             Case{kRoundDeadZone, 46, 30, 40, 2, 3}, // 50 from the centre leaves 4, which is 2.4 and 3.2
             Case{kRoundDeadZone, 46, -30, -40, -2, -3},
             Case{kRoundDeadZone, 46, 130, 20, 84, 13}, // 84.53 and 13.01, just enough for 13
             Case{kRoundDeadZone, 46, 110, 110, 70, 70}, // 99 at 45 degrees
             Case{kRoundDeadZone, 46, 32, 33, 0, 0},     // 45.97 from the centre
             // On each axis by itself, and then no further than 109 from the centre
             Case{kCrossDeadZone, 36, 36, -36, 0, 0},
             Case{kCrossDeadZone, 36, 37, -37, 1, -1},
             Case{kCrossDeadZone, 36, 36, 100, 0, 64},
             Case{kCrossDeadZone, 36, -156, 36, -109, 0},
             Case{kCrossDeadZone, 36, 110, 110, 74, 74},
             Case{kCrossDeadZone, 36, 120, 120, 77, 77},
         }) {
        PadState pad{kPadA, kPadB, kPadX, c.x, c.y};
        ApplyDeadZone(&pad, c.zone, c.inner, 145);
        CHECK(pad.x == c.expectedX && pad.y == c.expectedY);
        CHECK(pad.held == kPadA && pad.pressed == kPadB && pad.released == kPadX);
    }
}

static void Mouse() {
    Open();
    SendButton(SDL_BUTTON_LEFT, true, 40, 240);
    CHECK(IsTouchedAt(0, 0));
    SendMove(359, 479, 0, 0);
    CHECK(IsTouchedAt(319, 239));
    SendMove(5, 100, 0, 0); // a touch that leaves the screen stays at its edge
    CHECK(IsTouchedAt(0, 0));
    SendButton(SDL_BUTTON_LEFT, false, 5, 100);
    CHECK(!IsTouched());
    SendMove(200, 300, 0, 0); // moving alone does not touch
    CHECK(!IsTouched());
    SendButton(SDL_BUTTON_LEFT, true, 200, 100); // neither does a click on the top screen that moves down
    SendMove(200, 300, 0, 0);
    CHECK(!IsTouched());
    SendButton(SDL_BUTTON_LEFT, false, 200, 300);
    SendButton(SDL_BUTTON_RIGHT, true, 200, 300);
    CHECK(!IsTouched());
}

static void Focus() {
    Open();
    SendKey(SDL_SCANCODE_K, true);
    SendButton(SDL_BUTTON_LEFT, true, 100, 300);
    CHECK(GetPad().held == kPadA && IsTouched());
    SDL_Event event{};
    event.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    CHECK(SDL_PushEvent(&event));
    CHECK(GetPad().held == 0 && !IsTouched());
}

static void WriteFile(const char* path, const std::string& text) {
    CHECK(SDL_SaveFile(path, text.data(), text.size()));
}

static void Map() {
    Input::Map map;
    CHECK(Input::ParseMap(Input::WriteMap(Input::GetDefaultMap()), &map).empty());
    CHECK(map == Input::GetDefaultMap());

    Open();
    const char* path = "input_test_map.txt";
    WriteFile(path, "# a comment\r\n\r\n  A =  key Left Ctrl \r\nA = key =\nCircle Pad up = button north\nB = axis -rightx\n");
    CHECK(LoadInputMap(path));
    SendKey(SDL_SCANCODE_K, true);
    CHECK(GetPad().held == 0);
    SendKey(SDL_SCANCODE_LCTRL, true);
    CHECK(GetPad().held == kPadA);
    SendKey(SDL_SCANCODE_LCTRL, false);
    SendKey(SDL_SCANCODE_EQUALS, true);
    CHECK(GetPad().held == kPadA);
    SendKey(SDL_SCANCODE_EQUALS, false);
    CHECK(SaveInputMap(path));
    ResetInputMap();
    CHECK(GetPad().held == kPadA); // K again
    CHECK(LoadInputMap(path));
    CHECK(GetPad().held == 0);
    CHECK(SDL_RemovePath(path));
}

static void MapMistakes() {
    const std::pair<const char*, const char*> mistakes[] = {
        {"A = key K\nTurbo = key T\n", "line 2: there is no control named \"Turbo\""},
        {"A\n", "line 1: there is no control named \"A\""},
        {"A = key Any\n", "line 1: there is no key named \"Any\""},
        {"A = button a\n", "line 1: there is no button named \"a\""},
        {"A = button\n", "line 1: there is no button named \"\""},
        {"A = axis leftx\n", "line 1: there is no axis named \"leftx\"; it needs a + or - in front"},
        {"A = K\n", "line 1: \"K\" is not a key, button or axis"},
    };
    for (auto [text, problem] : mistakes) {
        Input::Map map = Input::GetDefaultMap();
        CHECK(Input::ParseMap(text, &map) == problem);
        CHECK(map == Input::GetDefaultMap());
    }
    Open();
    const char* path = "input_test_mistake.txt";
    WriteFile(path, "B = key K\nB = what\n");
    CHECK(!LoadInputMap(path) && !LoadInputMap("no such file"));
    CHECK(SDL_RemovePath(path));
    SendKey(SDL_SCANCODE_K, true);
    CHECK(GetPad().held == kPadA);
}

struct VirtualController {
    SDL_JoystickID id;
    SDL_Joystick* joystick;
};

static VirtualController Attach() {
    const SDL_VirtualJoystickTouchpadDesc touchpad{1, {}};
    const SDL_VirtualJoystickSensorDesc sensors[] = {{SDL_SENSOR_GYRO, 250}, {SDL_SENSOR_ACCEL, 250}};
    SDL_VirtualJoystickDesc description;
    SDL_INIT_INTERFACE(&description);
    description.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    description.naxes = SDL_GAMEPAD_AXIS_COUNT;
    description.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    description.ntouchpads = 1;
    description.touchpads = &touchpad;
    description.nsensors = 2;
    description.sensors = sensors;
    description.name = "test";
    VirtualController controller;
    controller.id = SDL_AttachVirtualJoystick(&description);
    controller.joystick = SDL_OpenJoystick(controller.id);
    CHECK(controller.joystick);
    // The triggers rest at the low end of their axis.
    CHECK(SDL_SetJoystickVirtualAxis(controller.joystick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN));
    CHECK(SDL_SetJoystickVirtualAxis(controller.joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN));
    CHECK(GetPad().pressed == 0);
    return controller;
}

static void Controller() {
    Open();
    const VirtualController controller = Attach();
    const std::pair<SDL_GamepadButton, unsigned int> buttons[] = {
        {SDL_GAMEPAD_BUTTON_EAST, kPadA},           {SDL_GAMEPAD_BUTTON_SOUTH, kPadB},
        {SDL_GAMEPAD_BUTTON_NORTH, kPadX},          {SDL_GAMEPAD_BUTTON_WEST, kPadY},
        {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, kPadL},  {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, kPadR},
        {SDL_GAMEPAD_BUTTON_START, kPadStart},      {SDL_GAMEPAD_BUTTON_BACK, kPadSelect},
        {SDL_GAMEPAD_BUTTON_DPAD_UP, kPadUp},       {SDL_GAMEPAD_BUTTON_DPAD_DOWN, kPadDown},
        {SDL_GAMEPAD_BUTTON_DPAD_LEFT, kPadLeft},   {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, kPadRight},
    };
    for (auto [button, bit] : buttons) {
        CHECK(SDL_SetJoystickVirtualButton(controller.joystick, button, true));
        CHECK(GetPad().held == bit);
        CHECK(SDL_SetJoystickVirtualButton(controller.joystick, button, false));
        CHECK(GetPad().held == 0);
    }
    CHECK(SDL_SetJoystickVirtualAxis(controller.joystick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MAX));
    CHECK(GetPad().held == kPadL);
}

static void Stick() {
    Open();
    const VirtualController controller = Attach();
    const auto move = [&](float x, float y) {
        SDL_SetJoystickVirtualAxis(controller.joystick, SDL_GAMEPAD_AXIS_LEFTX, static_cast<Sint16>(x * 32767));
        SDL_SetJoystickVirtualAxis(controller.joystick, SDL_GAMEPAD_AXIS_LEFTY, static_cast<Sint16>(y * 32767));
        return GetPad();
    };
    PadState pad = move(0.1f, -0.1f); // inside the dead zone
    CHECK(pad.x == 0 && pad.y == 0 && pad.held == 0);
    pad = move(1, 0);
    CHECK(pad.x == 156 && pad.y == 0 && pad.held == kCirclePadRight);
    pad = move(0, 1); // SDL's sticks are positive down
    CHECK(pad.x == 0 && pad.y == -156 && pad.held == kCirclePadDown);
    pad = move(-1, -1);
    CHECK(pad.x == -110 && pad.y == 110 && pad.held == (kCirclePadLeft | kCirclePadUp));
    pad = move(0.575f, 0); // half of what is outside the dead zone
    CHECK(pad.x == 78);
    pad = move(0.37f, 0);
    CHECK(pad.x == 40 && pad.held == 0);
    pad = move(0.38f, 0);
    CHECK(pad.x == 42 && pad.held == kCirclePadRight);
}

static void Touchpad() {
    Open();
    const VirtualController controller = Attach();
    CHECK(SDL_SetJoystickVirtualTouchpad(controller.joystick, 0, 0, true, 0.5f, 0.25f, 1));
    CHECK(IsTouchedAt(160, 60));
    CHECK(SDL_SetJoystickVirtualTouchpad(controller.joystick, 0, 0, true, 1, 1, 1));
    CHECK(IsTouchedAt(319, 239));
    CHECK(SDL_SetJoystickVirtualTouchpad(controller.joystick, 0, 0, false, 1, 1, 0));
    CHECK(!IsTouched());
}

// Whether the window shows the pointer's white centre at a pixel of the touch screen.
static bool HasPointerAt(int x, int y) {
    SDL_Surface* surface = Video::ReadWindow();
    Uint8 red = 0;
    CHECK(SDL_ReadSurfacePixel(surface, 40 + x, 240 + y, &red, nullptr, nullptr, nullptr));
    SDL_DestroySurface(surface);
    return red == 255;
}

static void Pointer() {
    Open();
    const VirtualController controller = Attach();
    CHECK(!HasPointerAt(160, 120));
    CHECK(SDL_SetJoystickVirtualButton(controller.joystick, SDL_GAMEPAD_BUTTON_RIGHT_STICK, true));
    CHECK(IsTouchedAt(160, 120) && HasPointerAt(160, 120));
    // Half a second to the right and up, in steps of a frame.
    CHECK(SDL_SetJoystickVirtualAxis(controller.joystick, SDL_GAMEPAD_AXIS_RIGHTX, SDL_JOYSTICK_AXIS_MAX));
    CHECK(UpdateWindow());
    for (int i = 0; i < 25; i++) {
        AdvanceClock(20 * kMillisecond);
        CHECK(UpdateWindow());
    }
    TouchState touch;
    ReadTouch(&touch);
    CHECK(touch.isTouched && std::abs(touch.x - 280) <= 1 && touch.y == 120);
    CHECK(HasPointerAt(touch.x, 120) && !HasPointerAt(160, 120));
    for (int i = 0; i < 50; i++) { // it stops at the edge
        AdvanceClock(20 * kMillisecond);
        CHECK(UpdateWindow());
    }
    CHECK(IsTouchedAt(319, 120));
    CHECK(SDL_SetJoystickVirtualAxis(controller.joystick, SDL_GAMEPAD_AXIS_RIGHTX, 0));
    CHECK(SDL_SetJoystickVirtualButton(controller.joystick, SDL_GAMEPAD_BUTTON_RIGHT_STICK, false));
    CHECK(UpdateWindow());
    CHECK(!HasPointerAt(160, 120) && HasPointerAt(319, 120));
    AdvanceClock(3001 * kMillisecond);
    CHECK(UpdateWindow() && !HasPointerAt(319, 120));
}

static void SendSensor(const VirtualController& controller, SDL_SensorType type, float x, float y, float z) {
    const float data[3] = {x, y, z};
    CHECK(SDL_SendJoystickVirtualSensorData(controller.joystick, type, 0, data, 3));
}

static void Sensors() {
    Open();
    const VirtualController controller = Attach();
    MotionState motion = GetMotion();
    CHECK(motion.direction[0] == 1 && motion.direction[4] == 1 && motion.direction[8] == 1);
    CHECK(motion.acceleration[1] == -1);

    // Held flat, with its right side a little lower: gravity pulls the 3DS toward its right, which is negative.
    SendSensor(controller, SDL_SENSOR_ACCEL, -0.1f * SDL_STANDARD_GRAVITY, SDL_STANDARD_GRAVITY, 0);
    motion = GetMotion();
    CHECK(IsNear(motion.acceleration[0], -0.1f, 0.001f) && IsNear(motion.acceleration[1], -1, 0.001f));
    ResetMotion();
    SendSensor(controller, SDL_SENSOR_ACCEL, 0, SDL_STANDARD_GRAVITY, 0);

    // SDL's positive y turns to the left: the 3DS's away axis swings toward its left axis.
    SendSensor(controller, SDL_SENSOR_GYRO, 0, SDL_PI_F, 0);
    CHECK(UpdateWindow());
    AdvanceClock(200 * kMillisecond);
    motion = GetMotion();
    CHECK(IsNear(motion.direction[6], std::sin(SDL_PI_F / 5), 0.02f));
    CHECK(IsNear(motion.direction[8], std::cos(SDL_PI_F / 5), 0.02f));

    // SDL's positive x tilts the far side up.
    SendSensor(controller, SDL_SENSOR_GYRO, 0, 0, 0);
    CHECK(UpdateWindow());
    AdvanceClock(1000 * kMillisecond);
    CHECK(UpdateWindow());
    ResetMotion();
    SendSensor(controller, SDL_SENSOR_GYRO, SDL_PI_F, 0, 0);
    CHECK(UpdateWindow());
    AdvanceClock(100 * kMillisecond);
    motion = GetMotion();
    CHECK(motion.direction[7] > 0.25f && IsNear(motion.direction[6], 0, 0.02f));
}

static void MouseMotion() {
    Open();
    SendMove(200, 300, 50, 0); // without the key nothing turns
    CHECK(GetMotion().direction[0] == 1);
    SendKey(SDL_SCANCODE_LSHIFT, true);
    CHECK(UpdateWindow());
    CHECK(SDL_GetWindowRelativeMouseMode(Video::GetWindow()));
    SendMove(200, 300, 500, 0); // right by 30 degrees
    MotionState motion = GetMotion();
    CHECK(IsNear(motion.direction[6], -0.5f, 0.001f) && IsNear(motion.acceleration[1], -1, 0.001f));
    ResetMotion();
    SendMove(200, 300, 0, 500); // toward the user, down by 30
    motion = GetMotion();
    CHECK(IsNear(motion.direction[7], -0.5f, 0.001f));
    CHECK(IsNear(motion.acceleration[2], 0.5f, 0.001f)); // the sensor agrees with the direction
    SendButton(SDL_BUTTON_LEFT, true, 200, 300);
    CHECK(!IsTouched());
    SendKey(SDL_SCANCODE_LSHIFT, false);
    CHECK(UpdateWindow());
    CHECK(!SDL_GetWindowRelativeMouseMode(Video::GetWindow()));
    CHECK(IsNear(GetMotion().direction[7], -0.5f, 0.001f)); // and it stays where it was put
}

static void Reconnect() {
    Open();
    const VirtualController first = Attach();
    CHECK(SDL_SetJoystickVirtualButton(first.joystick, SDL_GAMEPAD_BUTTON_EAST, true));
    SendSensor(first, SDL_SENSOR_GYRO, 0, 3, 0);
    CHECK(GetPad().held == kPadA);
    SDL_CloseJoystick(first.joystick);
    CHECK(SDL_DetachVirtualJoystick(first.id));
    CHECK(GetPad().held == 0); // what it held is let go
    ResetMotion();
    AdvanceClock(500 * kMillisecond);
    CHECK(GetMotion().direction[0] == 1); // and it no longer turns
    const VirtualController second = Attach();
    CHECK(SDL_SetJoystickVirtualButton(second.joystick, SDL_GAMEPAD_BUTTON_SOUTH, true));
    CHECK(GetPad().held == kPadB);
    CloseInput();
    CHECK(GetPad().held == 0);
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"keys", Keys},         {"taps", Taps},     {"circle_pad", CirclePad},     {"mouse", Mouse},
        {"dead_zones", DeadZones},
        {"focus", Focus},       {"map", Map},       {"map_mistakes", MapMistakes}, {"controller", Controller},
        {"stick", Stick},       {"touchpad", Touchpad},                            {"pointer", Pointer},
        {"sensors", Sensors},   {"mouse_motion", MouseMotion},                     {"reconnect", Reconnect},
    };
    return RunCase(cases, argc, argv);
}
