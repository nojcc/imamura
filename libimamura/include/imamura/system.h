// What the 3DS's settings hold, from those of the system this runs on.
#ifndef IMAMURA_SYSTEM_H
#define IMAMURA_SYSTEM_H

namespace Imamura {

// In the order of the 3DS's own numbers for them.
enum Language {
    kJapanese,
    kEnglish,
    kFrench,
    kGerman,
    kItalian,
    kSpanish,
    kSimplifiedChinese,
    kKorean,
    kDutch,
    kPortuguese,
    kRussian,
    kTraditionalChinese
};

// The system lists the player's languages, the preferred one first. This gives the first of them that is among the
// choices, or the first choice when none is. The environment variable SDL_PREFERRED_LOCALES, for example "fr,en",
// takes the place of the system's list.
Language GetLanguage(const Language* choices, int count);

// What the byte at 0x1FF810C0 of the 3DS's shared memory says. SDL cannot tell whether headphones are in use, so this is
// always false. The sound chip only needs it for surround sound.
bool HasHeadphones();

} // namespace Imamura

#endif
