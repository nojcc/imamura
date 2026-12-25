#include "imamura/system.h"

#include <algorithm>
#include <mutex>
#include <optional>
#include <string_view>

#include <SDL3/SDL_locale.h>
#include <SDL3/SDL_stdinc.h>

namespace Imamura {
namespace {

struct Name {
    std::string_view code; // ISO 639
    Language language;
};
constexpr Name kNames[] = {{"ja", kJapanese}, {"en", kEnglish}, {"fr", kFrench}, {"de", kGerman},
                           {"it", kItalian},  {"es", kSpanish}, {"ko", kKorean}, {"nl", kDutch},
                           {"pt", kPortuguese}, {"ru", kRussian}, {"zh", kSimplifiedChinese}};

// SDL gives "zh-Hant" and "HK", with the script only where the system has one, or "zh" and "Hant" without a country.
std::optional<Language> FindLanguage(const SDL_Locale& locale) {
    const std::string_view language = locale.language;
    const std::string_view country = locale.country ? locale.country : "";
    const auto name = std::ranges::find(kNames, language.substr(0, language.find('-')), &Name::code);
    if (name == std::end(kNames)) {
        return std::nullopt;
    }
    if (name->language == kSimplifiedChinese) {
        const auto isWritten = [&](std::string_view script) {
            return language.ends_with(script) || country == script;
        };
        const bool isTraditionalThere = country == "TW" || country == "HK" || country == "MO";
        if (isWritten("Hant") || (isTraditionalThere && !isWritten("Hans"))) {
            return kTraditionalChinese;
        }
    }
    return name->language;
}

} // namespace

Language GetLanguage(const Language* choices, int count) {
    static std::mutex mutex; // SDL's function may only run on one thread at a time
    const std::lock_guard lock(mutex);
    int localeCount = 0;
    SDL_Locale** locales = SDL_GetPreferredLocales(&localeCount);
    Language result = choices[0];
    for (int i = 0; i < localeCount; i++) {
        const std::optional<Language> language = FindLanguage(*locales[i]);
        if (language && std::find(choices, choices + count, *language) != choices + count) {
            result = *language;
            break;
        }
    }
    SDL_free(locales);
    return result;
}

bool HasHeadphones() {
    return false;
}

} // namespace Imamura
