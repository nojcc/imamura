#include "audio/mixer.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <memory>
#include <vector>

#include "test.h"

using namespace Imamura;
using namespace Imamura::Sound;

struct Block {
    std::unique_ptr<Mix[]> mixes = std::make_unique<Mix[]>(kMixCount);
    std::unique_ptr<Mix[]> shared = std::make_unique<Mix[]>(kBusCount);
    short samples[kSoundBlockLength * 2] = {};

    void Play(Mixer& mixer) { mixer.Play(mixes.get(), shared.get(), samples); }
    bool Is(int left, int right) const {
        for (int i = 0; i < kSoundBlockLength; i++) {
            if (samples[i * 2] != left || samples[i * 2 + 1] != right) {
                return false;
            }
        }
        return true;
    }
};

static void Fill(Mix& mix, int frontLeft, int frontRight, int rearLeft, int rearRight) {
    const int values[] = {frontLeft, frontRight, rearLeft, rearRight};
    for (int channel = 0; channel < kChannelCount; channel++) {
        std::fill_n(mix.channels[channel], kSoundBlockLength, values[channel]);
    }
}

static void Volumes() {
    Mixer mixer;
    Block block;
    Fill(block.mixes[0], 1000, -2000, 0, 0);
    block.Play(mixer);
    CHECK(block.Is(0, 0)); // silent until it is told otherwise
    mixer.SetVolume(0.5f);
    block.Play(mixer);
    CHECK(block.Is(500, -1000));
    mixer.SetVolume(4); // the most is just below 1
    block.Play(mixer);
    CHECK(block.Is(999, -2000));
    mixer.SetVolume(-1);
    block.Play(mixer);
    CHECK(block.Is(0, 0));
}

static void Buses() {
    Mixer mixer;
    mixer.SetVolume(0.5f);
    Block block;
    Fill(block.mixes[1], 100, 200, 300, 400);
    Fill(block.mixes[2], 10, 20, 30, 40);
    Fill(block.shared[0], 4000, 6000, 0, 0);
    Fill(block.shared[1], 800, 400, 0, 0);
    mixer.SetReturnVolume(0, 0.5f);
    mixer.SetReturnVolume(1, 0.25f);
    block.Play(mixer);
    CHECK(block.Is(0, 0)); // both are off, but the program still gets what was sent
    CHECK(block.shared[0].channels[3][159] == 400 && block.shared[1].channels[0][0] == 10);
    Fill(block.shared[0], 4000, 6000, 0, 0);
    Fill(block.shared[1], 800, 400, 0, 0);
    mixer.TurnBus(0, true);
    block.Play(mixer);
    CHECK(block.Is(1000, 1500) && block.shared[0].channels[1][5] == 200);
    Fill(block.shared[0], 4000, 6000, 0, 0);
    Fill(block.shared[1], 800, 400, 0, 0);
    mixer.TurnBus(1, true);
    block.Play(mixer);
    CHECK(block.Is(1100, 1550) && block.shared[1].channels[2][5] == 30);
}

static void Rear() {
    Mixer mixer;
    mixer.SetVolume(0.5f);
    Block block;
    Fill(block.mixes[0], 1000, 2000, 400, 800);
    const auto plays = [&](unsigned short volume, int left, int right) {
        mixer.SetRearVolume(volume);
        block.Play(mixer);
        return block.Is(left, right);
    };
    CHECK(plays(0, 500, 1000) && plays(0x4000, 600, 1200) && plays(0x8000, 700, 1400) && plays(0xC000, 400, 800));
}

static void Mono() {
    Mixer mixer;
    mixer.SetVolume(0.5f);
    mixer.SetMono(true);
    Block block;
    Fill(block.mixes[0], 1000, 3000, 0, 0);
    block.Play(mixer);
    CHECK(block.Is(1000, 1000));
}

static void Clipping() {
    Mixer mixer;
    mixer.SetVolume(0.5f);
    Block block;
    const auto plays = [&](int left, int right, int playedLeft, int playedRight) {
        Fill(block.mixes[0], left * 2, right * 2, 0, 0);
        block.Play(mixer);
        return std::abs(block.samples[0] - playedLeft) <= 1 && std::abs(block.samples[1] - playedRight) <= 1;
    };
    CHECK(plays(32767, -32768, 32767, -32768) && plays(100000, -100000, 32767, -32768));
    CHECK(plays(0x900000, 0, -32768, 0)); // more than 24 bits
    mixer.SetSoftClipping(true);
    // Nearly the same when quiet, but rounded down; 1.5 * 2/3 - 0.5 * (2/3)^3 = 0.85 at the top; full at one and a
    // half times that
    CHECK(plays(1000, -1000, 998, -999) && plays(32768, -32768, 27913, -27913));
    CHECK(plays(49152, -49152, 32767, -32768) && plays(0x900000, -0x900000, 32767, -32768));
}

