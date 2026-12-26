#include "audio/samples.h"
#include "test.h"

using namespace Imamura;
using namespace Imamura::Sound;

static void Pcm() {
    const unsigned char bytes[] = {0x00, 0x01, 0x7F, 0x80, 0xFF, 0xFE};
    const auto read = [&](Encoding encoding, int channels, unsigned position) {
        return ReadPcm(encoding, channels, bytes, position);
    };
    CHECK((read(Encoding::kPcm8, 1, 2) == Sample{0x7F00, 0x7F00}));
    CHECK((read(Encoding::kPcm8, 1, 3) == Sample{-32768, -32768}));
    CHECK((read(Encoding::kPcm8, 2, 1) == Sample{0x7F00, -32768}));
    CHECK((read(Encoding::kPcm16, 1, 0) == Sample{0x100, 0x100}));
    CHECK((read(Encoding::kPcm16, 1, 2) == Sample{-257, -257}));
    CHECK((read(Encoding::kPcm16, 2, 0) == Sample{0x100, -32641}));
    CHECK(GetEncodedSize(Encoding::kPcm8, 2, 3) == 6 && GetEncodedSize(Encoding::kPcm16, 2, 3) == 12);
}

static void Adpcm() {
    // The second pair doubles the last sample and takes away the one before: a straight line.
    const short coefficients[16] = {0, 0, 4096, -2048, 32767, 32767};
    const unsigned char bytes[] = {
        0x00, 0x17, 0x8F, 0, 0, 0, 0, 0x02,    // the numbers themselves
        0x13, 0x10, 0, 0, 0, 0, 0, 0,          // a line with one push of 8
        0x2C, 0x70, 0xF0, 0, 0, 0, 0, 0,       // far too loud
    };
    AdpcmState state;
    const short expected[] = {1, 7, -8, -1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2};
    for (unsigned i = 0; i < 14; i++) {
        CHECK(ReadAdpcm(coefficients, bytes, i, state) == expected[i]);
    }
    CHECK(state.last == 2 && state.beforeLast == 0);
    // 2 * 2 - 0 + 8 = 12, and then 10 more each time
    for (unsigned i = 14; i < 28; i++) {
        CHECK(ReadAdpcm(coefficients, bytes, i, state) == 12 + static_cast<int>(i - 14) * 10);
    }
    CHECK(ReadAdpcm(coefficients, bytes, 28, state) == 32767); // 7 * 4096 + 16 * (142 + 132)
    state = {-32768, -32768};
    CHECK(ReadAdpcm(coefficients, bytes, 29, state) == -32768 && state.beforeLast == -32768);

    const short lastPair[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2048, 2048};
    const unsigned char seventh[8] = {0x70};
    state = {30, 4};
    CHECK(ReadAdpcm(lastPair, seventh, 0, state) == 34);

    // Half rounds up: 1024 / 2048 of 1, and of -1.
    const short half[2] = {1024, 0};
    const unsigned char silence[8] = {};
    state = {1, 0};
    CHECK(ReadAdpcm(half, silence, 0, state) == 1);
    state = {-1, 0};
    CHECK(ReadAdpcm(half, silence, 0, state) == 0);
    state = {-3, 0};
    CHECK(ReadAdpcm(half, silence, 0, state) == -1);

    CHECK(GetEncodedSize(Encoding::kAdpcm, 1, 0) == 0 && GetEncodedSize(Encoding::kAdpcm, 1, 1) == 8);
    CHECK(GetEncodedSize(Encoding::kAdpcm, 1, 14) == 8 && GetEncodedSize(Encoding::kAdpcm, 1, 15) == 16);
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"pcm", Pcm}, {"adpcm", Adpcm}};
    return RunCase(cases, argc, argv);
}
