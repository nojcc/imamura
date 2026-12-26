#include "input/input.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <mutex>
#include <string>

#include <SDL3/SDL.h>

#include "imamura/input.h"
#include "imamura/time.h"
#include "imamura/video.h"
#include "input/map.h"
#include "input/motion.h"
#include "keyboard/keyboard.h"
#include "video/window.h"

namespace Imamura {
namespace Input {
namespace {

constexpr int kCirclePadThreshold = 41; // from which the pad's direction bits are set
constexpr float kPressed = 0.5f;        // how far a trigger or stick goes before it counts as a button
constexpr float kStickDeadZone = 0.15f;
constexpr float kPointerSpeed = 240;            // touch screen pixels a second, with the stick all the way
constexpr float kMouseTurn = 0.06f;             // degrees for each unit the mouse moves
constexpr Nanoseconds kPointerTime = 3000000000; // for which the pointer stays visible

struct Controller {
    SDL_Gamepad* gamepad = nullptr;
    SDL_JoystickID id = 0;
    bool buttons[SDL_GAMEPAD_BUTTON_COUNT] = {};
    float axes[SDL_GAMEPAD_AXIS_COUNT] = {};
    bool isTouched = false; // its touchpad
    int touchX = 0;
    int touchY = 0;
};

struct State {
    std::mutex mutex;
    Map map = GetDefaultMap();

    // What the devices do now.
    bool keys[SDL_SCANCODE_COUNT] = {};
    std::vector<Controller> controllers;
    bool isMouseDown = false; // since a click on the touch screen
    int mouseX = 0;
    int mouseY = 0;
    float pointerX = kTouchWidth / 2;
    float pointerY = kTouchHeight / 2;
    Nanoseconds pointerEnd = 0; // when the pointer disappears
    Nanoseconds lastUpdate = 0;

    // What that makes on the 3DS.
    unsigned int buttons = 0;
    int circleX = 0;
    int circleY = 0;
    TouchState touch = {};
    bool isTurnedByMouse = false;
    Motion motion;
    SDL_JoystickID motionController = 0; // the one whose sensors are used
    bool hasAcceleration = false;
    Vector acceleration; // positive upwards at rest

    unsigned int buttonsRead = 0; // held at the last read
    unsigned int buttonsSeen = 0; // pressed since then
    bool wasTouched = false;      // whether a touch began since the last read

