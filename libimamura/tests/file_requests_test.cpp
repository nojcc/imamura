#include "imamura/file_requests.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "imamura/save.h"
#include "save/disk.h"
#include "test.h"

using namespace Imamura;
namespace fs = std::filesystem;

constexpr int kNotFormatted = static_cast<int>(0xC8A04554);
constexpr int kNoArchive = static_cast<int>(0xC8804465);
constexpr int kNoArchiveId = static_cast<int>(0xC8804478);
constexpr int kNoFile = static_cast<int>(0xC8804470);
constexpr int kNoPath = static_cast<int>(0xC8804471);
constexpr int kNoRoom = static_cast<int>(0xC86044D2);
constexpr int kNotOpenedForThis = static_cast<int>(0xC92044E6);
constexpr int kNotAllowed = static_cast<int>(0xD9004676);
constexpr int kBadPath = static_cast<int>(0xE0E046BE);
constexpr int kBadFlags = static_cast<int>(0xE0C046F8);
constexpr int kNoHandle = static_cast<int>(0xD8E007F7);

static fs::path Prepare(const char* name) {
    const fs::path folder = fs::path("save_test_folders") / name;
    fs::remove_all(folder);
    CHECK(SetSaveFolder(folder.string().c_str()) == kSaveDone);
    return folder;
}

static std::string OnDisk(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return file ? std::string(std::istreambuf_iterator<char>(file), {}) : "nothing";
}

static int Open(unsigned long long* archive) {
    return FSUSER_OpenArchive(archive, kSaveDataArchive, kEmptyPath, "", 1);
}

static int Format() {
    return FSUSER_FormatSaveData(kSaveDataArchive, kEmptyPath, "", 1, 512, 0, 3, 1, 3, true);
}

static int OpenFile(Handle* file, unsigned long long archive, const char* path, unsigned int flags) {
    return FSUSER_OpenFile(file, archive, kAsciiPath, path, static_cast<unsigned int>(std::strlen(path) + 1), flags, 0);
}

static int Delete(unsigned long long archive, const char* path) {
    return FSUSER_DeleteFile(archive, kAsciiPath, path, static_cast<unsigned int>(std::strlen(path) + 1));
}

static int Commit(unsigned long long archive) {
    return FSUSER_ControlArchive(archive, kCommitSaveData, nullptr, 0, nullptr, 0);
}

static unsigned long long Start() {
    unsigned long long archive = 0;
    CHECK(Format() == 0 && Open(&archive) == 0 && archive);
    return archive;
}

// The jobs the game does, each with the archive opened for it alone.
static void Jobs() {
    const fs::path folder = Prepare("request_jobs");
    unsigned long long archive = 1;
    CHECK(Open(&archive) == kNotFormatted && archive == 0);
    CHECK(Format() == 0 && Open(&archive) == 0);
    Handle file = 1;
    CHECK(OpenFile(&file, archive, "/slot", kOpenToRead) == kNoFile && file == 0);
    CHECK(FSUSER_CloseArchive(archive) == 0);

    const std::string contents(5000, 's');
    unsigned int count = 0;
    CHECK(Open(&archive) == 0);
    CHECK(OpenFile(&file, archive, "/slot", kOpenToWrite | kOpenToCreate) == 0);
    CHECK(FSFILE_SetSize(file, contents.size()) == 0);
    CHECK(FSFILE_Write(file, &count, 0, contents.data(), 5000, 1) == 0 && count == 5000);
    CHECK(FSFILE_Close(file) == 0 && CloseHandle(file));
    CHECK(OnDisk(folder / "slot") == "nothing");
    CHECK(Commit(archive) == 0 && FSUSER_CloseArchive(archive) == 0);
    CHECK(OnDisk(folder / "slot") == contents);

    std::string read(6000, 'x');
    unsigned long long size = 0;
    CHECK(Open(&archive) == 0 && OpenFile(&file, archive, "/slot", kOpenToRead) == 0);
    CHECK(FSFILE_GetSize(file, &size) == 0 && size == 5000);
    CHECK(FSFILE_Read(file, &count, 0, read.data(), 6000) == 0 && count == 5000);
    CHECK(read == contents + std::string(1000, 'x'));
    CHECK(FSFILE_Close(file) == 0 && CloseHandle(file) && FSUSER_CloseArchive(archive) == 0);

    CHECK(Open(&archive) == 0 && Delete(archive, "/slot") == 0 && Delete(archive, "/slot") == kNoFile);
    CHECK(OnDisk(folder / "slot") == contents);
    CHECK(Commit(archive) == 0 && FSUSER_CloseArchive(archive) == 0 && OnDisk(folder / "slot") == "nothing");
}

