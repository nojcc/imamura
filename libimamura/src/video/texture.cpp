// The port's docs/textures.md lists where each format is documented. ETC1 follows the Khronos specification
// OES_compressed_ETC1_RGB8_texture and uses its names.
#include "video/texture.h"

#include <algorithm>
#include <cstdint>

namespace Imamura {
namespace {

using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

constexpr int kTileSide = 8;
constexpr int kTilePixels = kTileSide * kTileSide;
constexpr int kSideLimit = 2048;

struct FormatInfo {
    const char* name;
    int bits; // a pixel
};

constexpr FormatInfo kFormats[kTextureFormatCount] = {
    {"RGBA8", 32}, {"RGB8", 24}, {"RGBA5551", 16}, {"RGB565", 16}, {"RGBA4", 16}, {"LA8", 16},  {"HILO8", 16},
    {"L8", 8},     {"A8", 8},    {"LA4", 8},       {"L4", 4},      {"A4", 4},     {"ETC1", 4}, {"ETC1A4", 8},
};

struct Color {
    u8 red;
    u8 green;
    u8 blue;
    u8 alpha;
};

// Widens the lowest 4 to 8 bits of value to 8 by repeating the highest of them.
constexpr u8 Widen(u32 value, int bits) {
    value &= (1u << bits) - 1;
    return static_cast<u8>(value << (8 - bits) | value >> (2 * bits - 8));
}

constexpr Color Grey(u8 level, u8 alpha) {
    return {level, level, level, alpha};
}

// The colour of a pixel of any format but the compressed ones, from its bits.
Color ConvertPixel(TextureFormat format, u32 bits) {
    const u8 low = static_cast<u8>(bits);
    const u8 high = static_cast<u8>(bits >> 8);
    switch (format) {
    case kRgba8:
        return {static_cast<u8>(bits >> 24), static_cast<u8>(bits >> 16), high, low};
    case kRgb8:
        return {static_cast<u8>(bits >> 16), high, low, 255};
    case kRgba5551:
        return {Widen(bits >> 11, 5), Widen(bits >> 6, 5), Widen(bits >> 1, 5), static_cast<u8>(bits & 1 ? 255 : 0)};
    case kRgb565:
        return {Widen(bits >> 11, 5), Widen(bits >> 5, 6), Widen(bits, 5), 255};
    case kRgba4:
        return {Widen(bits >> 12, 4), Widen(bits >> 8, 4), Widen(bits >> 4, 4), Widen(bits, 4)};
    case kLa8:
        return Grey(high, low);
    case kHilo8:
        return {high, low, 0, 255};
    case kL8:
        return Grey(low, 255);
    case kA8:
        return Grey(0, low);
    case kLa4:
        return Grey(Widen(bits >> 4, 4), Widen(bits, 4));
    case kL4:
        return Grey(Widen(bits, 4), 255);
    case kA4:
        return Grey(0, Widen(bits, 4));
    default:
        return {};
    }
}

// The bits of one pixel of a tile. The first byte and the lower half of a byte are the lowest.
u32 ReadPixel(const u8* tile, int index, int bits) {
    if (bits == 4) {
        return tile[index / 2] >> (index % 2 * 4) & 0xF;
    }
    const int size = bits / 8;
    u32 value = 0;
    for (int i = size - 1; i >= 0; i--) {
        value = value << 8 | tile[index * size + i];
    }
    return value;
}

// The pixels of a tile follow a Z in every square of 2, 4 and 8, so the bits of their number are in turn those of the
// column and of the row.
struct Place {
    u8 column;
    u8 row;
};

constexpr Place FindPlace(int index) {
    int column = 0;
    int row = 0;
    for (int bit = 0; bit < 3; bit++) {
        column |= (index >> (2 * bit) & 1) << bit;
        row |= (index >> (2 * bit + 1) & 1) << bit;
    }
    return {static_cast<u8>(column), static_cast<u8>(row)};
}

// A tile of pixels that is written into an image.
class Tile {
  public:
    Tile(u8* corner, int imageWidth) : corner(corner), stride(imageWidth * 4) {}

    void Set(int column, int row, const Color& color) const {
        u8* pixel = corner + row * stride + column * 4;
        pixel[0] = color.red;
        pixel[1] = color.green;
        pixel[2] = color.blue;
        pixel[3] = color.alpha;
    }

