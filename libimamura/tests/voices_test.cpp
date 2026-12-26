// Plays short sounds with the voices, block by block and without a device, and compares what is heard with numbers that
// were worked out by hand.
#include "imamura/voices.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <vector>

#include <SDL3/SDL.h>

#include "audio/voices.h"
#include "imamura/os.h"
#include "imamura/time.h"
#include "test.h"

using namespace Imamura;

typedef std::vector<short> Samples;
constexpr int kBlock = kSoundBlockLength;

// What was heard, a left and a right sample in turn
static Samples Run(int blocks) {
    Samples heard;
    for (int i = 0; i < blocks; i++) {
        UpdateSound();
        short samples[kBlock * 2];
        Sound::TakeBlock(samples);
        heard.insert(heard.end(), std::begin(samples), std::end(samples));
    }
    return heard;
}

static Samples GetSide(const Samples& heard, std::size_t side) {
    Samples samples;
    for (std::size_t i = side; i < heard.size(); i += 2) {
        samples.push_back(heard[i]);
    }
    return samples;
}

static void Compare(const Samples& heard, const std::vector<double>& expected, double most = 0.51) {
    CHECK(heard.size() >= expected.size());
    for (std::size_t i = 0; i < expected.size(); i++) {
        if (std::fabs(heard[i] - expected[i]) > most) {
            std::fprintf(stderr, "sample %zu is %d and not %f\n", i, heard[i], expected[i]);
            CHECK(false);
        }
    }
}

// Every sample is another number, up to 8000.
static Samples MakeSamples(int length, int seed = 1) {
    Samples samples;
    for (int i = 0; i < length; i++) {
        samples.push_back(static_cast<short>((i * 7919 + seed * 104729) % 16001 - 8000));
    }
    return samples;
}

static SoundBuffer MakeBuffer(const Samples& samples, bool loops = false) {
    return {samples.data(), static_cast<unsigned>(samples.size()), nullptr, nullptr, loops, kBufferNew};
}

static Voice* Take() {
    Voice* voice = TakeVoice(1, nullptr, nullptr);
    CHECK(voice);
    return voice;
}

// A voice that plays the buffer from the next block on, with samples as they are.
static Voice* Play(SoundBuffer& buffer) {
    Voice* voice = Take();
    AddVoiceBuffer(voice, &buffer);
    SetVoiceState(voice, kVoicePlays);
    return voice;
}

static std::vector<double> ToNumbers(const Samples& samples) {
    return {samples.begin(), samples.end()};
}

// Taking

static std::vector<int> lost;

static void Lose(Voice* voice, void* argument) {
    CHECK(voice == GetVoice(*static_cast<int*>(argument)));
    lost.push_back(*static_cast<int*>(argument));
}

static void Priorities() {
    CHECK(!TakeVoice(1, nullptr, nullptr)); // nothing has started
    StartVoices();
    CHECK(!TakeVoice(-1, nullptr, nullptr) && !TakeVoice(kHighestVoicePriority + 1, nullptr, nullptr));
    CHECK(!GetVoice(-1) && !GetVoice(kVoiceCount));
    int numbers[kVoiceCount];
    for (int i = 0; i < kVoiceCount; i++) {
        numbers[i] = i;
        CHECK(TakeVoice(i < 3 ? 5 : 10, Lose, &numbers[i]) == GetVoice(i) && GetVoiceNumber(GetVoice(i)) == i);
    }
    CHECK(!TakeVoice(4, nullptr, nullptr) && lost.empty());
    // The lowest priority goes first, and of those the oldest. An equal one is enough.
    CHECK(TakeVoice(5, Lose, &numbers[0]) == GetVoice(0) && lost == std::vector<int>{0});
    CHECK(TakeVoice(20, Lose, &numbers[1]) == GetVoice(1) && lost == (std::vector<int>{0, 1}));
    SetVoicePriority(GetVoice(2), 30);
    CHECK(TakeVoice(20, Lose, &numbers[0]) == GetVoice(0) && lost == (std::vector<int>{0, 1, 0}));
    CHECK(TakeVoice(20, Lose, &numbers[3]) == GetVoice(3) && lost.back() == 3);
    // One given back is free. Giving it back again changes nothing.
    GiveVoiceBack(GetVoice(17));
    GiveVoiceBack(GetVoice(17));
    CHECK(TakeVoice(0, Lose, &numbers[17]) == GetVoice(17) && lost.size() == 4);
    // The highest is never taken.
    for (int i = 0; i < kVoiceCount; i++) {
        SetVoicePriority(GetVoice(i), kHighestVoicePriority + 5);
    }
    CHECK(!TakeVoice(kHighestVoicePriority, nullptr, nullptr) && lost.size() == 4);
    StopVoices();
    StartVoices();
    CHECK(Take() == GetVoice(0));
}

