// What the save data needs from the operating system beyond SDL. There is one file for each kind of system. Paths are
// UTF-8.
#pragma once

#include <string>

namespace Imamura::Save {

// Keeps other programs from locking the same file. The system lets go of it when the program ends, however it ends.
class FolderLock {
  public:
    FolderLock() = default;
    ~FolderLock() {
        Release();
    }
    FolderLock(const FolderLock&) = delete;
    FolderLock& operator=(const FolderLock&) = delete;

    enum Result { kLocked, kInUse, kFailed };
    // Makes the file when it is missing.
    Result Lock(const std::string& path);
    void Release();

  private:
    static constexpr long long kNone = -1;
    long long file = kNone; // what the system calls the open file
};

// Waits until what was written to a file is on the disk itself.
bool SyncFile(const std::string& path);

// The same for the names in a folder. Not every file system can do this.
void SyncFolder(const std::string& path);

} // namespace Imamura::Save