    // While the panel for entering text is open, all input is for it. What is still held when it closes only reaches
    // the program once it was let go.
    Keyboard::Controls panelControls = {};
    unsigned int blockedButtons = 0;
    bool isCircleBlocked = false;
    bool isTouchBlocked = false;
};
State& state = *new State; // never destroyed, because a program may end while other threads still run
bool isListening = false; // used on the main thread only

float GetValue(Control control, bool usesKeys = true) {
    float value = 0;
    for (const Binding& binding : state.map) {
        if (binding.control != control) {
            continue;
        }
        if (binding.kind == Kind::Key && usesKeys) {
            value = std::max(value, state.keys[binding.code] ? 1.0f : 0.0f);
        }
        for (const Controller& controller : state.controllers) {
            if (binding.kind == Kind::Button) {
                value = std::max(value, controller.buttons[binding.code] ? 1.0f : 0.0f);
            } else if (binding.kind == Kind::Axis) {
                value = std::max(value, controller.axes[binding.code] * static_cast<float>(binding.direction));
            }
        }
    }
    return value;
}

// The position of a stick made of four controls, inside a circle of radius 1. The dead zone is taken out of it.
void GetStick(Control right, Control left, Control up, Control down, float* x, float* y, bool usesKeys = true) {
    *x = GetValue(right, usesKeys) - GetValue(left, usesKeys);
    *y = GetValue(up, usesKeys) - GetValue(down, usesKeys);
    const float length = std::sqrt(*x * *x + *y * *y);
    if (length <= kStickDeadZone) {
        *x = *y = 0;
        return;
    }
    const float wanted = std::min(1.0f, (length - kStickDeadZone) / (1 - kStickDeadZone));
    *x *= wanted / length;
    *y *= wanted / length;
}

struct Pad {
    unsigned int buttons = 0;
    int x = 0;
    int y = 0;
};

Pad GetPad(bool usesKeys) {
    float x = 0;
    float y = 0;
    GetStick(kCircleRight, kCircleLeft, kCircleUp, kCircleDown, &x, &y, usesKeys);
    Pad pad;
    pad.x = static_cast<int>(std::lround(x * kCirclePadRange));
    pad.y = static_cast<int>(std::lround(y * kCirclePadRange));
    for (int button = 0; button < kButtonCount; button++) {
        pad.buttons |= GetValue(static_cast<Control>(button), usesKeys) >= kPressed ? 1u << button : 0;
    }
    pad.buttons |= pad.x >= kCirclePadThreshold ? kCirclePadRight : 0;
    pad.buttons |= pad.x <= -kCirclePadThreshold ? kCirclePadLeft : 0;
    pad.buttons |= pad.y >= kCirclePadThreshold ? kCirclePadUp : 0;
    pad.buttons |= pad.y <= -kCirclePadThreshold ? kCirclePadDown : 0;
    return pad;
}

TouchState GetTouch(bool usesKeys) {
    if (state.isMouseDown) {
        return {true, state.mouseX, state.mouseY};
    }
    if (GetValue(kPointerTouch, usesKeys) >= kPressed) {
        return {true, static_cast<int>(state.pointerX), static_cast<int>(state.pointerY)};
    }
    TouchState touch = {false, state.touch.x, state.touch.y};
    for (const Controller& controller : state.controllers) {
        if (controller.isTouched) {
            touch = {true, controller.touchX, controller.touchY};
        }
    }
    return touch;
}

// Works out what the devices make on the 3DS.
void Refresh() {
    Pad pad = GetPad(true);
    TouchState touch = GetTouch(true);
    const bool isPanelOpen = Keyboard::IsOpen();
    if (isPanelOpen) {
        const TouchState panelTouch = GetTouch(false);
        state.panelControls = {GetPad(false).buttons, panelTouch.isTouched, panelTouch.x, panelTouch.y};
        state.buttonsSeen = 0;
        state.wasTouched = false;
    }
    const bool isPushed = pad.x != 0 || pad.y != 0;
    state.blockedButtons = isPanelOpen ? pad.buttons : state.blockedButtons & pad.buttons;
    state.isCircleBlocked = isPushed && (isPanelOpen || state.isCircleBlocked);
    state.isTouchBlocked = touch.isTouched && (isPanelOpen || state.isTouchBlocked);
    if (state.isCircleBlocked) {
        pad.x = pad.y = 0;
        pad.buttons &= ~(kCirclePadRight | kCirclePadLeft | kCirclePadUp | kCirclePadDown);
    }
    pad.buttons &= ~state.blockedButtons;
    if (state.isTouchBlocked) {
        touch = {false, state.touch.x, state.touch.y};
    }

    state.circleX = pad.x;
    state.circleY = pad.y;
    state.buttonsSeen |= pad.buttons & ~state.buttons;
    state.buttons = pad.buttons;
    state.wasTouched |= touch.isTouched && !state.touch.isTouched;
    state.touch = touch;
    state.isTurnedByMouse = !isPanelOpen && GetValue(kMouseMotion) >= kPressed;
}

Controller* FindController(SDL_JoystickID id) {
    const auto found = std::find_if(state.controllers.begin(), state.controllers.end(),
                                    [id](const Controller& controller) { return controller.id == id; });
    return found == state.controllers.end() ? nullptr : &*found;
}

// Uses the sensors of the first controller that has a gyroscope.
void ChooseMotionController() {
    SDL_JoystickID chosen = 0;
    for (const Controller& controller : state.controllers) {
        if (SDL_GamepadHasSensor(controller.gamepad, SDL_SENSOR_GYRO)) {
            chosen = controller.id;
            break;
        }
    }
    if (chosen != state.motionController) {
        state.motionController = chosen;
        state.motion.Advance(GetTime());
        state.motion.SetSpeed({});
        state.hasAcceleration = false;
    }
}

void AddController(SDL_JoystickID id) {
    if (FindController(id)) {
        return;
    }
    Controller controller;
    controller.gamepad = SDL_OpenGamepad(id);
    controller.id = id;
    if (!controller.gamepad) {
        std::fprintf(stderr, "A controller could not be opened: %s\n", SDL_GetError());
        return;
    }
    for (SDL_SensorType sensor : {SDL_SENSOR_GYRO, SDL_SENSOR_ACCEL}) {
        if (SDL_GamepadHasSensor(controller.gamepad, sensor)) {
            SDL_SetGamepadSensorEnabled(controller.gamepad, sensor, true);
        }
    }
    state.controllers.push_back(controller);
    ChooseMotionController();
}

void RemoveController(SDL_JoystickID id) {
    if (Controller* controller = FindController(id)) {
        SDL_CloseGamepad(controller->gamepad);
        state.controllers.erase(state.controllers.begin() + (controller - state.controllers.data()));
        ChooseMotionController();
    }
}

// SDL's axes for a controller point right, up and toward the player, the 3DS's left, up and away.
Vector FromSensor(const float (&data)[3], float scale) {
    return {-data[0] * scale, data[1] * scale, -data[2] * scale};
}

void HandleSensor(const SDL_GamepadSensorEvent& event) {
    if (event.which != state.motionController) {
        return;
    }
    const float data[3] = {event.data[0], event.data[1], event.data[2]};
    if (event.sensor == SDL_SENSOR_GYRO) {
        state.motion.Advance(GetTime());
        state.motion.SetSpeed(FromSensor(data, 180 / SDL_PI_F));
    } else if (event.sensor == SDL_SENSOR_ACCEL) {
        state.acceleration = FromSensor(data, 1 / SDL_STANDARD_GRAVITY);
        state.hasAcceleration = true;
    }
}

void HandleTouchpad(const SDL_GamepadTouchpadEvent& event) {
    Controller* controller = FindController(event.which);
    if (!controller || event.touchpad != 0 || event.finger != 0) {
        return;
    }
    controller->isTouched = event.type != SDL_EVENT_GAMEPAD_TOUCHPAD_UP;
    controller->touchX = std::clamp(static_cast<int>(event.x * kTouchWidth), 0, kTouchWidth - 1);
    controller->touchY = std::clamp(static_cast<int>(event.y * kTouchHeight), 0, kTouchHeight - 1);
}

void HandleMouse(const SDL_Event& event) {
    if (event.type == SDL_EVENT_MOUSE_MOTION) {
        if (state.isTurnedByMouse) {
            // Moving right turns right, which is negative; moving toward the user looks down, which is positive.
            state.motion.Turn(event.motion.yrel * kMouseTurn, -event.motion.xrel * kMouseTurn);
        } else if (state.isMouseDown) {
            Video::FindTouchPixel(event.motion.x, event.motion.y, &state.mouseX, &state.mouseY);
        }
    } else if (event.button.button == SDL_BUTTON_LEFT) {
        int x = 0;
        int y = 0;
        state.isMouseDown = event.button.down && !state.isTurnedByMouse &&
                            Video::FindTouchPixel(event.button.x, event.button.y, &x, &y);
        if (state.isMouseDown) {
            state.mouseX = x;
            state.mouseY = y;
        }
    }
}

void MovePointer(Nanoseconds now) {
    const float time = std::min(static_cast<float>(now - state.lastUpdate) / 1e9f, 0.1f);
    float x = 0;
    float y = 0;
    const bool usesKeys = !Keyboard::IsOpen();
    GetStick(kPointerRight, kPointerLeft, kPointerUp, kPointerDown, &x, &y, usesKeys);
    if (x != 0 || y != 0) {
        state.pointerX = std::clamp(state.pointerX + x * kPointerSpeed * time, 0.0f, kTouchWidth - 1.0f);
        state.pointerY = std::clamp(state.pointerY - y * kPointerSpeed * time, 0.0f, kTouchHeight - 1.0f);
    }
    if (x != 0 || y != 0 || GetValue(kPointerTouch, usesKeys) >= kPressed) {
        state.pointerEnd = now + kPointerTime;
    }
    Video::ShowPointer(now < state.pointerEnd, static_cast<int>(state.pointerX), static_cast<int>(state.pointerY));
}

} // namespace

void HandleEvent(const SDL_Event& event) {
    std::lock_guard lock(state.mutex);
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if (event.key.scancode < SDL_SCANCODE_COUNT) {
            state.keys[event.key.scancode] = event.key.down;
        }
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        std::fill(std::begin(state.keys), std::end(state.keys), false);
        state.isMouseDown = false;
        break;
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        HandleMouse(event);
        break;
    case SDL_EVENT_GAMEPAD_ADDED:
        AddController(event.gdevice.which);
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        RemoveController(event.gdevice.which);
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        if (Controller* controller = FindController(event.gbutton.which)) {
            controller->buttons[event.gbutton.button] = event.gbutton.down;
        }
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (Controller* controller = FindController(event.gaxis.which)) {
            controller->axes[event.gaxis.axis] = static_cast<float>(event.gaxis.value) / SDL_JOYSTICK_AXIS_MAX;
        }
        break;
    case SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN:
    case SDL_EVENT_GAMEPAD_TOUCHPAD_MOTION:
    case SDL_EVENT_GAMEPAD_TOUCHPAD_UP:
        HandleTouchpad(event.gtouchpad);
        break;
    case SDL_EVENT_GAMEPAD_SENSOR_UPDATE:
        HandleSensor(event.gsensor);
        return;
    default:
        return;
    }
    Refresh();
}

void Update() {
    std::lock_guard lock(state.mutex);
    const Nanoseconds now = GetTime();
    state.motion.Advance(now);
    MovePointer(now);
    state.lastUpdate = now;
    Refresh();
    // Hides the cursor and lets the mouse move without end while it turns the 3DS.
    SDL_Window* window = Video::GetWindow();
    if (window && SDL_GetWindowRelativeMouseMode(window) != state.isTurnedByMouse) {
        SDL_SetWindowRelativeMouseMode(window, state.isTurnedByMouse);
    }
}

Keyboard::Controls GetPanelControls() {
    std::lock_guard lock(state.mutex);
    return state.panelControls;
}

} // namespace Input

