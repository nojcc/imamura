// Works in a folder in the build folder. To see what is left when a program stops in the middle of saving, the test
// starts itself again as another program, which ends at a chosen moment.
#include "imamura/save.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>

#include <SDL3/SDL_process.h>

#include "save/disk.h"
#include "test.h"

using namespace Imamura;
namespace fs = std::filesystem;

static std::string self; // the path of this program

// An empty folder of the case's own
static fs::path MakeFolder(const char* name) {
    const fs::path folder = fs::path("save_test_folders") / name;
    fs::remove_all(folder);
    fs::create_directories(folder);
    return folder;
}

static void Write(const fs::path& path, const std::string& contents) {
    std::ofstream file(path, std::ios::binary);
    file << contents;
    file.close();
    CHECK(file.good());
}

static std::optional<std::string> Read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return std::nullopt;
    }
    return std::string(std::istreambuf_iterator<char>(file), {});
}

static SaveResult Choose(const fs::path& folder) {
    const std::u8string text = folder.u8string();
    return SetSaveFolder(reinterpret_cast<const char*>(text.c_str()));
}

static SaveResult Put(const char* name, const std::string& contents) {
    SaveFile* file = nullptr;
    if (const SaveResult result = OpenSaveFile(name, true, &file); result != kSaveDone) {
        CHECK(!file);
        return result;
    }
    CHECK(SetSaveFileSize(file, static_cast<long long>(contents.size())) == kSaveDone);
    CHECK(WriteSaveFile(file, 0, contents.data(), static_cast<long long>(contents.size())) == kSaveDone);
    CloseSaveFile(file);
    return kSaveDone;
}

// Nothing when there is no such file
static std::optional<std::string> Get(const char* name) {
    SaveFile* file = nullptr;
    if (OpenSaveFile(name, false, &file) != kSaveDone) {
        return std::nullopt;
    }
    std::string contents(static_cast<std::size_t>(GetSaveFileSize(file)) + 1, 'x');
    CHECK(ReadSaveFile(file, 0, contents.data(), static_cast<long long>(contents.size())) == GetSaveFileSize(file));
    CHECK(contents.back() == 'x');
    contents.pop_back();
    CloseSaveFile(file);
    return contents;
}

// As the game saves: everything in one go.
static SaveResult SaveNow(const char* name, const std::string& contents) {
    CHECK(OpenSaveData() == kSaveDone);
    CHECK(Put(name, contents) == kSaveDone);
    const SaveResult result = CommitSaveData();
    CloseSaveData();
    return result;
}

static void Files() {
    CHECK(Choose(MakeFolder("files") / u8"d\u00E9j\u00E0" / "new") == kSaveDone);
    CHECK(FormatSaveData() == kSaveDone && OpenSaveData() == kSaveDone);
    SaveFile* file = nullptr;
    CHECK(OpenSaveFile("a.dat", false, &file) == kSaveNotFound && !file);
    CHECK(OpenSaveFile("a.dat", true, &file) == kSaveDone && GetSaveFileSize(file) == 0);
    CHECK(WriteSaveFile(file, 3, "abc", 3) == kSaveDone && GetSaveFileSize(file) == 6);
    CHECK(WriteSaveFile(file, 4, "XY", 2) == kSaveDone && GetSaveFileSize(file) == 6);
    CHECK(SetSaveFileSize(file, 5) == kSaveDone && SetSaveFileSize(file, 7) == kSaveDone);
    CHECK(Get("a.dat") == std::string("\0\0\0aX\0\0", 7));

    char part[4] = {'x', 'x', 'x', 'x'};
    CHECK(ReadSaveFile(file, 3, part, 2) == 2 && part[0] == 'a' && part[1] == 'X' && part[2] == 'x');
    CHECK(ReadSaveFile(file, 6, part, 4) == 1 && ReadSaveFile(file, 7, part, 4) == 0);
    CHECK(ReadSaveFile(file, -1, part, 4) == 0 && ReadSaveFile(file, 0, part, -1) == 0);
    CHECK(WriteSaveFile(file, -1, part, 1) == kSaveNoRoom && WriteSaveFile(file, 0, part, -1) == kSaveNoRoom);
    CHECK(WriteSaveFile(file, 32 << 20, part, 1) == kSaveNoRoom);
    CHECK(WriteSaveFile(file, 0x7FFFFFFFFFFFFFFF, part, 1) == kSaveNoRoom);
    CHECK(SetSaveFileSize(file, (32 << 20) + 1) == kSaveNoRoom && SetSaveFileSize(file, -1) == kSaveNoRoom);
    CHECK(GetSaveFileSize(file) == 7);

    // Another opening of the same file sees the same contents. One that was deleted takes no more.
    CHECK(Put("a.dat", "same") == kSaveDone && GetSaveFileSize(file) == 4);
    CHECK(DeleteSaveFile("a.dat") == kSaveDone && DeleteSaveFile("a.dat") == kSaveNotFound);
    CHECK(WriteSaveFile(file, 0, "z", 1) == kSaveNotFound && WriteSaveFile(file, 0, "", 0) == kSaveNotFound);
    CHECK(SetSaveFileSize(file, 1) == kSaveNotFound);
    CHECK(!Get("a.dat"));
    CloseSaveFile(file);
    CloseSaveFile(nullptr);
    CHECK(Put("a.dat", "") == kSaveDone && Get("a.dat") == "");
    CloseSaveData();
}

