#include <cstdio>
#include <cstring>

#include "platform/platform.h"

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
        std::printf("Imamura %s (%s)\n", IMAMURA_VERSION, Platform::GetName());
        return 0;
    }
    std::fprintf(stderr, "Imamura %s does not run the game yet.\nusage: imamura --version\n", IMAMURA_VERSION);
    return 1;
}
