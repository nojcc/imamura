#include "imamura/file.h"

#include <filesystem>
#include <fstream>
#include <string>

#include "imamura/os.h"
#include "test.h"

using namespace Imamura;
namespace fs = std::filesystem;

// An empty folder of the case's own
static fs::path MakeFolder(const char* name) {
    const fs::path folder = fs::path("file_test_folders") / name;
    fs::remove_all(folder);
    fs::create_directories(folder);
    return folder;
}

static void Write(const fs::path& path, const std::string& contents) {
    fs::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    file.close();
    CHECK(file.good());
}

static std::string ToUtf8(const fs::path& path) {
    const std::u8string text = path.u8string();
    return std::string(text.begin(), text.end());
}

static bool Mount(const char* place, const fs::path& folder) {
    return MountFolder(place, ToUtf8(folder).c_str());
}

static OpenResult TryOpen(const char* name) {
    File* file = nullptr;
    const OpenResult result = OpenFile(name, &file);
    CHECK((result == kOpened) == (file != nullptr));
    if (file) {
        CloseFile(file);
    }
    return result;
}

// The whole file, a few bytes at a time
static std::string ReadAll(const char* name) {
    File* file = nullptr;
    CHECK(OpenFile(name, &file) == kOpened);
    std::string contents;
    char part[7];
    long long count = 0;
    while ((count = ReadFile(file, static_cast<long long>(contents.size()), part, sizeof(part))) > 0) {
        contents.append(part, static_cast<std::size_t>(count));
    }
    CHECK(count == 0 && GetFileSize(file) == static_cast<long long>(contents.size()));
    CloseFile(file);
    return contents;
}

static void Names() {
    const fs::path folder = MakeFolder("names");
    Write(folder / "top.bin", "top");
    Write(folder / "scenes" / "Deep" / "a.zsi", "deep");
    Write(folder.parent_path() / "outside.bin", "outside");
    CHECK(Mount("rom", folder));

    CHECK(ReadAll("rom:/top.bin") == "top");
    CHECK(ReadAll("rom:/scenes/Deep/a.zsi") == "deep");
    CHECK(ReadAll("rom://scenes///Deep/a.zsi") == "deep");
    // Also where the system finds the file by either case
    for (const char* name : {"rom:/Top.bin", "rom:/scenes/deep/a.zsi", "rom:/SCENES/Deep/a.zsi", "rom:/other.bin",
                             "rom:/top.bin/", "rom:/top.bin/a", "rom:top.bin", "rom:", "rom:/../outside.bin",
                             "rom:/scenes/../top.bin", "rom:/./top.bin", "rom:\\top.bin", "rom:/top.bin:"}) {
        CHECK(TryOpen(name) == kNotFound);
    }
    for (const char* name : {"rom:/", "rom://", "rom:/scenes", "rom:/scenes/Deep"}) {
        CHECK(TryOpen(name) == kIsFolder);
    }
    for (const char* name : {"data:/top.bin", "Rom:/top.bin", "ro:/top.bin", ":/top.bin", "/top.bin", "rom", ""}) {
        CHECK(TryOpen(name) == kNotMounted);
    }
}