// A sound that is taken ends without a click, and its buffers are done.
static void Taken() {
    StartVoices();
    const Samples loud(10000, 6000);
    SoundBuffer buffers[2] = {MakeBuffer(loud), MakeBuffer(loud)};
    Voice* voice = Play(buffers[0]);
    AddVoiceBuffer(voice, &buffers[1]);
    CHECK(buffers[0].state == kBufferWaits);
    Run(2);
    CHECK(buffers[0].state == kBufferPlays && buffers[1].state == kBufferWaits);
    for (int i = 1; i < kVoiceCount; i++) {
        CHECK(TakeVoice(2, nullptr, nullptr));
    }
    CHECK(TakeVoice(1, nullptr, nullptr) == voice);
    CHECK(buffers[0].state == kBufferDone && buffers[1].state == kBufferDone);
    std::vector<double> expected;
    for (int i = 1; i <= kBlock; i++) {
        expected.push_back(6000 * (1 - i / 160.0));
    }
    expected.resize(3 * kBlock);
    Compare(GetSide(Run(3), 0), expected);
}

// Buffers

static void Formats() {
    StartVoices();
    // One channel is on both sides.
    const Samples samples = MakeSamples(400);
    SoundBuffer buffer = MakeBuffer(samples);
    Voice* voice = Play(buffer);
    std::vector<double> expected = ToNumbers(samples);
    expected.resize(3 * kBlock);
    Samples heard = Run(3);
    Compare(GetSide(heard, 0), expected);
    Compare(GetSide(heard, 1), expected);
    CHECK(buffer.state == kBufferDone);

    // Two channels
    SoundBuffer both = MakeBuffer(samples);
    both.length = 200;
    SetVoiceChannelCount(voice, 2);
    AddVoiceBuffer(voice, &both);
    heard = Run(2);
    CHECK(std::equal(samples.begin(), samples.end(), heard.begin()));

    // 8 bits are the higher half of 16.
    const signed char bytes[4] = {1, -1, 64, -64};
    SoundBuffer small{bytes, 4, nullptr, nullptr, false, kBufferNew};
    SetVoiceChannelCount(voice, 1);
    SetVoiceFormat(voice, kPcm8);
    AddVoiceBuffer(voice, &small);
    Compare(GetSide(Run(1), 0), {256, -256, 16384, -16384, 0, 0});

    // ADPCM with the pair 1: the sample before, plus the number times 2 to the power of 4. It starts after 1000.
    short coefficients[16] = {};
    coefficients[2] = 2048;
    const unsigned char group[8] = {0x14, 0x12, 0xF0};
    const AdpcmHistory history = {0x14, 1000, 0};
    SoundBuffer packed{group, 4, &history, nullptr, false, kBufferNew};
    SoundBuffer next{group, 2, nullptr, nullptr, false, kBufferNew}; // goes on after the one before
    SetVoiceFormat(voice, kAdpcm);
    SetVoiceCoefficients(voice, coefficients);
    AddVoiceBuffer(voice, &packed);
    AddVoiceBuffer(voice, &next);
    Compare(GetSide(Run(1), 0), {1016, 1048, 1032, 1032, 1048, 1080, 0});

    // Nothing to play
    SoundBuffer empty{group, 0, nullptr, nullptr, false, kBufferNew};
    AddVoiceBuffer(voice, &empty);
    CHECK(empty.state == kBufferDone);
}

