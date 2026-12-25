#include "save/system.h"

#include <cerrno>

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

namespace Imamura::Save {

static bool Sync(const std::string& path) {
    const int file = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (file < 0) {
        return false;
    }
#ifdef F_FULLFSYNC
    // On macOS, fsync leaves the data in the disk's own memory. Some file systems have nothing better.
    const bool isDone = fcntl(file, F_FULLFSYNC) == 0 || fsync(file) == 0;
#else
    const bool isDone = fsync(file) == 0;
#endif
    close(file);
    return isDone;
}

FolderLock::Result FolderLock::Lock(const std::string& path) {
    Release();
    const int opened = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0666);
    if (opened < 0) {
        return kFailed;
    }
    if (flock(opened, LOCK_EX | LOCK_NB) != 0) {
        const bool isInUse = errno == EWOULDBLOCK;
        close(opened);
        return isInUse ? kInUse : kFailed;
    }
    file = opened;
    return kLocked;
}

void FolderLock::Release() {
    if (file != kNone) {
        close(static_cast<int>(file));
        file = kNone;
    }
}

bool SyncFile(const std::string& path) {
    return Sync(path);
}

void SyncFolder(const std::string& path) {
    Sync(path);
}

} // namespace Imamura::Save