// 24 voices at their loudest, each four times over
static void Many() {
    Mixer mixer;
    mixer.SetVolume(1);
    mixer.SetSoftClipping(true);
    mixer.SetRearVolume(0x8000);
    mixer.SetReturnVolume(0, 1);
    mixer.TurnBus(0, true);
    Block block;
    Fill(block.mixes[0], 24 * 65535, -24 * 65536, 24 * 65535, -24 * 65536);
    Fill(block.shared[0], 2147483647, -2147483647 - 1, 0, 0);
    block.Play(mixer);
    CHECK(block.Is(32767, -32768) || block.Is(32766, -32768));
}

// Plays a single sample of 12800 and gives what is heard of it, on the first channel.
static std::vector<int> Echo(Reverb& reverb, int blocks) {
    std::vector<int> heard;
    auto mix = std::make_unique<Mix>();
    for (int block = 0; block < blocks; block++) {
        *mix = {};
        mix->channels[0][5] = block == 0 ? 12800 : 0;
        reverb.Apply(*mix);
        heard.insert(heard.end(), mix->channels[0], mix->channels[0] + kSoundBlockLength);
    }
    return heard;
}

// Everything but the sixth sample of a block is silent, and that one is as expected, for each block.
static bool IsHeard(const std::vector<int>& heard, std::initializer_list<int> expected) {
    for (std::size_t i = 0; i < heard.size(); i++) {
        const int wanted = i % kSoundBlockLength == 5 ? expected.begin()[i / kSoundBlockLength] : 0;
        if (heard[i] != wanted) {
            std::fprintf(stderr, "sample %zu is %d\n", i, heard[i]);
            return false;
        }
    }
    return heard.size() == expected.size() * kSoundBlockLength;
}

// 128 is 1. Loops of 2 and 3 blocks and nothing else after the first delay of 1
static Reverb::Settings GetSettings() {
    return {1, 1, 1, {2, 3}, 1, 0, 128, 0, {0, 0}, 128, 0};
}

static void Echoes() {
    Reverb reverb;
    Reverb::Settings settings = GetSettings();
    settings.earlyLength = 2;
    settings.earlyVolume = 64;
    reverb.Set(settings);
    CHECK(IsHeard(Echo(reverb, 3), {12800, 0, 0})); // off
    reverb.Turn(true);
    // The early one after 2, then 1 + 2 + 1 and 1 + 3 + 1, which is the other way round
    CHECK(IsHeard(Echo(reverb, 7), {0, 0, 6400, 0, 12800, -12800, 0}));
    settings.lateVolume = 32;
    settings.lateLength = 0; // the same as 1
    reverb.Set(settings);
    CHECK(IsHeard(Echo(reverb, 7), {0, 0, 6400, 0, 3200, -3200, 0}));
    // The delay that spreads the echoes, by a half: -1/2 at once, then 3/4, 3/8 and so on
    settings = GetSettings();
    settings.loopLengths[1] = 100;
    settings.spread = 64;
    reverb.Set(settings);
    CHECK(IsHeard(Echo(reverb, 7), {0, 0, 0, -6400, 9600, 4800, 2400}));
}

static void Loops() {
    Reverb reverb;
    reverb.Turn(true);
    Reverb::Settings settings = GetSettings();
    settings.loopVolumes[0] = 64;
    settings.loopVolumes[1] = 32;
    reverb.Set(settings);
    // Every 2 blocks half of it, and every 3 a quarter, taken away
    CHECK(IsHeard(Echo(reverb, 12), {0, 0, 0, 0, 12800, -12800, 6400, 0, 3200 - 3200, 0, 1600, -800}));
}

static void ReverbLowPass() {
    Reverb reverb;
    reverb.Turn(true);
    Reverb::Settings settings = GetSettings();
    settings.lowPassInput = 64;
    settings.lowPassLast = 64;
    reverb.Set(settings);
    std::vector<int> heard = Echo(reverb, 5);
    CHECK(heard[4 * 160 + 4] == 0 && heard[4 * 160 + 5] == 6400 && heard[4 * 160 + 6] == 3200);
    CHECK(heard[4 * 160 + 12] == 50 && heard[4 * 160 + 13] == 25 && heard[4 * 160 + 14] == 13); // rounded
}

