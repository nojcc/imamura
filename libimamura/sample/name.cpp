// Asks for a name the way a 3DS program does, to try the panel by hand, and shows the answer.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>

#include "imamura/input.h"
#include "imamura/keyboard.h"
#include "imamura/os.h"
#include "imamura/video.h"

using namespace Imamura;

namespace {

int length = 8;
const char* imagePath = nullptr;

void PrintText(const unsigned short* text) {
    for (; *text; text++) {
        const unsigned int character = *text;
        if (character < 0x80) {
            std::putchar(static_cast<int>(character));
        } else if (character < 0x800) {
            std::putchar(static_cast<int>(0xC0 | character >> 6));
            std::putchar(static_cast<int>(0x80 | (character & 0x3F)));
        }
    }
}

void Run(void*) {
    static unsigned short memory[17];
    while (true) {
        SwkbdState state;
        ClearKeyboard(&state);
        state.valid_input = 2;
        state.filter_flags = 1u << 4;
        state.max_text_len = static_cast<unsigned short>(length);
        state.multiline = false;
        constexpr char16_t kHint[] = u"What is your name?";
        std::copy(std::begin(kHint), std::end(kHint), state.hint_text);

        if (!ShowKeyboard(&state, memory, sizeof(memory), nullptr) || state.result != SWKBD_D1_CLICK1) {
            std::puts("cancelled");
            return;
        }
        std::printf("the name has %d characters: ", state.text_length);
        PrintText(memory + state.text_offset);
        std::puts("");
        std::fflush(stdout);
    }
}

int framesLeft = 0;

void UpdateHost() {
    const bool isOpen = UpdateWindow();
    if (framesLeft > 0 && --framesLeft == 0) {
        ExitProgram(imagePath && !SaveWindowImage(imagePath));
    } else if (!isOpen) {
        ExitProgram(0);
    }
}

} // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--length") == 0 && i + 1 < argc) {
            length = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--image") == 0 && i + 1 < argc) {
            imagePath = argv[++i];
            framesLeft = 100;
        } else {
            std::fputs("usage: imamura_name [--length COUNT] [--image FILE]\n"
                       "  --length COUNT  how long the name may be, up to 16. 8 unless given\n"
                       "  --image FILE    save what the window shows as a PNG file and end\n",
                       stderr);
            return 2;
        }
    }
    if (!OpenWindow("A name") || !OpenInput()) {
        return 1;
    }
    const int code = RunProgram(Run, nullptr, 30, UpdateHost);
    CloseInput();
    CloseWindow();
    return code;
}
