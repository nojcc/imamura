#include "imamura/file_requests.h"

#include <algorithm>
#include <memory>
#include <set>
#include <string>

#include "imamura/save.h"
#include "os/handles.h"

namespace Imamura {
namespace {

// A result has a level in its highest 5 bits, then what kind of failure it was, the part of the system (17 is files)
// and a description.
constexpr int MakeResult(unsigned int level, unsigned int summary, unsigned int description) {
    return static_cast<int>(level << 27 | summary << 21 | 17 << 10 | description);
}

enum Level { kStatus = 25, kPermanent = 27, kUsage = 28 };
enum Summary {
    kOutOfResource = 3,
    kNotFound = 4,
    kInvalidState = 5,
    kNotSupported = 6,
    kInvalidArgument = 7,
    kWrongArgument = 8,
    kCanceled = 9
};

constexpr int kSuccess = 0;
constexpr int kNoSuchArchive = MakeResult(kStatus, kNotFound, 101); // the archive's handle
constexpr int kNoSuchFile = MakeResult(kStatus, kNotFound, 112);
constexpr int kNoSuchPath = MakeResult(kStatus, kNotFound, 113);
constexpr int kNoSuchArchiveId = MakeResult(kStatus, kNotFound, 120);
constexpr int kNoRoom = MakeResult(kStatus, kOutOfResource, 210);
constexpr int kNotOpenedForThis = MakeResult(kStatus, kCanceled, 230);
constexpr int kNotFormatted = MakeResult(kStatus, kInvalidState, 340);
constexpr int kNotAllowed = MakeResult(kPermanent, kWrongArgument, 630);
constexpr int kBadPath = MakeResult(kUsage, kInvalidArgument, 702);
constexpr int kBadFlags = MakeResult(kUsage, kNotSupported, 760);
constexpr int kNoSuchHandle = static_cast<int>(0xD8E007F7); // the kernel's

int ToResult(SaveResult result) {
    switch (result) {
    case kSaveDone:
        return kSuccess;
    case kSaveNotFormatted:
        return kNotFormatted;
    case kSaveNotFound:
        return kNoSuchFile;
    case kSaveBadName:
        return kBadPath;
    case kSaveNoRoom:
        return kNoRoom;
    // The 3DS has nothing like these two. The number must not be one that makes a program format its save data.
    case kSaveInUse:
    case kSaveFailed:
        break;
    }
    return kNotAllowed;
}

struct File : Os::Object {
    ~File() override {
        CloseSaveFile(file);
    }
    SaveFile* file = nullptr; // null once it is closed
    unsigned int flags = 0;
};

// Only one of the program's threads runs at a time, and none of this gives another a turn.
struct Archives {
    std::set<unsigned long long> open;
    unsigned long long last = 0;
};

Archives& GetArchives() {
    static Archives& archives = *new Archives;
    return archives;
}

// Null when there is no such file or it is closed. The scheduler's lock is not kept, so that the disk holds nobody up.
std::shared_ptr<File> FindFile(Handle handle) {
    std::shared_ptr<File> file;
    {
        Os::Call call;
        file = std::dynamic_pointer_cast<File>(Os::FindObject(handle));
    }
    return file && file->file ? file : nullptr;
}

// Gives the name after the slash.
int GetName(int kind, const void* path, unsigned int size, std::string& name) {
    std::string text;
    if (!path) {
        return kBadPath;
    }
    if (kind == kAsciiPath) {
        text.assign(static_cast<const char*>(path), size);
    } else if (kind == kUtf16Path) {
        const auto* bytes = static_cast<const unsigned char*>(path);
        for (unsigned int i = 0; i + 1 < size; i += 2) {
            // No name has a character above 0x7F, so 0xFF stands for all of them.
            text += bytes[i + 1] || bytes[i] > 0x7F ? '\xFF' : static_cast<char>(bytes[i]);
        }
    } else {
        return kBadPath;
    }
    text.resize(std::min(text.size(), text.find('\0'))); // the size counts the end
    if (text.size() < 2 || text[0] != '/') {
        return kBadPath;
    }
    name = text.substr(1);
    return name.find('/') == std::string::npos ? kSuccess : kNoSuchPath; // there are no folders
}

} // namespace

int FSUSER_OpenArchive(unsigned long long* archive, unsigned int id, int, const void*, unsigned int) {
    *archive = 0;
    if (id != kSaveDataArchive) {
        return kNoSuchArchiveId;
    }
    if (const SaveResult result = OpenSaveData(); result != kSaveDone) {
        return ToResult(result);
    }
    Archives& archives = GetArchives();
    archives.open.insert(++archives.last);
    *archive = archives.last;
    return kSuccess;
}

int FSUSER_CloseArchive(unsigned long long archive) {
    if (!GetArchives().open.erase(archive)) {
        return kNoSuchArchive;
    }
    CloseSaveData();
    return kSuccess;
}

int FSUSER_FormatSaveData(unsigned int id, int, const void*, unsigned int, unsigned int, unsigned int, unsigned int,
                          unsigned int, unsigned int, bool) {
    return id == kSaveDataArchive ? ToResult(FormatSaveData()) : kNoSuchArchiveId;
}

int FSUSER_OpenFile(Handle* handle, unsigned long long archive, int pathKind, const void* path, unsigned int pathSize,
                    unsigned int flags, unsigned int) {
    *handle = 0;
    if (!GetArchives().open.contains(archive)) {
        return kNoSuchArchive;
    }
    std::string name;
    if (const int result = GetName(pathKind, path, pathSize, name)) {
        return result;
    }
    const bool canCreate = flags & kOpenToCreate;
    if (!flags || flags > 7 || (canCreate && !(flags & kOpenToWrite))) {
        return kBadFlags;
    }
    auto file = std::make_shared<File>();
    file->flags = flags;
    if (const SaveResult result = OpenSaveFile(name.c_str(), canCreate, &file->file); result != kSaveDone) {
        return ToResult(result);
    }
    Os::Call call;
    *handle = Os::AddHandle(std::move(file));
    return kSuccess;
}

int FSUSER_DeleteFile(unsigned long long archive, int pathKind, const void* path, unsigned int pathSize) {
    if (!GetArchives().open.contains(archive)) {
        return kNoSuchArchive;
    }
    std::string name;
    const int result = GetName(pathKind, path, pathSize, name);
    return result ? result : ToResult(DeleteSaveFile(name.c_str()));
}

int FSUSER_ControlArchive(unsigned long long archive, int action, const void*, unsigned int, void*, unsigned int) {
    if (!GetArchives().open.contains(archive)) {
        return kNoSuchArchive;
    }
    return action == kCommitSaveData ? ToResult(CommitSaveData()) : kNotAllowed;
}

int FSFILE_Read(Handle handle, unsigned int* bytesRead, unsigned long long offset, void* buffer, unsigned int size) {
    *bytesRead = 0;
    const auto file = FindFile(handle);
    if (!file) {
        return kNoSuchHandle;
    }
    if (!(file->flags & kOpenToRead)) {
        return kNotOpenedForThis;
    }
    // An offset that is too large becomes negative, where there is nothing to read either.
    *bytesRead = static_cast<unsigned int>(ReadSaveFile(file->file, static_cast<long long>(offset), buffer, size));
    return kSuccess;
}

int FSFILE_Write(Handle handle, unsigned int* bytesWritten, unsigned long long offset, const void* buffer,
                 unsigned int size, unsigned int) {
    *bytesWritten = 0;
    const auto file = FindFile(handle);
    if (!file) {
        return kNoSuchHandle;
    }
    if (!(file->flags & kOpenToWrite)) {
        return kNotOpenedForThis;
    }
    // One that is too large becomes negative, which is refused.
    const SaveResult result = WriteSaveFile(file->file, static_cast<long long>(offset), buffer, size);
    *bytesWritten = result == kSaveDone ? size : 0;
    return ToResult(result);
}

int FSFILE_GetSize(Handle handle, unsigned long long* size) {
    const auto file = FindFile(handle);
    *size = file ? static_cast<unsigned long long>(GetSaveFileSize(file->file)) : 0;
    return file ? kSuccess : kNoSuchHandle;
}

int FSFILE_SetSize(Handle handle, unsigned long long size) {
    const auto file = FindFile(handle);
    if (!file) {
        return kNoSuchHandle;
    }
    if (!(file->flags & kOpenToWrite)) {
        return kNotOpenedForThis;
    }
    return ToResult(SetSaveFileSize(file->file, static_cast<long long>(size)));
}

int FSFILE_Close(Handle handle) {
    const auto file = FindFile(handle);
    if (!file) {
        return kNoSuchHandle;
    }
    CloseSaveFile(file->file);
    file->file = nullptr;
    return kSuccess;
}

} // namespace Imamura
