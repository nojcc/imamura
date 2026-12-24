// Installs the function table and calls a stand-in through it.
#include <cstdio>
#include <cstring>

#include "bindings/bindings.h"
#include "imamura/record.h"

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
    return 0;
}