// Buffers of all lengths follow each other without a gap, also when they come later.
static void Queues() {
    StartVoices();
    const Samples samples = MakeSamples(1500);
    const int lengths[] = {1, 1, 2, 3, 160, 159, 161, 500, 7, 506};
    SoundBuffer buffers[10];
    const short* start = samples.data();
    for (int i = 0; i < 10; i++) {
        buffers[i] = {start, static_cast<unsigned>(lengths[i]), nullptr, nullptr, false, kBufferNew};
        start += lengths[i];
    }
    Voice* voice = Take();
    SetVoiceState(voice, kVoicePlays);
    for (int i = 0; i < 6; i++) {
        AddVoiceBuffer(voice, &buffers[i]);
    }
    Samples heard = Run(1);
    CHECK(buffers[3].state == kBufferDone && buffers[4].state == kBufferPlays && buffers[5].state == kBufferWaits);
    CHECK(GetVoicePosition(voice) == 153);
    for (int i = 6; i < 10; i++) {
        AddVoiceBuffer(voice, &buffers[i]);
    }
    const Samples rest = Run(9);
    heard.insert(heard.end(), rest.begin(), rest.end());
    std::vector<double> expected = ToNumbers(samples);
    expected.resize(10 * kBlock);
    Compare(GetSide(heard, 0), expected);
    CHECK(buffers[9].state == kBufferDone && GetVoicePosition(voice) == 0);
    // A voice that has run out goes on with the next one.
    AddVoiceBuffer(voice, &buffers[4]);
    Compare(GetSide(Run(1), 0), {expected.begin() + 7, expected.begin() + 167});
}

static void Repeats() {
    StartVoices();
    const Samples samples = MakeSamples(77);
    SoundBuffer once = MakeBuffer(samples);
    SoundBuffer again = MakeBuffer(samples, true);
    Voice* voice = Play(once);
    AddVoiceBuffer(voice, &again);
    std::vector<double> expected;
    for (int i = 0; i < 20 * kBlock; i++) {
        expected.push_back(samples[static_cast<std::size_t>(i % 77)]);
    }
    Compare(GetSide(Run(20), 0), expected);
    CHECK(again.state == kBufferPlays && GetVoicePosition(voice) == 20 * kBlock % 77);
    ClearVoiceBuffers(voice);
    CHECK(again.state == kBufferDone);
    Run(1);
    Compare(GetSide(Run(1), 0), std::vector<double>(kBlock));

    // An ADPCM buffer has the same samples before its start each time: 500, and then 32 more with each of two numbers.
    short coefficients[16] = {};
    coefficients[2] = 2048;
    const unsigned char group[8] = {0x14, 0x22};
    const AdpcmHistory history = {0x14, 500, 0};
    SoundBuffer packed{group, 2, &history, nullptr, true, kBufferNew};
    SetVoiceFormat(voice, kAdpcm);
    SetVoiceCoefficients(voice, coefficients);
    AddVoiceBuffer(voice, &packed);
    Compare(GetSide(Run(1), 0), {532, 564, 532, 564, 532, 564});
}

// Rates

static void Rates() {
    StartVoices();
    const Samples samples = {0, 1600, 3200, -3200, 0, 0};
    SoundBuffer buffer = MakeBuffer(samples);
    Voice* voice = Take();
    const auto play = [&](Interpolation interpolation, int rate, float speed) {
        SetVoiceState(voice, kVoiceStopped);
        Run(1);
        SetVoiceInterpolation(voice, interpolation);
        SetVoiceSampleRate(voice, rate);
        SetVoiceSpeed(voice, speed);
        AddVoiceBuffer(voice, &buffer);
        SetVoiceState(voice, kVoicePlays);
        return GetSide(Run(1), 0);
    };
    // Four for each sample
    Compare(play(kNearest, kSoundRate / 2, 0.5f), {0, 0, 0, 0, 1600, 1600, 1600, 1600, 3200});
    Compare(play(kLine, kSoundRate / 4, 1), {0, 400, 800, 1200, 1600, 2000, 2400, 2800, 3200, 1600, 0, -1600, -3200});
    // Halfway through four samples a, b, c and d a curve is at (9 (b + c) - (a + d)) / 16.
    Compare(play(kCurve, kSoundRate / 2, 1),
            {0, 9 * 1600 / 16.0 - 3200 / 16.0, 1600, 9 * 4800 / 16.0 + 3200 / 16.0, 3200, -1600 / 16.0, -3200,
             -9 * 3200 / 16.0 - 3200 / 16.0, 0});
    // Two samples at once
    Compare(play(kCurve, kSoundRate, 2), {0, 3200, 0, 0});
    // A speed that makes no sense stands still, and one that is too high ends at once.
    Compare(play(kNearest, kSoundRate, -1), std::vector<double>(kBlock, 0));
    CHECK(buffer.state == kBufferPlays);
    Compare(play(kNearest, kSoundRate, std::nanf("")), std::vector<double>(kBlock, 0));
    CHECK(buffer.state == kBufferPlays);
    Compare(play(kNearest, kSoundRate, 1e30f), {0, 0, 0});
    CHECK(buffer.state == kBufferDone);
}

