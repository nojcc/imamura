// The game's save jobs and the entry of a name, on the functions the game calls for them. Its code for these is not
// matched, so the test does what it does, in the same order.
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <SDL3/SDL.h>

#include "bindings/files.h"
#include "bindings/game_types.h"
#include "host.h"
#include "imamura/file.h"
#include "imamura/input.h"
#include "imamura/keyboard.h"
#include "imamura/os.h"
#include "imamura/save.h"
#include "imamura/video.h"

#include "game_names.inc"

#define GAME_FUNCTION(name, address, result, parameters)                                                              \
    extern "C" result GAME_NAME_##address parameters;                                                                 \
    static constexpr auto name = GAME_NAME_##address;

GAME_FUNCTION(FindArchive, 0x00129FD4, Bindings::GameArchive*, (const char16_t* path))
GAME_FUNCTION(Mount, 0x0012D1F0, int, (const char* name))
GAME_FUNCTION(Unmount, 0x0013C20C, int, (const char* name))
GAME_FUNCTION(Commit, 0x0013C120, int, (const char* name))
GAME_FUNCTION(Format, 0x001514D0, int, (unsigned int files, unsigned int folders, bool withCopy))
GAME_FUNCTION(Delete, 0x005C6690, int, (const char16_t* path))
GAME_FUNCTION(SetSize, 0x005C6EA0, int, (GameOpenFile* file, long long size))
GAME_FUNCTION(Write, 0x005C6EE8, int, (GameOpenFile*, int* written, const void*, unsigned int size, bool flush))
GAME_FUNCTION(ClearRecord, 0x005D0004, void, (Imamura::SwkbdState* state))
GAME_FUNCTION(GetMemorySize, 0x005D00E0, unsigned int, (const Imamura::SwkbdState* state, bool, bool))
GAME_FUNCTION(Show, 0x005D017C, bool,
              (unsigned char* reason, Imamura::SwkbdState* state, void* memory, unsigned int size,
               const unsigned short* text, const void*, const void*, const void*, const void*))

namespace fs = std::filesystem;

static const char kPlace[] = "data:";
static const char16_t kName[] = u"data:/save0.bin";
static const int kNotMounted = static_cast<int>(0xC8804465);
static const int kNotFound = static_cast<int>(0xC8804470);
static const int kNotOpen = static_cast<int>(0xE0E046BC);
static const int kAlreadyMounted = static_cast<int>(0xC92044E7);

static fs::path Prepare(const char* name) {
    const fs::path folder = fs::path("saves_test_folders") / name; // tests run at the same time
    fs::remove_all(folder);
    CHECK(Imamura::SetSaveFolder(folder.string().c_str()) == Imamura::kSaveDone);
    return folder;
}

static std::string OnDisk(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return file ? std::string(std::istreambuf_iterator<char>(file), {}) : "nothing";
}

// 0x107B60 asks this of a result, and stops at every other failure.
static bool ShouldFormat(int result) {
    const unsigned int bits = static_cast<unsigned int>(result);
    return result < 0 && (bits >> 10 & 0xFF) == 17 && (bits & 0x3FF) >= 340 && (bits & 0x3FF) < 400;
}

// 0x5A08CC asks this of the result for opening a file.
static bool IsMissing(int result) {
    const unsigned int bits = static_cast<unsigned int>(result);
    return (bits & 0x3FC00) == 0x4400 && (bits & 0x3FF) >= 100 && (bits & 0x3FF) < 180;
}

// Every job starts like this.
static void StartJob() {
    int result;
    while ((result = Mount(kPlace)) < 0) {
        CHECK(ShouldFormat(result));
        CHECK(Format(3, 0, true) == 0);
    }
}

static void EndJob() {
    CHECK(Unmount(kPlace) == 0);
}

// Not matched: 0x151548
static int Open(GameOpenFile* file, const char16_t* path, unsigned int mode) {
    *file = {};
    Bindings::GameArchive* archive = FindArchive(path);
    if (!archive) {
        return kNotMounted;
    }
    path = std::u16string_view(path).data() + std::u16string_view(path).find(u':') + 1;
    const auto size = static_cast<unsigned int>((std::char_traits<char16_t>::length(path) + 1) * 2);
    const Bindings::GamePath name = {4, path, size};
    Bindings::GameFile* object = nullptr;
    const int result = archive->OpenFile(&object, &name, mode);
    if (result >= 0) {
        file->object = reinterpret_cast<std::uintptr_t>(object);
    }
    return result;
}