using namespace Input;

bool OpenInput() {
    if (isListening) {
        return true;
    }
    isListening = SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    if (!isListening) {
        std::fprintf(stderr, "Controllers could not be used: %s\n", SDL_GetError());
    }
    return isListening;
}

void CloseInput() {
    if (!isListening) {
        return;
    }
    std::lock_guard lock(state.mutex);
    while (!state.controllers.empty()) {
        RemoveController(state.controllers.back().id);
    }
    Refresh();
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    isListening = false;
}

void ReadPad(PadState* pad) {
    std::lock_guard lock(state.mutex);
    pad->held = state.buttons | state.buttonsSeen;
    pad->pressed = pad->held & ~state.buttonsRead;
    pad->released = state.buttonsRead & ~pad->held;
    pad->x = state.circleX;
    pad->y = state.circleY;
    state.buttonsRead = pad->held;
    state.buttonsSeen = 0;
}

// The 3DS reckons in whole 128ths and rounds down, so this does too: games see the same numbers.
void ApplyDeadZone(PadState* pad, DeadZone zone, int inner, int outer) {
    constexpr int kParts = 128;
    const int range = outer - inner;
    if (zone == kCrossDeadZone) {
        for (int* axis : {&pad->x, &pad->y}) {
            *axis = *axis > inner ? *axis - inner : *axis < -inner ? *axis + inner : 0;
        }
    }
    const int squared = pad->x * pad->x + pad->y * pad->y;
    const int length = static_cast<int>(std::sqrt(static_cast<double>(squared)) * kParts);
    const int edge = zone == kCrossDeadZone ? range : outer;
    int wanted = length;
    if (squared >= edge * edge) {
        wanted = range * kParts;
    } else if (zone == kRoundDeadZone) {
        wanted = squared > inner * inner ? length - inner * kParts : 0;
    }
    pad->x = length ? pad->x * wanted / length : 0;
    pad->y = length ? pad->y * wanted / length : 0;
}

