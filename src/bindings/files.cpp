#include "bindings/files.h"

#include <map>
#include <utility>

#include "compat/system_calls.h"
#include "imamura/os.h"

namespace Bindings {
namespace {

template <typename Character> std::string ReadPlace(const Character* name) {
    std::string place;
    for (; *name != ':'; name++) {
        if (*name == 0) {
            return "";
        }
        place += static_cast<char>(*name); // the game takes the low byte as well
    }
    return place;
}

} // namespace

int StopAtUnknownFunction() {
    Imamura::StopWithReport("The game called a function of a file or an archive that nothing provides.");
    return kNotSupported;
}

GameFile::GameFile(Imamura::File* file, std::string name) : file(file), name(std::move(name)) {
}

GameFile::~GameFile() {
    Imamura::CloseFile(file);
}

int GameFile::Read(int* count, long long offset, void* buffer, unsigned int size) {
    const long long read = Imamura::ReadFile(file, offset, buffer, size);
    if (read < 0) {
        Imamura::StopWithReport(("The file " + name + " can no longer be read.").c_str());
    }
    *count = static_cast<int>(read);
    return SystemCalls::kSuccess;
}

int GameFile::Write(int*, long long, const void*, unsigned int, bool) {
    return kNotSupported;
}

int GameFile::GetSize(long long* size) {
    *size = Imamura::GetFileSize(file);
    return SystemCalls::kSuccess;
}

int GameFile::SetSize(long long) {
    return kNotSupported;
}

void GameFile::Close() {
    delete this;
}

GameArchive::GameArchive(std::string place) : place(std::move(place)) {
}

int GameArchive::OpenFile(GameFile** file, const GamePath* path, unsigned int) {
    std::string name = place + ":";
    for (const char16_t* c = path->text; *c != 0; c++) {
        if (*c >= 0x80) {
            return kNoSuchFile; // the names of the game's files are all ASCII
        }
        name += static_cast<char>(*c);
    }
    Imamura::File* opened = nullptr;
    switch (Imamura::OpenFile(name.c_str(), &opened)) {
        case Imamura::kOpened:
            *file = new GameFile(opened, name);
            return SystemCalls::kSuccess;
        case Imamura::kNotMounted:
            return kNoSuchPlace;
        case Imamura::kIsFolder:
            return kNotAFile;
        default:
            return kNoSuchFile;
    }
}

int GameArchive::DeleteFile(const GamePath*) {
    return kNotSupported;
}

GameArchive* GetArchive(const std::string& place) {
    static std::map<std::string, GameArchive> archives;
    return Imamura::IsMounted(place.c_str()) ? &archives.try_emplace(place, place).first->second : nullptr;
}

std::string GetPlace(const char* name) {
    return ReadPlace(name);
}

std::string GetPlace(const char16_t* path) {
    return ReadPlace(path);
}

} // namespace Bindings