static void Reading() {
    std::string large;
    for (int i = 0; i < 300000; i++) {
        large += static_cast<char>(i * i >> 5);
    }
    const fs::path folder = MakeFolder("reading");
    Write(folder / "large", large);
    Write(folder / "small", std::string("a\0\r\n\x1A\xFFz", 7));
    Write(folder / "empty", "");
    CHECK(Mount("rom", folder));

    CHECK(ReadAll("rom:/small") == std::string("a\0\r\n\x1A\xFFz", 7));
    CHECK(ReadAll("rom:/empty").empty());
    File* file = nullptr;
    File* same = nullptr;
    CHECK(OpenFile("rom:/large", &file) == kOpened && OpenFile("rom:/large", &same) == kOpened);
    CHECK(GetFileSize(file) == 300000);
    std::string read(300001, 'x');
    CHECK(ReadFile(file, 0, read.data(), 300001) == 300000);
    CHECK(read == large + 'x');
    // Backwards and with two files open, so nothing depends on the last read
    for (long long offset = 299990; offset >= 0; offset -= 43210) {
        char part[20];
        std::memset(part, 'x', sizeof(part));
        std::string expected = large.substr(static_cast<std::size_t>(offset), sizeof(part));
        CHECK(ReadFile(offset % 20 == 0 ? file : same, offset, part, sizeof(part)) ==
              static_cast<long long>(expected.size()));
        expected.resize(sizeof(part), 'x');
        CHECK(std::string(part, sizeof(part)) == expected);
    }
    char byte = 'x';
    for (const long long offset : {300000LL, 300001LL, 1LL << 40, -1LL}) {
        CHECK(ReadFile(file, offset, &byte, 1) == 0);
    }
    CHECK(ReadFile(file, 5, &byte, 0) == 0 && ReadFile(file, 5, &byte, -1) == 0 && byte == 'x');
    CloseFile(file);
    CHECK(ReadFile(same, 299999, &byte, 1) == 1 && byte == large.back());
    CloseFile(same);
    CloseFile(nullptr);
}

// A file that gets shorter while it is open cannot give what it had.
static void Shortened() {
    const fs::path folder = MakeFolder("shortened");
    Write(folder / "a", std::string(100000, 'a'));
    CHECK(Mount("rom", folder));
    File* file = nullptr;
    CHECK(OpenFile("rom:/a", &file) == kOpened);
    fs::resize_file(folder / "a", 10);
    char part[20];
    CHECK(ReadFile(file, 50000, part, sizeof(part)) == -1);
    CloseFile(file);
}

static void Places() {
    const fs::path folder = MakeFolder("places");
    Write(folder / "one" / "a", "one");
    Write(folder / "two" / "a", "two");
    Write(folder / "two" / "b", "two");
    CHECK(!IsMounted("rom"));
    CHECK(Mount("rom", folder / "one") && Mount("data", folder / "two" / ""));
    CHECK(IsMounted("rom") && IsMounted("data") && !IsMounted("dat") && !IsMounted("rom:"));
    CHECK(ReadAll("rom:/a") == "one" && ReadAll("data:/a") == "two" && TryOpen("rom:/b") == kNotFound);

    // Nothing changes when a folder cannot be mounted.
    CHECK(!Mount("rom", folder / "none") && !Mount("rom", folder / "two" / "a") && !Mount("rom", ""));
    CHECK(!Mount("", folder / "two") && !Mount("a:", folder / "two") && !Mount("a/b", folder / "two"));
    CHECK(ReadAll("rom:/a") == "one" && !IsMounted("") && !IsMounted("a:"));

    File* file = nullptr;
    CHECK(OpenFile("rom:/a", &file) == kOpened);
    CHECK(Mount("rom", folder / "two"));
    CHECK(ReadAll("rom:/b") == "two");
    UnmountFolder("rom");
    UnmountFolder("rom");
    CHECK(!IsMounted("rom") && TryOpen("rom:/a") == kNotMounted && ReadAll("data:/a") == "two");
    char contents[3];
    CHECK(ReadFile(file, 0, contents, 3) == 3 && std::string(contents, 3) == "one");
    CloseFile(file);
}

// The list is made when the folder is mounted.
static void Changes() {
    const fs::path folder = MakeFolder("changes");
    Write(folder / "removed", "a");
    CHECK(Mount("rom", folder));
    fs::remove(folder / "removed");
    Write(folder / "added", "b");
    CHECK(TryOpen("rom:/removed") == kNotFound && TryOpen("rom:/added") == kNotFound);
    CHECK(Mount("rom", folder));
    CHECK(TryOpen("rom:/removed") == kNotFound && ReadAll("rom:/added") == "b");
}

