#include "input/map.h"

#include <iterator>
#include <sstream>

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_keyboard.h>

namespace Imamura::Input {
namespace {

constexpr const char* kControlNames[] = {
    "A",         "B",          "Select",        "Start",          "Right",         "Left",
    "Up",        "Down",       "R",             "L",              "X",             "Y",
    "Circle Pad right",        "Circle Pad left",                 "Circle Pad up", "Circle Pad down",
    "Pointer right",           "Pointer left",  "Pointer up",     "Pointer down",  "Pointer touch",
    "Mouse motion",
};
static_assert(std::size(kControlNames) == kControlCount);

// SDL names these four after one maker's letters, though it means their positions.
struct {
    SDL_GamepadButton button;
    const char* name;
} constexpr kPositions[] = {
    {SDL_GAMEPAD_BUTTON_SOUTH, "south"},
    {SDL_GAMEPAD_BUTTON_EAST, "east"},
    {SDL_GAMEPAD_BUTTON_WEST, "west"},
    {SDL_GAMEPAD_BUTTON_NORTH, "north"},
};

constexpr const char* kExplanation =
    "# Which key or controller input does what. Each line is one input; a control can have several, or none.\n"
    "#\n"
    "#   key     a key, by the name it has on a US keyboard\n"
    "#   button  a controller's button: south, east, west and north are the four on the right, by position. The others\n"
    "#           are leftshoulder, rightshoulder, start, back, guide, leftstick, rightstick, dpup, dpdown, dpleft,\n"
    "#           dpright, misc1 and paddle1 to paddle4\n"
    "#   axis    a direction of a controller's stick, or a trigger: +leftx is right, +lefty is down, and so on for\n"
    "#           rightx and righty; +lefttrigger and +righttrigger\n"
    "#\n"
    "# The pointer moves over the touch screen and touches it with \"Pointer touch\". The mouse always touches with its\n"
    "# left button. While the key for \"Mouse motion\" is held, moving the mouse turns the 3DS instead.\n"
    "\n";

std::string GetButtonName(int button) {
    for (const auto& position : kPositions) {
        if (position.button == button) {
            return position.name;
        }
    }
    return SDL_GetGamepadStringForButton(static_cast<SDL_GamepadButton>(button));
}

int FindButton(const std::string& name) {
    for (const auto& position : kPositions) {
        if (name == position.name) {
            return position.button;
        }
    }
    const int button = SDL_GetGamepadButtonFromString(name.c_str());
    // SDL's own letters are refused, since they would not say which position they mean.
    return button >= 0 && GetButtonName(button) == name ? button : SDL_GAMEPAD_BUTTON_INVALID;
}

std::string Trim(const std::string& text) {
    const size_t first = text.find_first_not_of(" \t\r");
    return first == std::string::npos ? "" : text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

std::string ParseLine(const std::string& line, Map* map) {
    const size_t equals = line.find('=');
    const std::string name = Trim(line.substr(0, equals));
    int control = 0;
    while (control < kControlCount && name != kControlNames[control]) {
        control++;
    }
    if (equals == std::string::npos || control == kControlCount) {
        return "there is no control named \"" + name + "\"";
    }
    const std::string input = Trim(line.substr(equals + 1));
    const size_t space = input.find(' ');
    const std::string kind = input.substr(0, space);
    const std::string code = space == std::string::npos ? "" : Trim(input.substr(space));

    Binding binding{static_cast<Control>(control), Kind::Key, 0, 1};
    if (kind == "key") {
        binding.code = SDL_GetScancodeFromName(code.c_str());
        if (binding.code == SDL_SCANCODE_UNKNOWN) {
            return "there is no key named \"" + code + "\"";
        }
    } else if (kind == "button") {
        binding.kind = Kind::Button;
        binding.code = FindButton(code);
        if (binding.code == SDL_GAMEPAD_BUTTON_INVALID) {
            return "there is no button named \"" + code + "\"";
        }
    } else if (kind == "axis") {
        binding.kind = Kind::Axis;
        const bool hasSign = !code.empty() && (code[0] == '+' || code[0] == '-');
        binding.direction = hasSign && code[0] == '-' ? -1 : 1;
        binding.code = hasSign ? SDL_GetGamepadAxisFromString(code.substr(1).c_str()) : SDL_GAMEPAD_AXIS_INVALID;
        if (binding.code == SDL_GAMEPAD_AXIS_INVALID) {
            return "there is no axis named \"" + code + "\"; it needs a + or - in front";
        }
    } else {
        return "\"" + input + "\" is not a key, button or axis";
    }
    map->push_back(binding);
    return "";
}

} // namespace

// Letters around WASD for the left hand's shoulder buttons and under the right hand for the others.
Map GetDefaultMap() {
    constexpr Kind key = Kind::Key;
    constexpr Kind button = Kind::Button;
    constexpr Kind axis = Kind::Axis;
    return {
        {kButtonA, key, SDL_SCANCODE_K, 1},
        {kButtonA, button, SDL_GAMEPAD_BUTTON_EAST, 1},
        {kButtonB, key, SDL_SCANCODE_J, 1},
        {kButtonB, button, SDL_GAMEPAD_BUTTON_SOUTH, 1},
        {kButtonX, key, SDL_SCANCODE_I, 1},
        {kButtonX, button, SDL_GAMEPAD_BUTTON_NORTH, 1},
        {kButtonY, key, SDL_SCANCODE_U, 1},
        {kButtonY, button, SDL_GAMEPAD_BUTTON_WEST, 1},
        {kButtonL, key, SDL_SCANCODE_Q, 1},
        {kButtonL, button, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 1},
        {kButtonL, axis, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 1},
        {kButtonR, key, SDL_SCANCODE_E, 1},
        {kButtonR, button, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, 1},
        {kButtonR, axis, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 1},
        {kButtonStart, key, SDL_SCANCODE_RETURN, 1},
        {kButtonStart, button, SDL_GAMEPAD_BUTTON_START, 1},
        {kButtonSelect, key, SDL_SCANCODE_BACKSPACE, 1},
        {kButtonSelect, button, SDL_GAMEPAD_BUTTON_BACK, 1},
        {kButtonUp, key, SDL_SCANCODE_UP, 1},
        {kButtonUp, button, SDL_GAMEPAD_BUTTON_DPAD_UP, 1},
        {kButtonDown, key, SDL_SCANCODE_DOWN, 1},
        {kButtonDown, button, SDL_GAMEPAD_BUTTON_DPAD_DOWN, 1},
        {kButtonLeft, key, SDL_SCANCODE_LEFT, 1},
        {kButtonLeft, button, SDL_GAMEPAD_BUTTON_DPAD_LEFT, 1},
        {kButtonRight, key, SDL_SCANCODE_RIGHT, 1},
        {kButtonRight, button, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 1},
        {kCircleUp, key, SDL_SCANCODE_W, 1},
        {kCircleUp, axis, SDL_GAMEPAD_AXIS_LEFTY, -1},
        {kCircleDown, key, SDL_SCANCODE_S, 1},
        {kCircleDown, axis, SDL_GAMEPAD_AXIS_LEFTY, 1},
        {kCircleLeft, key, SDL_SCANCODE_A, 1},
        {kCircleLeft, axis, SDL_GAMEPAD_AXIS_LEFTX, -1},
        {kCircleRight, key, SDL_SCANCODE_D, 1},
        {kCircleRight, axis, SDL_GAMEPAD_AXIS_LEFTX, 1},
        {kPointerUp, axis, SDL_GAMEPAD_AXIS_RIGHTY, -1},
        {kPointerDown, axis, SDL_GAMEPAD_AXIS_RIGHTY, 1},
        {kPointerLeft, axis, SDL_GAMEPAD_AXIS_RIGHTX, -1},
        {kPointerRight, axis, SDL_GAMEPAD_AXIS_RIGHTX, 1},
        {kPointerTouch, button, SDL_GAMEPAD_BUTTON_RIGHT_STICK, 1},
        {kMouseMotion, key, SDL_SCANCODE_LSHIFT, 1},
    };
}

std::string WriteMap(const Map& map) {
    std::string text = kExplanation;
    for (const Binding& binding : map) {
        text += std::string(kControlNames[binding.control]) + " = ";
        if (binding.kind == Kind::Key) {
            text += std::string("key ") + SDL_GetScancodeName(static_cast<SDL_Scancode>(binding.code));
        } else if (binding.kind == Kind::Button) {
            text += "button " + GetButtonName(binding.code);
        } else {
            text += binding.direction < 0 ? "axis -" : "axis +";
            text += SDL_GetGamepadStringForAxis(static_cast<SDL_GamepadAxis>(binding.code));
        }
        text += "\n";
    }
    return text;
}

std::string ParseMap(const std::string& text, Map* map) {
    Map parsed;
    std::istringstream lines(text);
    std::string line;
    for (int number = 1; std::getline(lines, line); number++) {
        line = Trim(line);
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const std::string problem = ParseLine(line, &parsed);
        if (!problem.empty()) {
            return "line " + std::to_string(number) + ": " + problem;
        }
    }
    *map = parsed;
    return "";
}

} // namespace Imamura::Input
