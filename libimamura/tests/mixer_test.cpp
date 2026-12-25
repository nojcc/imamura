#include "audio/mixer.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include "test.h"

using namespace Imamura;
using namespace Imamura::Sound;

struct Block {
    std::unique_ptr<Mix[]> mixes = std::make_unique<Mix[]>(kMixCount);
    std::unique_ptr<Mix[]> shared = std::make_unique<Mix[]>(kBusCount);
    short samples[kSoundBlockLength * 2] = {};

    void Play(const Mixer& mixer) { mixer.Play(mixes.get(), shared.get(), samples); }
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

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"volumes", Volumes}, {"buses", Buses},       {"rear", Rear},
        {"mono", Mono},       {"clipping", Clipping}, {"many", Many},
    };
    return RunCase(cases, argc, argv);
}
