#include "image/image.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL_stdinc.h>

namespace Imamura {
namespace {

using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

constexpr u64 kMediaUnit = 0x200;
constexpr u32 kNone = 0xFFFFFFFF; // in place of an offset in the file system's tables
// The file system's own header comes after that of the tree of hashes around it.
constexpr u64 kHashTreeHeaderSize = 0x1000;
constexpr u32 kMaxTableSize = 64 << 20;

u32 Read32(const u8* data) {
    return data[0] | u32{data[1]} << 8 | u32{data[2]} << 16 | u32{data[3]} << 24;
}

u64 Read64(const u8* data) {
    return Read32(data) | u64{Read32(data + 4)} << 32;
}

struct File {
    std::string path;
    u64 offset;
    u64 size;
};

// A part of the image. Every read is checked against it.
struct Region {
    u64 start = 0;
    u64 size = 0;

    bool Contains(u64 offset, u64 count) const { return offset <= size && count <= size - offset; }
};

} // namespace

struct Image {
    std::unique_ptr<SDL_IOStream, decltype(&SDL_CloseIO)> stream{nullptr, SDL_CloseIO};
    ImageInfo info{};
    std::vector<File> files;

    bool Read(const Region& region, u64 offset, void* buffer, u64 size) {
        return region.Contains(offset, size) &&
               SDL_SeekIO(stream.get(), static_cast<Sint64>(region.start + offset), SDL_IO_SEEK_SET) >= 0 &&
               SDL_ReadIO(stream.get(), buffer, size) == size;
    }

