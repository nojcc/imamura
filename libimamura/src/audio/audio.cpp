#include "imamura/audio.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <mutex>

#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_init.h>

#include "audio/stream.h"

namespace Imamura {
namespace {

constexpr int kBlockSamples = kSoundBlockLength * 2;
constexpr double kToneFrequency = 440;
constexpr double kToneLevel = 3000;                              // of 32767
constexpr double kToneStep = kToneLevel / (4 * kSoundBlockLength); // how fast it fades, which avoids clicks

constexpr SDL_AudioSpec kFormat{SDL_AUDIO_S16, 2, kSoundRate};

SDL_AudioDeviceID device = 0;
SDL_AudioStream* stream = nullptr;
std::atomic<bool> isOpen{false}; // the same for other threads

// Held while the source runs. It is never destroyed, because a program may end while the sound still plays.
std::mutex& mutex = *new std::mutex;
SoundSource source = nullptr;
void* sourceArgument = nullptr;

std::atomic<bool> hasTone{false};
std::atomic<unsigned long long> blockCount{0};

// Used by the thread that makes the blocks only.
double tonePhase = 0;
double toneLevel = 0;

void AddTone(short* samples) {
    const double wanted = hasTone ? kToneLevel : 0;
    if (toneLevel == 0 && wanted == 0) {
        tonePhase = 0;
        return;
    }
    constexpr double kTurn = 2 * 3.14159265358979;
    for (int i = 0; i < kBlockSamples; i += 2) {
        toneLevel += std::clamp(wanted - toneLevel, -kToneStep, kToneStep);
        const int tone = static_cast<int>(std::lround(std::sin(tonePhase) * toneLevel));
        tonePhase = std::fmod(tonePhase + kTurn * kToneFrequency / kSoundRate, kTurn);
        for (int channel = 0; channel < 2; channel++) {
            samples[i + channel] = static_cast<short>(std::clamp(samples[i + channel] + tone, -32768, 32767));
        }
    }
}

void SDLCALL MakeBlocks(void*, SDL_AudioStream* output, int bytesNeeded, int) {
    for (int bytes = 0; bytes < bytesNeeded; bytes += kBlockSamples * static_cast<int>(sizeof(short))) {
        short samples[kBlockSamples] = {};
        {
            std::lock_guard lock(mutex);
            if (source) {
                source(samples, sourceArgument);
            }
        }
        AddTone(samples);
        SDL_PutAudioStreamData(output, samples, sizeof(samples));
        blockCount++;
    }
}

} // namespace

SDL_AudioStream* Audio::CreateStream() {
    SDL_AudioStream* created = SDL_CreateAudioStream(&kFormat, &kFormat);
    if (created) {
        SDL_SetAudioStreamGetCallback(created, MakeBlocks, nullptr);
    }
    return created;
}

bool Audio::IsOpen() {
    return isOpen;
}

bool OpenSound() {
    if (stream) {
        return true;
    }
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        std::fprintf(stderr, "Sound could not be used: %s\n", SDL_GetError());
        return false;
    }
    device = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &kFormat);
    stream = device ? Audio::CreateStream() : nullptr;
    if (!stream || !SDL_BindAudioStream(device, stream)) {
        std::fprintf(stderr, "Sound could not be played: %s\n", SDL_GetError());
        CloseSound();
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return false;
    }
    isOpen = true;
    return true;
}

void CloseSound() {
    isOpen = false;
    const bool wasOpen = stream && SDL_GetAudioStreamDevice(stream);
    SDL_DestroyAudioStream(stream);
    SDL_CloseAudioDevice(device);
    stream = nullptr;
    device = 0;
    if (wasOpen) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
}

void SetSoundSource(SoundSource newSource, void* argument) {
    std::lock_guard lock(mutex);
    source = newSource;
    sourceArgument = argument;
}

void PlayTestTone(bool isOn) {
    hasTone = isOn;
}

unsigned long long GetSoundBlockCount() {
    return blockCount;
}

} // namespace Imamura