static Bindings::GameFile* GetObject(const GameOpenFile& file) {
    CHECK((file.object & 1) == 0); // the game stops otherwise
    return reinterpret_cast<Bindings::GameFile*>(file.object);
}

// 0x5A4E9C
static void WriteSave(const std::string& contents) {
    StartJob();
    GameOpenFile file;
    CHECK(Open(&file, kName, 6) == 0);
    const int size = static_cast<int>(contents.size());
    CHECK(SetSize(&file, size) == 0 && file.sizeLow == contents.size() && file.sizeHigh == 0);
    int written = 0;
    CHECK(Write(&file, &written, contents.data(), contents.size(), true) == 0 && written == size);
    CHECK(file.positionLow == contents.size());
    GetObject(file)->Close();
    CHECK(Commit(kPlace) == 0);
    EndJob();
}

// 0x5A08CC. Empty when there is no such file.
static std::string ReadSave() {
    StartJob();
    GameOpenFile file;
    std::string contents;
    const int result = Open(&file, kName, 1);
    if (result >= 0) {
        long long size = 0;
        int count = 0;
        CHECK(GetObject(file)->GetSize(&size) == 0);
        contents.resize(static_cast<std::size_t>(size));
        CHECK(GetObject(file)->Read(&count, 0, contents.data(), static_cast<unsigned int>(size)) == 0 && count == size);
        CHECK(GetObject(file)->Read(&count, size, contents.data(), 1) == 0 && count == 0);
        GetObject(file)->Close();
    } else {
        CHECK(IsMissing(result));
    }
    EndJob();
    return contents;
}

static void TestJobs() {
    const fs::path folder = Prepare("jobs");
    CHECK(ReadSave().empty()); // the first start formats
    const std::string first(79384, '1');
    const std::string second(79384, '2');
    WriteSave(first);
    CHECK(OnDisk(folder / "save0.bin") == first && ReadSave() == first);
    WriteSave(second);
    CHECK(ReadSave() == second && OnDisk(folder / "save0.bin.bak") == first);
    // 0x5A5188
    StartJob();
    CHECK(Delete(kName) == 0 && Commit(kPlace) == 0);
    EndJob();
    CHECK(OnDisk(folder / "save0.bin") == "nothing" && ReadSave().empty());
}

static void TestFiles() {
    const fs::path folder = Prepare("files");
    CHECK(Commit(kPlace) == kNotMounted && Unmount(kPlace) == kNotMounted && Delete(kName) == kNotMounted);
    GameOpenFile file;
    int count = 1;
    CHECK(Open(&file, kName, 6) == kNotMounted);
    CHECK(SetSize(&file, 1) == kNotOpen && Write(&file, &count, "a", 1, true) == kNotOpen && count == 0);
    StartJob();
    CHECK(Mount(kPlace) == kAlreadyMounted && !ShouldFormat(kAlreadyMounted));
    CHECK(Delete(kName) == kNotFound && Open(&file, kName, 2) == kNotFound);
    CHECK(Open(&file, u"data:save0.bin", 6) == kNotFound && Open(&file, u"data:/s\u00E4ve", 6) == kNotFound);

    // In pieces, and not flushed until the last one
    CHECK(Open(&file, kName, 6) == 0);
    CHECK(Write(&file, &count, "abc", 3, false) == 0 && count == 3 && (file.object & 1) == 1);
    CHECK(Write(&file, &count, "x", 0, true) == 0 && count == 0 && (file.object & 1) == 1);
    CHECK(Write(&file, &count, "de", 2, true) == 0 && count == 2 && file.positionLow == 5);
    CHECK(SetSize(&file, 4) == 0 && file.positionLow == 4 && SetSize(&file, 6) == 0 && file.positionLow == 4);
    char bytes[8] = {};
    CHECK(GetObject(file)->Read(&count, 0, bytes, 8) < 0 && count == 0); // it was not opened to read
    CHECK(SetSize(&file, 1ll << 40) < 0 && file.sizeHigh == 0);

    GameOpenFile reader;
    CHECK(Open(&reader, kName, 1) == 0 && GetObject(reader)->Read(&count, 0, bytes, 8) == 0 && count == 6);
    CHECK(std::memcmp(bytes, "abcd\0\0", 6) == 0);
    int result = Write(&reader, &count, "x", 1, true);
    CHECK(result < 0 && !ShouldFormat(result) && !IsMissing(result) && SetSize(&reader, 0) < 0);
    GetObject(reader)->Close();
    GetObject(file)->Close();
    Bindings::GameArchive* archive = FindArchive(kName);
    EndJob(); // without a commit, which drops everything
    CHECK(OnDisk(folder / "save0.bin") == "nothing" && ReadSave().empty());
    const Bindings::GamePath path = {4, u"/save0.bin", 22};
    Bindings::GameFile* object = nullptr;
    CHECK(archive->OpenFile(&object, &path, 1) == kNotMounted && archive->DeleteFile(&path) == kNotMounted);

    // The game's own files are not save data.
    CHECK(Imamura::MountFolder("rom", folder.string().c_str()) && Commit("rom:") < 0 && Delete(u"rom:/a") < 0);
    StartJob();
    CHECK(FindArchive(u"rom:/a") != FindArchive(kName) && FindArchive(kName) == archive);
    EndJob();
    CHECK(FindArchive(u"rom:/a") && !FindArchive(kName));
}

