#include "imamura/system.h"

#include <SDL3/SDL_hints.h>

#include "test.h"

using namespace Imamura;

static bool Gives(const char* preferred, const Language* choices, int count, Language expected) {
    CHECK(SDL_SetHint(SDL_HINT_PREFERRED_LOCALES, preferred));
    return GetLanguage(choices, count) == expected;
}

static void Languages() {
    const Language all[] = {kTraditionalChinese, kRussian, kPortuguese, kDutch,  kKorean,  kSimplifiedChinese,
                            kSpanish,            kItalian, kGerman,     kFrench, kEnglish, kJapanese};
    const struct {
        const char* preferred;
        Language language;
    } kCases[] = {
        {"ja_JP", kJapanese},           {"en_GB", kEnglish},            {"fr", kFrench},
        {"de_AT", kGerman},             {"it_IT", kItalian},            {"es_419", kSpanish},
        {"ko_KR", kKorean},             {"nl_BE", kDutch},              {"pt_BR", kPortuguese},
        {"ru_RU", kRussian},            {"zh_CN", kSimplifiedChinese},  {"zh", kSimplifiedChinese},
        {"zh_TW", kTraditionalChinese}, {"zh_HK", kTraditionalChinese}, {"zh_MO", kTraditionalChinese},
        {"zh_Hant", kTraditionalChinese}, {"zh-Hans_HK", kSimplifiedChinese}, {"zh-Hant_CN", kTraditionalChinese},
        {"fr-Latn_CA", kFrench},        {"zh_Hans", kSimplifiedChinese},
    };
    for (const auto& [preferred, language] : kCases) {
        CHECK(Gives(preferred, all, 12, language));
    }
}

// The order is the player's, and not the one of the choices.
static void Choices() {
    const Language choices[] = {kEnglish, kFrench, kSpanish};
    CHECK(Gives("es,fr", choices, 3, kSpanish) && Gives("fr,es", choices, 3, kFrench));
    CHECK(Gives("sv_SE,nl_NL,fr_BE,en", choices, 3, kFrench));
    CHECK(Gives("sv_SE,nl_NL", choices, 3, kEnglish) && Gives("es", choices, 2, kEnglish));
    CHECK(Gives("sv_SE,en", choices + 1, 2, kFrench)); // none fits, so the first
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"languages", Languages}, {"choices", Choices}};
    return RunCase(cases, argc, argv);
}
