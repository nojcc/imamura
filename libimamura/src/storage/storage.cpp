#include "imamura/storage.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

namespace Imamura {

bool GetDataFolder(const char* application, char* folder, int size) {
    char* path = SDL_GetPrefPath(nullptr, application);
    const bool fits = path && size > 0 && SDL_strlen(path) < static_cast<size_t>(size);
    if (fits) {
        SDL_strlcpy(folder, path, size);
    }
    SDL_free(path);
    return fits;
}

} // namespace Imamura
