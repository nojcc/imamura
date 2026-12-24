// Builds small files of the game's formats that hold textures, for tests.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "image_builder.h"

struct MadeTexture {
    std::string name;
    unsigned format; // the two numbers the game's files have for a format
    unsigned type;
    int width;
    int height;
    int levels;
    std::string pixels;
};

// The header, the block of entries at 0x50 and the pixels. The two fields give the offsets of the last two.
inline std::string MakeTextureHolder(const std::string& magic, int blockField, int pixelsField,
                                     const std::vector<MadeTexture>& textures) {
    Bytes file;
    file.PutText(0, magic);
    file.Put32(blockField, 0x50);
    file.PutText(0x50, "tex ");
    file.Put32(0x54, 12 + 0x24 * textures.size());
    file.Put32(0x58, textures.size());
    std::string pixels;
    for (std::size_t i = 0; i < textures.size(); i++) {
        const MadeTexture& texture = textures[i];
        const std::size_t entry = 0x5C + 0x24 * i;
        file.Put32(entry, texture.pixels.size());
        file.Put16(entry + 0x04, texture.levels);
        file.Put16(entry + 0x08, texture.width);
        file.Put16(entry + 0x0A, texture.height);
        file.Put16(entry + 0x0C, texture.format);
        file.Put16(entry + 0x0E, texture.type);
        file.Put32(entry + 0x10, pixels.size());
        file.Put(entry + 0x23, 0, 1);
        file.PutText(entry + 0x14, texture.name);
        pixels += texture.pixels;
    }
    file.Align(16);
    file.Put32(pixelsField, file.Size());
    file.data += pixels;
    file.Put32(4, file.Size());
    return file.data;
}

inline std::string MakeTextureFile(const MadeTexture& texture) {
    return MakeTextureHolder("ctxb", 0x10, 0x14, {texture});
}

inline std::string MakeModel(const std::vector<MadeTexture>& textures) {
    return MakeTextureHolder("cmb ", 0x30, 0x44, textures);
}

inline std::string MakeSlide(const MadeTexture& texture) {
    const std::string inner = MakeTextureFile(texture);
    Bytes file;
    file.PutText(0, "JSLD");
    file.Put32(0x10, inner.size());
    file.PutText(0x14, inner);
    return file.data;
}

// A part for each texture
inline std::string MakeEffects(const std::vector<MadeTexture>& textures) {
    Bytes file;
    file.PutText(0, "gfb\5");
    file.Put32(4, textures.size());
    file.Put32(0x0C + 4 * textures.size(), 0);
    for (std::size_t i = 0; i < textures.size(); i++) {
        file.Align(4);
        const std::size_t part = file.Size();
        const std::string inner = MakeTextureFile(textures[i]);
        file.Put32(0x10 + 4 * i, part);
        file.PutText(part, "gfbd");
        file.Put32(part + 0x20, inner.size());
        file.Put32(part + 0x2C, 0x40);
        file.PutText(part + 0x40, inner);
    }
    return file.data;
}

// Sheets of the font's format, 4 bits a pixel
inline std::string MakeFont(const std::vector<MadeTexture>& sheets) {
    Bytes file;
    file.PutText(0, "GZFX");
    file.Put16(0x08, 0x30);
    file.Put16(0x0A, 8);
    file.Put32(0x10, sheets.size());
    file.Put16(0x1C, 2);
    for (std::size_t i = 0; i < sheets.size(); i++) {
        file.Put32(0x30 + 8 * i, 0);
        file.Put16(0x34 + 8 * i, sheets[i].width);
        file.Put16(0x36 + 8 * i, sheets[i].height);
    }
    for (std::size_t i = 0; i < sheets.size(); i++) {
        file.Align(0x80);
        file.Put32(0x30 + 8 * i, file.Size());
        file.data += sheets[i].pixels;
    }
    return file.data;
}

// A room whose mesh header has an entry for every two models
inline std::string MakeRoom(const std::vector<std::string>& models) {
    Bytes file;
    file.PutText(0, "ZSI\t");
    file.Put(0x10, 0x08, 1); // a command that does not matter here
    file.Put(0x18, 0x0A, 1);
    file.Put32(0x1C, 0x20); // offsets count from 0x10
    file.Put(0x20, 0x14, 1);
    file.Put(0x30, 2, 1);
    file.Put(0x31, (models.size() + 1) / 2, 1);
    file.Put32(0x34, 0x30);
    file.Put32(0x40 + (models.size() + 1) / 2 * 16 - 4, 0);
    for (std::size_t i = 0; i < models.size(); i++) {
        file.Align(16);
        file.Put32(0x40 + i / 2 * 16 + 8 + i % 2 * 4, file.Size() - 0x10);
        file.PutText(file.Size(), models[i]);
    }
    return file.data;
}
