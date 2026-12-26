// Asks for a name the way a 3DS program does, to try the panel by hand, and shows the answer.
//
// It sends the same requests as a program for the 3DS: it shares memory with the keyboard, starts it, waits for its
// message and reads the text.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>

#include "imamura/applet_requests.h"
#include "imamura/input.h"
#include "imamura/os.h"
#include "imamura/video.h"

using namespace Imamura;

namespace {

alignas(0x1000) unsigned short memory[0x800];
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

void Receive(Handle event, SwkbdState* state, unsigned int* command) {
    while (APT_ReceiveParameter(APPID_APPLICATION, state, sizeof(*state), nullptr, command, nullptr, nullptr) != 0) {
        Wait(event, kForever);
    }
}

void Run(void*) {
    Handle notification = 0;
    Handle message = 0;
    unsigned int command = 0;
    SwkbdState state{};
    APT_Initialize(APPID_APPLICATION, 0, &notification, &message);
    Receive(message, &state, &command);

    const Handle shared = NewSharedMemory(memory, sizeof(memory));
    while (true) {
        state = {};
        state.num_buttons_m1 = 1;
        state.valid_input = 2;
        state.filter_flags = 1u << 4;
        state.max_text_len = static_cast<unsigned short>(length);
        state.initial_text_offset = state.dict_offset = -1;
        state.initial_status_offset = state.initial_learning_offset = -1;
        state.shared_memory_size = sizeof(memory);
        state.version = 5;
        constexpr char16_t kHint[] = u"What is your name?";
        std::copy(std::begin(kHint), std::end(kHint), state.hint_text);

        APT_PrepareToStartLibraryApplet(APPID_SOFTWARE_KEYBOARD);
        APT_StartLibraryApplet(APPID_SOFTWARE_KEYBOARD, &state, sizeof(state), shared);
        Receive(message, &state, &command);
        if (state.result != SWKBD_D1_CLICK1) {
            std::puts("cancelled");
            return;
        }
        std::printf("the name has %d characters: ", state.text_length);
        PrintText(memory + state.text_offset / 2);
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
