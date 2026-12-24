// Reads the blocks as they are made, and plays to SDL's driver that writes a file in place of a device.
#include "imamura/audio.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "audio/stream.h"
#include "test.h"

using namespace Imamura;

typedef std::vector<short> Samples;

static std::string path;
static int fileRate; // SDL converts to the rate of the device

static void Open(const char* name) {
    path = std::string("audio_test_") + name + ".raw";
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "disk");
    SDL_SetHint(SDL_HINT_AUDIO_DISK_OUTPUT_FILE, path.c_str());
    SDL_SetHint(SDL_HINT_AUDIO_FORMAT, "S16");
    CHECK(OpenSound());
    SDL_AudioSpec format;
    CHECK(SDL_GetAudioDeviceFormat(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &format, nullptr));
    CHECK(format.channels == 2);
    fileRate = format.freq;
}

static void WaitForBlocks(unsigned long long count) {
    const unsigned long long end = GetSoundBlockCount() + count;
    while (GetSoundBlockCount() < end) {
        SDL_Delay(1);
    }
}

// Ends the sound and returns what was played.
static Samples Close() {
    CloseSound();
    size_t size = 0;
    void* data = SDL_LoadFile(path.c_str(), &size);
    CHECK(data && size > 0 && size % 4 == 0);
    const Samples samples(static_cast<short*>(data), static_cast<short*>(data) + size / 2);
    SDL_free(data);
    CHECK(SDL_RemovePath(path.c_str()));
    return samples;
}

// Counts the samples up on the left and down on the right.
static void Count(short* samples, void* argument) {
    int* next = static_cast<int*>(argument);
    for (int i = 0; i < kSoundBlockLength; i++, ++*next) {
        samples[2 * i] = static_cast<short>(*next % 30000 + 1);
        samples[2 * i + 1] = static_cast<short>(-(*next % 30000 + 1));
    }
}

// Takes sound from the stream itself, in pieces of different lengths.
static Samples Take(int count) {
    SDL_AudioStream* stream = Audio::CreateStream();
    CHECK(stream);
    Samples samples(static_cast<size_t>(count) * 2);
    int taken = 0;
    for (int length = 1; taken < count; length = length * 3 % 1021) {
        length = std::min(length, count - taken);
        CHECK(SDL_GetAudioStreamData(stream, &samples[static_cast<size_t>(taken) * 2], length * 4) == length * 4);
        taken += length;
    }
    SDL_DestroyAudioStream(stream);
    return samples;
}

static void Blocks() {
    // Everything the source makes is played once and in order, and no more blocks are made than needed.
    int next = 0;
    SetSoundSource(Count, &next);
    const int count = 50000;
    const Samples samples = Take(count);
    CHECK(next >= count && next <= count + 2 * kSoundBlockLength && next % kSoundBlockLength == 0);
    CHECK(GetSoundBlockCount() * kSoundBlockLength == static_cast<unsigned long long>(next));
    for (int i = 0; i < count; i++) {
        CHECK(samples[2 * i] == i % 30000 + 1 && samples[2 * i + 1] == -(i % 30000 + 1));
    }
}

static void Silence() {
    Open("silence");
    WaitForBlocks(50);
    for (short sample : Close()) {
        CHECK(sample == 0);
    }
}

static void Tone() {
    PlayTestTone(true);
    Open("tone");
    WaitForBlocks(220);
    PlayTestTone(false);
    WaitForBlocks(60);
    const Samples samples = Close();
    int highest = 0;
    int rises = 0;
    int firstRise = 0;
    int lastRise = 0;
    for (int i = 0; i < static_cast<int>(samples.size() / 2); i++) {
        CHECK(samples[2 * i] == samples[2 * i + 1]);
        highest = std::max(highest, std::abs(samples[2 * i]));
        if (i > 0) {
            CHECK(std::abs(samples[2 * i] - samples[2 * i - 2]) < 300); // no clicks
            // Up to where the tone is still at its full level.
            if (rises < 250 && samples[2 * i - 2] < 0 && samples[2 * i] >= 0) {
                rises++;
                firstRise = firstRise ? firstRise : i;
                lastRise = i;
            }
        }
    }
    if (highest < 2900 || highest > 3030) { // 3000, give or take what the change of rate does
        std::fprintf(stderr, "the highest is %d\n", highest);
        CHECK(false);
    }
    CHECK(rises == 250);
    CHECK(std::fabs((rises - 1) * static_cast<double>(fileRate) / (lastRise - firstRise) - 440) < 0.1);
    CHECK(samples.back() == 0);
}

static void Loud(short* samples, void*) {
    std::fill_n(samples, kSoundBlockLength * 2, static_cast<short>(32000));
}

static void Limit() {
    // The tone on top of a loud sound stops at the highest value and does not wrap around.
    SetSoundSource(Loud, nullptr);
    PlayTestTone(true);
    short highest = 0;
    for (short sample : Take(5000)) {
        CHECK(sample >= 32000 - 3000);
        highest = std::max(highest, sample);
    }
    CHECK(highest == 32767);
}

static void Mark(short*, void* argument) {
    CHECK(*static_cast<std::atomic<bool>*>(argument));
}

static void Replace() {
    // A source is never used once another has taken its place.
    Open("replace");
    for (int i = 0; i < 200; i++) {
        std::atomic<bool> isValid{true};
        SetSoundSource(Mark, &isValid);
        SDL_DelayNS(100000);
        SetSoundSource(nullptr, nullptr);
        isValid = false;
    }
    Close();
}

static void Rate() {
    // SDL's silent device takes sound about as fast as a real one. The limits leave room for a busy machine.
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    CHECK(OpenSound());
    WaitForBlocks(1);
    const Uint64 start = SDL_GetTicksNS();
    const unsigned long long first = GetSoundBlockCount();
    SDL_Delay(1000);
    const double seconds = static_cast<double>(SDL_GetTicksNS() - start) / 1e9;
    const double rate = static_cast<double>(GetSoundBlockCount() - first) * kSoundBlockLength / seconds;
    CHECK(rate > kSoundRate * 0.5 && rate < kSoundRate * 1.2);
    CloseSound();
    const unsigned long long count = GetSoundBlockCount();
    SDL_Delay(50);
    CHECK(GetSoundBlockCount() == count);
    CHECK(OpenSound());
    WaitForBlocks(1);
}

static void Missing() {
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "none such");
    CHECK(!OpenSound());
    CloseSound();
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    CHECK(OpenSound());
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"blocks", Blocks}, {"silence", Silence}, {"tone", Tone},      {"limit", Limit},
                              {"replace", Replace}, {"rate", Rate},     {"missing", Missing}};
    return RunCase(cases, argc, argv);
}