// The 3DS's curves: one table for each range of rates, and a row for each 128th of the way.
static void Curves() {
    StartVoices();
    std::vector<short> numbers(3 * 128 * 4);
    const auto set = [&](std::size_t table, std::size_t row, std::array<short, 4> values) {
        std::copy(values.begin(), values.end(), numbers.begin() + static_cast<std::ptrdiff_t>((table * 128 + row) * 4));
    };
    set(2, 0, {0, 16384, 0, 0});
    set(2, 64, {8192, 0, 0, 16384});
    set(1, 0, {0, 0, 16384, 0});
    set(1, 32, {0, 8192, 0, 0});
    set(0, 0, {16384, 0, 0, 0});
    SetSoundCurves(numbers.data());
    const Samples samples = {1000, 2000, 3000, 4000, 5000, 6000, 7000, 8000};
    const auto play = [&](float speed) {
        SoundBuffer buffer = MakeBuffer(samples);
        Voice* voice = Play(buffer);
        SetVoiceSpeed(voice, speed);
        const Samples heard = GetSide(Run(1), 0);
        GiveVoiceBack(voice);
        Run(1);
        return heard;
    };
    Compare(play(0.5f), {500, 1500, 1000, 1000 / 4.0 + 2000, 1500});
    Compare(play(1.25f), {1000, 500, 0, 0, 3500});
    Compare(play(2), {0, 1000, 2000, 3000});
    SetSoundCurves(nullptr);
    Compare(play(1), {1000, 2000, 3000});
}

// Filters

constexpr FilterNumbers kNumbers = {4096, 2048, 1024, 8192, -4096};

static void Filters() {
    StartVoices();
    const Samples impulse = {16000, 0, 0, 0, 0, 0, 0, 0};
    const auto play = [&](void (*set)(Voice* voice)) {
        SoundBuffer buffer = MakeBuffer(impulse);
        Voice* voice = Play(buffer);
        set(voice);
        const Samples heard = GetSide(Run(1), 0);
        GiveVoiceBack(voice);
        Run(1);
        return heard;
    };
    // The highest frequency of the low-pass: cos is nearly -1, so it keeps 3 - sqrt(8) of the sample before.
    const double middle = 2 - std::cos(2 * 3.14159265358979 * 16000 / kSoundRate);
    const double keeps = middle - std::sqrt(middle * middle - 1);
    CHECK(std::fabs(keeps - 0.1716) < 0.001);
    const std::vector<double> low = {16000 * (1 - keeps), 16000 * (1 - keeps) * keeps,
                                     16000 * (1 - keeps) * keeps * keeps};
    Compare(play([](Voice* voice) {
                SetVoiceLowPass(voice, 60000);
                TurnVoiceLowPass(voice, true);
            }), low);
    // 1/4, 1/8 and 1/16 of the samples, and 1/2 and -1/4 of the results
    const std::vector<double> other = {4000, 2000 + 2000, 1000 + 2000 - 1000, 1000 - 1000, -500};
    Compare(play([](Voice* voice) {
                SetVoiceFilter(voice, &kNumbers);
                TurnVoiceFilter(voice, true);
            }), other);
    // Both, one after the other
    std::vector<double> both;
    double before = 0;
    for (const double sample : other) {
        both.push_back(before = (1 - keeps) * sample + keeps * before);
    }
    Compare(play([](Voice* voice) {
                SetVoiceFilter(voice, &kNumbers);
                TurnVoiceFilter(voice, true);
                SetVoiceLowPass(voice, 16000);
                TurnVoiceLowPass(voice, true);
            }), both);
    // Off, they change nothing. One that gets louder and louder stays a sound.
    Compare(play([](Voice* voice) {
                SetVoiceLowPass(voice, 100);
                SetVoiceFilter(voice, &kNumbers);
            }), {16000, 0, 0});
    play([](Voice* voice) {
        constexpr FilterNumbers kLouder = {16384, 0, 0, 32767, 0};
        SetVoiceFilter(voice, &kLouder);
        TurnVoiceFilter(voice, true);
    });
}

