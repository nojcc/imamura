#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <vector>

#include "audio/resampler.h"
#include "audio/samples.h"
#include "audio/voice.h"
#include "imamura/commands.h"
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

static void LowPasses() {
    LowPass filter;
    CHECK((filter.Apply({1234, -1234}) == Sample{1234, -1234}));
    filter.Set(1 << 14, 1 << 14); // the middle of the sample and what was played before
    CHECK((filter.Apply({1000, -1001}) == Sample{1117, -1118}) && (filter.Apply({0, 0}) == Sample{558, -559}));
    filter.Set(32767, 32767);
    CHECK((filter.Apply({32767, -32768}) == Sample{32767, -32768}));
}

static void TwoPoles() {
    TwoPole filter;
    CHECK((filter.Apply({1234, -1234}) == Sample{1234, -1234}));
    filter = {};
    filter.Set({1 << 14, {1 << 13, 1 << 12}, {-(1 << 13), 1 << 12}});
    // 800; 400 - 400; 200 + 200 - 0; then only what was played
    const short expected[] = {800, 0, 400, -200, 200};
    for (int i = 0; i < 5; i++) {
        const short sample = i ? 0 : 800;
        CHECK((filter.Apply({sample, static_cast<short>(-sample)}) ==
               Sample{expected[i], static_cast<short>(-expected[i])}));
    }
    // What was played before is kept without the limit: 65532 * 0.5
    filter = {};
    filter.Set({32767, {}, {0, 1 << 13}});
    CHECK(filter.Apply({32767, 0}).left == 32767 && filter.Apply({0, 0}).left == 0);
    CHECK(filter.Apply({0, 0}).left == 32766);
    // But the sum is limited to 32 bits, which leaves 131071 of 196602 here. A sixteenth of it is played next.
    filter = {};
    filter.Set({32767, {32767, 32767}, {}});
    for (int i = 0; i < 3; i++) {
        filter.Apply({32767, 0});
    }
    filter.Set({0, {}, {1 << 10, 0}});
    CHECK(filter.Apply({0, 0}).left == 8191);
}

constexpr unsigned kPlace = kMainMemory + 0x1000;

template <typename T> static T* Memory(unsigned address, int count) {
    return static_cast<T*>(GetGraphicsMemory(address, static_cast<unsigned>(count * sizeof(T))));
}

// 1, 2, 3 and so on in the parts that are asked for
static void Fill(unsigned address, int count, int first) {
    short* samples = Memory<short>(address, count);
    for (int i = 0; i < count; i++) {
        samples[i] = static_cast<short>(first + i);
    }
}

struct Player {
    Voice voice;
    std::unique_ptr<Mix[]> mixes = std::make_unique<Mix[]>(kMixCount);

    Player() {
        const float volumes[] = {1, 0, 0, 0};
        voice.SetFormat(Encoding::kPcm16, 1);
        voice.SetInterpolation(Interpolation::kNone, nullptr);
        voice.SetVolumes(0, volumes);
        voice.SetOn(true);
    }
    VoiceStatus Play() {
        std::fill_n(mixes.get(), kMixCount, Mix{});
        voice.Play(mixes.get());
        return voice.Finish();
    }
    int Get(int i, int channel = 0, int mix = 0) const { return mixes[mix].channels[channel][i]; }
};

