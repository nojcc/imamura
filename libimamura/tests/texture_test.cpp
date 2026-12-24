#include "imamura/texture.h"

#include <algorithm>
#include <array>
#include <utility>
#include <vector>

#include "test.h"

using namespace Imamura;

typedef std::vector<unsigned char> Bytes;
typedef std::array<int, 4> Color;

static Bytes Decode(TextureFormat format, int width, int height, const Bytes& data) {
    Bytes pixels(width * height * 4);
    CHECK(DecodeTexture(format, width, height, data.data(), data.size(), pixels.data()));
    return pixels;
}

static Color GetPixel(const Bytes& pixels, int width, int x, int y) {
    const unsigned char* pixel = &pixels[(y * width + x) * 4];
    return {pixel[0], pixel[1], pixel[2], pixel[3]};
}

static void Sizes() {
    const int bits[] = {32, 24, 16, 16, 16, 16, 16, 8, 8, 8, 4, 4, 4, 8};
    for (int i = 0; i < kTextureFormatCount; i++) {
        const TextureFormat format = static_cast<TextureFormat>(i);
        CHECK(GetTextureSize(format, 8, 8) == static_cast<unsigned long long>(bits[i] * 8));
        CHECK(GetTextureSize(format, 512, 1024) == 512ull * 1024 * bits[i] / 8);
        CHECK(GetTextureSize(format, 48, 48) == 48ull * 48 * bits[i] / 8);
        CHECK(std::strlen(GetTextureFormatName(format)) >= 2);
        for (auto [width, height] : {std::pair{0, 8}, {8, 0}, {4, 8}, {8, 12}, {-8, 8}, {2048, 8}, {8, 2048}}) {
            CHECK(GetTextureSize(format, width, height) == 0);
        }
    }
    CHECK(GetTextureSize(static_cast<TextureFormat>(14), 8, 8) == 0);
    CHECK(GetTextureSize(static_cast<TextureFormat>(-1), 8, 8) == 0);
    CHECK(std::strcmp(GetTextureFormatName(kEtc1A4), "ETC1A4") == 0);
    CHECK(std::strcmp(GetTextureFormatName(static_cast<TextureFormat>(14)), "?") == 0);
}

// Which pixel of a tile comes when.
constexpr int kOrder[8][8] = {
    {0, 1, 4, 5, 16, 17, 20, 21},     {2, 3, 6, 7, 18, 19, 22, 23},     {8, 9, 12, 13, 24, 25, 28, 29},
    {10, 11, 14, 15, 26, 27, 30, 31}, {32, 33, 36, 37, 48, 49, 52, 53}, {34, 35, 38, 39, 50, 51, 54, 55},
    {40, 41, 44, 45, 56, 57, 60, 61}, {42, 43, 46, 47, 58, 59, 62, 63},
};

static void Order() {
    // Every byte is different, and with three tiles each way none can take the place of another.
    for (auto [width, height] : {std::pair{8, 8}, {24, 8}, {8, 24}, {16, 8}, {8, 16}}) {
        Bytes data;
        for (int i = 0; i < width * height; i++) {
            data.push_back(static_cast<unsigned char>(i));
        }
        const Bytes pixels = Decode(kL8, width, height, data);
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                const int level = (y / 8 * (width / 8) + x / 8) * 64 + kOrder[y % 8][x % 8];
                CHECK((GetPixel(pixels, width, x, y) == Color{level, level, level, 255}));
            }
        }
    }
    // 4 bits a pixel: the lower half of a byte is the first pixel.
    Bytes data;
    for (int i = 0; i < 64; i += 2) {
        data.push_back(static_cast<unsigned char>((i * 7 & 15) | ((i + 1) * 7 & 15) << 4));
    }
    const Bytes pixels = Decode(kL4, 8, 8, data);
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 8; x++) {
            const int level = (kOrder[y][x] * 7 & 15) * 17;
            CHECK((GetPixel(pixels, 8, x, y) == Color{level, level, level, 255}));
        }
    }
}

// The bytes of one pixel, and the colour it has to give.
struct Sample {
    TextureFormat format;
    Bytes bytes;
    Color color;
};

