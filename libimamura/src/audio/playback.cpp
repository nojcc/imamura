#include "audio/playback.h"

#include <algorithm>
#include <cmath>

namespace Imamura::Sound {
namespace {

// More than any sound of a game needs.
constexpr double kFastest = 64;

Encoding GetEncoding(SampleFormat format) {
    return format == kPcm8 ? Encoding::kPcm8 : format == kPcm16 ? Encoding::kPcm16 : Encoding::kAdpcm;
}

double GetStep(const VoiceSettings& settings) {
    const double step = static_cast<double>(settings.rate) * settings.speed / kSoundRate;
    return std::isfinite(step) ? std::clamp(step, 0.0, kFastest) : 0;
}

// From 0 to 1 within a block, where the last sample has reached the end.
float GetPart(int sample) {
    return static_cast<float>(sample + 1) / kSoundBlockLength;
}

} // namespace

QueuedBuffer::QueuedBuffer(SoundBuffer* buffer)
    : buffer(buffer), samples(static_cast<const unsigned char*>(buffer->samples)), length(buffer->length),
      loops(buffer->loops), hasHistory(buffer->history != nullptr) {
    if (buffer->history) {
        history = {buffer->history->last, buffer->history->beforeLast};
    }
}

void Playback::SetSettings(const VoiceSettings& newSettings, bool newPlays) {
    settings = newSettings;
    if (plays && !newPlays) {
        FadeOut();
    } else if (!plays && newPlays) {
        for (std::size_t i = 0; i < volumes.size(); i++) {
            volumes[i] = isFresh ? settings.mix[i] * settings.volume : 0;
        }
    }
    plays = newPlays;
}

void Playback::Add(const QueuedBuffer& buffer) {
    queue.push_back(buffer);
    queue.back().number = ++added;
}

void Playback::Clear() {
    FadeOut();
    for (const QueuedBuffer& queued : queue) {
        done.push_back(queued.buffer);
    }
    queue.clear();
    reading = 0;
    readPosition = 0;
    adpcm = {};
    window = {};
    place = 0;
    filters[0] = filters[1] = {};
    plays = false; // until the next settings
    isFresh = true;
}

void Playback::UpdateStates() {
    for (SoundBuffer* buffer : done) {
        buffer->state = kBufferDone;
    }
    done.clear();
    if (window[1].isThere) {
        queue.front().buffer->state = kBufferPlays;
    }
}

void Playback::FadeOut() {
    for (std::size_t i = 0; i < tail.size(); i++) {
        tail[i] += last[i];
        last[i] = 0;
    }
}

// The next sample of the buffers, or one that is not there.
Playback::Entry Playback::Read() {
    while (reading < queue.size()) {
        const QueuedBuffer& queued = queue[reading];
        if (readPosition == queued.length) {
            readPosition = 0;
            if (!queued.loops) {
                reading++;
                continue;
            }
        }
        if (readPosition == 0 && queued.hasHistory) {
            adpcm = queued.history;
        }
        Entry entry;
        entry.isThere = true;
        entry.position = readPosition;
        entry.number = queued.number;
        if (settings.format == kAdpcm) {
            entry.sides.fill(ReadAdpcm(settings.coefficients.data(), queued.samples, readPosition, adpcm));
        } else {
            const Sample sample =
                ReadPcm(GetEncoding(settings.format), settings.channelCount, queued.samples, readPosition);
            entry.sides = {static_cast<float>(sample.left), static_cast<float>(sample.right)};
        }
        readPosition++;
        return entry;
    }
    return {};
}

// Reads what was not there the last time.
void Playback::Fill() {
    for (std::size_t i = 1; i < window.size(); i++) {
        if (!window[i].isThere) {
            window[i] = Read();
        }
    }
}

void Playback::Step(unsigned count) {
    for (; count > 0 && window[1].isThere; count--) {
        std::copy(window.begin() + 1, window.end(), window.begin());
        window.back() = Read();
    }
    while (!queue.empty() && (!window[1].isThere || queue.front().number < window[1].number)) {
        done.push_back(queue.front().buffer);
        queue.pop_front();
        reading--;
    }
    if (!window[1].isThere) {
        place = 0;
    }
}

float Playback::Interpolate(int side, const short* curves) const {
    const auto get = [&](std::size_t i) { return window[i].sides[static_cast<std::size_t>(side)]; };
    const float part = static_cast<float>(place);
    if (settings.interpolation == kNearest) {
        return get(1);
    }
    if (settings.interpolation == kLine) {
        return get(1) + (get(2) - get(1)) * part;
    }
    if (curves) {
        const double step = GetStep(settings);
        const int table = step <= 1 ? 2 : step <= 4 / 3.0 ? 1 : 0;
        const short* row = curves + (table * 128 + static_cast<int>(place * 128)) * 4;
        return (static_cast<float>(row[0]) * get(0) + static_cast<float>(row[1]) * get(1) +
                static_cast<float>(row[2]) * get(2) + static_cast<float>(row[3]) * get(3)) / 32768;
    }
    // Goes through the two in the middle, at each in the direction from its neighbour on one side to the other one.
    const float first = (get(2) - get(0)) / 2;
    const float second = (get(3) - get(1)) / 2;
    const float change = get(2) - get(1);
    return get(1) + part * (first + part * (3 * change - 2 * first - second + part * (first + second - 2 * change)));
}

float Playback::Filter(int side, float sample) {
    FilterState& state = filters[side];
    if (settings.hasFilter) {
        const FilterNumbers& numbers = settings.filter;
        const float result = (static_cast<float>(numbers.b0) * sample +
                              static_cast<float>(numbers.b1) * state.inputs[0] +
                              static_cast<float>(numbers.b2) * state.inputs[1] +
                              static_cast<float>(numbers.a1) * state.outputs[0] +
                              static_cast<float>(numbers.a2) * state.outputs[1]) / 16384;
        state.inputs[1] = state.inputs[0];
        state.inputs[0] = sample;
        state.outputs[1] = state.outputs[0];
        // Some numbers make it louder and louder.
        state.outputs[0] = std::clamp(result, -32768.0f, 32767.0f);
        sample = state.outputs[0];
    }
    if (settings.hasLowPass) {
        state.low = settings.passes * sample + settings.keeps * state.low;
        sample = state.low;
    }
    return sample;
}

void Playback::AddTo(Mix (&mixes)[kMixCount], const short* curves) {
    const auto getSamples = [&](std::size_t i) {
        return mixes[i / kSoundChannelCount].channels[i % kSoundChannelCount];
    };
    for (std::size_t i = 0; i < tail.size(); i++) {
        if (tail[i] != 0) {
            float* samples = getSamples(i);
            for (int j = 0; j < kSoundBlockLength; j++) {
                samples[j] += tail[i] * (1 - GetPart(j));
            }
            tail[i] = 0;
        }
    }
    if (!plays) {
        return;
    }
    Fill();
    std::array<std::array<float, kSoundBlockLength>, 2> sides{};
    const double step = GetStep(settings);
    const bool isAlone = settings.format == kAdpcm || settings.channelCount == 1;
    for (std::size_t i = 0; i < kSoundBlockLength && window[1].isThere; i++) {
        isFresh = false;
        sides[0][i] = Filter(0, Interpolate(0, curves));
        sides[1][i] = isAlone ? sides[0][i] : Filter(1, Interpolate(1, curves));
        place += step;
        const auto whole = static_cast<unsigned>(place);
        place -= whole;
        Step(whole);
    }
    for (std::size_t i = 0; i < volumes.size(); i++) {
        const float wanted = settings.mix[i] * settings.volume;
        const std::array<float, kSoundBlockLength>& side = sides[i % 2]; // the channels are left and right in turn
        if (wanted != 0 || volumes[i] != 0) {
            float* samples = getSamples(i);
            for (int j = 0; j < kSoundBlockLength; j++) {
                samples[j] += side[static_cast<std::size_t>(j)] * (volumes[i] + (wanted - volumes[i]) * GetPart(j));
            }
        }
        volumes[i] = wanted;
        last[i] = side.back() * wanted;
    }
}

} // namespace Imamura::Sound
