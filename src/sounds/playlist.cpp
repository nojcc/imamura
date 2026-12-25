#include "sounds/playlist.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <memory>
#include <system_error>
#include <utility>

namespace Sounds {
namespace {

namespace fs = std::filesystem;

constexpr std::string_view kEnding = ".bcstm";
constexpr std::string_view kSecondEnding = ".dspadpcm"; // which most of the game's have before it

std::string ToText(const fs::path& path) {
    const std::u8string text = path.generic_u8string();
    return {text.begin(), text.end()};
}

std::string ToLower(std::string text) {
    std::ranges::transform(text, text.begin(), [](unsigned char letter) { return std::tolower(letter); });
    return text;
}

} // namespace

Assets::StreamSource OpenSource(const fs::path& path) {
    std::error_code error;
    const std::uintmax_t size = fs::file_size(path, error);
    const auto file = std::make_shared<std::ifstream>(path, std::ios::binary);
    return {error ? 0 : size, [file](std::uint64_t offset, void* buffer, std::size_t count) {
                file->clear();
                file->seekg(static_cast<std::streamoff>(offset));
                return static_cast<bool>(file->read(static_cast<char*>(buffer), static_cast<std::streamsize>(count)));
            }};
}

Playlist::Playlist(const fs::path& folder) {
    std::error_code error;
    for (fs::recursive_directory_iterator entry(folder, error), end; !error && entry != end; entry.increment(error)) {
        std::string name = ToText(entry->path().filename());
        if (!name.ends_with(kEnding) || !entry->is_regular_file(error)) {
            continue;
        }
        Assets::Stream stream;
        if (const std::string reason = Assets::ReadStream(OpenSource(entry->path()), stream); !reason.empty()) {
            std::fprintf(stderr, "%s is left out: %s\n", name.c_str(), reason.c_str());
            continue;
        }
        name.resize(name.size() - kEnding.size());
        if (name.ends_with(kSecondEnding)) {
            name.resize(name.size() - kSecondEnding.size());
        }
        entries.push_back({std::move(name), entry->path(), stream.rate, stream.length, stream.GetChannelCount(),
                           stream.loops, stream.loopStart});
    }
    std::ranges::sort(entries, {}, [](const Entry& entry) { return std::pair(entry.name, entry.path); });
}

int Playlist::Find(const std::string& text) const {
    const auto found = std::ranges::find_if(
        entries, [&](const Entry& entry) { return ToLower(entry.name).find(ToLower(text)) != std::string::npos; });
    return found == entries.end() ? -1 : static_cast<int>(found - entries.begin());
}

std::string FormatTime(float seconds) {
    const int tenths = static_cast<int>(seconds * 10);
    char text[32];
    std::snprintf(text, sizeof(text), "%d:%02d.%d", tenths / 600, tenths / 10 % 60, tenths % 10);
    return text;
}

} // namespace Sounds
