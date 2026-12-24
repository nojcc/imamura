// The functions the game calls that libimamura does not provide yet, under the names mm3d-decomp has for them. Each records
// its call and returns 0.
#include "imamura/record.h"

// The arguments the caller passed in registers as integers or pointers. A function that takes fewer gets whatever the
// rest of the registers held, so only the ones it takes mean something in the record.
#define STAND_IN(address, name)                                                                                       \
    extern "C" unsigned long long name(unsigned long long a, unsigned long long b, unsigned long long c,              \
                                       unsigned long long d) {                                                        \
        const unsigned long long arguments[] = {a, b, c, d};                                                          \
        return Imamura::CallStandIn(address, arguments, 4);                                                           \
    }

#include "stand_ins.inc"
