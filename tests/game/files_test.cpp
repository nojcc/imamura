// The game's code that sets up its files when it starts, on a folder the test makes. The code that opens and reads a
// file is not matched, so the test does what it does: it finds the archive by the name, and calls the functions of the
// archive and the file by their position.
#include "global.h"
#include "grezzo/class_0063ad94.h"

#include "files_host.h"
#include "host.h"

extern "C" {

// The game code under test: ask how much memory the archive needs, mount it as "rom:", and unmount "data:"
s32 FUN_00107e50(void* files, void* folders, void* withTables);
void FUN_00107ecc(void* files, void* folders, void* buffer, void* size, void* withTables);
void FUN_00112d44(void);

// What provides the 3DS's functions
s32 FSUSER_InitializeWithSdkVersion_WithSession(u32 session);
s32 FSUSER_SetPriority(const u32* session, s32 priority);
s32 FUN_00120e74(const char* name, void* archive, bool, bool);
s32 FUN_00120fd0(void** archive, s32 files, s32 folders, void* buffer, u32 size, bool withTables, const u32* block);
void* FUN_00129fd4(const char16_t* name);
s32 FUN_0013c20c(const char* name);
}

static const s32 kNotMounted = 0xC8804465;
static const s32 kNotFound = 0xC8804470;
static const s32 kIsFolder = 0xE0C04702;
static const s32 kNotSupported = 0xE0C046F8;

struct FilePath {
    s32 kind;
    const char16_t* text;
    u32 size;
};

template <typename Result, typename... Arguments>
static Result Call(void* object, int position, Arguments... arguments) {
    typedef Result (*Function)(void*, Arguments...);
    return (*static_cast<Function**>(object))[position](object, arguments...);
}

// Not matched: makes the archive and gives it its name. It stops the game when either fails.
extern "C" void FUN_001131e0(const char* name, void* files, void* folders, void* buffer, void* size, void* withTables) {
    void* archive = NULL;
    const u32 block[3] = {};
    CHECK(FUN_00120fd0(&archive, (s32)(s64)files, (s32)(s64)folders, buffer, (u32)(s64)size, withTables != NULL,
                       block) == 0);
    CHECK(archive != NULL);
    CHECK(FUN_00120e74(name, archive, false, false) == 0);
}

// Not matched: opens a file, as 0x151548 does.
static s32 Open(void** file, const char16_t* name, u32 mode = 1) {
    void* archive = FUN_00129fd4(name);
    if (archive == NULL) {
        return kNotMounted;
    }
    while (*name++ != ':') {
    }
    u32 length = 0;
    while (name[length] != 0) {
        length++;
    }
    const FilePath path = { 4, name, (length + 1) * 2 };
    return Call<s32>(archive, 0, file, &path, mode);
}

// Not matched: reads until it has everything or the file ends, as 0x13C184 does.
static s32 Read(void* file, s64 offset, char* buffer, u32 size) {
    s32 total = 0;
    s32 count = 0;
    do {
        CHECK(static_cast<Unk63AD94File*>(file)->Read(&count, offset + total, buffer + total, size - total) == 0);
        total += count;
    } while (count != 0 && (u32)total != size);
    return total;
}

static void StartFiles(const char* name) {
    MakeFiles(name);
    const u32 session = 1;
    CHECK(FSUSER_InitializeWithSdkVersion_WithSession(session) == 0 && FSUSER_SetPriority(&session, 0) == 0);
    void* const files = (void*)8;
    void* const folders = (void*)2;
    void* const withTables = (void*)1;
    const s32 size = FUN_00107e50(files, folders, withTables);
    static char buffer[0x1000];
    CHECK(size > 0 && size <= (s32)sizeof(buffer));
    FUN_00107ecc(files, folders, buffer, (void*)(s64)size, withTables);
}

static void TestReads() {
    StartFiles("reads");
    void* shortFile = NULL;
    void* longFile = NULL;
    CHECK(Open(&shortFile, u"rom:/scenes/short.zsi") == 0 && Open(&longFile, u"rom:/long.bin") == 0);
    s64 size = 0;
    CHECK(Call<s32>(shortFile, 3, &size) == 0 && size == 5);
    CHECK(Call<s32>(longFile, 3, &size) == 0 && size == kLongSize);

    static char data[kLongSize + 1];
    data[5] = 'x';
    CHECK(Read(shortFile, 0, data, sizeof(data)) == 5);
    CHECK(data[0] == 's' && data[1] == 'h' && data[2] == 'o' && data[3] == 'r' && data[4] == 't' && data[5] == 'x');
    CHECK(Read(longFile, 0, data, sizeof(data)) == kLongSize);
    for (int i = 0; i < kLongSize; i++) {
        CHECK(data[i] == GetLongByte(i));
    }
    CHECK(Read(longFile, 60001, data, 9000) == 9000 && data[0] == GetLongByte(60001));
    CHECK(Read(longFile, kLongSize, data, 1) == 0);

    Call<void>(longFile, 12);
    CHECK(Read(shortFile, 4, data, 1) == 1 && data[0] == 't');
    Call<void>(shortFile, 12);
}

static void TestRefusals() {
    StartFiles("refusals");
    void* file = NULL;
    CHECK(Open(&file, u"rom:/scenes/none.zsi") == kNotFound && Open(&file, u"rom:/Long.bin") == kNotFound);
    CHECK(Open(&file, u"rom:/l\u00F6ng.bin") == kNotFound && Open(&file, u"rom:/\u016Cong.bin") == kNotFound);
    CHECK(Open(&file, u"rom:/scenes") == kIsFolder);
    CHECK(Open(&file, u"data:/save.bin") == kNotMounted && Open(&file, u"/long.bin") == kNotMounted);
    CHECK(file == NULL);

    // The game's own files cannot be changed, also when it opens them to write.
    void* archive = FUN_00129fd4(u"rom:/long.bin");
    const FilePath path = { 4, u"/long.bin", 20 };
    CHECK(Call<s32>(archive, 2, &path) == kNotSupported);
    CHECK(Open(&file, u"rom:/long.bin", 6) == 0);
    s32 count = 0;
    CHECK(Call<s32>(file, 1, &count, (s64)0, (const void*)"x", 1u, true) == kNotSupported);
    CHECK(Call<s32>(file, 4, (s64)0) == kNotSupported);
    char first = 'x';
    CHECK(Read(file, 0, &first, 1) == 1 && first == GetLongByte(0));
    Call<void>(file, 12);

    // Nothing is mounted as "data:", and what the game mounted goes when it says so.
    CHECK(FUN_00120e74("data:", archive, false, false) == kNotMounted);
    FUN_00112d44();
    CHECK(FUN_0013c20c("data:") == kNotMounted && FUN_00129fd4(u"rom:/") == archive);
    CHECK(FUN_0013c20c("rom:") == 0 && FUN_0013c20c("rom:") == kNotMounted && FUN_00129fd4(u"rom:/") == NULL);
    CHECK(Call<s32>(archive, 0, &file, &path, 1u) == kNotMounted);
}

// Stops the program with the file's name, since the game cannot go on without it.
static void TestLost() {
    StartFiles("lost");
    void* file = NULL;
    CHECK(Open(&file, u"rom:/long.bin") == 0);
    CutLongFile();
    AllowStop();
    char data[4];
    Read(file, 100, data, sizeof(data));
    CHECK(!"it stops");
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        { "reads", TestReads },
        { "refusals", TestRefusals },
        { "lost", TestLost },
    };
    return RunCase(cases, sizeof(cases) / sizeof(cases[0]), argc, argv);
}
