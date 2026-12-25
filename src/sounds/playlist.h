// The streams in a folder.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "assets/stream.h"

namespace Sounds {

class Playlist {
  public:
    struct Entry {
        std::string name; // that of the file, without its endings
        std::filesystem::path path;
        unsigned rate;
        unsigned length;
        unsigned channelCount;
        bool loops;
        unsigned loopStart;
    };

    // Lists the streams in the folder and the ones below it by their names. Damaged ones are left out and named on the
    // error output.
    explicit Playlist(const std::filesystem::path& folder);

    int GetCount() const { return static_cast<int>(entries.size()); }
    const Entry& Get(int index) const { return entries[index]; }

    // The first with that text in its name, whether its letters are large or small, or -1.
    int Find(const std::string& text) const;

  private:
    std::vector<Entry> entries;
};

// The file stays open as long as the source or a copy of it exists.
Assets::StreamSource OpenSource(const std::filesystem::path& path);

// Minutes, seconds and tenths, such as 1:02.3
std::string FormatTime(float seconds);

} // namespace Sounds
