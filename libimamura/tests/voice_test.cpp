#include <cmath>
#include <limits>
#include <vector>

#include "audio/resampler.h"
#include "audio/samples.h"
#include "test.h"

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

static void Rates() {
    constexpr unsigned kSlowest = 104857; // 2^24 / 160
    CHECK(ToStep(1.0f) == kOneSample && ToStep(0.5f) == kOneSample / 2 && ToStep(1.5f) == kOneSample / 2 * 3);
    CHECK(ToStep(0.0f) == 0 && ToStep(-0.0f) == kSlowest && ToStep(-1.0f) == kSlowest);
    CHECK(ToStep(0.00625f) == kSlowest && ToStep(0.0001f) == kSlowest && ToStep(1e-40f) == kSlowest);
    CHECK(ToStep(0.01f) == 167772);
    CHECK(ToStep(255.0f) == 255u << 24 && ToStep(256.0f) == kSlowest && ToStep(257.0f) == kOneSample);
    CHECK(ToStep(std::numeric_limits<float>::infinity()) == kSlowest);
    CHECK(ToStep(std::numeric_limits<float>::quiet_NaN()) == kSlowest);
}

// Plays 0, 100, 200 and so on, with the opposite on the right.
struct Ramp {
    int count = 0;

    Sample operator()() {
        const short value = static_cast<short>(count++ * 100);
        return {value, static_cast<short>(-value)};
    }
};

static std::vector<Sample> Play(Resampler& resampler, unsigned step, Interpolation interpolation, const Curve* curve,
                                int length, Ramp& ramp) {
    std::vector<Sample> played;
    for (int i = 0; i < length; i++) {
        played.push_back(resampler.Next(step, interpolation, curve, ramp));
    }
    return played;
}

static void Resampling() {
    Ramp ramp;
    Resampler resampler;
    std::vector<Sample> played = Play(resampler, kOneSample, Interpolation::kNone, nullptr, 6, ramp);
    CHECK((played == std::vector<Sample>{{0, 0}, {0, 0}, {0, 0}, {100, -100}, {200, -200}, {300, -300}}));
    CHECK(ramp.count == 6);

    // Half as fast: each is played twice, or with one between. A line rounds down on both sides.
    resampler.Reset();
    ramp = {};
    played = Play(resampler, kOneSample / 2, Interpolation::kNone, nullptr, 9, ramp);
    CHECK(played[6].left == 100 && played[7].left == 100 && played[8].left == 200 && ramp.count == 5);
    resampler.Reset();
    ramp = {};
    played = Play(resampler, kOneSample / 8 * 3, Interpolation::kLine, nullptr, 9, ramp);
    CHECK((played[6] == Sample{25, -25}) && (played[7] == Sample{62, -63}) && (played[8] == Sample{100, -100}));

    // Three times as fast, and slower from one sample to the next.
    resampler.Reset();
    ramp = {};
    played = Play(resampler, kOneSample * 3, Interpolation::kNone, nullptr, 4, ramp);
    CHECK(ramp.count == 10 && played[1].left == 100 && played[3].left == 700);
    CHECK(resampler.Next(kOneSample, Interpolation::kNone, nullptr, ramp).left == 1000 && ramp.count == 13);

    // The change between two samples is limited too.
    resampler.Reset();
    bool isHigh = false;
    const auto square = [&] {
        isHigh = !isHigh;
        return isHigh ? Sample{32767, -32768} : Sample{-32768, 32767};
    };
    for (int i = 0; i < 3; i++) {
        resampler.Next(kOneSample, Interpolation::kLine, nullptr, square);
    }
    CHECK((resampler.Next(kOneSample / 2, Interpolation::kLine, nullptr, square) == Sample{-32768, 32767}));
    CHECK((resampler.Next(kOneSample / 2, Interpolation::kLine, nullptr, square) == Sample{-16385, 16383}));
}

static void Curves() {
    // Made-up numbers: which of the four samples is taken shows in the result.
    Curve curve = {};
    for (int i = 0; i < 4; i++) {
        curve.weights[0][i] = static_cast<short>(1 << (i * 3 + 3));
    }
    curve.weights[64][1] = 32767;
    curve.weights[64][2] = 32767;
    curve.weights[127][0] = -32768;
    for (short& weight : curve.weights[1]) {
        weight = 32767;
    }

    const short values[] = {4096, 8192, 16384, 32767};
    int index = 0;
    const auto read = [&] {
        const short value = values[index++ % 4];
        return Sample{value, static_cast<short>(-value)};
    };
    Resampler resampler;
    for (int i = 0; i < 3; i++) {
        resampler.Next(kOneSample, Interpolation::kCurve, &curve, read);
    }
    // 1 + 16 + 256 + 4095.9, and the opposite rounded down
    CHECK((resampler.Next(kOneSample / 2, Interpolation::kCurve, &curve, read) == Sample{4368, -4369}));
    CHECK((resampler.Next(kOneSample / 128 * 63, Interpolation::kCurve, &curve, read) == Sample{24575, -24576}));
    CHECK((resampler.Next(kOneSample, Interpolation::kCurve, &curve, read) == Sample{-4096, 4096}));
    // Too loud: nearly all of the four together
    Resampler loud;
    for (int i = 0; i < 4; i++) {
        loud.Next(i < 3 ? kOneSample : kOneSample / 128, Interpolation::kCurve, &curve, read);
    }
    CHECK((loud.Next(kOneSample, Interpolation::kCurve, &curve, read) == Sample{32767, -32768}));
    // Without a program there is no curve.
    Resampler other;
    Ramp ramp;
    CHECK(Play(other, kOneSample, Interpolation::kCurve, nullptr, 4, ramp)[3].left == 100);

    resampler.Replace(5000, 3000);
    CHECK((resampler.Next(kOneSample, Interpolation::kNone, nullptr, read) == Sample{3000, 3000}));
    CHECK((resampler.Next(kOneSample, Interpolation::kNone, nullptr, read) == Sample{5000, 5000}));
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"pcm", Pcm}, {"adpcm", Adpcm}, {"rates", Rates}, {"resampling", Resampling}, {"curves", Curves},
    };
    return RunCase(cases, argc, argv);
}
