// The table that says which key or controller input does what.
#pragma once

#include <string>
#include <vector>

namespace Imamura::Input {

// The first twelve are the 3DS's buttons, in the order of their bits.
enum Control {
    kButtonA,
    kButtonB,
    kButtonSelect,
    kButtonStart,
    kButtonRight,
    kButtonLeft,
    kButtonUp,
    kButtonDown,
    kButtonR,
    kButtonL,
    kButtonX,
    kButtonY,
    kCircleRight,
    kCircleLeft,
    kCircleUp,
    kCircleDown,
    kPointerRight,
    kPointerLeft,
    kPointerUp,
    kPointerDown,
    kPointerTouch,
    kMouseMotion,
    kControlCount
};
constexpr int kButtonCount = kButtonY + 1;

enum class Kind { Key, Button, Axis };

struct Binding {
    Control control;
    Kind kind;
    int code;      // an SDL_Scancode, SDL_GamepadButton or SDL_GamepadAxis
    int direction; // of an axis: 1 or -1

    bool operator==(const Binding&) const = default;
};
typedef std::vector<Binding> Map;

Map GetDefaultMap();
std::string WriteMap(const Map& map);

// Returns what is wrong with the text, or an empty string.
std::string ParseMap(const std::string& text, Map* map);

} // namespace Imamura::Input