// A folder or file that is somewhere else and only linked to counts as being here.
static void Links() {
    const fs::path folder = MakeFolder("links");
    Write(folder / "elsewhere" / "a", "a");
    fs::create_directories(folder / "game");
    std::error_code error;
    fs::create_directory_symlink(fs::absolute(folder / "elsewhere"), folder / "game" / "scenes", error);
    if (error) {
        Skip("this system does not let the test make a link");
    }
    fs::create_symlink(fs::absolute(folder / "elsewhere" / "a"), folder / "game" / "file");
    fs::create_symlink("nowhere", folder / "game" / "broken");
    CHECK(Mount("rom", folder / "game"));
    CHECK(ReadAll("rom:/scenes/a") == "a" && ReadAll("rom:/file") == "a");
    CHECK(TryOpen("rom:/scenes") == kIsFolder && TryOpen("rom:/broken") == kNotFound);

    // Two that lead to the same folder are two folders.
    fs::create_directories(folder / "game" / "deep");
    fs::create_directory_symlink(fs::absolute(folder / "elsewhere"), folder / "game" / "deep" / "again");
    CHECK(Mount("rom", folder / "game") && ReadAll("rom:/deep/again/a") == "a" && ReadAll("rom:/scenes/a") == "a");

    // One that leads round in a circle has no end, whether it goes straight back or by way of a folder elsewhere.
    fs::create_directory_symlink(fs::absolute(folder / "game"), folder / "game" / "circle");
    CHECK(!Mount("rom", folder / "game") && ReadAll("rom:/file") == "a");
    fs::remove(folder / "game" / "circle");
    CHECK(Mount("rom", folder / "game"));
    fs::create_directory_symlink(fs::absolute(folder / "game"), folder / "elsewhere" / "back");
    CHECK(!Mount("rom", folder / "game") && ReadAll("rom:/file") == "a");
    fs::remove(folder / "elsewhere" / "back");

    // So does one to a folder the game's is in. The name of the folder may end with a separator or be relative.
    fs::create_directory_symlink(fs::absolute(folder), folder / "game" / "deep" / "up");
    CHECK(!Mount("rom", folder / "game" / "") && !Mount("rom", fs::relative(folder / "game")));
    fs::remove(folder / "game" / "deep" / "up");
    CHECK(Mount("rom", folder / "game" / "") && Mount("rom", fs::relative(folder / "game")));
}

static void Utf8() {
    const fs::path folder = MakeFolder("utf8") / u8"d\u00E9j\u00E0 \u6642";
    Write(folder / u8"\u6642\U0001F319.bin", "moon");
    CHECK(Mount("rom", folder));
    CHECK(ReadAll("rom:/\xE6\x99\x82\xF0\x9F\x8C\x99.bin") == "moon");
}

// Threads of the program that take turns at reading get their own bytes.
static void ReadInTurns(void* name) {
    File* file = nullptr;
    CHECK(OpenFile(static_cast<const char*>(name), &file) == kOpened);
    const char expected = static_cast<const char*>(name)[5];
    for (int i = 0; i < 500; i++) {
        char part[64];
        CHECK(ReadFile(file, i * 100, part, sizeof(part)) == 64);
        CHECK(std::string(part, 64) == std::string(64, expected));
        SleepFor(0);
    }
    CloseFile(file);
}

static void RunThreads(void*) {
    static char names[][8] = {"rom:/a", "rom:/b", "rom:/a"};
    Handle threads[3];
    for (int i = 0; i < 3; i++) {
        threads[i] = StartThread("reader", ReadInTurns, names[i], 30);
    }
    CHECK(WaitMany(threads, 3, true, kForever, nullptr) == kSignalled);
}

static void Threads() {
    const fs::path folder = MakeFolder("threads");
    Write(folder / "a", std::string(60000, 'a'));
    Write(folder / "b", std::string(60000, 'b'));
    CHECK(Mount("rom", folder));
    CHECK(RunProgram(RunThreads, nullptr, 40, nullptr) == 0);
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"names", Names},     {"reading", Reading}, {"shortened", Shortened}, {"places", Places},
        {"changes", Changes}, {"links", Links},     {"utf8", Utf8},           {"threads", Threads},
    };
    return RunCase(cases, argc, argv);
}
