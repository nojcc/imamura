// Checks the intrinsics in compat/armcc.h.
#include "compat/armcc.h"

#include <cstdio>

static int sFailures = 0;

static void Check(bool ok, const char* what) {
    if (!ok) {
        std::printf("failed: %s\n", what);
        sFailures++;
    }
}

int main() {
    volatile float minusTwo = -2.0f;
    volatile float nine = 9.0f;
    Check(__fabsf(minusTwo) == 2.0f, "__fabsf of a negative number");
    Check(__fabsf(nine) == 9.0f, "__fabsf of a positive number");
    Check(__sqrtf(nine) == 3.0f, "__sqrtf");
    float root = __sqrtf(minusTwo);
    Check(root != root, "__sqrtf of a negative number is not a number");

    unsigned int first = __current_pc();
    unsigned int second = __current_pc();
    Check(first != 0 && first != second, "__current_pc differs between call sites");
    return sFailures != 0;
}