// The low-pass is 3 dB quieter at its frequency, and quieter still above it.
static void LowPass() {
    StartVoices();
    const auto measure = [](double frequency) {
        Samples tone;
        for (int i = 0; i < 20 * kBlock; i++) {
            tone.push_back(static_cast<short>(10000 * std::sin(2 * 3.14159265358979 * frequency * i / kSoundRate)));
        }
        SoundBuffer buffer = MakeBuffer(tone);
        Voice* voice = Play(buffer);
        SetVoiceLowPass(voice, 2000);
        TurnVoiceLowPass(voice, true);
        const Samples heard = GetSide(Run(18), 0);
        GiveVoiceBack(voice);
        Run(1);
        double sum = 0;
        for (std::size_t i = 8 * kBlock; i < heard.size(); i++) {
            sum += heard[i] * heard[i];
        }
        return std::sqrt(2 * sum / (10 * kBlock)) / 10000;
    };
    CHECK(measure(100) > 0.99);
    CHECK(std::fabs(measure(2000) - 0.7071) < 0.01);
    CHECK(measure(8000) < 0.3);
}

// Volumes

static void Volumes() {
    StartVoices();
    const Samples loud(20000, 8000);
    SoundBuffer buffer = MakeBuffer(loud);
    Voice* voice = Play(buffer);
    // The first settings count at once, without getting louder.
    float mix[12] = {0.5f, 0.25f};
    SetVoiceMix(voice, mix);
    SetVoiceVolume(voice, 0.5f);
    Samples heard = Run(1);
    Compare(GetSide(heard, 0), std::vector<double>(kBlock, 2000));
    Compare(GetSide(heard, 1), std::vector<double>(kBlock, 1000));
    // Later ones change step by step within a block.
    SetVoiceVolume(voice, 1);
    std::vector<double> expected;
    for (int i = 1; i <= kBlock; i++) {
        expected.push_back(2000 + 2000 * i / 160.0);
    }
    expected.resize(2 * kBlock, 4000);
    Compare(GetSide(Run(2), 0), expected);
    // So does the main volume.
    SetMainVolume(0);
    expected.clear();
    for (int i = 1; i <= kBlock; i++) {
        expected.push_back(4000 * (1 - i / 160.0));
    }
    expected.resize(2 * kBlock);
    Compare(GetSide(Run(2), 0), expected);
    SetMainVolume(1);
    SetVoiceVolume(voice, INFINITY); // makes no sense
    Run(1);
    Compare(GetSide(Run(1), 0), std::vector<double>(kBlock));
}

static void Pauses() {
    StartVoices();
    const Samples samples = MakeSamples(3000);
    SoundBuffer buffer = MakeBuffer(samples);
    Voice* voice = Take();
    AddVoiceBuffer(voice, &buffer);
    Compare(GetSide(Run(1), 0), std::vector<double>(kBlock)); // paused at first
    SetVoiceState(voice, kVoicePlays);
    const Samples heard = GetSide(Run(2), 0);
    Compare(heard, {samples.begin(), samples.begin() + 2 * kBlock});
    SetVoiceState(voice, kVoicePaused);
    std::vector<double> expected;
    for (int i = 1; i <= kBlock; i++) {
        expected.push_back(heard.back() * (1 - i / 160.0));
    }
    expected.resize(5 * kBlock);
    Compare(GetSide(Run(5), 0), expected);
    CHECK(GetVoicePosition(voice) == 2 * kBlock && buffer.state == kBufferPlays);
    // It goes on with the next sample, and gets louder at first.
    SetVoiceState(voice, kVoicePlays);
    expected.clear();
    for (int i = 0; i < 2 * kBlock; i++) {
        expected.push_back(samples[static_cast<std::size_t>(2 * kBlock + i)] * std::min((i + 1) / 160.0, 1.0));
    }
    Compare(GetSide(Run(2), 0), expected);
}

// What was changed is heard with the next UpdateSound, for all voices together, also if the device takes a block
// before.
static void Together() {
    StartVoices();
    const Samples samples(1000, 1000);
    SoundBuffer buffers[2] = {MakeBuffer(samples), MakeBuffer(samples)};
    Play(buffers[0]);
    short block[kBlock * 2];
    Sound::TakeBlock(block);
    CHECK(block[0] == 0);
    Play(buffers[1]);
    Sound::TakeBlock(block);
    CHECK(block[0] == 0);
    CHECK(Run(1)[0] == 2000);
    // When the program is late, the voices go on.
    Sound::TakeBlock(block);
    CHECK(block[0] == 2000 && block[319] == 2000);
    CHECK(GetVoicePosition(GetVoice(0)) == kBlock);
    UpdateSound();
    CHECK(GetVoicePosition(GetVoice(0)) == 3 * kBlock);
}

