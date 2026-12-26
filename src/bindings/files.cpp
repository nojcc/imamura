#include "bindings/files.h"

#include <map>
#include <utility>

#include "compat/system_calls.h"
#include "imamura/file.h"
#include "imamura/os.h"
#include "imamura/save.h"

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

// The game's names are all ASCII. One that isn't names nothing.
bool ReadName(const GamePath& path, std::string& name) {
    for (const char16_t* c = path.text; *c != 0; c++) {
        if (*c >= 0x80) {
            return false;
        }
        name += static_cast<char>(*c);
    }
    return true;
}

class ReadOnlyFile final : public GameFile {
  public:
    ReadOnlyFile(Imamura::File* file, std::string name) : file(file), name(std::move(name)) {}

    int Read(int* count, long long offset, void* buffer, unsigned int size) override {
        const long long read = Imamura::ReadFile(file, offset, buffer, size);
        if (read < 0) {
            Imamura::StopWithReport(("The file " + name + " can no longer be read.").c_str());
        }
        *count = static_cast<int>(read);
        return SystemCalls::kSuccess;
    }
    int Write(int*, long long, const void*, unsigned int, bool) override { return kNotSupported; }
    int GetSize(long long* size) override {
        *size = Imamura::GetFileSize(file);
        return SystemCalls::kSuccess;
    }
    int SetSize(long long) override { return kNotSupported; }
    void Close() override {
        Imamura::CloseFile(file);
        delete this;
    }

  private:
    Imamura::File* file;
    std::string name;
};

class ReadOnlyArchive final : public GameArchive {
  public:
    explicit ReadOnlyArchive(std::string place) : place(std::move(place)) {}

    // The game says whether it wants to read or write, which makes no difference to its own files.
    int OpenFile(GameFile** file, const GamePath* path, unsigned int) override {
        std::string name = place + ":";
        if (!ReadName(*path, name)) {
            return kNoSuchFile;
        }
        Imamura::File* opened = nullptr;
        switch (Imamura::OpenFile(name.c_str(), &opened)) {
            case Imamura::kOpened:
                *file = new ReadOnlyFile(opened, name);
                return SystemCalls::kSuccess;
            case Imamura::kNotMounted:
                return kNoSuchPlace;
            case Imamura::kIsFolder:
                return kNotAFile;
            default:
                return kNoSuchFile;
        }
    }
    int DeleteFile(const GamePath*) override { return kNotSupported; }

  private:
    std::string place;
};

int ToResult(Imamura::SaveResult result) {
    switch (result) {
        case Imamura::kSaveDone:
            return SystemCalls::kSuccess;
        case Imamura::kSaveNotFormatted:
            return kNotFormatted;
        case Imamura::kSaveNotFound:
            return kNoSuchFile;
        default:
            return kFailed;
    }
}

class SavedFile final : public GameFile {
  public:
    SavedFile(Imamura::SaveFile* file, unsigned int mode) : file(file), mode(mode) {}

    int Read(int* count, long long offset, void* buffer, unsigned int size) override {
        *count = 0;
        if (!(mode & kRead)) {
            return kFailed;
        }
        *count = static_cast<int>(Imamura::ReadSaveFile(file, offset, buffer, size));
        return SystemCalls::kSuccess;
    }
    // The bytes count once they are committed, so there is nothing more to do to flush them.
    int Write(int* count, long long offset, const void* buffer, unsigned int size, bool) override {
        const Imamura::SaveResult result =
            mode & kWrite ? Imamura::WriteSaveFile(file, offset, buffer, size) : Imamura::kSaveFailed;
        *count = result == Imamura::kSaveDone ? static_cast<int>(size) : 0;
        return ToResult(result);
    }
    int GetSize(long long* size) override {
        *size = Imamura::GetSaveFileSize(file);
        return SystemCalls::kSuccess;
    }
    int SetSize(long long size) override {
        return mode & kWrite ? ToResult(Imamura::SetSaveFileSize(file, size)) : kFailed;
    }
    void Close() override {
        Imamura::CloseSaveFile(file);
        delete this;
    }

  private:
    Imamura::SaveFile* file;
    unsigned int mode;
};

// It has no folders: a name is a slash and what libimamura calls the file.
class SaveArchive final : public GameArchive {
  public:
    int OpenFile(GameFile** file, const GamePath* path, unsigned int mode) override {
        std::string name;
        if (!isMounted) {
            return kNoSuchPlace;
        }
        if (!ReadName(*path, name) || name[0] != '/') {
            return kNoSuchFile;
        }
        Imamura::SaveFile* opened = nullptr;
        const Imamura::SaveResult result = Imamura::OpenSaveFile(name.c_str() + 1, (mode & kCreate) != 0, &opened);
        if (result == Imamura::kSaveDone) {
            *file = new SavedFile(opened, mode);
        }
        return ToResult(result);
    }
    int DeleteFile(const GamePath* path) override {
        std::string name;
        if (!isMounted) {
            return kNoSuchPlace;
        }
        return ReadName(*path, name) && name[0] == '/' ? ToResult(Imamura::DeleteSaveFile(name.c_str() + 1))
                                                       : kNoSuchFile;
    }

    std::string place;
    bool isMounted = false;
};

SaveArchive saveArchive;

bool IsSave(const std::string& place) {
    return saveArchive.isMounted && saveArchive.place == place;
}

} // namespace

int StopAtUnknownFunction() {
    Imamura::StopWithReport("The game called a function of a file or an archive that nothing provides.");
    return kNotSupported;
}

GameArchive* GetArchive(const std::string& place) {
    static std::map<std::string, ReadOnlyArchive> archives;
    if (IsSave(place)) {
        return &saveArchive;
    }
    return Imamura::IsMounted(place.c_str()) ? &archives.try_emplace(place, place).first->second : nullptr;
}

int FormatSave() {
    return ToResult(Imamura::FormatSaveData());
}

int MountSave(const std::string& place) {
    if (saveArchive.isMounted) {
        return kAlreadyMounted;
    }
    const Imamura::SaveResult result = Imamura::OpenSaveData();
    if (result == Imamura::kSaveDone) {
        saveArchive.place = place;
        saveArchive.isMounted = true;
    }
    return ToResult(result);
}

int Commit(const std::string& place) {
    if (!GetArchive(place)) {
        return kNoSuchPlace;
    }
    return IsSave(place) ? ToResult(Imamura::CommitSaveData()) : kNotSupported;
}

int Unmount(const std::string& place) {
    if (!GetArchive(place)) {
        return kNoSuchPlace;
    }
    if (IsSave(place)) {
        saveArchive.isMounted = false;
        Imamura::CloseSaveData();
    } else {
        Imamura::UnmountFolder(place.c_str());
    }
    return SystemCalls::kSuccess;
}

std::string GetPlace(const char* name) {
    return ReadPlace(name);
}

std::string GetPlace(const char16_t* path) {
    return ReadPlace(path);
}

} // namespace Bindings
