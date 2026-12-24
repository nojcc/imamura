// Builds small images of made-up games, for tests.
#pragma once

#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "imamura/sha256.h"

class Bytes {
  public:
    std::string data;

    std::size_t Size() const { return data.size(); }
    void Put(std::size_t offset, unsigned long long value, int size) {
        if (data.size() < offset + size) {
            data.resize(offset + size);
        }
        for (int i = 0; i < size; i++) {
            data[offset + i] = static_cast<char>(value >> (8 * i));
        }
    }
    void Put16(std::size_t offset, unsigned value) { Put(offset, value, 2); }
    void Put32(std::size_t offset, unsigned long long value) { Put(offset, value & 0xFFFFFFFF, 4); }
    void Put64(std::size_t offset, unsigned long long value) { Put(offset, value, 8); }
    void PutText(std::size_t offset, const std::string& text) {
        if (data.size() < offset + text.size()) {
            data.resize(offset + text.size());
        }
        data.replace(offset, text.size(), text);
    }
    void Align(std::size_t alignment) { data.resize((data.size() + alignment - 1) / alignment * alignment); }
};

struct ImageBuilder {
    unsigned long long titleId = 0x0004000000ABCDEF;
    std::string productCode = "CTR-P-TEST";
    std::string code = "not really an executable";
    // Path, starting with a slash, and contents. Names are ASCII.
    std::vector<std::pair<std::string, std::string>> files;
    bool isCartridge = true;
    bool isEncrypted = false;

    std::string Build() const {
        Bytes exeFs;
        exeFs.PutText(0, ".code");
        exeFs.Put32(12, code.size());
        Imamura::Sha256 hash;
        hash.Add(code.data(), code.size());
        unsigned char result[Imamura::kSha256Size];
        hash.Finish(result);
        exeFs.PutText(0x1E0, std::string(reinterpret_cast<char*>(result), sizeof(result)));
        exeFs.PutText(0x200, code);
        exeFs.Align(0x200);

        Bytes romFs;
        romFs.PutText(0, "IVFC");
        romFs.PutText(0x1000, BuildFileSystem());
        romFs.Align(0x200);

        Bytes game;
        game.PutText(0x100, "NCCH");
        game.Put64(0x118, titleId);
        game.PutText(0x150, productCode);
        game.Put(0x18F, isEncrypted ? 0 : 4, 1);
        const std::size_t romFsStart = 0xA00 + exeFs.Size();
        game.Put32(0x1A0, 0xA00 / 0x200);
        game.Put32(0x1A4, exeFs.Size() / 0x200);
        game.Put32(0x1B0, romFsStart / 0x200);
        game.Put32(0x1B4, romFs.Size() / 0x200);
        game.PutText(0xA00, exeFs.data);
        game.PutText(romFsStart, romFs.data);
        if (!isCartridge) {
            return game.data;
        }
        Bytes cartridge;
        cartridge.PutText(0x100, "NCSD");
        cartridge.Put32(0x120, 0x400 / 0x200);
        cartridge.Put32(0x124, game.Size() / 0x200);
        cartridge.PutText(0x400, game.data);
        return cartridge.data;
    }

  private:
    struct Directory {
        std::map<std::string, Directory> directories;
        std::vector<std::pair<std::string, std::string>> files;
    };

    // Writes a name with its length before it, as UTF-16, and returns where the next entry goes.
    static void PutName(Bytes& table, std::size_t offset, const std::string& name) {
        table.Put32(offset, name.size() * 2);
        for (std::size_t i = 0; i < name.size(); i++) {
            table.Put16(offset + 4 + 2 * i, static_cast<unsigned char>(name[i]));
        }
        table.Align(4);
    }

    static std::size_t PutDirectory(const Directory& directory, const std::string& name, std::size_t parent,
                                    Bytes& directories, Bytes& entries, Bytes& contents) {
        constexpr unsigned kNone = 0xFFFFFFFF;
        const std::size_t at = directories.Size();
        directories.Put32(at, parent);
        for (int field = 4; field <= 16; field += 4) {
            directories.Put32(at + field, kNone);
        }
        PutName(directories, at + 0x14, name);
        std::size_t link = 0;
        for (const auto& [fileName, data] : directory.files) {
            const std::size_t file = entries.Size();
            if (link == 0) {
                directories.Put32(at + 0x0C, file);
            } else {
                entries.Put32(link, file);
            }
            link = file + 4;
            contents.Align(16);
            entries.Put32(file, at);
            entries.Put32(file + 0x04, kNone);
            entries.Put64(file + 0x08, contents.Size());
            entries.Put64(file + 0x10, data.size());
            entries.Put32(file + 0x18, kNone);
            PutName(entries, file + 0x1C, fileName);
            contents.data += data;
        }
        link = at + 0x08;
        for (const auto& [childName, child] : directory.directories) {
            const std::size_t offset = PutDirectory(child, childName, at, directories, entries, contents);
            directories.Put32(link, offset);
            link = offset + 4;
        }
        return at;
    }

    std::string BuildFileSystem() const {
        Directory root;
        for (const auto& [path, data] : files) {
            Directory* directory = &root;
            std::size_t start = 1;
            for (std::size_t end; (end = path.find('/', start)) != std::string::npos; start = end + 1) {
                directory = &directory->directories[path.substr(start, end - start)];
            }
            directory->files.emplace_back(path.substr(start), data);
        }
        Bytes directories, entries, contents;
        PutDirectory(root, "", 0, directories, entries, contents);
        Bytes result;
        result.Put32(0x00, 0x28);
        const std::size_t entriesStart = 0x28 + directories.Size();
        const std::size_t contentsStart = (entriesStart + entries.Size() + 15) / 16 * 16;
        result.Put32(0x0C, 0x28);
        result.Put32(0x10, directories.Size());
        result.Put32(0x1C, entriesStart);
        result.Put32(0x20, entries.Size());
        result.Put32(0x24, contentsStart);
        result.PutText(0x28, directories.data);
        result.PutText(entriesStart, entries.data);
        result.PutText(contentsStart, contents.data);
        return result.data;
    }
};