// Output

static void Outputs() {
    StartVoices();
    CHECK(GetSoundOutput() == kStereo);
    const Samples loud(20000, 1000);
    SoundBuffer buffer = MakeBuffer(loud);
    Voice* voice = Play(buffer);
    const float mix[12] = {1, 2, 3, 4};
    SetVoiceMix(voice, mix);
    const double rear = std::sqrt(0.5);
    for (const SoundOutput output : {kStereo, kSurround}) {
        SetSoundOutput(output);
        const Samples heard = Run(1);
        Compare(GetSide(heard, 0), std::vector<double>(kBlock, 1000 + 3000 * rear));
        Compare(GetSide(heard, 1), std::vector<double>(kBlock, 2000 + 4000 * rear));
    }
    SetSoundOutput(kMono);
    const Samples heard = Run(1);
    Compare(GetSide(heard, 0), std::vector<double>(kBlock, 1500 + 3500 * rear));
    CHECK(GetSide(heard, 0) == GetSide(heard, 1));
}

// Up to three quarters of the loudest a sound stays as it is. Above that it is made quieter, and never cut off.
static void Loud() {
    StartVoices();
    Samples rising;
    for (int i = 0; i < 4 * kBlock; i++) {
        rising.push_back(static_cast<short>(i * 50 - 16000));
    }
    SoundBuffer buffer = MakeBuffer(rising);
    Voice* voice = Play(buffer);
    const float mix[12] = {3, 3};
    SetVoiceMix(voice, mix);
    const Samples heard = GetSide(Run(4), 0);
    for (std::size_t i = 0; i < heard.size(); i++) {
        const int whole = 3 * rising[i];
        CHECK(std::abs(whole) > 24576 || heard[i] == whole);
        CHECK(std::abs(heard[i]) <= std::abs(whole));
        CHECK(i == 0 || heard[i] >= heard[i - 1]);
    }
    CHECK(heard.front() == -32714 && heard[440] == 18000); // -48000: -24576 - 8192 tanh(23424 / 8192), and 6000 * 3
}

// Buses

struct Effect {
    int calls = 0;
    int first = 0;
    int factor = 1;
    static void Run(int* const* channels, int count, void* argument) {
        Effect& effect = *static_cast<Effect*>(argument);
        CHECK(count == kBlock);
        effect.calls++;
        effect.first = channels[kFrontLeft][0];
        for (int channel = 0; channel < kSoundChannelCount; channel++) {
            for (int i = 0; i < count; i++) {
                channels[channel][i] *= effect.factor;
            }
        }
    }
};

static void Buses() {
    StartVoices();
    const Samples loud(20000, 1000);
    SoundBuffer buffer = MakeBuffer(loud);
    Voice* voice = Play(buffer);
    const float mix[12] = {1, 1, 0, 0, 2, 0, 0, 0, 50, 0, 0, 0};
    SetVoiceMix(voice, mix);
    SetBusVolume(1, 0);
    Run(1);
    // Without an effect a bus is heard as it is.
    Samples heard = Run(1);
    CHECK(heard[0] == 3000 && heard[1] == 1000);
    // The program's effect gets numbers that don't fit 16 bits.
    Effect effect;
    effect.factor = -1;
    SetBusEffect(0, Effect::Run, &effect);
    Effect other;
    SetBusEffect(1, Effect::Run, &other);
    SetBusEffect(2, Effect::Run, &other); // there is none
    heard = Run(2);
    CHECK(effect.calls == 2 && effect.first == 2000 && heard[0] == -1000 && heard[1] == 1000);
    CHECK(other.calls == 2 && other.first == 50000);
    BusEffect set = nullptr;
    void* argument = nullptr;
    GetBusEffect(1, &set, &argument);
    CHECK(set == Effect::Run && argument == &other);
    SetBusVolume(0, 0.5f);
    Run(1);
    CHECK(Run(1)[0] == 0);
    // It cannot run on the device's thread. That block goes without it.
    short block[kBlock * 2];
    Sound::TakeBlock(block);
    CHECK(effect.calls == 4 && block[0] == 1000);
    SetBusEffect(0, nullptr, nullptr);
    CHECK(Run(1)[0] == 2000);
}

