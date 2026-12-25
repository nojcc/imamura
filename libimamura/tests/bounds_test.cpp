// Checks that a build with a sanitizer stops at an index outside its container. Each case reads one place too far, where
// the memory belongs to the program and the sanitizer sees nothing wrong.
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <vector>

int main(int argc, char** argv) {
    // The checks end the program with one of these signals.
    for (int signal : {SIGABRT, SIGILL, SIGTRAP}) {
        std::signal(signal, [](int) { std::_Exit(0); });
    }
    const char* name = argc > 1 ? argv[1] : "";
    const volatile std::size_t end = 3;
    int read = 0;
    if (std::strcmp(name, "string") == 0) {
        const std::string text = "abc";
        read = text[end + 1]; // the one before is the zero at its end
    } else if (std::strcmp(name, "view") == 0) {
        read = std::string_view("abcdef", 3)[end];
    } else if (std::strcmp(name, "span") == 0) {
        const int numbers[6] = {};
        read = std::span(numbers, 3)[end];
    } else if (std::strcmp(name, "vector") == 0) {
        std::vector<int> numbers;
        numbers.reserve(6);
        numbers.resize(3);
        read = numbers.data()[0] + numbers[end];
    }
    std::printf("%s: read %d past the end\n", name, read);
    return 1;
}