static void Names() {
    const fs::path folder = MakeFolder("names");
    CHECK(Choose(folder) == kSaveDone && FormatSaveData() == kSaveDone && OpenSaveData() == kSaveDone);
    for (const char* name : {"", ".", "..", ".hidden", "a.", "../a", "a/b", "/a", "a\\b", "a:b", "A", "a b", "a.bak",
                             "a.tmp", ".imamura-save", ".lock", "\xC3\xA9",
                             "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}) {
        CHECK(Put(name, "x") == kSaveBadName && DeleteSaveFile(name) == kSaveBadName);
    }
    for (const char* name : {"a", "save0.dat", "a_b-c.d.e", "0"}) {
        CHECK(Put(name, name) == kSaveDone && Get(name) == name);
    }
    CHECK(CommitSaveData() == kSaveDone);
    CloseSaveData();
    CHECK(Read(folder / "a_b-c.d.e") == "a_b-c.d.e");
}

static void Uncommitted() {
    const fs::path folder = MakeFolder("uncommitted");
    CHECK(Choose(folder) == kSaveDone && FormatSaveData() == kSaveDone);
    CHECK(SaveNow("a", "old") == kSaveDone && SaveNow("b", "old") == kSaveDone);

    CHECK(OpenSaveData() == kSaveDone && OpenSaveData() == kSaveDone);
    CHECK(Put("a", "new") == kSaveDone && DeleteSaveFile("b") == kSaveDone && Put("c", "new") == kSaveDone);
    CHECK(Get("a") == "new" && !Get("b") && Read(folder / "a") == "old" && !Read(folder / "c"));
    CloseSaveData();
    CHECK(Get("a") == "new"); // still open once
    CloseSaveData();
    CHECK(!Get("a") && CommitSaveData() == kSaveFailed && Put("a", "new") == kSaveNotFound);
    CHECK(OpenSaveData() == kSaveDone);
    CHECK(Get("a") == "old" && Get("b") == "old" && !Get("c"));

    // One commit makes all of them last.
    CHECK(Put("a", "new") == kSaveDone && DeleteSaveFile("b") == kSaveDone && Put("c", "new") == kSaveDone);
    CHECK(CommitSaveData() == kSaveDone);
    CHECK(Read(folder / "a") == "new" && !Read(folder / "b") && Read(folder / "c") == "new");
    CloseSaveData();
    CHECK(OpenSaveData() == kSaveDone && Get("a") == "new" && !Get("b") && Get("c") == "new");
    CloseSaveData();
}

static void Format() {
    const fs::path folder = MakeFolder("format");
    CHECK(OpenSaveData() == kSaveFailed && FormatSaveData() == kSaveFailed);
    CHECK(Choose(folder) == kSaveDone && OpenSaveData() == kSaveNotFormatted);
    CHECK(FormatSaveData() == kSaveDone && OpenSaveData() == kSaveDone);
    CHECK(FormatSaveData() == kSaveInUse && SetSaveFolder(nullptr) == kSaveInUse);
    CloseSaveData();
    // It stays formatted without any files, for another program as well.
    CHECK(SetSaveFolder(nullptr) == kSaveDone && Choose(folder) == kSaveDone && OpenSaveData() == kSaveDone);
    CloseSaveData();
    CHECK(SaveNow("a", "kept") == kSaveDone);
    CHECK(FormatSaveData() == kSaveDone && !Read(folder / "a") && Read(folder / "a.bak") == "kept");

    // Files copied into an empty folder are found, and other things in it are left alone.
    const fs::path copied = MakeFolder("format_copied");
    Write(copied / "a", "copied");
    Write(copied / "Read me.txt", "mine");
    Write(copied / "other.tmp.txt", "mine");
    Write(copied / "Mine.tmp", "mine");
    fs::create_directory(copied / "folder");
    CHECK(SetSaveFolder(nullptr) == kSaveDone && Choose(copied) == kSaveDone && OpenSaveData() == kSaveDone);
    CHECK(Get("a") == "copied" && !Get("folder"));
    CloseSaveData();
    CHECK(Read(copied / "Read me.txt") == "mine" && Read(copied / "Mine.tmp") == "mine");
}

static void Backups() {
    const fs::path folder = MakeFolder("backups");
    CHECK(Choose(folder) == kSaveDone && FormatSaveData() == kSaveDone);
    CHECK(SaveNow("a", "1") == kSaveDone && !Read(folder / "a.bak"));
    CHECK(SaveNow("a", "2") == kSaveDone && Read(folder / "a") == "2" && Read(folder / "a.bak") == "1");
    CHECK(SaveNow("a", "3") == kSaveDone && Read(folder / "a") == "3" && Read(folder / "a.bak") == "2");
    CHECK(OpenSaveData() == kSaveDone && DeleteSaveFile("a") == kSaveDone && CommitSaveData() == kSaveDone);
    CloseSaveData();
    CHECK(!Read(folder / "a") && Read(folder / "a.bak") == "3");
    CHECK(SaveNow("a", "4") == kSaveDone && Read(folder / "a") == "4" && Read(folder / "a.bak") == "3");
}

// Several commits without closing in between
static void Again() {
    const fs::path folder = MakeFolder("again");
    CHECK(Choose(folder) == kSaveDone && FormatSaveData() == kSaveDone && OpenSaveData() == kSaveDone);
    SaveFile* file = nullptr;
    CHECK(OpenSaveFile("a", true, &file) == kSaveDone && CommitSaveData() == kSaveDone);
    CHECK(Read(folder / "a") == "" && !Read(folder / "a.bak"));
    CHECK(WriteSaveFile(file, 0, "1", 1) == kSaveDone && CommitSaveData() == kSaveDone);
    CHECK(Read(folder / "a") == "1" && Read(folder / "a.bak") == "");
    CHECK(WriteSaveFile(file, 0, "2", 1) == kSaveDone && CommitSaveData() == kSaveDone);
    CHECK(Read(folder / "a") == "2" && Read(folder / "a.bak") == "1");
    CHECK(CommitSaveData() == kSaveDone && Read(folder / "a.bak") == "1"); // nothing has changed
    CloseSaveFile(file);
    CloseSaveData();
}

static fs::path damaged;

static bool Damage(const char* operation) {
    if (std::strcmp(operation, "read") == 0 && Read(damaged)) {
        Write(damaged, "something else");
    }
    return true;
}

// The disk says that it has the new save, and has something else.
static void Damaged() {
    const fs::path folder = MakeFolder("damaged");
    CHECK(Choose(folder) == kSaveDone && FormatSaveData() == kSaveDone && SaveNow("a", "old") == kSaveDone);
    damaged = folder / "a.tmp";
    Save::beforeOperation = Damage;
    CHECK(SaveNow("a", "new") == kSaveFailed && Read(folder / "a") == "old");
}

// CMakeLists.txt checks the message.
static void Sizes() {
    const fs::path folder = MakeFolder("sizes");
    Write(folder / "a.sav", "short");
    Write(folder / "a.sav.bak", "as before");
    CHECK(Choose(folder) == kSaveDone && OpenSaveData() == kSaveDone && Get("a.sav") == "short");
    CloseSaveData();
}

static bool RefuseReading(const char* operation) {
    return std::strcmp(operation, "read") != 0;
}

// A save the disk cannot read is not a missing one, but a new one can take its place.
static void Unreadable() {
    const fs::path folder = MakeFolder("unreadable");
    Write(folder / "a", "old");
    Write(folder / "b", "old");
    CHECK(Choose(folder) == kSaveDone && OpenSaveData() == kSaveDone);
    Save::beforeOperation = RefuseReading;
    SaveFile* file = nullptr;
    CHECK(OpenSaveFile("a", false, &file) == kSaveFailed && OpenSaveFile("a", true, &file) == kSaveFailed && !file);
    CHECK(DeleteSaveFile("b") == kSaveDone && CommitSaveData() == kSaveDone);
    Save::beforeOperation = nullptr;
    CHECK(!Read(folder / "b") && Read(folder / "b.bak") == "old" && Get("a") == "old");
    CloseSaveData();
}

static void Folders() {
    const fs::path folder = MakeFolder("folders");
    Write(folder / "file", "");
    CHECK(Choose(folder / "file") == kSaveFailed && Choose(folder / "file" / "a") == kSaveFailed);
    CHECK(OpenSaveData() == kSaveFailed);
    CHECK(Choose(folder / "saves" / "") == kSaveDone && FormatSaveData() == kSaveDone);
    CHECK(SaveNow("a", "1") == kSaveDone);
    CHECK(Read(folder / "saves" / "a") == "1");
    // One that disappears is a failure. It must not look like one that was never used, which a program would format.
    fs::remove_all(folder / "saves");
    CHECK(OpenSaveData() == kSaveFailed);
}

// What the other program does, and how the folder looks before
struct Change {
    const char* name;
    bool hasOld;
    void (*run)();
};

// Longer than one part of a file that is being written
static const std::string kOld(70000, 'o');
static const std::string kOlder(70000, 'r');
static const std::string kNew(70001, 'n');

static const Change kChanges[] = {
    {"replace", true, [] { CHECK(SaveNow("a", kNew) == kSaveDone); }},
    {"create", false, [] { CHECK(SaveNow("a", kNew) == kSaveDone); }},
    {"delete", true, [] {
        CHECK(OpenSaveData() == kSaveDone && DeleteSaveFile("a") == kSaveDone && CommitSaveData() == kSaveDone);
    }},
    {"format", true, [] { CHECK(FormatSaveData() == kSaveDone); }},
};

static int operationsLeft = 0;

static bool EndInTime(const char*) {
    if (operationsLeft-- == 0) {
        std::_Exit(3); // nothing is closed or flushed, as when the system ends a program
    }
    return true;
}

static std::string refused; // the operation that failed

static bool FailInTime(const char* operation) {
    if (operationsLeft-- == 0) {
        refused = operation;
        return false;
    }
    return true;
}

static int RunSelf(const char* what, const std::string& folder, const std::string& number) {
    const char* arguments[] = {self.c_str(), what, folder.c_str(), number.c_str(), nullptr};
    SDL_Process* process = SDL_CreateProcess(arguments, false);
    CHECK(process);
    int code = -1;
    CHECK(SDL_WaitProcess(process, true, &code));
    SDL_DestroyProcess(process);
    return code;
}

static void Prepare(const fs::path& folder, bool hasOld) {
    fs::remove_all(folder);
    fs::create_directories(folder);
    Write(folder / ".imamura-save", "");
    if (hasOld) {
        Write(folder / "a", kOld);
        Write(folder / "a.bak", kOlder);
    }
}

// Whether the change was made. Checks that no file is partly written. A save that could not be read has no backup, so
// the one before it stays.
static bool CheckWhole(const fs::path& folder, const Change& change, bool wasRead = true) {
    const auto file = Read(folder / "a");
    const auto backup = Read(folder / "a.bak");
    const std::optional<std::string> before = change.hasOld ? std::optional(kOld) : std::nullopt;
    const bool writes = std::strcmp(change.name, "replace") == 0 || std::strcmp(change.name, "create") == 0;
    const bool isDone = file == (writes ? std::optional(kNew) : std::nullopt);
    CHECK(isDone || file == before);
    if (change.hasOld) {
        CHECK(backup == kOld || ((!isDone || !wasRead) && backup == kOlder));
    } else {
        CHECK(!backup);
    }
    return isDone;
}

template <int Index> static void Stopped() {
    const Change& change = kChanges[Index];
    const fs::path folder = MakeFolder((std::string("stopped_") + change.name).c_str()) / "saves";
    int counts[2] = {};
    int code = 3;
    for (int count = 0; code == 3; count++) {
        Prepare(folder, change.hasOld);
        code = RunSelf("stop", folder.string(), std::to_string(count * 10 + Index));
        CHECK(code == 3 || code == 0);
        const bool isDone = CheckWhole(folder, change);
        CHECK(isDone || code == 3);
        counts[isDone]++;
        // The next program finds the same, and tidies up.
        CHECK(Choose(folder) == kSaveDone && OpenSaveData() == kSaveDone);
        CHECK(Get("a") == Read(folder / "a"));
        CloseSaveData();
        CHECK(SetSaveFolder(nullptr) == kSaveDone && CheckWhole(folder, change) == isDone);
        for (const auto& entry : fs::directory_iterator(folder)) {
            CHECK(entry.path().extension() != ".tmp");
        }
    }
    std::printf("stopped %d times before the change and %d times after it\n", counts[0], counts[1] - 1);
    CHECK(counts[0] > 0 && counts[1] > 1);
}

// The same moments, but the disk refuses and the program goes on.
static void RefusedByDisk() {
    const fs::path folder = MakeFolder("refused_by_disk") / "saves";
    int failures = 0;
    for (int count = 0;; count++) {
        Prepare(folder, true);
        CHECK(Choose(folder) == kSaveDone && OpenSaveData() == kSaveDone && Put("a", kNew) == kSaveDone);
        operationsLeft = count;
        refused.clear();
        Save::beforeOperation = FailInTime;
        const SaveResult result = CommitSaveData();
        Save::beforeOperation = nullptr;
        CHECK(result == kSaveDone || result == kSaveFailed);
        const bool wasRead = refused != "read";
        CHECK(CheckWhole(folder, kChanges[0], wasRead) || result != kSaveDone);
        failures += result != kSaveDone;
        // It can be tried again.
        CHECK(Get("a") == kNew && CommitSaveData() == kSaveDone);
        CHECK(CheckWhole(folder, kChanges[0], wasRead));
        CloseSaveData();
        CHECK(SetSaveFolder(nullptr) == kSaveDone);
        if (operationsLeft >= 0) {
            break;
        }
    }
    CHECK(failures > 10);

    // Something the disk itself refuses: a folder has the name of the temporary file.
    Prepare(folder, true);
    fs::create_directories(folder / "a.tmp" / "b");
    CHECK(Choose(folder) == kSaveDone && SaveNow("a", kNew) == kSaveFailed);
    CHECK(Read(folder / "a") == kOld && Read(folder / "a.bak") == kOlder);
}

static void TwoPrograms() {
    const fs::path folder = MakeFolder("two_programs");
    CHECK(Choose(folder) == kSaveDone && FormatSaveData() == kSaveDone);
    CHECK(RunSelf("choose", folder.string(), "0") == kSaveInUse);
    CHECK(SaveNow("a", "mine") == kSaveDone);
    CHECK(SetSaveFolder(nullptr) == kSaveDone);
    CHECK(RunSelf("choose", folder.string(), "0") == kSaveDone);
    // The other one has ended without letting go of it.
    CHECK(Choose(folder) == kSaveDone);
}

int main(int argc, char** argv) {
    self = fs::absolute(argv[0]).string();
    if (argc == 4 && std::strcmp(argv[1], "choose") == 0) {
        std::_Exit(SetSaveFolder(argv[2]));
    }
    if (argc == 4 && std::strcmp(argv[1], "stop") == 0) {
        CHECK(SetSaveFolder(argv[2]) == kSaveDone);
        operationsLeft = std::atoi(argv[3]) / 10;
        Save::beforeOperation = EndInTime;
        kChanges[std::atoi(argv[3]) % 10].run();
        return 0;
    }
    const TestCase cases[] = {
        {"files", Files},
        {"names", Names},
        {"uncommitted", Uncommitted},
        {"format", Format},
        {"backups", Backups},
        {"again", Again},
        {"damaged", Damaged},
        {"sizes", Sizes},
        {"unreadable", Unreadable},
        {"folders", Folders},
        {"stopped_replacing", Stopped<0>},
        {"stopped_creating", Stopped<1>},
        {"stopped_deleting", Stopped<2>},
        {"stopped_formatting", Stopped<3>},
        {"refused_by_disk", RefusedByDisk},
        {"two_programs", TwoPrograms},
    };
    return RunCase(cases, argc, argv);
}
