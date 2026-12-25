#include "assets/archive.h"

#include <algorithm>

#include "assets/bytes.h"

namespace Assets {
namespace {

using namespace std::string_view_literals;

// The header: the magic, the size of all of it, how many types and files there are, where the tables of types, files
// and file contents are, and a name every archive has. Every table and list is at a multiple of 4.
constexpr std::string_view kMagic = "GAR\2"sv;
constexpr std::string_view kTag = "jenkins\0"sv;
constexpr std::size_t kHeaderSize = 0x20;
constexpr std::size_t kTypeSize = 0x10; // how many files, the list of them, the name, and a word that is always kNone
constexpr std::size_t kFileSize = 0x0C; // the size, the name, the path
constexpr std::uint32_t kNone = 0xFFFFFFFF;

bool ReadText(std::string_view data, std::uint32_t offset, std::string& text) {
    const std::size_t end = data.find('\0', offset);
    if (end == std::string_view::npos) {
        return false;
    }
    text = data.substr(offset, end - offset);
    return true;
}

void Append32(std::string& data, std::size_t value) {
    for (int shift = 0; shift < 32; shift += 8) {
        data += static_cast<char>(value >> shift);
    }
}

void Set32(std::string& data, std::size_t offset, std::size_t value) {
    for (int i = 0; i < 4; i++) {
        data[offset + i] = static_cast<char>(value >> (8 * i));
    }
}

void Align(std::string& data) {
    data.resize((data.size() + 3) / 4 * 4);
}

} // namespace

bool IsArchive(std::string_view data) {
    return data.starts_with(kMagic);
}

std::string ReadArchive(std::string_view data, Archive& archive) {
    archive = {};
    if (!IsArchive(data) || data.size() < kHeaderSize) {
        return "it is not an archive";
    }
    if (Read32(data, 0x04) != data.size()) {
        return "its size is not the one it gives";
    }
    const std::uint32_t typeCount = Read16(data, 0x08);
    const std::uint32_t fileCount = Read16(data, 0x0A);
    const std::uint32_t types = Read32(data, 0x0C);
    const std::uint32_t files = Read32(data, 0x10);
    const std::uint32_t offsets = Read32(data, 0x14);
    if (!Contains(data, types, typeCount * kTypeSize) || !Contains(data, files, fileCount * kFileSize) ||
        !Contains(data, offsets, std::uint64_t{fileCount} * 4)) {
        return "a table is outside it";
    }
    // Entries may share contents, so a damaged archive can name more than it holds.
    std::uint64_t total = 0;
    for (std::uint32_t i = 0; i < typeCount; i++) {
        const std::size_t entry = types + i * kTypeSize;
        const std::uint32_t count = Read32(data, entry);
        const std::uint32_t list = Read32(data, entry + 4);
        Archive::Type type;
        if (count > fileCount || (count != 0 && !Contains(data, list, std::uint64_t{count} * 4)) ||
            !ReadText(data, Read32(data, entry + 8), type.name)) {
            return "a type is damaged";
        }
        for (std::uint32_t j = 0; j < count; j++) {
            const std::uint32_t index = Read32(data, list + 4 * j);
            if (index >= fileCount) {
                return "a type is damaged";
            }
            type.files.push_back(index);
        }
        total += type.name.size() + std::uint64_t{count} * 4;
        archive.types.push_back(std::move(type));
        if (total > data.size()) {
            return "a type is damaged";
        }
    }
    total = 0;
    for (std::uint32_t i = 0; i < fileCount; i++) {
        const std::size_t entry = files + i * kFileSize;
        const std::uint32_t size = Read32(data, entry);
        const std::uint32_t offset = Read32(data, offsets + 4 * i);
        Archive::File file;
        if (!Contains(data, offset, size) || !ReadText(data, Read32(data, entry + 4), file.name) ||
            !ReadText(data, Read32(data, entry + 8), file.path)) {
            return "a file is damaged";
        }
        total += size + file.name.size() + file.path.size();
        if (total > data.size()) {
            return "a file is damaged";
        }
        file.data = data.substr(offset, size);
        file.offset = offset;
        archive.files.push_back(std::move(file));
    }
    return "";
}

const Archive::File* FindFile(const Archive& archive, std::string_view type, std::size_t number) {
    const auto found = std::ranges::find(archive.types, type, &Archive::Type::name);
    const bool isThere = found != archive.types.end() && number < found->files.size();
    return isThere ? &archive.files[found->files[number]] : nullptr;
}

std::string WriteArchive(const Archive& archive) {
    std::string data(kHeaderSize, '\0');
    data.replace(0, kMagic.size(), kMagic);
    Set32(data, 0x08, archive.types.size() | archive.files.size() << 16);
    data.replace(0x18, kTag.size(), kTag);

    const std::size_t types = data.size();
    data.resize(types + archive.types.size() * kTypeSize);
    for (std::size_t i = 0; i < archive.types.size(); i++) {
        const Archive::Type& type = archive.types[i];
        const std::size_t entry = types + i * kTypeSize;
        Align(data);
        Set32(data, entry, type.files.size());
        Set32(data, entry + 4, type.files.empty() ? kNone : data.size());
        for (const unsigned index : type.files) {
            Append32(data, index);
        }
        Set32(data, entry + 8, data.size());
        Set32(data, entry + 12, kNone);
        data.append(type.name.c_str(), type.name.size() + 1);
    }
    Align(data);

    const std::size_t files = data.size();
    data.resize(files + archive.files.size() * kFileSize);
    for (std::size_t i = 0; i < archive.files.size(); i++) {
        const Archive::File& file = archive.files[i];
        const std::size_t entry = files + i * kFileSize;
        Align(data);
        Set32(data, entry, file.data.size());
        Set32(data, entry + 8, data.size());
        data.append(file.path.c_str(), file.path.size() + 1);
        Set32(data, entry + 4, data.size());
        data.append(file.name.c_str(), file.name.size() + 1);
    }
    Align(data);

    const std::size_t offsets = data.size();
    data.resize(offsets + archive.files.size() * 4);
    for (std::size_t i = 0; i < archive.files.size(); i++) {
        Set32(data, offsets + 4 * i, data.size());
        data += archive.files[i].data;
        Align(data);
    }
    Set32(data, 0x0C, types);
    Set32(data, 0x10, files);
    Set32(data, 0x14, offsets);
    Set32(data, 0x04, data.size());
    return data;
}

} // namespace Assets