// One loud sample goes into the reverb. The times are in whole samples here: 10 ms are 327, 20 ms are 654.
static void Reverbs() {
    StartVoices();
    Samples impulse(1, 16000);
    SoundBuffer buffer = MakeBuffer(impulse);
    Voice* voice = Play(buffer);
    float mix[12] = {0, 0, 0, 0, 1, 0, 0, 1};
    SetVoiceMix(voice, mix);
    const unsigned delays[3] = {100, 170, 33};
    // After 1000 ms a sound is 60 dB quieter. A delay of 100 samples repeats 0.001^(100 / 32728) of it.
    ReverbSettings settings = {10, 1000, 20, 0.5f, 0, delays, 0.5f, 1, false};
    CHECK(StartReverb(0, &settings));
    const Samples heard = Run(20);
    const double first = std::pow(0.001, 100.0 / kSoundRate);
    std::vector<double> expected(1100);
    expected[327] = 8000;
    // The first repeat comes 100 samples after the start of the late part. The third delay lets -1/2 of it through at
    // once, 3/4 after 33 samples, and half as much again and again.
    const auto spread = [&](std::size_t start, double sample) {
        expected[start] -= sample / 2;
        for (std::size_t i = start + 33; i < expected.size(); i += 33) {
            expected[i] += 0.75 * sample * std::pow(0.5, static_cast<double>((i - start) / 33 - 1));
        }
    };
    const double second = std::pow(0.001, 170.0 / kSoundRate);
    for (std::size_t i = 0; 654 + 100 * (i + 1) < expected.size(); i++) {
        spread(654 + 100 * (i + 1), 16000 * std::pow(first, static_cast<double>(i)));
    }
    for (std::size_t i = 0; 654 + 170 * (i + 1) < expected.size(); i++) {
        spread(654 + 170 * (i + 1), -16000 * std::pow(second, static_cast<double>(i)));
    }
    Compare(GetSide(heard, 0), expected, 1);
    // What was sent to a rear channel comes from the same side.
    CHECK(GetSide(heard, 0) == GetSide(heard, 1));

    // With damping, half of each sample stays for the next one.
    settings.damping = 0.5f;
    CHECK(StartReverb(0, &settings));
    AddVoiceBuffer(voice, &buffer);
    const Samples damped = GetSide(Run(20), 0);
    double kept = 0;
    for (std::size_t i = 654; i < expected.size(); i++) {
        kept = 0.5 * expected[i] + 0.5 * kept;
        CHECK(std::fabs(damped[i] - kept) <= 1);
    }
    // For the low tones the same with the sign turned
    settings.dampsLow = true;
    CHECK(StartReverb(0, &settings));
    AddVoiceBuffer(voice, &buffer);
    const Samples high = GetSide(Run(20), 0);
    kept = 0;
    for (std::size_t i = 654; i < expected.size(); i++) {
        kept = -0.5 * expected[i] - 0.5 * kept;
        CHECK(std::fabs(high[i] - kept) <= 1);
    }

    StopReverbAndEcho(0);
    AddVoiceBuffer(voice, &buffer);
    CHECK(Run(1)[0] == 16000);
    // Numbers out of range are refused.
    const auto refuse = [&](auto change) {
        ReverbSettings wrong = settings;
        change(wrong);
        CHECK(!StartReverb(0, &wrong));
    };
    refuse([](ReverbSettings& wrong) { wrong.density = 1.1f; });
    refuse([](ReverbSettings& wrong) { wrong.damping = -0.1f; });
    refuse([](ReverbSettings& wrong) { wrong.earlyVolume = std::nanf(""); });
    refuse([](ReverbSettings& wrong) { wrong.earlyTime = 100000; });
    static const unsigned zero[3] = {100, 0, 100};
    refuse([](ReverbSettings& wrong) { wrong.delays = zero; });
    CHECK(!StartReverb(2, &kUsualReverb) && StartReverb(1, &kUsualReverb));
}

