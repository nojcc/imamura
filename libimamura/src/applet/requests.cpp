#include "imamura/applet_requests.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "keyboard/keyboard.h"

namespace Imamura {
namespace {

static_assert(sizeof(SwkbdState) == 0x400 && offsetof(SwkbdState, initial_text_offset) == 0x120 &&
              offsetof(SwkbdState, result) == 0x138 && offsetof(SwkbdState, text_offset) == 0x144);

struct Message {
    unsigned int sender;
    unsigned int command;
    std::vector<unsigned char> parameter;
};

struct Service {
    std::mutex mutex;
    bool isInitialized = false;
    unsigned int program = 0;
    Handle event = 0;
    std::optional<Message> message;
    bool isOtherRunning = false; // from its preparation to its end
};
Service& service = *new Service; // never destroyed, because a program may end while other threads still run

// Signals without the lock, because that may let another thread run.
void Send(Message message) {
    Handle event = 0;
    {
        const std::lock_guard lock(service.mutex);
        service.message = std::move(message);
        event = service.event;
    }
    SignalEvent(event);
}

void EndOther(unsigned int program, std::vector<unsigned char> parameter) {
    {
        const std::lock_guard lock(service.mutex);
        service.isOtherRunning = false;
    }
    Send({program, APTCMD_WAKEUP_EXIT, std::move(parameter)});
}

std::u16string GetString(const unsigned short* text, int room) {
    return {text, std::find(text, text + room, 0)};
}

// What the panel can't do, or null
const char* FindProblem(const SwkbdState& state, const void* memory, unsigned int size) {
    constexpr unsigned int kBadWords = 1u << 4; // the only filter that may be asked for
    const unsigned int needed = (state.max_text_len + 1u) * sizeof(char16_t);
    return state.type != 0                                                  ? "another type of keyboard"
           : state.num_buttons_m1 != 1                                      ? "another number of buttons than two"
           : state.valid_input < 0 || state.valid_input > 4                 ? "an unknown rule for the text"
           : state.password_mode != 0 || state.is_parental_screen != 0      ? "a password"
           : (state.filter_flags & ~kBadWords) != 0                         ? "a filter"
           : state.max_text_len == 0 || state.max_text_len > Keyboard::kMaxLength ? "a text of such a length"
           : state.multiline                                                ? "several lines"
           : state.initial_text_offset >= 0                                 ? "a text to start with"
           : !memory || size < needed                                       ? "no memory for the text"
                                                                            : nullptr;
}

void StartKeyboard(const SwkbdState& state, Handle memory) {
    const auto end = [state, memory](int result, const std::u16string& text) {
        if (void* place = GetSharedMemory(memory, nullptr); place && result == SWKBD_D1_CLICK1) {
            std::memcpy(place, text.c_str(), (text.size() + 1) * sizeof(char16_t));
        }
        CloseHandle(memory);
        SwkbdState answer = state;
        answer.result = result;
        answer.text_offset = 0;
        answer.text_length = static_cast<unsigned short>(result == SWKBD_D1_CLICK1 ? text.size() : 0);
        const auto* bytes = reinterpret_cast<const unsigned char*>(&answer);
        EndOther(APPID_SOFTWARE_KEYBOARD, {bytes, bytes + sizeof(answer)});
    };
    unsigned int size = 0;
    const void* place = GetSharedMemory(memory, &size);
    if (const char* problem = FindProblem(state, place, size)) {
        std::fprintf(stderr, "The keyboard was asked for something it can't do: %s\n", problem);
        end(SWKBD_INVALID_INPUT, {});
        return;
    }
    Keyboard::Open({GetString(state.hint_text, 65), state.max_text_len, static_cast<Keyboard::Rule>(state.valid_input),
                    GetString(state.button_text[0], 17), GetString(state.button_text[2], 17)},
                   [end](bool isAccepted, const std::u16string& text) {
                       end(isAccepted ? SWKBD_D1_CLICK1 : SWKBD_D1_CLICK0, text);
                   });
}

int GetMessage(unsigned int program, void* parameter, unsigned int size, unsigned int* sender, unsigned int* command,
               unsigned int* actualSize, Handle* handle, bool takesIt) {
    const std::lock_guard lock(service.mutex);
    if (!service.message) {
        return kNoMessage;
    }
    if (program != service.program) {
        return kMessageForOther;
    }
    const Message& message = *service.message;
    const auto length = static_cast<unsigned int>(message.parameter.size());
    if (length != 0 && size != 0) {
        std::memcpy(parameter, message.parameter.data(), std::min(size, length));
    }
    for (auto [target, value] : {std::pair{sender, message.sender}, std::pair{command, message.command},
                                 std::pair{actualSize, std::min(size, length)}, std::pair{handle, 0u}}) {
        if (target) {
            *target = value;
        }
    }
    if (takesIt) {
        service.message.reset();
    }
    return 0;
}

} // namespace

int APT_Initialize(unsigned int program, unsigned int, Handle* notification, Handle* message) {
    {
        const std::lock_guard lock(service.mutex);
        if (service.isInitialized) {
            return kAlreadyThere;
        }
        service.isInitialized = true;
        service.program = program;
    }
    const Handle event = NewEvent(false);
    *notification = NewEvent(false);
    *message = CopyHandle(event);
    {
        const std::lock_guard lock(service.mutex);
        service.event = event;
    }
    Send({0, APTCMD_WAKEUP, {}});
    return 0;
}

int APT_PrepareToStartLibraryApplet(unsigned int) {
    const std::lock_guard lock(service.mutex);
    if (service.message) {
        return kMessageWaiting;
    }
    return std::exchange(service.isOtherRunning, true) ? kAlreadyThere : 0;
}

int APT_StartLibraryApplet(unsigned int program, const void* parameter, unsigned int size, Handle memory) {
    {
        const std::lock_guard lock(service.mutex);
        if (service.message) {
            return kMessageWaiting;
        }
    }
    if (program == APPID_SOFTWARE_KEYBOARD && size == sizeof(SwkbdState)) {
        SwkbdState state;
        std::memcpy(&state, parameter, size);
        StartKeyboard(state, CopyHandle(memory));
    } else {
        const auto* bytes = static_cast<const unsigned char*>(parameter);
        EndOther(program, {bytes, bytes + size});
    }
    return 0;
}

int APT_ReceiveParameter(unsigned int program, void* parameter, unsigned int size, unsigned int* sender,
                         unsigned int* command, unsigned int* actualSize, Handle* handle) {
    return GetMessage(program, parameter, size, sender, command, actualSize, handle, true);
}

int APT_GlanceParameter(unsigned int program, void* parameter, unsigned int size, unsigned int* sender,
                        unsigned int* command, unsigned int* actualSize, Handle* handle) {
    return GetMessage(program, parameter, size, sender, command, actualSize, handle, false);
}

bool CanEnterCharacter(unsigned short character) {
    return Keyboard::HasLetter(static_cast<char16_t>(character));
}

} // namespace Imamura
