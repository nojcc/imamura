// The panel for entering a short text: what it holds, what its keys do and how it looks. It knows nothing of devices.
#pragma once

#include <string>
#include <vector>

#include "keyboard/letters.h"

namespace Imamura::Keyboard {

// Which texts are accepted, by the numbers of the 3DS
enum class Rule { Anything, NotEmpty, NotEmptyOrBlank, NotBlank, FullLength };

struct Question {
    std::u16string hint;
    int maxLength;
    Rule rule;
    std::u16string cancel; // the names of the two buttons, or empty for the panel's own
    std::u16string accept;
    std::u16string text = {}; // that is there at the start. What can't be entered is left out
};

constexpr int kMaxLength = 16; // of what the panel has room for

enum class Outcome { Open, Accepted, Cancelled };

class Panel {
public:
    explicit Panel(Question question);

    const std::u16string& GetText() const { return text; }
    Outcome GetOutcome() const { return outcome; }

    // A character that has no letter, and one too many, is left out.
    void Type(char16_t character);
    void Delete();
    void Accept(); // does nothing while the text is not allowed
    void Cancel();
    void SwitchCapitals();
    void HoldShift(bool isHeld); // shows the other kind of letters meanwhile

    // For a controller: moves the mark to the next key that way, around the edge if need be. The first move only shows
    // it.
    void Move(int right, int down);
    void PressMarked();

    // Presses what is there, in pixels of the touch screen.
    void PressAt(int x, int y);

    // Whether it looks different from when it was last asked
    bool TakeChange();
    void Draw(Image& image) const; // fills it

private:
    enum class Page { Letters, Symbols, Accents };
    enum class Action { None, Character, Capitals, Symbols, Accents, Space, Delete, Cancel, Accept };
    struct Key {
        Action action;
        char16_t character;
        int x, y, width, height;
    };

    void MakeKeys();
    void Press(const Key& key);
    bool IsAllowed() const;
    std::u16string GetName(const Key& key) const;

    Question question;
    std::u16string text;
    Outcome outcome = Outcome::Open;
    Page page = Page::Letters;
    bool hasCapitals = true;
    bool isShiftHeld = false;
    bool showsMark = false;
    int marked = 0;
    bool hasChanged = true;
    std::vector<Key> keys;
};

} // namespace Imamura::Keyboard
