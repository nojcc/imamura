#include "imamura/save.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include <SDL3/SDL_error.h>

#include "save/disk.h"
#include "save/system.h"

namespace fs = std::filesystem;

namespace Imamura {
namespace {

using Save::Bytes;

constexpr long long kLargestFile = 32 << 20;

// Neither can be the name of a file of the save data.
constexpr char kLockName[] = ".lock";
constexpr char kFormatName[] = ".imamura-save"; // says that the folder is formatted, also when it has no files

struct Entry {
    bool isOnDisk = false;
    bool isLoaded = false;
    // Once it is loaded
    bool exists = false;
    bool isChanged = false;
    Bytes bytes;
};

struct Store {
    std::string folder; // ends in a slash; empty when there is none
    Save::FolderLock lock;
    int openCount = 0;
    std::map<std::string, std::shared_ptr<Entry>, std::less<>> entries; // while it is open
};

// Never destroyed, because a thread may still save while the program ends.
Store& GetStore() {
    static Store& store = *new Store;
    return store;
}

fs::path ToPath(const std::string& utf8) {
    return fs::path(std::u8string(utf8.begin(), utf8.end()));
}

std::string ToUtf8(const fs::path& path) {
    const std::u8string text = path.generic_u8string();
    return std::string(text.begin(), text.end());
}

bool IsGoodName(std::string_view name) {
    constexpr std::string_view kAllowed = "abcdefghijklmnopqrstuvwxyz0123456789_-.";
    return !name.empty() && name.size() <= 64 && name.front() != '.' && name.back() != '.' &&
           name.find_first_not_of(kAllowed) == std::string_view::npos && !name.ends_with(".bak") &&
           !name.ends_with(".tmp");
}

// Whether a commit could have left this file behind.
bool IsLeftover(std::string_view name) {
    if (!name.ends_with(".tmp")) {
        return false;
    }
    name.remove_suffix(4);
    if (name.ends_with(".bak")) {
        name.remove_suffix(4);
    }
    return IsGoodName(name) || name == kFormatName;
}

SaveResult Fail(const std::string& path, const char* what, const char* reason) {
    std::fprintf(stderr, "Save data: %s could not be %s: %s\n", path.c_str(), what, reason);
    return kSaveFailed;
}

// The names of the ordinary files in the folder.
bool ListFiles(const std::string& folder, std::map<std::string, bool>& names) {
    std::error_code error;
    for (fs::directory_iterator entry(ToPath(folder), error); !error && entry != end(entry); entry.increment(error)) {
        std::error_code isGone;
        if (entry->is_regular_file(isGone)) {
            names.emplace(ToUtf8(entry->path().filename()), true);
        }
    }
    if (error) {
        Fail(folder, "read", error.message().c_str());
    }
    return !error;
}

// Reads the file, and says so when it does not have the size its backup has. The files of a program keep their size, so
// that is a sign of damage.
bool Load(const std::string& path, Entry& entry) {
    if (!Save::ReadBytes(path, entry.bytes)) {
        return false;
    }
    entry.isLoaded = true;
    entry.exists = true;
    std::error_code hasNoBackup;
    const std::string backup = path + ".bak";
    const auto size = fs::file_size(ToPath(backup), hasNoBackup);
    if (!hasNoBackup && size != entry.bytes.size()) {
        std::fprintf(stderr, "Save data: %s has %zu bytes, and the save before it, %s, has %llu. One of them may be "
                     "damaged.\n", path.c_str(), entry.bytes.size(), backup.c_str(),
                     static_cast<unsigned long long>(size));
    }
    return true;
}

SaveResult FailToSave(const std::string& path, std::size_t size) {
    const std::string reason = SDL_GetError();
    Fail(path, "saved", reason.c_str());
    std::error_code error;
    const fs::space_info space = fs::space(ToPath(GetStore().folder), error);
    return !error && space.available < size ? kSaveNoRoom : kSaveFailed;
}

SaveResult Commit(const std::string& path, Entry& entry) {
    const std::string backup = path + ".bak";
    if (!entry.exists) {
        if (entry.isOnDisk && !Save::Rename(path, backup)) {
            return FailToSave(path, 0);
        }
        entry.isOnDisk = false;
        return kSaveDone;
    }
    if (!Save::WriteTemporary(path, entry.bytes)) {
        return FailToSave(path, entry.bytes.size());
    }
    if (entry.isOnDisk) {
        Bytes old;
        if (!Save::ReadBytes(path, old)) {
            // It is lost either way, and the new one is not.
            Fail(path, "kept as a backup", SDL_GetError());
        } else if (!Save::Replace(backup, old)) {
            return FailToSave(backup, old.size());
        }
    }
    if (!Save::Rename(Save::GetTemporaryName(path), path)) {
        return FailToSave(path, 0);
    }
    entry.isOnDisk = true;
    return kSaveDone;
}

// The entry of a file that exists, with its contents. Null, with the reason, when there is none.
std::shared_ptr<Entry> FindEntry(std::string_view name, SaveResult& result) {
    Store& store = GetStore();
    const auto found = store.entries.find(name);
    if (!IsGoodName(name)) {
        result = kSaveBadName;
        return nullptr;
    }
    if (found == store.entries.end() || (found->second->isLoaded && !found->second->exists)) {
        result = kSaveNotFound;
        return nullptr;
    }
    if (!found->second->isLoaded && !Load(store.folder + found->first, *found->second)) {
        result = Fail(store.folder + found->first, "read", SDL_GetError());
        return nullptr;
    }
    result = kSaveDone;
    return found->second;
}

} // namespace

struct SaveFile {
    std::shared_ptr<Entry> entry;
};

SaveResult SetSaveFolder(const char* folder) {
    Store& store = GetStore();
    if (store.openCount) {
        return kSaveInUse;
    }
    store.lock.Release();
    store.folder.clear();
    if (!folder) {
        return kSaveDone;
    }
    const std::string path = ToUtf8(ToPath(folder) / "");
    std::error_code error;
    fs::create_directories(ToPath(folder), error);
    if (error) {
        return Fail(path, "made", error.message().c_str());
    }
    switch (store.lock.Lock(path + kLockName)) {
    case Save::FolderLock::kLocked:
        break;
    case Save::FolderLock::kInUse:
        std::fprintf(stderr, "Save data: another program is using %s\n", path.c_str());
        return kSaveInUse;
    case Save::FolderLock::kFailed:
        return Fail(path, "locked", "it cannot be written to");
    }
    std::map<std::string, bool> names;
    if (!ListFiles(path, names)) {
        store.lock.Release();
        return kSaveFailed;
    }
    for (const auto& [name, isFile] : names) {
        if (IsLeftover(name)) {
            fs::remove(ToPath(path + name), error); // one that stays is written over later
        }
    }
    store.folder = path;
    return kSaveDone;
}

SaveResult FormatSaveData() {
    Store& store = GetStore();
    if (store.openCount) {
        return kSaveInUse;
    }
    if (store.folder.empty()) {
        return Fail("nothing", "formatted", "no folder was chosen");
    }
    std::map<std::string, bool> names;
    if (!ListFiles(store.folder, names)) {
        return kSaveFailed;
    }
    for (const auto& [name, isFile] : names) {
        const std::string path = store.folder + name;
        if (IsGoodName(name) && !Save::Rename(path, path + ".bak")) {
            return FailToSave(path, 0);
        }
    }
    const std::string path = store.folder + kFormatName;
    const std::string_view text = "Imamura keeps its save data in this folder.\n";
    return Save::Replace(path, Bytes(text.begin(), text.end())) ? kSaveDone : FailToSave(path, text.size());
}

SaveResult OpenSaveData() {
    Store& store = GetStore();
    if (store.folder.empty()) {
        return Fail("nothing", "opened", "no folder was chosen");
    }
    if (!store.openCount) {
        std::map<std::string, bool> names;
        if (!ListFiles(store.folder, names)) {
            return kSaveFailed;
        }
        for (const auto& [name, isFile] : names) {
            if (IsGoodName(name)) {
                auto entry = std::make_shared<Entry>();
                entry->isOnDisk = true;
                store.entries.emplace(name, std::move(entry));
            }
        }
        // A folder that someone copied only the files into counts as well.
        if (store.entries.empty() && !names.contains(kFormatName)) {
            return kSaveNotFormatted;
        }
    }
    store.openCount++;
    return kSaveDone;
}

void CloseSaveData() {
    Store& store = GetStore();
    if (store.openCount && --store.openCount == 0) {
        // Files that are still open can be read, but a write to one must not seem to have worked.
        for (const auto& [name, entry] : store.entries) {
            entry->exists = false;
        }
        store.entries.clear();
    }
}

SaveResult CommitSaveData() {
    Store& store = GetStore();
    if (!store.openCount) {
        return Fail("nothing", "saved", "the save data is not open");
    }
    for (const auto& [name, entry] : store.entries) {
        if (entry->isChanged) {
            if (const SaveResult result = Commit(store.folder + name, *entry); result != kSaveDone) {
                return result;
            }
            entry->isChanged = false;
        }
    }
    return kSaveDone;
}

SaveResult OpenSaveFile(const char* name, bool canCreate, SaveFile** file) {
    SaveResult result;
    std::shared_ptr<Entry> entry = FindEntry(name, result);
    if (result == kSaveNotFound && canCreate && GetStore().openCount) {
        std::shared_ptr<Entry>& made = GetStore().entries[name];
        if (!made) {
            made = std::make_shared<Entry>();
        }
        made->isLoaded = made->exists = made->isChanged = true;
        made->bytes.clear();
        entry = made;
        result = kSaveDone;
    }
    if (entry) {
        *file = new SaveFile{std::move(entry)};
    }
    return result;
}

void CloseSaveFile(SaveFile* file) {
    delete file;
}

SaveResult DeleteSaveFile(const char* name) {
    Store& store = GetStore();
    if (!IsGoodName(name)) {
        return kSaveBadName;
    }
    // It need not be readable.
    const auto found = store.entries.find(std::string_view(name));
    if (found == store.entries.end() || (found->second->isLoaded && !found->second->exists)) {
        return kSaveNotFound;
    }
    Entry& entry = *found->second;
    entry.isLoaded = entry.isChanged = true;
    entry.exists = false;
    entry.bytes.clear();
    return kSaveDone;
}

long long GetSaveFileSize(const SaveFile* file) {
    return static_cast<long long>(file->entry->bytes.size());
}

SaveResult SetSaveFileSize(SaveFile* file, long long size) {
    if (!file->entry->exists) {
        return kSaveNotFound;
    }
    if (size < 0 || size > kLargestFile) {
        return kSaveNoRoom;
    }
    file->entry->bytes.resize(static_cast<std::size_t>(size));
    file->entry->isChanged = true;
    return kSaveDone;
}

long long ReadSaveFile(const SaveFile* file, long long offset, void* buffer, long long size) {
    const Bytes& bytes = file->entry->bytes;
    const long long end = static_cast<long long>(bytes.size());
    if (offset < 0 || offset >= end || size <= 0) {
        return 0;
    }
    const long long count = std::min(size, end - offset);
    std::memcpy(buffer, bytes.data() + offset, static_cast<std::size_t>(count));
    return count;
}

SaveResult WriteSaveFile(SaveFile* file, long long offset, const void* buffer, long long size) {
    if (offset < 0 || size < 0 || offset > kLargestFile || size > kLargestFile - offset) {
        return kSaveNoRoom;
    }
    if (offset + size > GetSaveFileSize(file)) {
        if (const SaveResult result = SetSaveFileSize(file, offset + size); result != kSaveDone) {
            return result;
        }
    }
    if (!file->entry->exists) {
        return kSaveNotFound;
    }
    if (size) {
        std::memcpy(file->entry->bytes.data() + offset, buffer, static_cast<std::size_t>(size));
        file->entry->isChanged = true;
    }
    return kSaveDone;
}

} // namespace Imamura
