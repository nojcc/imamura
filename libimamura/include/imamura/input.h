// The 3DS's buttons, Circle Pad, touch screen and motion sensors, from the host's keyboard, mouse and controllers.
// UpdateWindow collects what they do; the functions here may be called on any thread.
#ifndef IMAMURA_INPUT_H
#define IMAMURA_INPUT_H

namespace Imamura {

// Starts listening to controllers. Call it on the thread main runs on. False, with the reason on the error output, when
// that fails; the keyboard and the mouse work regardless.
bool OpenInput();
void CloseInput();

// Buttons and Circle Pad

// The bits the 3DS uses. The last four say that the Circle Pad is pushed that way by 41 or more.
enum PadBit : unsigned int {
    kPadA = 1u << 0,
    kPadB = 1u << 1,
    kPadSelect = 1u << 2,
    kPadStart = 1u << 3,
    kPadRight = 1u << 4,
    kPadLeft = 1u << 5,
    kPadUp = 1u << 6,
    kPadDown = 1u << 7,
    kPadR = 1u << 8,
    kPadL = 1u << 9,
    kPadX = 1u << 10,
    kPadY = 1u << 11,
    kCirclePadRight = 1u << 28,
    kCirclePadLeft = 1u << 29,
    kCirclePadUp = 1u << 30,
    kCirclePadDown = 1u << 31
};

// How far the Circle Pad goes from its centre.
const int kCirclePadRange = 156;

struct PadState {
    unsigned int held;
    unsigned int pressed;  // held now and not at the last ReadPad
    unsigned int released; // the other way round
    int x;                 // the Circle Pad, positive to the right
    int y;                 // positive up
};

// A button that was pressed and let go since the last call counts as held in this one, so no press is lost.
void ReadPad(PadState* state);

// Takes the dead zone off what ReadPad gave, the way 3DS programs do: up to `inner` from its centre the Circle Pad
// counts as let go, and from `outer` on as pushed all the way, which is then outer - inner.
enum DeadZone {
    kRoundDeadZone, // measured along the way the pad is pushed
    kCrossDeadZone  // measured on each axis by itself, so it is easier to push the pad straight
};
void ApplyDeadZone(PadState* state, DeadZone zone, int inner, int outer);

// Touch screen

struct TouchState {
    bool isTouched;
    int x; // the pixel, from the top left. Where the last touch was when there is none
    int y;
};

// As with the buttons, a touch that began and ended since the last call is still reported once.
void ReadTouch(TouchState* state);

// Motion

// The 3DS's own axes: x to its left, y up and z away from the player, when it is held level.
struct MotionState {
    float direction[9];    // where its three axes point, a row each. Level and facing ahead is 1 0 0, 0 1 0, 0 0 1
    float acceleration[3]; // along its axes, in g, as its sensor gives it: 0 -1 0 at rest and level
};

// The direction follows the gyroscope the way the 3DS does it. Each call also pulls it a little toward what the
// accelerometer says is down, so it expects to be called 30 times a second.
void ReadMotion(MotionState* state);

// Makes the direction level and facing ahead again and turns the zero play off and the zero drift on.
void ResetMotion();

// The zero play drops turns slower than 1.8 degrees a second. The zero drift learns the speed the gyroscope reports at
// rest, and subtracts it.
void SetMotionZeroPlay(bool isOn);
void SetMotionZeroDrift(bool isOn);

// Which key or controller input does what

// The table is a text file with a line for each input, such as "A = key K" or "Circle Pad up = axis -lefty".
// SaveInputMap writes the one in use, with an explanation. LoadInputMap replaces it; when the file cannot be read or
// has a mistake, it says so on the error output, returns false and changes nothing.
bool SaveInputMap(const char* path);
bool LoadInputMap(const char* path);
void ResetInputMap();

} // namespace Imamura

#endif
