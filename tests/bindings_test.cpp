// Installs the function table and calls a stand-in through it. Then sets up sound the way the game does.
#include <cstdio>
#include <cstring>

#include "bindings/bindings.h"
#include "imamura/record.h"
#include "imamura/voices.h"

#include "game_names.inc"

extern "C" {
int GAME_NAME_0x0013C860();
void GAME_NAME_0x0013C92C();
void GAME_NAME_0x0013D340();
bool GAME_NAME_0x00151F5C(int output);
}

static bool SetUpSound() {
    if (GAME_NAME_0x0013C860() != 0) {
        return false;
    }
    GAME_NAME_0x0013C92C();
    GAME_NAME_0x0013D340();
    return Imamura::TakeVoice(1, nullptr, nullptr) && GAME_NAME_0x00151F5C(2) &&
           Imamura::GetSoundOutput() == Imamura::kSurround;
}

int main() {
    Bindings::Install();
    const unsigned int address = 0x00121DE0; // reads the buttons and the Circle Pad
    const Imamura::Function* function = Imamura::FindFunction(address);
    if (!function || std::strcmp(function->piece, "input") != 0) {
        std::fprintf(stderr, "0x%08X is missing or in the wrong piece\n", address);
        return 1;
    }
    const unsigned long long argument = 0x1234;
    Imamura::CallRecord record;
    if (Imamura::CallStandIn(address, &argument, 1) != 0 || !Imamura::GetCallRecord(address, &record) ||
        record.count != 1 || record.arguments[0] != argument) {
        std::fprintf(stderr, "the call was not recorded\n");
        return 1;
    }
    if (!SetUpSound()) {
        std::fprintf(stderr, "sound could not be set up\n");
        return 1;
    }
    return 0;
}
