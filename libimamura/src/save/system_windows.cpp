#include "save/system.h"

#include <cstdint>
#include <filesystem>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace Imamura::Save {

static HANDLE Open(const std::string& path, DWORD sharing, DWORD creation) {
    const std::filesystem::path name(std::u8string(path.begin(), path.end()));
    return CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, sharing, nullptr, creation, FILE_ATTRIBUTE_NORMAL,
                       nullptr);
}

FolderLock::Result FolderLock::Lock(const std::string& path) {
    Release();
    const HANDLE opened = Open(path, 0, OPEN_ALWAYS); // shared with nobody
    if (opened == INVALID_HANDLE_VALUE) {
        return GetLastError() == ERROR_SHARING_VIOLATION ? kInUse : kFailed;
    }
    file = reinterpret_cast<std::intptr_t>(opened);
    return kLocked;
}

void FolderLock::Release() {
    if (file != kNone) {
        CloseHandle(reinterpret_cast<HANDLE>(static_cast<std::intptr_t>(file)));
        file = kNone;
    }
}

bool SyncFile(const std::string& path) {
    const HANDLE opened = Open(path, FILE_SHARE_READ, OPEN_EXISTING);
    if (opened == INVALID_HANDLE_VALUE) {
        return false;
    }
    const bool isDone = FlushFileBuffers(opened);
    CloseHandle(opened);
    return isDone;
}

void SyncFolder(const std::string&) {
    // Windows has no such call. NTFS keeps its own record of renames.
}

} // namespace Imamura::Save