static void Colors() {
    const Sample samples[] = {
        {kRgba8, {0x44, 0x33, 0x22, 0x11}, {0x11, 0x22, 0x33, 0x44}},
        {kRgb8, {0x33, 0x22, 0x11}, {0x11, 0x22, 0x33, 255}},
        // Red 1, green 2, blue 4, then each at its highest
        {kRgba5551, {0x88, 0x08}, {8, 16, 33, 0}},
        {kRgba5551, {0x01, 0xF8}, {255, 0, 0, 255}},
        {kRgba5551, {0xC0, 0x07}, {0, 255, 0, 0}},
        {kRgba5551, {0x3E, 0x00}, {0, 0, 255, 0}},
        {kRgb565, {0x44, 0x08}, {8, 8, 33, 255}},
        {kRgb565, {0x00, 0xF8}, {255, 0, 0, 255}},
        {kRgb565, {0xE0, 0x07}, {0, 255, 0, 255}},
        {kRgb565, {0x1F, 0x00}, {0, 0, 255, 255}},
        {kRgba4, {0x34, 0x12}, {0x11, 0x22, 0x33, 0x44}},
        {kLa8, {0x22, 0x11}, {0x11, 0x11, 0x11, 0x22}},
        {kHilo8, {0x22, 0x11}, {0x11, 0x22, 0, 255}},
        {kL8, {0x5A}, {0x5A, 0x5A, 0x5A, 255}},
        {kA8, {0x5A}, {0, 0, 0, 0x5A}},
        {kLa4, {0x12}, {0x11, 0x11, 0x11, 0x22}},
        {kL4, {0x11}, {0x11, 0x11, 0x11, 255}},
        {kA4, {0x11}, {0, 0, 0, 0x11}},
    };
    for (const Sample& sample : samples) {
        const unsigned long long size = GetTextureSize(sample.format, 8, 8);
        Bytes data;
        while (data.size() < size) {
            data.insert(data.end(), sample.bytes.begin(), sample.bytes.end());
        }
        const Bytes pixels = Decode(sample.format, 8, 8, data);
        for (int i = 0; i < 64; i++) {
            CHECK(GetPixel(pixels, 8, i % 8, i / 8) == sample.color);
        }
    }
    // Every value of 5 and 6 bits: the highest bits again below them
    Bytes data;
    for (int i = 0; i < 64; i++) {
        const int bits = (i / 2) << 11 | i << 5 | i / 2;
        data.push_back(static_cast<unsigned char>(bits));
        data.push_back(static_cast<unsigned char>(bits >> 8));
    }
    const Bytes pixels = Decode(kRgb565, 8, 8, data);
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 8; x++) {
            const int six = kOrder[y][x];
            const int five = six / 2;
            const int level = five * 8 + five / 4;
            CHECK((GetPixel(pixels, 8, x, y) == Color{level, six * 4 + six / 16, level, 255}));
        }
    }
}

// A block as the specification writes it, by the numbers of its bits.
struct Block {
    unsigned long long bits = 0;

    Block& Set(int highest, int lowest, unsigned long long value) {
        CHECK(value >> (highest - lowest + 1) == 0);
        bits |= value << lowest;
        return *this;
    }
    // The pixel index value of the pixel with that letter
    Block& Pixel(char letter, int value) {
        return Set(letter - 'a' + 16, letter - 'a' + 16, value >> 1).Set(letter - 'a', letter - 'a', value & 1);
    }
    void AppendTo(Bytes& data) const {
        for (int i = 0; i < 8; i++) {
            data.push_back(static_cast<unsigned char>(bits >> (8 * i)));
        }
    }
};

// The specification's picture of a block.
constexpr const char* kLetters[4] = {"aeim", "bfjn", "cgko", "dhlp"};

// Decodes the block as the first of a tile.
static Bytes DecodeBlock(const Block& block) {
    Bytes data;
    block.AppendTo(data);
    data.resize(32);
    return Decode(kEtc1, 8, 8, data);
}

static Color Add(Color color, int change) {
    for (int i = 0; i < 3; i++) {
        color[i] = std::min(255, std::max(0, color[i] + change));
    }
    return color;
}

// The base colours are the specification's own examples.
static void Etc1Modes() {
    for (const int flipbit : {0, 1}) {
        const Block individual = Block().Set(63, 60, 14).Set(55, 52, 3).Set(47, 44, 8)
                                     .Set(59, 56, 1).Set(51, 48, 10).Set(43, 40, 5).Set(32, 32, flipbit);
        const Block differential = Block().Set(63, 59, 28).Set(55, 51, 4).Set(47, 43, 3)
                                       .Set(58, 56, 4).Set(50, 48, 2).Set(42, 40, 0)
                                       .Set(33, 33, 1).Set(32, 32, flipbit);
        const Color bases[2][2] = {{{238, 51, 136, 255}, {17, 170, 85, 255}}, {{231, 33, 24, 255}, {198, 49, 24, 255}}};
        for (int mode = 0; mode < 2; mode++) {
            const Bytes pixels = DecodeBlock(mode ? differential : individual);
            for (int y = 0; y < 4; y++) {
                for (int x = 0; x < 4; x++) {
                    // Both table codewords and every pixel index are 0, which adds 2.
                    CHECK(GetPixel(pixels, 8, x, y) == Add(bases[mode][(flipbit ? y : x) / 2], 2));
                }
            }
        }
    }
    // Every difference
    for (int difference = -4; difference < 4; difference++) {
        const Bytes pixels = DecodeBlock(Block().Set(63, 59, 16).Set(58, 56, difference & 7).Set(33, 33, 1));
        const int five = 16 + difference;
        CHECK(GetPixel(pixels, 8, 0, 0)[0] == 132 + 2 && GetPixel(pixels, 8, 2, 0)[0] == five * 8 + five / 4 + 2);
    }
}

