#include "audio/voice.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "imamura/commands.h"

namespace Imamura::Sound {

void Voice::SetFormat(Encoding newEncoding, int newChannels) {
    encoding = newEncoding;
    channels = newChannels;
    if (bytes) {
        Find();
    }
}

void Voice::SetCoefficients(const short* numbers) {
    std::copy_n(numbers, 16, coefficients);
}

void Voice::SetInterpolation(Interpolation kind, const Curve* newCurve) {
    interpolation = kind;
    curve = newCurve;
}

void Voice::SetVolumes(int mix, const float* newVolumes) {
    for (int i = 0; i < kChannelCount; i++) {
        // Written so that a volume that is not a number becomes 0.
        const float volume = newVolumes[i] > 0 ? newVolumes[i] * 32768 : 0;
        volumes[mix][i] = static_cast<unsigned short>(std::min(volume, 65535.0f));
    }
}

void Voice::ChooseFilters(bool newHasLowPass, bool newHasTwoPole) {
    hasLowPass = newHasLowPass;
    hasTwoPole = newHasTwoPole;
}

void Voice::Start(const Buffer& buffer, std::optional<unsigned> newPosition, bool newFadesIn) {
    std::ranges::fill(queue, std::nullopt);
    resampler.Reset();
    position = newPosition.value_or(position);
    fadesIn = newFadesIn;
    isFromQueue = false;
    Open(buffer);
    if (encoding == Encoding::kAdpcm) {
        UseState(buffer.state.value_or(adpcm));
    }
}

void Voice::ClearQueue() {
    std::ranges::fill(queue, std::nullopt);
    nextPlace = 0;
}

void Voice::ChangeBuffer(unsigned short changedId, unsigned length, bool loops) {
    if (bytes && changedId == id) {
        current.length = length;
        current.loops = loops;
        Find();
    }
}

void Voice::Reset() {
    isOn = wasOn = false;
    ClearQueue();
    id = lastId = 0;
    resampler.Reset();
}

void Voice::Open(const Buffer& buffer) {
    current = buffer;
    id = buffer.id;
    Find();
}

// Finds the samples of the current buffer. All of them have to be in memory.
void Voice::Find() {
    const unsigned address = current.address & ~3u;
    const unsigned long long size = GetEncodedSize(encoding, channels, current.length);
    bytes = size <= kMainMemorySize
                ? static_cast<const unsigned char*>(GetGraphicsMemory(address, static_cast<unsigned>(size)))
                : nullptr;
    if (!bytes && current.length) {
        std::fprintf(stderr, "a sound of %u samples at 0x%08X is not in memory, so it is left out\n", current.length,
                     current.address);
    }
}

void Voice::UseState(const AdpcmState& state) {
    adpcm = state;
    resampler.Replace(state.last, state.beforeLast);
}

// Begins the loop or the next buffer. False when there is neither.
bool Voice::GoOn() {
    if (bytes && current.length && current.loops) {
        position = 0;
        // A buffer of the queue that came without a state loops with the one it has.
        if (encoding == Encoding::kAdpcm && (current.state || !isFromQueue)) {
            UseState(current.state.value_or(AdpcmState{}));
        }
        return true;
    }
    std::optional<Buffer>& next = queue[nextPlace];
    if (!next) {
        return false;
    }
    position = 0;
    isFromQueue = true;
    hasNewId = true;
    Open(*next);
    if (encoding == Encoding::kAdpcm && next->state) {
        UseState(*next->state);
    }
    next.reset();
    nextPlace = (nextPlace + 1) % kQueueLength;
    return true;
}

Sample Voice::Read() {
    while (!bytes || position >= current.length) {
        if (!GoOn()) {
            return {};
        }
    }
    if (encoding == Encoding::kAdpcm) {
        const short sample = ReadAdpcm(coefficients, bytes, position++, adpcm);
        return {sample, sample};
    }
    return ReadPcm(encoding, channels, bytes, position++);
}

void Voice::AddTo(Mix& mix, const Sample* samples, const unsigned short* from, const unsigned short* to) const {
    for (int channel = 0; channel < kChannelCount; channel++) {
        if (!from[channel] && !to[channel]) {
            continue;
        }
        // The volume moves by 409/65536 of the change with every sample, which is nearly all of it after 160. The chip
        // keeps the change in 16 bits, so one of 1.0 or more goes the other way round.
        const unsigned change = static_cast<unsigned>(static_cast<short>(to[channel] - from[channel]) * 409);
        unsigned volume = static_cast<unsigned>(from[channel]) << 16;
        const bool isLeft = channel == kFrontLeft || channel == kRearLeft;
        for (int i = 0; i < kSoundBlockLength; i++) {
            const long long sample = isLeft ? samples[i].left : samples[i].right;
            mix.channels[channel][i] += static_cast<int>(sample * (volume >> 16) >> 15);
            volume += change;
        }
    }
}

void Voice::Play(Mix* mixes) {
    if (!isOn) {
        return;
    }
    Sample samples[kSoundBlockLength] = {};
    if (step) {
        for (Sample& sample : samples) {
            sample = resampler.Next(step, interpolation, curve, [this] { return Read(); });
            if (hasTwoPole) {
                sample = twoPole.Apply(sample);
            }
            if (hasLowPass) {
                sample = lowPass.Apply(sample);
            }
        }
    }
    for (int mix = 0; mix < kMixCount; mix++) {
        AddTo(mixes[mix], samples, playedVolumes[mix], volumes[mix]);
    }
    std::memcpy(playedVolumes, volumes, sizeof(volumes));
}

VoiceStatus Voice::Finish() {
    if (isOn && (!bytes || position >= current.length) && !GoOn()) {
        isOn = false;
        hasNewId = true;
        lastId = id;
        id = 0;
    }
    if (isOn && !wasOn && !fadesIn) {
        std::memcpy(playedVolumes, volumes, sizeof(volumes));
    }
    wasOn = isOn;
    const VoiceStatus status = {isOn, hasNewId, position, id, lastId};
    hasNewId = false;
    return status;
}

} // namespace Imamura::Sound