static void Archives() {
    const fs::path folder = Prepare("request_archives");
    unsigned long long first = Start();
    unsigned long long second = 0;
    CHECK(Open(&second) == 0 && second != first);
    Handle file = 0;
    CHECK(OpenFile(&file, first, "/a", kOpenToWrite | kOpenToCreate) == 0);
    CHECK(FSUSER_CloseArchive(first) == 0 && FSUSER_CloseArchive(first) == kNoArchive);
    CHECK(OpenFile(&file, first, "/a", kOpenToRead) == kNoArchive && Delete(first, "/a") == kNoArchive);
    CHECK(Commit(first) == kNoArchive && Commit(0) == kNoArchive);
    CHECK(OpenFile(&file, second, "/a", kOpenToRead | kOpenToWrite) == 0); // not committed, but the second is open
    CHECK(Format() == kNotAllowed);
    CHECK(FSUSER_ControlArchive(second, 1, nullptr, 0, nullptr, 0) == kNotAllowed);
    CHECK(FSUSER_CloseArchive(second) == 0);

    // The file outlives its archive. What is written to it now could not be committed.
    unsigned int count = 1;
    CHECK(FSFILE_Write(file, &count, 0, "x", 1, 0) == kNoFile && count == 0);
    CHECK(FSFILE_Close(file) == 0);
    CHECK(OnDisk(folder / "a") == "nothing");

    CHECK(FSUSER_OpenArchive(&first, 3, kEmptyPath, "", 1) == kNoArchiveId && first == 0);
    CHECK(FSUSER_FormatSaveData(8, kEmptyPath, "", 1, 512, 0, 3, 1, 3, true) == kNoArchiveId);
}

static void Files() {
    Prepare("request_files");
    const unsigned long long archive = Start();
    Handle file = 0;
    for (const unsigned int flags : {0u, 4u, 5u, 8u, 10u}) {
        CHECK(OpenFile(&file, archive, "/a", flags) == kBadFlags && file == 0);
    }
    CHECK(OpenFile(&file, archive, "/a", kOpenToWrite) == kNoFile);
    CHECK(OpenFile(&file, archive, "/a", kOpenToWrite | kOpenToCreate) == 0);
    unsigned int count = 1;
    unsigned long long size = 1;
    char bytes[4] = {};
    CHECK(FSFILE_Read(file, &count, 0, bytes, 4) == kNotOpenedForThis && count == 0);
    CHECK(FSFILE_Write(file, &count, 2, "ab", 2, 0) == 0 && count == 2);
    CHECK(FSFILE_GetSize(file, &size) == 0 && size == 4);
    CHECK(FSFILE_Write(file, &count, 64 << 20, "ab", 2, 0) == kNoRoom && count == 0);
    CHECK(FSFILE_Write(file, &count, ~0ull, "ab", 2, 0) == kNoRoom && FSFILE_SetSize(file, ~0ull) == kNoRoom);

    Handle reader = 0;
    CHECK(OpenFile(&reader, archive, "/a", kOpenToRead) == 0 && reader != file);
    CHECK(FSFILE_Write(reader, &count, 0, "x", 1, 0) == kNotOpenedForThis && count == 0);
    CHECK(FSFILE_SetSize(reader, 0) == kNotOpenedForThis);
    CHECK(FSFILE_Read(reader, &count, 1, bytes, 4) == 0 && count == 3 && std::memcmp(bytes, "\0ab", 3) == 0);
    CHECK(FSFILE_Read(reader, &count, 4, bytes, 4) == 0 && count == 0);
    CHECK(FSFILE_Read(reader, &count, ~0ull, bytes, 4) == 0 && count == 0);

    CHECK(FSFILE_Close(reader) == 0 && FSFILE_Close(reader) == kNoHandle);
    CHECK(FSFILE_Read(reader, &count, 0, bytes, 4) == kNoHandle && FSFILE_GetSize(reader, &size) == kNoHandle);
    CHECK(size == 0 && FSFILE_SetSize(reader, 0) == kNoHandle);
    CHECK(FSFILE_Write(reader, &count, 0, "x", 1, 0) == kNoHandle);
    CHECK(CloseHandle(reader));
    const Handle event = NewEvent(false);
    CHECK(FSFILE_Close(event) == kNoHandle && FSFILE_Close(12345) == kNoHandle);
    CHECK(CloseHandle(file) && FSFILE_Close(file) == kNoHandle); // the handle alone closes it as well
}

