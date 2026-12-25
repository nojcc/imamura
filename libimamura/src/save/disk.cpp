#include "save/disk.h"

#include <algorithm>
#include <cstddef>
#include <memory>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>

#include "save/system.h"

namespace Imamura::Save {
namespace {

typedef std::unique_ptr<SDL_IOStream, decltype(&SDL_CloseIO)> Stream;

bool Proceed(const char* operation) {
    return !beforeOperation || beforeOperation(operation) || SDL_SetError("%s failed", operation);
}

bool WriteBytes(const std::string& path, const Bytes& bytes) {
    if (!Proceed("open")) {
        return false;
    }
    Stream stream(SDL_IOFromFile(path.c_str(), "wb"), SDL_CloseIO);
    if (!stream) {
        return false;
    }
    constexpr std::size_t kPart = 0x4000;
    for (std::size_t start = 0; start < bytes.size(); start += kPart) {
        const std::size_t size = std::min(kPart, bytes.size() - start);
        if (!Proceed("write") || SDL_WriteIO(stream.get(), bytes.data() + start, size) != size) {
            return false;
        }
    }
    return Proceed("close") && SDL_CloseIO(stream.release());
}

} // namespace

bool (*beforeOperation)(const char* operation) = nullptr;

bool ReadBytes(const std::string& path, Bytes& bytes) {
    if (!Proceed("read")) {
        return false;
    }
    const Stream stream(SDL_IOFromFile(path.c_str(), "rb"), SDL_CloseIO);
    const Sint64 size = stream ? SDL_GetIOSize(stream.get()) : -1;
    if (size < 0) {
        return false;
    }
    bytes.resize(static_cast<std::size_t>(size));
    return bytes.empty() || SDL_ReadIO(stream.get(), bytes.data(), bytes.size()) == bytes.size();
}

std::string GetTemporaryName(const std::string& path) {
    return path + ".tmp";
}

bool WriteTemporary(const std::string& path, const Bytes& bytes) {
    const std::string temporary = GetTemporaryName(path);
    if (!WriteBytes(temporary, bytes)) {
        return false;
    }
    if (!Proceed("sync") || !SyncFile(temporary)) {
        return SDL_SetError("the disk did not confirm it");
    }
    Bytes written;
    return ReadBytes(temporary, written) && (written == bytes || SDL_SetError("the disk has something else"));
}

bool Rename(const std::string& path, const std::string& newPath) {
    if (!Proceed("rename") || !SDL_RenamePath(path.c_str(), newPath.c_str())) {
        return false;
    }
    // The file has its new name, whether or not the system can promise that it keeps it when the power fails.
    if (Proceed("sync folder")) {
        SyncFolder(newPath.substr(0, newPath.rfind('/') + 1));
    }
    return true;
}

bool Replace(const std::string& path, const Bytes& bytes) {
    return WriteTemporary(path, bytes) && Rename(GetTemporaryName(path), path);
}

} // namespace Imamura::Save