static void Positions() {
    Fill(kPlace, 500, 1);
    Player player;
    player.voice.Start({kPlace, 500, {}, false, 7}, 0, false);
    VoiceStatus status = player.voice.Finish();
    CHECK(status.isOn && !status.hasNewId && status.position == 0 && status.id == 7 && status.lastId == 0);
    status = player.Play();
    CHECK(player.Get(0) == 0 && player.Get(1) == 0 && player.Get(2) == 1 && player.Get(159) == 158);
    CHECK(player.Get(5, 1) == 0 && player.Get(5, 2) == 0 && player.Get(5, 0, 1) == 0);
    CHECK(status.position == 160 && !status.hasNewId);
    player.voice.SetRate(0);
    status = player.Play();
    CHECK(player.Get(0) == 0 && player.Get(159) == 0 && status.isOn && status.position == 160);
    player.voice.SetRate(1);
    status = player.Play();
    CHECK(player.Get(0) == 159 && status.position == 320);
    status = player.Play();
    CHECK(player.Get(159) == 478 && status.position == 480 && status.isOn);
    status = player.Play();
    CHECK(player.Get(21) == 500 && player.Get(22) == 0 && player.Get(159) == 0);
    CHECK(!status.isOn && status.hasNewId && status.id == 0 && status.lastId == 7);
    status = player.Play();
    CHECK(player.Get(0) == 0 && !status.hasNewId && status.lastId == 7);

    // From the middle, then another buffer that goes on at the same place
    player.voice.SetOn(true);
    player.voice.Start({kPlace, 500, {}, false, 8}, 100, false);
    player.voice.Finish();
    status = player.Play();
    CHECK(player.Get(2) == 101 && status.position == 260 && status.id == 8);
    Fill(kPlace + 0x1000, 500, 1001);
    player.voice.Start({kPlace + 0x1003, 500, {}, false, 9}, std::nullopt, false); // the lowest bits do not count
    status = player.Play();
    CHECK(player.Get(2) == 1261 && status.id == 9 && status.position == 420);
}

static void Queues() {
    Player player;
    Fill(kPlace, 100, 1);
    Fill(kPlace + 0x100, 100, 101);
    Fill(kPlace + 0x200, 200, 201);
    player.voice.Start({kPlace, 100, {}, false, 1}, 0, false);
    player.voice.Queue(0, {kPlace + 0x100, 40, {}, false, 2});
    player.voice.Queue(2, {kPlace + 0x100, 100, {}, false, 4});
    player.voice.Queue(1, {kPlace + 0x200, 200, {}, false, 3});
    player.voice.Finish();
    VoiceStatus status = player.Play();
    CHECK(player.Get(101) == 100 && player.Get(102) == 101 && player.Get(141) == 140 && player.Get(142) == 201);
    CHECK(status.isOn && status.hasNewId && status.id == 3 && status.position == 20 && status.lastId == 0);
    player.Play();
    status = player.Play();
    CHECK(player.Get(21) == 400 && player.Get(22) == 101 && !status.isOn && status.lastId == 4);
    // The end of a buffer at the end of a block already goes on to the next.
    player.voice.SetOn(true);
    player.voice.Start({kPlace, 160, {}, false, 5}, 0, false);
    player.voice.Finish();
    player.voice.Queue(3, {kPlace, 10, {}, false, 6}); // the turn stays where it was
    status = player.Play();
    CHECK(status.isOn && status.id == 6 && status.position == 0 && status.hasNewId);
    player.voice.Queue(0, {kPlace, 10, {}, false, 7});
    player.voice.ClearQueue();
    status = player.Play();
    CHECK(!status.isOn && status.lastId == 6);
    player.voice.SetOn(true);
    player.voice.Queue(0, {kPlace, 200, {}, false, 8}); // the first again
    status = player.voice.Finish();
    CHECK(status.isOn && status.id == 8 && status.hasNewId);
    player.voice.Reset();
    status = player.Play();
    CHECK(!status.isOn && status.id == 0 && status.lastId == 0);

    // Starting another buffer forgets the queue.
    Player other;
    other.voice.Queue(0, {kPlace, 10, {}, false, 1});
    other.voice.Start({kPlace, 10, {}, false, 2}, 0, false);
    other.voice.Finish();
    status = other.Play();
    CHECK(!status.isOn && status.lastId == 2);
    // Once the turn has come to the second place, only clearing the queue brings it back to the first.
    other.voice.SetOn(true);
    other.voice.Queue(0, {kPlace, 200, {}, false, 3});
    CHECK(other.voice.Finish().id == 3);
    other.voice.ClearQueue();
    other.voice.Queue(0, {kPlace, 200, {}, false, 4});
    other.Play();
    CHECK(other.Play().id == 4);
}

