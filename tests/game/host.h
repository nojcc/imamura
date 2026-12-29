// What the tests of game code need from the host. The game's types clash with the system's headers, so this names none.
#pragma once

#define CHECK(condition) ((condition) ? (void)0 : Fail(__FILE__, __LINE__, #condition))

[[noreturn]] void Fail(const char* file, int line, const char* condition);

struct TestCase {
    const char* name;
    void (*run)();
};

int RunCase(const TestCase* cases, int count, int argc, char** argv);

// From here on the library may stop the program, which does not fail the test.
void AllowStop();

// Runs it on the program's first thread, for code that sleeps.
void RunOnThread(void (*run)());

// Opens a window no screen shows, for a stylus and keys that are moved by hand. A key goes by SDL's name for it.
void OpenInputs();
void MoveStylus(int x, int y, bool isDown);
void MoveKey(const char* name, bool isDown);
// Turns the 3DS by moving the mouse to the right while Left Shift is held.
void TurnRight(int pixels);

// The languages the player's system prefers, such as "fr_CA,en".
void SetPreferredLanguages(const char* languages);
