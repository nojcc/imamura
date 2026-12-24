// A test program runs the case its argument names. Each case gets its own process, so it starts with nothing running.
#pragma once

#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(condition)                                                                                              \
    do {                                                                                                              \
        if (!(condition)) {                                                                                           \
            std::fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition);                              \
            std::_Exit(1);                                                                                            \
        }                                                                                                             \
    } while (0)

// Ends a test that needs something this machine does not have. CMakeLists.txt tells CTest what the number means.
inline void Skip(const char* reason) {
    std::printf("skipped: %s\n", reason);
    std::fflush(stdout);
    std::_Exit(77);
}

struct TestCase {
    const char* name;
    void (*run)();
};

template <int N> int RunCase(const TestCase (&cases)[N], int argc, char** argv) {
    for (const TestCase& test : cases) {
        if (argc == 2 && std::strcmp(argv[1], test.name) == 0) {
            test.run();
            return 0;
        }
    }
    std::fprintf(stderr, "no such case\n");
    return 2;
}