static void Loops() {
    Player player;
    Fill(kPlace, 200, 1);
    player.voice.Start({kPlace, 50, {}, true, 1}, 0, false);
    player.voice.Queue(0, {kPlace, 200, {}, false, 2});
    player.voice.Finish();
    VoiceStatus status = player.Play();
    CHECK(player.Get(51) == 50 && player.Get(52) == 1 && player.Get(159) == 8);
    CHECK(status.isOn && !status.hasNewId && status.id == 1 && status.position == 10);
    player.voice.ChangeBuffer(1, 60, false);
    player.voice.ChangeBuffer(9, 0, false); // another one
    status = player.Play();
    CHECK(player.Get(51) == 60 && player.Get(52) == 1 && status.id == 2 && status.hasNewId);
    // Without samples a loop would never end.
    player.voice.Start({kPlace, 0, {}, true, 3}, 0, false);
    status = player.Play();
    CHECK(!status.isOn);
}

// The guess is the last sample and the numbers are 0, so what is heard is the state a buffer begins with.
static void Histories() {
    Player player;
    const short coefficients[16] = {2048};
    std::fill_n(Memory<unsigned char>(kPlace, 64), 64, 0);
    player.voice.SetFormat(Encoding::kAdpcm, 1);
    player.voice.SetCoefficients(coefficients);
    player.voice.Start({kPlace, 28, AdpcmState{50, 40}, true, 1}, 0, false);
    player.voice.Finish();
    player.Play();
    CHECK(player.Get(0) == 40 && player.Get(1) == 50 && player.Get(27) == 50 && player.Get(28) == 40);
    player.voice.ChangeBuffer(1, 28, false);
    player.voice.Queue(0, {kPlace, 28, {}, true, 2}); // goes on with the state it finds, also when it loops
    player.Play();
    CHECK(player.Get(100) == 50 && player.Get(159) == 50);
    player.voice.ChangeBuffer(2, 28, false);
    player.voice.Queue(1, {kPlace, 56, AdpcmState{70, 60}, false, 3});
    player.Play();
    CHECK(player.Get(0) == 50 && std::count(player.mixes[0].channels[0], player.mixes[0].channels[0] + 160, 60) == 1);
    CHECK(std::count(player.mixes[0].channels[0], player.mixes[0].channels[0] + 160, 70) == 57);
    // One that is started without a state has the last one, but loops from silence.
    player.voice.SetOn(true);
    player.voice.Start({kPlace, 28, {}, true, 4}, 0, false);
    player.voice.Finish();
    player.Play();
    CHECK(player.Get(1) == 70 && player.Get(27) == 70 && player.Get(28) == 0 && player.Get(159) == 0);
}

static void Changes() {
    Player player;
    std::fill_n(Memory<unsigned char>(kPlace, 0x800), 0x800, 0x10);
    player.voice.SetFormat(Encoding::kPcm8, 1);
    player.voice.Start({kPlace, 0x800, {}, false, 1}, 0, false);
    player.voice.Finish();
    player.Play();
    CHECK(player.Get(10) == 0x1000);
    player.voice.SetFormat(Encoding::kPcm16, 1);
    player.Play();
    CHECK(player.Get(10) == 0x1010);
    // Two channels go to the two sides.
    unsigned char* bytes = Memory<unsigned char>(kPlace, 0x800);
    for (int i = 1; i < 0x800; i += 2) {
        bytes[i] = 0x20;
    }
    const float both[] = {1, 1, 0.5f, 0.5f};
    player.voice.SetVolumes(0, both);
    player.voice.SetFormat(Encoding::kPcm8, 2);
    player.voice.Reset();
    player.voice.SetOn(true);
    player.voice.Start({kPlace, 0x400, {}, false, 1}, 0, false);
    player.voice.Finish();
    player.Play();
    CHECK(player.Get(10, kFrontLeft) == 0x1000 && player.Get(10, kFrontRight) == 0x2000);
    CHECK(player.Get(10, kRearLeft) == 0x800 && player.Get(10, kRearRight) == 0x1000);
}