void ReadTouch(TouchState* touch) {
    std::lock_guard lock(state.mutex);
    *touch = state.touch;
    touch->isTouched |= state.wasTouched;
    state.wasTouched = false;
}

void ReadMotion(MotionState* motion) {
    std::lock_guard lock(state.mutex);
    state.motion.Advance(GetTime());
    // The mouse turns the 3DS and leaves the controller where it is, so the two would disagree on what is down.
    const bool usesSensor = state.hasAcceleration && !state.isTurnedByMouse;
    const Vector up = usesSensor ? state.acceleration : state.motion.GetUp();
    if (usesSensor) {
        state.motion.Level(up);
    }
    const Vector* rows = state.motion.GetRows();
    for (int i = 0; i < 3; i++) {
        motion->direction[i * 3] = rows[i].x;
        motion->direction[i * 3 + 1] = rows[i].y;
        motion->direction[i * 3 + 2] = rows[i].z;
    }
    motion->acceleration[0] = -up.x;
    motion->acceleration[1] = -up.y;
    motion->acceleration[2] = -up.z;
}

void ResetMotion() {
    std::lock_guard lock(state.mutex);
    state.motion.Advance(GetTime());
    state.motion.Reset();
}

void SetMotionZeroPlay(bool isOn) {
    std::lock_guard lock(state.mutex);
    state.motion.Advance(GetTime());
    state.motion.hasZeroPlay = isOn;
}

void SetMotionZeroDrift(bool isOn) {
    std::lock_guard lock(state.mutex);
    state.motion.Advance(GetTime());
    state.motion.hasZeroDrift = isOn;
}

bool SaveInputMap(const char* path) {
    std::lock_guard lock(state.mutex);
    const std::string text = WriteMap(state.map);
    if (!SDL_SaveFile(path, text.data(), text.size())) {
        std::fprintf(stderr, "%s could not be written: %s\n", path, SDL_GetError());
        return false;
    }
    return true;
}

bool LoadInputMap(const char* path) {
    size_t size = 0;
    char* data = static_cast<char*>(SDL_LoadFile(path, &size));
    if (!data) {
        std::fprintf(stderr, "%s could not be read: %s\n", path, SDL_GetError());
        return false;
    }
    Map map;
    const std::string problem = ParseMap(std::string(data, size), &map);
    SDL_free(data);
    if (!problem.empty()) {
        std::fprintf(stderr, "%s, %s\n", path, problem.c_str());
        return false;
    }
    std::lock_guard lock(state.mutex);
    state.map = map;
    Refresh();
    return true;
}

void ResetInputMap() {
    std::lock_guard lock(state.mutex);
    state.map = GetDefaultMap();
    Refresh();
}

} // namespace Imamura