    const char* Open();
    const char* CheckCode(const Region& exeFs);
    const char* ListFiles(const Region& romFs);
};

namespace {

// A name from the file system's tables as UTF-8, or an empty one when it is not safe as the name of a file.
std::string ConvertName(const u8* name, u32 size) {
    char* converted = SDL_iconv_string("UTF-8", "UTF-16LE", reinterpret_cast<const char*>(name), size);
    if (!converted) {
        return "";
    }
    std::string result = converted;
    SDL_free(converted);
    const bool isSafe = result != "." && result != ".." && std::ranges::none_of(result, [](char c) {
        return static_cast<unsigned char>(c) < 0x20 || std::strchr("/\\:*?\"<>|", c);
    });
    // A null character would have ended the conversion early.
    for (u32 i = 0; i + 1 < size; i += 2) {
        if (name[i] == 0 && name[i + 1] == 0) {
            return "";
        }
    }
    return isSafe ? result : "";
}

} // namespace

const char* Image::Open() {
    const Sint64 streamSize = SDL_GetIOSize(stream.get());
    const Region whole{0, streamSize > 0 ? static_cast<u64>(streamSize) : 0};
    u8 header[0x200];
    if (!Read(whole, 0, header, sizeof(header))) {
        return "it is too short to be a 3DS image";
    }
    Region game = whole;
    if (std::memcmp(header + 0x100, "NCSD", 4) == 0) {
        // The game is the first part of a cartridge.
        game = {Read32(header + 0x120) * kMediaUnit, Read32(header + 0x124) * kMediaUnit};
        if (!whole.Contains(game.start, game.size) || !Read(game, 0, header, sizeof(header))) {
            return "it is cut short";
        }
    }
    if (std::memcmp(header + 0x100, "NCCH", 4) != 0) {
        return "it is not a .3ds, .cci or .cxi image";
    }
    if (!(header[0x18F] & 4)) {
        return "it is encrypted, and only a decrypted image can be read";
    }
    if (header[0x18E] > 8) {
        return "its header is damaged";
    }
    const u64 unit = kMediaUnit << header[0x18E];
    info.titleId = Read64(header + 0x118);
    std::memcpy(info.productCode, header + 0x150, 16);
    const auto getRegion = [&](int at) { return Region{Read32(header + at) * unit, Read32(header + at + 4) * unit}; };
    Region exeFs = getRegion(0x1A0);
    Region romFs = getRegion(0x1B0);
    if (!game.Contains(exeFs.start, exeFs.size) || !game.Contains(romFs.start, romFs.size)) {
        return "it is cut short";
    }
    exeFs.start += game.start;
    romFs.start += game.start;
    if (const char* error = CheckCode(exeFs)) {
        return error;
    }
    return ListFiles(romFs);
}

// Hashes the executable and compares the result with the hash the image gives.
const char* Image::CheckCode(const Region& exeFs) {
    u8 header[0x200];
    if (!Read(exeFs, 0, header, sizeof(header))) {
        return "it has no executable";
    }
    for (int i = 0; i < 8; i++) {
        const u8* section = header + 16 * i;
        if (std::memcmp(section, ".code\0\0", 8) != 0) {
            continue;
        }
        const Region code{exeFs.start + sizeof(header) + Read32(section + 8), Read32(section + 12)};
        if (!exeFs.Contains(code.start - exeFs.start, code.size)) {
            return "its executable is cut short";
        }
        Sha256 hash;
        std::vector<u8> buffer(1 << 16);
        for (u64 offset = 0; offset < code.size; offset += buffer.size()) {
            const u64 count = std::min<u64>(buffer.size(), code.size - offset);
            if (!Read(code, offset, buffer.data(), count)) {
                return "it cannot be read";
            }
            hash.Add(buffer.data(), count);
        }
        hash.Finish(info.codeHash);
        // The hashes are in the opposite order.
        return std::memcmp(info.codeHash, header + 0x200 - 32 * (i + 1), 32) == 0 ? nullptr
                                                                                  : "its executable is damaged";
    }
    return "it has no executable";
}

const char* Image::ListFiles(const Region& romFs) {
    constexpr const char* kDamaged = "the tables of its files are damaged";
    u8 header[0x28];
    if (!Read(romFs, 0, header, 4) || std::memcmp(header, "IVFC", 4) != 0 || romFs.size < kHashTreeHeaderSize) {
        return "it has no files";
    }
    const Region tables{romFs.start + kHashTreeHeaderSize, romFs.size - kHashTreeHeaderSize};
    if (!Read(tables, 0, header, sizeof(header))) {
        return kDamaged;
    }
    const auto readTable = [&](int at, std::vector<u8>& table) {
        const u32 size = Read32(header + at + 4);
        if (size > kMaxTableSize || !tables.Contains(Read32(header + at), size)) {
            return false;
        }
        table.resize(size);
        return Read(tables, Read32(header + at), table.data(), size);
    };
    std::vector<u8> directories, entries;
    const u32 dataOffset = Read32(header + 0x24);
    if (!readTable(0x0C, directories) || !readTable(0x1C, entries) || dataOffset > tables.size) {
        return kDamaged;
    }
    const Region data{tables.start + dataOffset, tables.size - dataOffset};

    // An entry is some fixed fields, the length of its name in bytes and the name. Each is reached once, so tables that
    // lead in a circle are damaged.
    std::set<u32> seenDirectories, seenFiles;
    const auto getEntry = [](const std::vector<u8>& table, std::set<u32>& seen, u32 offset, u32 size) -> const u8* {
        if (offset % 4 != 0 || offset > table.size() || table.size() - offset < size || !seen.insert(offset).second) {
            return nullptr;
        }
        const u32 length = Read32(&table[offset + size - 4]);
        return length <= table.size() - offset - size ? &table[offset] : nullptr;
    };
    struct Directory {
        u32 offset;
        std::string path; // of the one it is in
    };
    std::vector<Directory> waiting{{0, ""}};
    while (!waiting.empty()) {
        const auto [offset, parent] = std::move(waiting.back());
        waiting.pop_back();
        const u8* directory = getEntry(directories, seenDirectories, offset, 0x18);
        if (!directory) {
            return kDamaged;
        }
        std::string path = "/";
        if (offset != 0) {
            const std::string name = ConvertName(directory + 0x18, Read32(directory + 0x14));
            if (name.empty()) {
                return kDamaged;
            }
            path = parent + name + "/";
            if (const u32 sibling = Read32(directory + 0x04); sibling != kNone) {
                waiting.push_back({sibling, parent});
            }
        }
        if (const u32 child = Read32(directory + 0x08); child != kNone) {
            waiting.push_back({child, path});
        }
        for (u32 next = Read32(directory + 0x0C); next != kNone;) {
            const u8* file = getEntry(entries, seenFiles, next, 0x20);
            const std::string name = file ? ConvertName(file + 0x20, Read32(file + 0x1C)) : "";
            if (name.empty() || !data.Contains(Read64(file + 0x08), Read64(file + 0x10))) {
                return kDamaged;
            }
            files.push_back({path + name, data.start + Read64(file + 0x08), Read64(file + 0x10)});
            next = Read32(file + 0x04);
        }
    }
    std::ranges::sort(files, {}, &File::path);
    std::set<std::string> lowerPaths;
    for (const File& file : files) {
        std::string lower = file.path;
        std::ranges::transform(lower, lower.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c; });
        if (!lowerPaths.insert(std::move(lower)).second) {
            return kDamaged;
        }
    }
    return nullptr;
}

Image* OpenImage(SDL_IOStream* stream, const char** error) {
    auto image = std::make_unique<Image>();
    image->stream.reset(stream);
    *error = image->Open();
    return *error ? nullptr : image.release();
}

Image* OpenImage(const char* path, const char** error) {
    SDL_IOStream* stream = SDL_IOFromFile(path, "rb");
    if (!stream) {
        *error = "it cannot be opened";
        return nullptr;
    }
    return OpenImage(stream, error);
}

void CloseImage(Image* image) {
    delete image;
}

void GetImageInfo(const Image* image, ImageInfo* info) {
    *info = image->info;
}

int GetImageFileCount(const Image* image) {
    return static_cast<int>(image->files.size());
}

const char* GetImageFilePath(const Image* image, int index) {
    return image->files[index].path.c_str();
}

unsigned long long GetImageFileSize(const Image* image, int index) {
    return image->files[index].size;
}

bool ReadImageFile(Image* image, int index, unsigned long long offset, void* buffer, unsigned long long size) {
    const File& file = image->files[index];
    return size == 0 ? offset <= file.size : image->Read({file.offset, file.size}, offset, buffer, size);
}

} // namespace Imamura
