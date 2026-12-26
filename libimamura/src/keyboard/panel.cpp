#include "keyboard/panel.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <utility>

#include "imamura/system.h"
#include "imamura/video.h"

namespace Imamura::Keyboard {
namespace {

constexpr int kColumns = 10;
constexpr int kRows = 4;

// Row by row. A space leaves its place empty.
constexpr std::u16string_view kPages[] = {
    u"abcdefghij"
    u"klmnopqrst"
    u"uvwxyz.-'!"
    u"1234567890",

    u".,:;!?'\"-_"
    u"()[]{}<>/\\"
    u"+=*#%&@$~^"
    u"|`\u00A1\u00BF\u00AB\u00BB    ",

    u"\u00E0\u00E1\u00E2\u00E3\u00E4\u00E5\u00E6\u00E7\u00E8\u00E9"
    u"\u00EA\u00EB\u00EC\u00ED\u00EE\u00EF\u00F1\u00F2\u00F3\u00F4"
    u"\u00F5\u00F6\u00F8\u0153\u00F9\u00FA\u00FB\u00FC\u00FD\u00FF"
    u"\u00DF         ",
};

char16_t GetCapital(char16_t character) {
    if (character == u'\u0153') {
        return u'\u0152';
    }
    const bool isPlain = character >= u'a' && character <= u'z';
    const bool isMarked = character >= u'\u00E0' && character <= u'\u00FE';
    return static_cast<char16_t>(isPlain || isMarked ? character - 0x20 : character);
}

struct Names {
    std::u16string_view capitals, symbols, accents, space, remove, cancel, accept;
};
constexpr Names kEnglishNames{u"Capitals", u"Symbols", u"Accents", u"Space", u"Delete", u"Cancel", u"OK"};
constexpr Names kFrenchNames{u"Majuscules", u"Symboles", u"Accents", u"Espace", u"Effacer", u"Annuler", u"OK"};
constexpr Names kSpanishNames{u"May\u00FAsculas", u"S\u00EDmbolos", u"Acentos", u"Espacio", u"Borrar", u"Cancelar",
                              u"Aceptar"};

const Names& GetNames() {
    constexpr Language kLanguages[] = {kEnglish, kFrench, kSpanish};
    static const Language language = GetLanguage(kLanguages, static_cast<int>(std::size(kLanguages)));
    return language == kFrench ? kFrenchNames : language == kSpanish ? kSpanishNames : kEnglishNames;
}

constexpr Color kBackground{24, 38, 44};
constexpr Color kKey{52, 78, 86};
constexpr Color kActionKey{36, 56, 64};
constexpr Color kLitKey{214, 160, 62};
constexpr Color kPlace{14, 24, 28};
constexpr Color kMark{255, 226, 150};
constexpr Color kLight{238, 242, 236};
constexpr Color kDark{26, 30, 30};
constexpr Color kFaint{96, 116, 120};

} // namespace

Panel::Panel(Question asked) : question(std::move(asked)) {
    for (const char16_t character : question.text) {
        Type(character);
    }
    MakeKeys();
}

void Panel::MakeKeys() {
    keys.clear();
    const std::u16string_view characters = kPages[static_cast<int>(page)];
    for (int i = 0; i < kColumns * kRows; i++) {
        if (characters[i] != u' ') {
            keys.push_back({Action::Character, characters[i], 11 + i % kColumns * 30, 66 + i / kColumns * 28, 28, 26});
        }
    }
    constexpr Action kUpper[] = {Action::Capitals, Action::Symbols, Action::Accents, Action::Space};
    for (int i = 0; i < 4; i++) {
        keys.push_back({kUpper[i], 0, 11 + i * 75, 180, 73, 25});
    }
    constexpr Action kLower[] = {Action::Delete, Action::Cancel, Action::Accept};
    for (int i = 0; i < 3; i++) {
        keys.push_back({kLower[i], 0, 11 + i * 100, 209, 98, 25});
    }
    hasChanged = true;
}

bool Panel::IsAllowed() const {
    const bool isBlank = std::ranges::all_of(text, [](char16_t character) { return character == u' '; });
    switch (question.rule) {
    case Rule::NotEmpty:
        return !text.empty();
    case Rule::NotEmptyOrBlank:
        return !isBlank;
    case Rule::NotBlank:
        return text.empty() || !isBlank;
    case Rule::FullLength:
        return static_cast<int>(text.size()) == question.maxLength;
    default:
        return true;
    }
}

void Panel::Type(char16_t character) {
    if (HasLetter(character) && static_cast<int>(text.size()) < question.maxLength) {
        text += character;
        hasChanged = true;
    }
}

void Panel::Delete() {
    if (!text.empty()) {
        text.pop_back();
        hasChanged = true;
    }
}

void Panel::Accept() {
    if (IsAllowed()) {
        outcome = Outcome::Accepted;
    }
}

void Panel::Cancel() {
    outcome = Outcome::Cancelled;
}

void Panel::SwitchCapitals() {
    hasCapitals = !hasCapitals;
    hasChanged = true;
}

void Panel::HoldShift(bool isHeld) {
    hasChanged |= isShiftHeld != isHeld;
    isShiftHeld = isHeld;
}

void Panel::Press(const Key& pressed) {
    const Key key = pressed; // changing the page makes new ones
    const auto turnTo = [&](Page wanted) {
        page = page == wanted ? Page::Letters : wanted;
        MakeKeys();
        // The mark stays on the key that was pressed.
        marked = static_cast<int>(std::ranges::find(keys, key.action, &Key::action) - keys.begin());
    };
    switch (key.action) {
    case Action::Character:
        Type(hasCapitals != isShiftHeld ? GetCapital(key.character) : key.character);
        break;
    case Action::Capitals:
        SwitchCapitals();
        break;
    case Action::Symbols:
        turnTo(Page::Symbols);
        break;
    case Action::Accents:
        turnTo(Page::Accents);
        break;
    case Action::Space:
        Type(u' ');
        break;
    case Action::Delete:
        Delete();
        break;
    case Action::Cancel:
        Cancel();
        break;
    case Action::Accept:
        Accept();
        break;
    default:
        break;
    }
}

void Panel::Move(int right, int down) {
    hasChanged = true;
    if (!showsMark) {
        showsMark = true;
        return;
    }
    // The nearest key that way counts. Going around the edge counts as further than anything on the way.
    constexpr int kAround = 1000;
    const Key from = keys[marked];
    int best = -1;
    int bestDistance = 0;
    for (int i = 0; i < static_cast<int>(keys.size()); i++) {
        const int x = keys[i].x + keys[i].width / 2 - from.x - from.width / 2;
        const int y = keys[i].y - from.y;
        if (right != 0 ? y != 0 || x == 0 : y == 0) {
            continue;
        }
        const int ahead = right != 0 ? x * right : y * down;
        const int aside = right != 0 ? 0 : std::abs(x);
        // A row counts for more than any distance to the side.
        const int distance = (ahead > 0 ? ahead : ahead + kAround) * kAround + aside;
        if (best < 0 || distance < bestDistance) {
            best = i;
            bestDistance = distance;
        }
    }
    marked = best < 0 ? marked : best;
}

void Panel::PressMarked() {
    if (showsMark) {
        Press(keys[marked]);
    } else {
        Move(0, 0);
    }
}

void Panel::PressAt(int x, int y) {
    hasChanged |= showsMark;
    showsMark = false;
    const auto key = std::ranges::find_if(keys, [&](const Key& key) {
        return x >= key.x && x < key.x + key.width && y >= key.y && y < key.y + key.height;
    });
    if (key != keys.end()) {
        Press(*key);
    }
}

bool Panel::TakeChange() {
    return std::exchange(hasChanged, false);
}

std::u16string Panel::GetName(const Key& key) const {
    const Names& names = GetNames();
    switch (key.action) {
    case Action::Capitals:
        return std::u16string(names.capitals);
    case Action::Symbols:
        return std::u16string(names.symbols);
    case Action::Accents:
        return std::u16string(names.accents);
    case Action::Space:
        return std::u16string(names.space);
    case Action::Delete:
        return std::u16string(names.remove);
    case Action::Cancel:
        return question.cancel.empty() ? std::u16string(names.cancel) : question.cancel;
    case Action::Accept:
        return question.accept.empty() ? std::u16string(names.accept) : question.accept;
    default:
        return {hasCapitals != isShiftHeld ? GetCapital(key.character) : key.character};
    }
}

void Panel::Draw(Image& image) const {
    const float scale = static_cast<float>(image.width) / kTouchWidth;
    const auto drawBox = [&](float x, float y, float width, float height, float radius, Color color) {
        DrawBox(image, x * scale, y * scale, width * scale, height * scale, radius * scale, color);
    };
    // In the middle between left and right, and smaller when it would not fit
    const auto drawText = [&](std::u16string_view written, float left, float width, float line, float size,
                              Color color) {
        size *= scale;
        const float room = width * scale;
        size = std::min(size, size * room / std::max(GetTextWidth(written, size), 1.0f));
        DrawText(image, left * scale + (room - GetTextWidth(written, size)) / 2, line * scale, size, written, color);
    };
    drawBox(-1, -1, kTouchWidth + 2, kTouchHeight + 2, 0, kBackground);
    drawText(question.hint, 10, 300, 20, 9, kLight);

    const float pitch = std::min(30.0f, 300.0f / static_cast<float>(question.maxLength));
    const float start = (kTouchWidth - pitch * static_cast<float>(question.maxLength)) / 2;
    for (int i = 0; i < question.maxLength; i++) {
        const float x = start + pitch * static_cast<float>(i);
        const bool isNext = i == static_cast<int>(text.size());
        drawBox(x + 1, 31, pitch - 2, 28, 3, isNext ? kMark : kPlace);
        if (isNext) {
            drawBox(x + 2, 32, pitch - 4, 26, 2, kPlace);
        } else if (i < static_cast<int>(text.size())) {
            drawText(std::u16string_view(text).substr(i, 1), x + 3, pitch - 6, 51, 12, kLight);
        }
    }

    for (int i = 0; i < static_cast<int>(keys.size()); i++) {
        const Key& key = keys[i];
        const auto x = static_cast<float>(key.x);
        const auto y = static_cast<float>(key.y);
        const auto width = static_cast<float>(key.width);
        const auto height = static_cast<float>(key.height);
        const bool isLit = (key.action == Action::Capitals && hasCapitals != isShiftHeld) ||
                           (key.action == Action::Symbols && page == Page::Symbols) ||
                           (key.action == Action::Accents && page == Page::Accents);
        const bool isOff = key.action == Action::Accept && !IsAllowed();
        if (showsMark && i == marked) {
            drawBox(x - 2, y - 2, width + 4, height + 4, 6, kMark);
        }
        drawBox(x, y, width, height, 4, isLit ? kLitKey : key.action == Action::Character ? kKey : kActionKey);
        drawText(GetName(key), x + 4, width - 8, y + height / 2 + 4.5f, 9, isLit ? kDark : isOff ? kFaint : kLight);
    }
}

} // namespace Imamura::Keyboard
