// Asks the player for a short text, such as a name, with a panel over the touch screen. It takes what is typed on a
// keyboard, and can be used with the mouse and with a controller alone. UpdateWindow runs it.
//
// SwkbdState and its results are from libctru, changed for this library. Its license is in
// libimamura/licenses/libctru.txt.
#ifndef IMAMURA_KEYBOARD_H
#define IMAMURA_KEYBOARD_H

namespace Imamura {

// What a program asks the keyboard for, with the 3DS's layout. The panel has two buttons and one line, and holds up to
// 16 characters. The fields without a comment make no difference here.
struct SwkbdState {
    int type;
    int num_buttons_m1;
    int valid_input; // 0 anything, 1 not empty, 2 not empty and not only spaces, 3 not only spaces, 4 the full length
    int password_mode;
    int is_parental_screen;
    int darken_top_screen;
    unsigned int filter_flags;
    unsigned int save_state_flags;
    unsigned short max_text_len;
    unsigned short dict_word_count;
    unsigned short max_digits;
    unsigned short button_text[3][17]; // the first and the last are used. Empty stands for the panel's own names
    unsigned short numpad_keys[2];
    unsigned short hint_text[65]; // shown while there is no text
    bool predictive_input;
    bool multiline;
    bool fixed_width;
    bool allow_home;
    bool allow_reset;
    bool allow_power;
    bool unknown;
    bool default_qwerty;
    bool button_submits_text[4];
    unsigned short language;
    int initial_text_offset;
    int dict_offset;
    int initial_status_offset;
    int initial_learning_offset;
    unsigned int shared_memory_size;
    unsigned int version;
    int result;
    int status_offset;
    int learning_offset;
    int text_offset; // of the answer in the memory, in characters. Always 0 here
    unsigned short text_length;
    int callback_result;
    unsigned short callback_msg[257];
    bool skip_at_check;
    unsigned char reserved[173];
};

// Its result
const int SWKBD_INVALID_INPUT = -2; // the panel can't do what it was asked for, which is on the error output
const int SWKBD_D1_CLICK0 = 1;      // cancelled
const int SWKBD_D1_CLICK1 = 2;      // accepted

// Sets every field to what it is before a program chooses anything. The type, the length, the rule and the number of
// lines still have to be chosen.
void ClearKeyboard(SwkbdState* state);

// How many bytes of memory the answer needs, in whole pages of 4,096
unsigned int GetKeyboardMemorySize(const SwkbdState& state);

// Opens the panel with a text to start with, or none for null, and waits until the player is done. Other threads of the
// program run meanwhile. The result goes into the record. A text that was accepted goes to the memory, with a 0 after
// it, and its length into the record. False when the panel could not open.
//
// It does not look for bad words, because that list belongs to the 3DS.
bool ShowKeyboard(SwkbdState* state, void* memory, unsigned int size, const unsigned short* text);

// Whether the panel can enter a character, which is a number of UTF-16
bool CanEnterCharacter(unsigned short character);

} // namespace Imamura

#endif