// A disk that fails must not make the game format, or take a save for a missing one.
static void TestFailures() {
    int result = Mount(kPlace); // no folder was chosen
    CHECK(result < 0 && !ShouldFormat(result) && !IsMissing(result) && Format(3, 0, true) < 0);
    const fs::path folder = Prepare("failures");
    WriteSave("save");
    fs::remove_all(folder);
    result = Mount(kPlace);
    CHECK(result < 0 && !ShouldFormat(result) && !IsMissing(result));
}

alignas(0x1000) static unsigned short memory[0x800];

// 0x5B9014
static void EnterName(void*) {
    for (const int expected : {2, 1}) {
        Imamura::SwkbdState state;
        std::memset(&state, 0x55, sizeof(state));
        ClearRecord(&state);
        state.type = 0;
        state.darken_top_screen = 0;
        state.num_buttons_m1 = 1;
        state.valid_input = 2;
        state.max_text_len = 8;
        state.filter_flags = 0x10;
        state.predictive_input = false;
        state.multiline = false;
        state.fixed_width = true;
        state.button_submits_text[2] = true;
        const unsigned short name[] = {'H', 'e', 'r', 'o', 0};
        std::copy(std::begin(name), std::end(name), state.hint_text);
        const unsigned int size = GetMemorySize(&state, false, false);
        CHECK(size == 0x1000);
        unsigned char reason = 0x55;
        CHECK(Show(&reason, &state, memory, size, state.hint_text, nullptr, nullptr, nullptr, nullptr) && reason == 0);
        CHECK(state.result == expected);
        const unsigned short* text = memory + state.text_offset;
        CHECK(std::u16string(text, text + 6) == std::u16string_view(u"Hero2", 6));
    }
    Imamura::ExitProgram(7);
}

static void Press(SDL_Scancode key) {
    SDL_Event event{};
    event.key.scancode = key;
    for (const bool isDown : {true, false}) {
        event.type = isDown ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.down = isDown;
        CHECK(SDL_PushEvent(&event));
    }
    CHECK(Imamura::UpdateWindow());
}

// The panel takes no key that was pressed before it opened, so these do nothing until then.
static void PlayPanel() {
    static int step = 0;
    CHECK(Imamura::UpdateWindow());
    SDL_Window** windows = SDL_GetWindows(nullptr);
    CHECK(windows && windows[0]);
    const bool isOpen = SDL_TextInputActive(windows[0]);
    SDL_free(windows);
    if (!isOpen) {
        return;
    }
    if (step++ == 0) {
        SDL_Event event{};
        event.type = SDL_EVENT_TEXT_INPUT;
        event.text.text = "2";
        CHECK(SDL_PushEvent(&event));
        Press(SDL_SCANCODE_RETURN);
    } else {
        Press(SDL_SCANCODE_ESCAPE);
    }
}

static void TestName() {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    CHECK(Imamura::OpenWindow("test") && Imamura::OpenInput());
    CHECK(Imamura::RunProgram(EnterName, nullptr, 30, PlayPanel) == 7);
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"jobs", TestJobs}, {"files", TestFiles}, {"failures", TestFailures}, {"name", TestName}};
    return RunCase(cases, sizeof(cases) / sizeof(cases[0]), argc, argv);
}