static void Etc1Modifiers() {
    const int table[8][2] = {{2, 8}, {5, 17}, {9, 29}, {13, 42}, {18, 60}, {24, 80}, {33, 106}, {47, 183}};
    for (int first = 0; first < 8; first++) {
        const int second = 7 - first;
        // Every value of the pixel index is in both subblocks.
        Block block = Block().Set(63, 60, 7).Set(59, 56, 7).Set(55, 52, 0).Set(51, 48, 0).Set(47, 44, 15)
                          .Set(43, 40, 15).Set(39, 37, first).Set(36, 34, second);
        for (char letter = 'a'; letter <= 'p'; letter++) {
            block.Pixel(letter, (letter - 'a') * 3 % 4);
        }
        const Bytes pixels = DecodeBlock(block);
        for (int y = 0; y < 4; y++) {
            for (int x = 0; x < 4; x++) {
                const int value = (kLetters[y][x] - 'a') * 3 % 4;
                const int size = table[x < 2 ? first : second][value & 1];
                CHECK(GetPixel(pixels, 8, x, y) == Add({119, 0, 255, 255}, value & 2 ? -size : size));
            }
        }
    }
    // Each pixel alone, so that no two can change places
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            const Bytes pixels = DecodeBlock(Block().Set(39, 37, 7).Set(36, 34, 7).Pixel(kLetters[y][x], 1));
            for (int i = 0; i < 16; i++) {
                CHECK(GetPixel(pixels, 8, i % 4, i / 4)[0] == (i == y * 4 + x ? 183 : 47));
            }
        }
    }
}

// Four blocks make a tile, along the rows. With alpha, that of a block comes ahead of it.
static void Etc1Tiles() {
    for (const TextureFormat format : {kEtc1, kEtc1A4}) {
        Bytes data;
        for (int block = 0; block < 8; block++) {
            if (format == kEtc1A4) {
                Block alphas;
                for (int letter = 0; letter < 16; letter++) {
                    alphas.Set(4 * letter + 3, 4 * letter, (letter + block) % 16);
                }
                alphas.AppendTo(data);
            }
            Block().Set(63, 60, block).Set(59, 56, block).AppendTo(data);
        }
        const Bytes pixels = Decode(format, 16, 8, data);
        for (int y = 0; y < 8; y++) {
            for (int x = 0; x < 16; x++) {
                const int block = x / 8 * 4 + y / 4 * 2 + x % 8 / 4;
                const int alpha = (kLetters[y % 4][x % 4] - 'a' + block) % 16 * 17;
                CHECK((GetPixel(pixels, 16, x, y) == Color{block * 17 + 2, 2, 2, format == kEtc1A4 ? alpha : 255}));
            }
        }
    }
}

// Reads no more than the size and writes no more than the pixels. The address sanitizer sees the reading.
static void Limits() {
    for (int i = 0; i < kTextureFormatCount; i++) {
        const TextureFormat format = static_cast<TextureFormat>(i);
        const std::size_t size = GetTextureSize(format, 16, 24);
        const Bytes data(size, 0xFF);
        Bytes pixels(16 * 24 * 4 + 1, 0x5A);
        CHECK(!DecodeTexture(format, 16, 24, data.data(), size - 1, pixels.data()));
        CHECK(!DecodeTexture(format, 16, 20, data.data(), size, pixels.data()));
        CHECK(pixels == Bytes(pixels.size(), 0x5A));
        CHECK(DecodeTexture(format, 16, 24, data.data(), size, pixels.data()));
        CHECK(pixels.back() == 0x5A && pixels[pixels.size() - 2] == 0xFF);
    }
    // Whatever the bytes of a block are
    unsigned number = 1;
    for (int i = 0; i < 20000; i++) {
        Bytes data;
        while (data.size() < 64) {
            number = number * 1103515245 + 12345;
            data.push_back(static_cast<unsigned char>(number >> 16));
        }
        Decode(kEtc1A4, 8, 8, data);
    }
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"sizes", Sizes},
        {"order", Order},
        {"colors", Colors},
        {"etc1_modes", Etc1Modes},
        {"etc1_modifiers", Etc1Modifiers},
        {"etc1_tiles", Etc1Tiles},
        {"limits", Limits},
    };
    return RunCase(cases, argc, argv);
}