// 10 ms are two whole blocks. Each echo is half as loud as the one before, with the sign turned, and half of each
// sample stays for the next one.
static void Echoes() {
    StartVoices();
    const Samples impulse(1, 16000);
    SoundBuffer buffer = MakeBuffer(impulse);
    Voice* voice = Play(buffer);
    const float mix[12] = {0, 0, 0, 0, 1, 0, 1, 0};
    SetVoiceMix(voice, mix);
    EchoSettings settings = {10, 0.5f, 0.5f, true};
    CHECK(StartEcho(0, &settings));
    // Both channels of the left side: 1 + sqrt(1/2)
    const double both = 1 + std::sqrt(0.5);
    std::vector<double> expected(5 * kBlock);
    double sample = 8000 * both;
    for (std::size_t i = 0; i < 10; i++) {
        expected[320 + i] = sample;
        sample /= 2;
        // The second echo: what went in n samples ago counts 2^-(n + 1), and that for each of the i + 1 samples.
        expected[640 + i] = -0.25 * 8000 * both * static_cast<double>(i + 1) / std::pow(2, i);
    }
    const Samples heard = GetSide(Run(5), 0);
    for (std::size_t i = 0; i < expected.size(); i++) {
        CHECK(i % 320 >= 10 || std::fabs(heard[i] - expected[i]) <= 1);
    }
    // Without the rear channels, those are heard at once.
    settings.hasRear = false;
    settings.time = 0; // one block
    CHECK(StartEcho(0, &settings));
    AddVoiceBuffer(voice, &buffer);
    const Samples front = GetSide(Run(2), 0);
    CHECK(front[0] == 11314 && front[1] == 0 && front[160] == 8000 && front[161] == 4000);
    // It takes the place of a reverb, and the other way round.
    CHECK(StartReverb(0, &kUsualReverb));
    StopReverbAndEcho(0);
    SetVoiceVolume(voice, 0.5f);
    Run(1);
    AddVoiceBuffer(voice, &buffer);
    CHECK(Run(1)[0] == 13657);
    settings.repeats = 1.5f;
    CHECK(!StartEcho(0, &settings) && !StartEcho(-1, &settings));
}

// The usual reverb gets quieter by 60 dB in 4 seconds.
static void Decay() {
    StartVoices();
    const Samples noise = MakeSamples(kSoundRate / 4);
    SoundBuffer buffer = MakeBuffer(noise);
    Voice* voice = Play(buffer);
    const float mix[12] = {0, 0, 0, 0, 1, 1};
    SetVoiceMix(voice, mix);
    CHECK(StartReverb(0, &kUsualReverb));
    const auto measure = [] {
        double sum = 0;
        for (const short sample : Run(40)) {
            sum += static_cast<double>(sample) * sample;
        }
        return std::sqrt(sum / (40 * 2 * kBlock));
    };
    Run(100);
    const double start = measure();
    CHECK(start > 500);
    Run(2 * kSoundRate / kBlock - 40);
    const double later = measure();
    // 30 dB in 2 seconds are a factor of 31.6.
    CHECK(start / later > 25 && start / later < 40);
}

// Frames

static std::atomic<int> frames;

static void RunFrames(void*) {
    StartVoices();
    // Without a device the clock takes the blocks: 204.55 a second. Eight are made ahead.
    const Nanoseconds start = GetTime();
    int count = 0;
    while (GetTime() - start < 500'000'000) {
        WaitForSoundFrame();
        UpdateSound();
        count++;
    }
    frames = count;
}

static void Clock() {
    CHECK(RunProgram(RunFrames, nullptr, 30, nullptr) == 0);
    CHECK(frames >= 102 + 7 && frames <= 102 + 10);
}

// With a device, the thread for sound makes as many blocks as are taken, and all of what it plays is heard.
static void RunDevice(void*) {
    StartVoices();
    static const Samples tone(100000, 5000);
    static SoundBuffer buffer = MakeBuffer(tone, true);
    Play(buffer);
    CHECK(OpenSound());
    const unsigned long long before = GetSoundBlockCount();
    int count = 0;
    while (GetSoundBlockCount() - before < 100) {
        WaitForSoundFrame();
        UpdateSound();
        count++;
    }
    frames = count;
}

static void Device() {
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    CHECK(RunProgram(RunDevice, nullptr, 30, nullptr) == 0);
    CloseSound();
    StopVoices();
    StopVoices(); // changes nothing
    CHECK(frames >= 50 && frames <= 130);
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"priorities", Priorities}, {"taken", Taken}, {"formats", Formats}, {"queues", Queues},
                              {"repeats", Repeats}, {"rates", Rates}, {"curves", Curves}, {"filters", Filters},
                              {"low_pass", LowPass}, {"volumes", Volumes}, {"pauses", Pauses}, {"together", Together},
                              {"outputs", Outputs}, {"loud", Loud}, {"buses", Buses}, {"reverbs", Reverbs},
                              {"echoes", Echoes}, {"decay", Decay}, {"clock", Clock}, {"device", Device}};
    return RunCase(cases, argc, argv);
}
