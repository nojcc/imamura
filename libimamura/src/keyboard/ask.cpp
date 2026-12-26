#include "imamura/keyboard.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <utility>

#include "imamura/os.h"
#include "keyboard/keyboard.h"

namespace Imamura {
namespace {

static_assert(sizeof(SwkbdState) == 0x400 && offsetof(SwkbdState, hint_text) == 0x90 &&
              offsetof(SwkbdState, initial_text_offset) == 0x120 && offsetof(SwkbdState, result) == 0x138 &&
              offsetof(SwkbdState, text_offset) == 0x144);

constexpr unsigned int kBadWords = 1u << 4; // the only filter that may be asked for

std::u16string GetString(const unsigned short* text, std::size_t room) {
    return {text, std::find(text, text + room, 0)};
}

unsigned int GetTextSize(const SwkbdState& state) {
    return (state.max_text_len + 1u) * static_cast<unsigned int>(sizeof(char16_t));
}

// What the panel can't do, or null
const char* FindProblem(const SwkbdState& state, const void* memory, unsigned int size) {
    return state.type != 0                                             ? "another type of keyboard"
           : state.num_buttons_m1 != 1                                 ? "another number of buttons than two"
           : state.valid_input < 0 || state.valid_input > 4            ? "an unknown rule for the text"
           : state.password_mode != 0 || state.is_parental_screen != 0 ? "a password"
           : (state.filter_flags & ~kBadWords) != 0                    ? "a filter"
           : state.max_text_len == 0 || state.max_text_len > Keyboard::kMaxLength ? "a text of such a length"
           : state.multiline                                                      ? "several lines"
           : !memory || size < GetTextSize(state)                                 ? "no memory for the text"
                                                                                  : nullptr;
}

} // namespace

void ClearKeyboard(SwkbdState* state) {
    *state = {};
    state->num_buttons_m1 = 1;
    state->max_text_len = 65000;
    state->multiline = true;
    state->allow_home = true;
    state->allow_power = true;
    state->button_submits_text[2] = true;
    for (int* offset : {&state->initial_text_offset, &state->dict_offset, &state->initial_status_offset,
                        &state->initial_learning_offset, &state->result, &state->status_offset, &state->learning_offset,
                        &state->text_offset}) {
        *offset = -1;
    }
}

unsigned int GetKeyboardMemorySize(const SwkbdState& state) {
    constexpr unsigned int kPage = 0x1000;
    return (GetTextSize(state) + kPage - 1) / kPage * kPage;
}

bool ShowKeyboard(SwkbdState* state, void* memory, unsigned int size, const unsigned short* text) {
    state->result = SWKBD_INVALID_INPUT;
    state->text_offset = 0;
    state->text_length = 0;
    const char* problem = FindProblem(*state, memory, size);
    if (!problem) {
        Keyboard::Question question{GetString(state->hint_text, std::size(state->hint_text)), state->max_text_len,
                                    static_cast<Keyboard::Rule>(state->valid_input),
                                    GetString(state->button_text[0], std::size(state->button_text[0])),
                                    GetString(state->button_text[2], std::size(state->button_text[2]))};
        if (text) {
            question.text = GetString(text, state->max_text_len);
        }
        const Handle end = NewEvent(false);
        const bool isOpen = Keyboard::Open(std::move(question), [=](bool isAccepted, const std::u16string& answer) {
            state->result = isAccepted ? SWKBD_D1_CLICK1 : SWKBD_D1_CLICK0;
            if (isAccepted) {
                std::memcpy(memory, answer.c_str(), (answer.size() + 1) * sizeof(char16_t));
                state->text_length = static_cast<unsigned short>(answer.size());
            }
            SignalEvent(end);
        });
        if (isOpen) {
            Wait(end, kForever);
        } else {
            problem = "a second text at the same time";
        }
        CloseHandle(end);
    }
    if (problem) {
        std::fprintf(stderr, "The keyboard was asked for something it can't do: %s\n", problem);
    }
    return !problem;
}

bool CanEnterCharacter(unsigned short character) {
    return Keyboard::HasLetter(static_cast<char16_t>(character));
}

} // namespace Imamura