static void Volumes() {
    Player player;
    std::fill_n(Memory<short>(kPlace, 4000), 4000, 16384);
    player.voice.Start({kPlace, 4000, {}, false, 1}, 0, false);
    player.voice.Finish();
    player.Play();
    CHECK(player.Get(2) == 16384 && player.Get(159) == 16384); // at once
    const float less[] = {0.5f, 0, 0, 0.25f};
    player.voice.SetVolumes(0, less);
    player.voice.SetVolumes(2, less);
    player.Play();
    // 16384 * 409 / 65536 is 102 less with every sample, and the volume is rounded down.
    CHECK(player.Get(0) == 16384 && player.Get(1) == 16332 && player.Get(159) == 8255);
    CHECK(player.Get(0, kRearRight) == 0 && player.Get(159, kRearRight) == 4064 && player.Get(159, 0, 2) == 8128);
    player.Play();
    CHECK(player.Get(0) == 8192 && player.Get(159) == 8192 && player.Get(9, kRearRight, 2) == 4096);

    // The settings for the next block come before the end of this one.
    const float none[] = {0, 0, 0, 0};
    player.voice.Play(player.mixes.get());
    player.voice.SetVolumes(0, none);
    player.voice.Finish();
    player.Play();
    CHECK(player.Get(0) == 8192 && player.Get(100) > 0 && player.Get(159) < 100);
    // A change of 1.0 goes the other way round.
    const float full[] = {1, 0, 0, 0};
    player.voice.SetVolumes(0, full);
    player.Play();
    CHECK(player.Get(0) == 0 && player.Get(1) == 32665 && player.Get(159) > 16384);

    // Out of range: twice as loud is the most there is.
    const float odd[] = {5, -1, std::numeric_limits<float>::quiet_NaN(), 2};
    player.voice.SetVolumes(0, odd);
    player.Play();
    player.Play();
    CHECK(player.Get(0) == 32767 && player.Get(0, 1) == 0 && player.Get(0, 2) == 0 && player.Get(0, 3) == 32767);

    // A voice that fades in begins at the volume it last had, which is none for a new one.
    Player other;
    other.voice.Start({kPlace, 4000, {}, false, 1}, 0, true);
    other.voice.Finish();
    const float half[] = {0.5f, 0, 0, 0};
    other.voice.SetVolumes(0, half);
    other.Play();
    CHECK(other.Get(2) > 90 && other.Get(2) < 110 && other.Get(159) > 8000);
}

static void FiltersOfVoices() {
    const auto play = [](bool hasLowPass, bool hasTwoPole) {
        Player player;
        std::fill_n(Memory<short>(kPlace, 400), 400, 8000);
        player.voice.SetLowPass(1 << 14, 0); // half
        player.voice.SetTwoPole({-(1 << 12), {}, {}}); // a quarter the other way round
        player.voice.ChooseFilters(hasLowPass, hasTwoPole);
        player.voice.Start({kPlace, 400, {}, false, 1}, 0, false);
        player.voice.Finish();
        player.Play();
        return player.Get(100);
    };
    CHECK(play(false, false) == 8000 && play(true, false) == 4000 && play(false, true) == -2000);
    CHECK(play(true, true) == -1000);
}

static void MemoryLimits() {
    Player player;
    constexpr unsigned kEnd = kMainMemory + kMainMemorySize;
    Fill(kEnd - 200, 100, 1);
    player.voice.Start({kEnd - 200, 100, {}, false, 1}, 0, false);
    CHECK(player.voice.Finish().isOn);
    player.voice.SetFormat(Encoding::kPcm16, 2); // now half of it is outside
    CHECK(!player.voice.Finish().isOn);
    for (const Buffer& buffer : {Buffer{kEnd - 200, 101, {}, true, 2}, Buffer{0x1000, 10, {}, true, 3},
                                 Buffer{kMainMemory, 0x80000001, {}, true, 4}}) {
        player.voice.SetFormat(Encoding::kPcm16, 1);
        player.voice.SetOn(true);
        player.voice.Start(buffer, 0, false);
        const VoiceStatus status = player.voice.Finish();
        CHECK(!status.isOn && status.lastId == buffer.id);
    }
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"pcm", Pcm}, {"adpcm", Adpcm}, {"rates", Rates}, {"resampling", Resampling}, {"curves", Curves},
        {"low_pass", LowPasses}, {"two_pole", TwoPoles}, {"positions", Positions}, {"queue", Queues}, {"loops", Loops},
        {"histories", Histories}, {"changes", Changes}, {"volumes", Volumes}, {"filters_of_voices", FiltersOfVoices},
        {"memory", MemoryLimits},
    };
    return RunCase(cases, argc, argv);
}