  private:
    u8* corner;
    int stride;
};

void DecodePlainTile(TextureFormat format, const u8* data, const Tile& tile) {
    for (int i = 0; i < kTilePixels; i++) {
        const Place place = FindPlace(i);
        tile.Set(place.column, place.row, ConvertPixel(format, ReadPixel(data, i, kFormats[format].bits)));
    }
}

// 8 bytes, the first of which is the lowest. The specification counts them the other way.
u64 ReadBlock(const u8* data) {
    u64 value = 0;
    for (int i = 7; i >= 0; i--) {
        value = value << 8 | data[i];
    }
    return value;
}

// What is added to a base colour, by table codeword (table 3.17.2) and then by pixel index value (table 3.17.3).
constexpr int kModifiers[8][4] = {
    {2, 8, -2, -8},     {5, 17, -5, -17},   {9, 29, -9, -29},   {13, 42, -13, -42},
    {18, 60, -18, -60}, {24, 80, -24, -80}, {33, 106, -33, -106}, {47, 183, -47, -183},
};

// Decodes 4 by 4 pixels, the first of which is at left, top of the tile. alphas has 4 bits a pixel.
void DecodeEtc1Block(u64 block, u64 alphas, int left, int top, const Tile& tile) {
    const bool diffbit = block >> 33 & 1;
    const bool flipbit = block >> 32 & 1;

    // The four colours each subblock can have.
    Color colors[2][4];
    int base[2][3];
    for (int channel = 0; channel < 3; channel++) {
        const int codewords = static_cast<int>(block >> (56 - 8 * channel) & 0xFF);
        if (diffbit) {
            const int first = codewords >> 3;
            const int difference = (codewords & 7) < 4 ? codewords & 7 : (codewords & 7) - 8;
            base[0][channel] = Widen(first, 5);
            base[1][channel] = Widen(std::clamp(first + difference, 0, 31), 5);
        } else {
            base[0][channel] = Widen(codewords >> 4, 4);
            base[1][channel] = Widen(codewords, 4);
        }
    }
    for (int subblock = 0; subblock < 2; subblock++) {
        const int* modifiers = kModifiers[block >> (subblock == 0 ? 37 : 34) & 7];
        for (int value = 0; value < 4; value++) {
            const auto change = [&](int channel) {
                return static_cast<u8>(std::clamp(base[subblock][channel] + modifiers[value], 0, 255));
            };
            colors[subblock][value] = {change(0), change(1), change(2), 255};
        }
    }

    // The specification calls the pixels a to p, down the first column and then the next ones.
    for (int letter = 0; letter < 16; letter++) {
        const int column = letter / 4;
        const int row = letter % 4;
        const int subblock = (flipbit ? row : column) / 2;
        const int value = static_cast<int>((block >> (16 + letter) & 1) << 1 | (block >> letter & 1));
        Color color = colors[subblock][value];
        color.alpha = Widen(static_cast<u32>(alphas >> (4 * letter) & 0xF), 4);
        tile.Set(left + column, top + row, color);
    }
}

void DecodeEtc1Tile(bool hasAlpha, const u8* data, const Tile& tile) {
    for (int top = 0; top < kTileSide; top += 4) {
        for (int left = 0; left < kTileSide; left += 4) {
            u64 alphas = ~u64{0};
            if (hasAlpha) {
                alphas = ReadBlock(data);
                data += 8;
            }
            DecodeEtc1Block(ReadBlock(data), alphas, left, top, tile);
            data += 8;
        }
    }
}

bool IsFormat(TextureFormat format) {
    return format >= 0 && format < kTextureFormatCount;
}

} // namespace

void Video::DecodePixel(TextureFormat format, const unsigned char* data, unsigned char* pixel) {
    Tile(pixel, 1).Set(0, 0, ConvertPixel(format, ReadPixel(data, 0, kFormats[format].bits)));
}

void Video::EncodePixel(TextureFormat format, const unsigned char* pixel, unsigned char* data) {
    const auto take = [&](int channel, int bits) { return static_cast<u32>(pixel[channel]) >> (8 - bits); };
    u32 value = 0;
    switch (format) {
    case kRgba8:
        value = take(0, 8) << 24 | take(1, 8) << 16 | take(2, 8) << 8 | take(3, 8);
        break;
    case kRgb8:
        value = take(0, 8) << 16 | take(1, 8) << 8 | take(2, 8);
        break;
    case kRgba5551:
        value = take(0, 5) << 11 | take(1, 5) << 6 | take(2, 5) << 1 | take(3, 1);
        break;
    case kRgb565:
        value = take(0, 5) << 11 | take(1, 6) << 5 | take(2, 5);
        break;
    default: // kRgba4
        value = take(0, 4) << 12 | take(1, 4) << 8 | take(2, 4) << 4 | take(3, 4);
        break;
    }
    for (int i = 0; i < kFormats[format].bits / 8; i++) {
        data[i] = static_cast<u8>(value >> (8 * i));
    }
}

unsigned Video::FindTilePixel(unsigned column, unsigned row) {
    unsigned index = 0;
    for (int bit = 0; bit < 3; bit++) {
        index |= (column >> bit & 1) << (2 * bit) | (row >> bit & 1) << (2 * bit + 1);
    }
    return index;
}

const char* GetTextureFormatName(TextureFormat format) {
    return IsFormat(format) ? kFormats[format].name : "?";
}

unsigned long long GetTextureSize(TextureFormat format, int width, int height) {
    const auto isSide = [](int side) { return side > 0 && side < kSideLimit && side % kTileSide == 0; };
    if (!IsFormat(format) || !isSide(width) || !isSide(height)) {
        return 0;
    }
    return static_cast<unsigned long long>(width) * height * kFormats[format].bits / 8;
}

bool DecodeTexture(TextureFormat format, int width, int height, const void* data, unsigned long long size,
                   unsigned char* pixels) {
    const unsigned long long needed = GetTextureSize(format, width, height);
    if (needed == 0 || size < needed) {
        return false;
    }
    const u8* next = static_cast<const u8*>(data);
    const int tileSize = kTilePixels * kFormats[format].bits / 8;
    for (int top = 0; top < height; top += kTileSide) {
        for (int left = 0; left < width; left += kTileSide) {
            const Tile tile(pixels + (static_cast<std::size_t>(top) * width + left) * 4, width);
            if (format == kEtc1 || format == kEtc1A4) {
                DecodeEtc1Tile(format == kEtc1A4, next, tile);
            } else {
                DecodePlainTile(format, next, tile);
            }
            next += tileSize;
        }
    }
    return true;
}

} // namespace Imamura