static void Paths() {
    const fs::path folder = Prepare("request_paths");
    const unsigned long long archive = Start();
    Handle file = 0;
    constexpr unsigned int kMake = kOpenToWrite | kOpenToCreate;
    for (const char* path : {"", "/", "a", "abc", "/A", "/a b", "/../a"}) {
        const int expected = std::strcmp(path, "/../a") == 0 ? kNoPath : kBadPath;
        CHECK(OpenFile(&file, archive, path, kMake) == expected && Delete(archive, path) == expected);
    }
    CHECK(OpenFile(&file, archive, "/folder/a", kMake) == kNoPath);
    CHECK(FSUSER_OpenFile(&file, archive, kAsciiPath, "/abc", 3, kMake, 0) == 0); // without an end
    CHECK(FSUSER_OpenFile(&file, archive, kAsciiPath, "/cd\0/f", 7, kMake, 0) == 0);
    CHECK(FSUSER_OpenFile(&file, archive, kUtf16Path, u"/wide", 12, kMake, 0) == 0);
    CHECK(FSUSER_OpenFile(&file, archive, kUtf16Path, u"/\u0161", 6, kMake, 0) == kBadPath);
    CHECK(FSUSER_OpenFile(&file, archive, kUtf16Path, u"/\u00E9", 6, kMake, 0) == kBadPath);
    CHECK(FSUSER_OpenFile(&file, archive, kBinaryPath, "/a", 3, kMake, 0) == kBadPath);
    CHECK(FSUSER_OpenFile(&file, archive, kAsciiPath, nullptr, 0, kMake, 0) == kBadPath);
    CHECK(Commit(archive) == 0);
    CHECK(OnDisk(folder / "ab") == "" && OnDisk(folder / "cd") == "" && OnDisk(folder / "wide") == "");
    CHECK(OnDisk(folder / "abc") == "nothing");
}

static bool Refuse(const char*) {
    return false;
}

// The game formats the save data after the results 340 to 399, so a disk that fails must not give one of them.
static void Failures() {
    unsigned long long archive = 0;
    CHECK(Open(&archive) == kNotAllowed && Format() == kNotAllowed); // no folder was chosen
    const fs::path folder = Prepare("request_failures");
    archive = Start();
    Handle file = 0;
    CHECK(OpenFile(&file, archive, "/a", kOpenToWrite | kOpenToCreate) == 0);
    Save::beforeOperation = Refuse;
    CHECK(Commit(archive) == kNotAllowed && OnDisk(folder / "a") == "nothing");
    Save::beforeOperation = nullptr;
    CHECK(Commit(archive) == 0 && OnDisk(folder / "a") == "" && FSUSER_CloseArchive(archive) == 0);
    fs::remove_all(folder);
    CHECK(Open(&archive) == kNotAllowed && archive == 0);
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"jobs", Jobs},   {"archives", Archives}, {"files", Files},
        {"paths", Paths}, {"failures", Failures},
    };
    return RunCase(cases, argc, argv);
}
