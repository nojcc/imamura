// The requests with which a 3DS program starts another one over itself and gets its answer. The names, the numbers and
// the arguments are libctru's, except that the program's parameter is a pointer.
//
// The only other program here is the keyboard, for which a panel opens over the touch screen. It takes what the player
// types, and can be used with the mouse and with a controller alone. UpdateWindow runs it. Any other program ends at
// once and gives its parameter back as it was.
//
// Each returns the 3DS's result: 0 for success, or a number with the highest bit set.
//
// The names, the numbers and SwkbdState are from libctru, changed for this library. Its licence is in
// libimamura/licenses/libctru.txt.
#ifndef IMAMURA_APPLET_REQUESTS_H
#define IMAMURA_APPLET_REQUESTS_H

#include "imamura/os.h"

namespace Imamura {

// Programs
const unsigned int APPID_APPLICATION = 0x300;
const unsigned int APPID_SOFTWARE_KEYBOARD = 0x401;

// What a message says
const unsigned int APTCMD_WAKEUP = 1;       // the program may start
const unsigned int APTCMD_WAKEUP_EXIT = 10; // the program it started has ended

// Results
const int kNoMessage = static_cast<int>(0xC8A0CFEF);
const int kMessageForOther = static_cast<int>(0xC880CFFA);
const int kMessageWaiting = static_cast<int>(0xC8A0CC02); // the last one was not received yet
const int kAlreadyThere = static_cast<int>(0xC8A0CFFC);

// Gives the program two events, which the caller closes: one for notifications, of which there are none, and one that
// is signalled when a message arrives. The first message is there at once and wakes the program.
int APT_Initialize(unsigned int program, unsigned int attributes, Handle* notification, Handle* message);

int APT_PrepareToStartLibraryApplet(unsigned int program);

// The parameter is copied, and the memory is what the program shares with the other one.
int APT_StartLibraryApplet(unsigned int program, const void* parameter, unsigned int size, Handle memory);

// Gives the message for the program and takes it away, or leaves it with the second. At most `size` bytes of its
// parameter are copied. Each of the last four may be null.
int APT_ReceiveParameter(unsigned int program, void* parameter, unsigned int size, unsigned int* sender,
                         unsigned int* command, unsigned int* actualSize, Handle* handle);
int APT_GlanceParameter(unsigned int program, void* parameter, unsigned int size, unsigned int* sender,
                        unsigned int* command, unsigned int* actualSize, Handle* handle);

// The parameter of the keyboard, with the 3DS's layout. The panel has two buttons and one line, and holds up to 16
// characters. It ends at once with SWKBD_INVALID_INPUT when it is asked for something else, and says so on the error
// output. It does not look for bad words, because that list belongs to the 3DS.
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
    unsigned short hint_text[65];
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
    int text_offset; // in the shared memory. Always 0 here
    unsigned short text_length;
    int callback_result;
    unsigned short callback_msg[257];
    bool skip_at_check;
    unsigned char reserved[173];
};

// Its result
const int SWKBD_INVALID_INPUT = -2;
const int SWKBD_D1_CLICK0 = 1; // cancelled
const int SWKBD_D1_CLICK1 = 2; // accepted

// Whether the panel can enter a character, which is a number of UTF-16
bool CanEnterCharacter(unsigned short character);

} // namespace Imamura

#endif