static void ReverbSettings() {
    Reverb reverb;
    reverb.Turn(true);
    reverb.Set(GetSettings());
    Echo(reverb, 2);
    // Off and on again goes on where it was. New settings begin with silence, but only if they are possible.
    reverb.Turn(false);
    auto mix = std::make_unique<Mix>();
    mix->channels[0][5] = 77;
    reverb.Apply(*mix);
    CHECK(mix->channels[0][5] == 77);
    reverb.Turn(true);
    Reverb::Settings wrong = GetSettings();
    wrong.channels = 5;
    reverb.Set(wrong);
    for (int block = 0; block < 3; block++) {
        *mix = {};
        reverb.Apply(*mix);
    }
    CHECK(mix->channels[0][5] == 12800);
    reverb.Set(GetSettings());
    for (int block = 0; block < 4; block++) {
        *mix = {};
        reverb.Apply(*mix);
        CHECK(mix->channels[0][5] == 0);
    }
    // Each channel has its own delays, and those that are not named stay as they are.
    Reverb::Settings two = GetSettings();
    two.channels = 2;
    reverb.Set(two);
    for (int block = 0; block < 5; block++) {
        *mix = {};
        if (block == 0) {
            mix->channels[1][7] = 1000;
        }
        mix->channels[2][7] = 500;
        reverb.Apply(*mix);
        CHECK(mix->channels[2][7] == 500 && mix->channels[0][7] == 0);
        CHECK(mix->channels[1][7] == (block == 4 ? 1000 : 0));
    }
    // A reverb that grows without end comes round, and does not stop the program.
    Reverb::Settings loud = GetSettings();
    loud.loopVolumes[0] = 32767;
    loud.loopVolumes[1] = -32768;
    loud.lowPassLast = loud.lowPassInput = loud.lateVolume = loud.earlyVolume = 32767;
    reverb.Set(loud);
    Echo(reverb, 50);
    // New settings also empty the filter, and shorter delays begin at their start.
    Reverb::Settings shorter = GetSettings();
    shorter.lowPassLast = 127;
    reverb.Set(shorter);
    CHECK(IsHeard(Echo(reverb, 2), {0, 0}));
    // Rounded to the nearest: 64/128 is 1, and 63/128 is 0.
    shorter = GetSettings();
    shorter.lateVolume = 0;
    shorter.earlyVolume = 1;
    reverb.Set(shorter);
    *mix = {};
    mix->channels[0][0] = 64;
    mix->channels[0][1] = 63;
    reverb.Apply(*mix);
    reverb.Apply(*mix);
    CHECK(mix->channels[0][0] == 1 && mix->channels[0][1] == 0);
    // The longest there can be
    shorter.earlyVolume = 128;
    shorter.earlyLength = 65535;
    reverb.Set(shorter);
    const std::vector<int> heard = Echo(reverb, 2049);
    CHECK(std::count(heard.begin(), heard.end(), 0) == 2049 * 160 - 1 && heard[2048 * 160 + 5] == 12800);
    reverb.Set(GetSettings());
    CHECK(IsHeard(Echo(reverb, 7), {0, 0, 0, 0, 12800, -12800, 0}));
}

static void ReverbBuses() {
    Mixer mixer;
    mixer.SetVolume(0.5f);
    mixer.SetReturnVolume(1, 0.5f);
    Reverb::Settings settings = GetSettings();
    settings.earlyVolume = 128;
    settings.lateVolume = 0;
    mixer.GetReverb(1).Set(settings);
    mixer.GetReverb(1).Turn(true);
    Block block;
    // Without the program: what is heard is also what it finds in the shared memory.
    Fill(block.mixes[2], 4000, 800, 0, 0);
    Fill(block.shared[1], 9, 9, 9, 9);
    block.Play(mixer);
    CHECK(block.Is(0, 200) && block.shared[1].channels[0][3] == 0 && block.shared[1].channels[1][3] == 400);
    block.Play(mixer);
    CHECK(block.Is(1000, 200) && block.shared[1].channels[0][3] == 2000);
    mixer.SetReturnVolume(1, 0);
    block.Play(mixer);
    CHECK(block.Is(0, 0) && block.shared[1].channels[0][3] == 4000);
    // After the program's effect
    mixer.SetReturnVolume(1, 0.5f);
    mixer.GetReverb(1).Set(settings);
    mixer.TurnBus(1, true);
    Fill(block.shared[1], 400, 0, 0, 0);
    block.Play(mixer);
    CHECK(block.Is(0, 0) && block.shared[1].channels[0][3] == 4000);
    block.Play(mixer);
    CHECK(block.Is(100, 200));
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"volumes", Volumes}, {"buses", Buses},       {"rear", Rear},
        {"mono", Mono},       {"clipping", Clipping}, {"many", Many},
        {"echoes", Echoes},   {"loops", Loops},       {"low_pass", ReverbLowPass},
        {"reverb_settings", ReverbSettings},        {"reverb_buses", ReverbBuses},
    };
    return RunCase(cases, argc, argv);
}
