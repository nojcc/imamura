// The voices as a program sees them, the buses, and when each block is made.
//
// Blocks are made by the program's own thread, in UpdateSound, a little ahead of the sound device. If the program is
// late and nothing is left, the device's thread makes them. The lock keeps the two apart. No function that can switch
// the program's threads is called with it, and none of the program's own.
#include "imamura/voices.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <memory>
#include <mutex>
#include <vector>

#include "audio/playback.h"
#include "audio/reverb.h"
#include "audio/stream.h"
#include "audio/voices.h"
#include "imamura/os.h"
#include "imamura/time.h"

namespace Imamura {

struct Voice {
    int number = 0;
    bool isTaken = false;
    int priority = 0;
    unsigned long long order = 0; // a higher one was placed among its priority later
    VoiceTaken taken = nullptr;
    void* argument = nullptr;
    // What the program wants. The playback gets it with the next frame.
    VoiceState state = kVoiceStopped;
    Sound::VoiceSettings settings;
    std::vector<Sound::QueuedBuffer> buffers;
    unsigned position = 0;
    Sound::Playback playback;
};

namespace {

using Sound::kMixCount;
using Sound::Mix;

// How many blocks are ready at most: 39 milliseconds. Devices ask for several at once.
constexpr std::size_t kBlocksAhead = 8;
constexpr Nanoseconds kBlockTime = Nanoseconds{kSoundBlockLength} * 1'000'000'000 / kSoundRate;

// How long to wait before looking again whether the device still plays
constexpr Timeout kDeviceTimeout = 100'000'000;

constexpr unsigned kHighestFrequency = 16000;

// A sound from behind comes from the same side in front, 3 dB quieter.
constexpr float kRearVolume = 0.70710678f;

// Up to here the sound stays as it is. Above, it comes ever closer to the loudest, 32768, and never gets there.
constexpr float kLoudest = 32768;
constexpr float kKnee = 0.75f * kLoudest;

struct Level {
    float wanted = 1;
    float now = 1;

    float Get(int sample) const {
        return now + (wanted - now) * static_cast<float>(sample + 1) / kSoundBlockLength;
    }
};

struct Bus {
    Level volume;
    BusEffect effect = nullptr;
    void* argument = nullptr;
    std::unique_ptr<Sound::Reverb> reverb;
    std::unique_ptr<Sound::Echo> echo;
};

struct Block {
    short samples[kSoundBlockLength * 2];
};

struct Mixer {
    std::mutex mutex;
    bool hasStarted = false;
    bool isMaking = false; // UpdateSound has let go of the lock with a block half made
    Voice voices[kVoiceCount];
    unsigned long long nextOrder = 0;
    Bus buses[kBusCount];
    Level volume;
    SoundOutput output = kStereo;
    const short* curves = nullptr;
    std::deque<Block> ready;
    Handle roomEvent = 0; // signalled when a block was taken
    Nanoseconds nextTime = 0; // when the clock takes the next one
};

// Never destroyed, because a program may end while other threads still run.
Mixer& GetMixer() {
    static Mixer& mixer = *new Mixer;
    return mixer;
}

float CheckVolume(float volume) {
    return std::isfinite(volume) ? volume : 0;
}

float Limit(float sample) {
    const float size = std::fabs(sample);
    if (size <= kKnee) {
        return sample;
    }
    const float limited = kKnee + (kLoudest - kKnee) * std::tanh((size - kKnee) / (kLoudest - kKnee));
    return std::copysign(limited, sample);
}

void MixVoices(Mixer& mixer, Mix (&mixes)[kMixCount]) {
    for (Voice& voice : mixer.voices) {
        voice.playback.AddTo(mixes, mixer.curves);
    }
}

void RunProgramEffect(BusEffect effect, void* argument, Mix& mix) {
    int samples[kSoundChannelCount][kSoundBlockLength];
    int* channels[kSoundChannelCount];
    for (int i = 0; i < kSoundChannelCount; i++) {
        std::transform(std::begin(mix.channels[i]), std::end(mix.channels[i]), samples[i],
                       [](float sample) { return static_cast<int>(std::lround(sample)); });
        channels[i] = samples[i];
    }
    effect(channels, kSoundBlockLength, argument);
    for (int i = 0; i < kSoundChannelCount; i++) {
        std::transform(std::begin(samples[i]), std::end(samples[i]), mix.channels[i],
                       [](int sample) { return static_cast<float>(sample); });
    }
}

// The reverb has two sides and takes what is behind with what is in front.
void RunReverb(Sound::Reverb& reverb, Mix& mix) {
    for (int i = 0; i < kSoundBlockLength; i++) {
        mix.channels[kFrontLeft][i] += mix.channels[kRearLeft][i];
        mix.channels[kFrontRight][i] += mix.channels[kRearRight][i];
        mix.channels[kRearLeft][i] = mix.channels[kRearRight][i] = 0;
    }
    reverb.Run(mix.channels[kFrontLeft], mix.channels[kFrontRight]);
}

Block FinishBlock(Mixer& mixer, Mix (&mixes)[kMixCount]) {
    Mix& heard = mixes[0];
    for (int i = 0; i < kBusCount; i++) {
        Bus& bus = mixer.buses[i];
        Mix& mix = mixes[1 + i];
        if (bus.reverb) {
            RunReverb(*bus.reverb, mix);
        } else if (bus.echo) {
            bus.echo->Run(mix.channels);
        }
        for (int channel = 0; channel < kSoundChannelCount; channel++) {
            for (int j = 0; j < kSoundBlockLength; j++) {
                heard.channels[channel][j] += mix.channels[channel][j] * bus.volume.Get(j);
            }
        }
        bus.volume.now = bus.volume.wanted;
    }
    Block block;
    for (int i = 0; i < kSoundBlockLength; i++) {
        const float volume = mixer.volume.Get(i);
        float left = (heard.channels[kFrontLeft][i] + kRearVolume * heard.channels[kRearLeft][i]) * volume;
        float right = (heard.channels[kFrontRight][i] + kRearVolume * heard.channels[kRearRight][i]) * volume;
        if (mixer.output == kMono) {
            left = right = (left + right) / 2;
        }
        const auto round = [](float sample) {
            return static_cast<short>(std::clamp(std::lround(Limit(sample)), -32768l, 32767l));
        };
        block.samples[i * 2] = round(left);
        block.samples[i * 2 + 1] = round(right);
    }
    mixer.volume.now = mixer.volume.wanted;
    return block;
}

void MakeSource(short* samples, void*) {
    Sound::TakeBlock(samples);
}

bool IsBus(int bus) {
    return bus >= 0 && bus < kBusCount;
}

void ClearBuffers(Voice& voice) {
    voice.playback.Clear();
    voice.playback.UpdateStates();
    for (const Sound::QueuedBuffer& queued : voice.buffers) {
        queued.buffer->state = kBufferDone;
    }
    voice.buffers.clear();
}

void GiveBack(Voice& voice) {
    ClearBuffers(voice);
    voice.state = kVoiceStopped;
    voice.isTaken = false;
}

} // namespace

void StartVoices() {
    Mixer& mixer = GetMixer();
    if (!mixer.roomEvent) {
        mixer.roomEvent = NewEvent(false);
    }
    {
        const std::lock_guard lock(mixer.mutex);
        if (mixer.hasStarted) {
            return;
        }
        for (int i = 0; i < kVoiceCount; i++) {
            mixer.voices[i] = Voice{};
            mixer.voices[i].number = i;
        }
        for (Bus& bus : mixer.buses) {
            bus = Bus{};
        }
        mixer.volume = {};
        mixer.output = kStereo;
        mixer.ready.clear();
        mixer.nextTime = GetTime();
        mixer.hasStarted = true;
    }
    SetSoundSource(MakeSource, nullptr);
}

void StopVoices() {
    Mixer& mixer = GetMixer();
    {
        const std::lock_guard lock(mixer.mutex);
        if (!mixer.hasStarted) {
            return;
        }
        for (Voice& voice : mixer.voices) {
            GiveBack(voice);
        }
        mixer.ready.clear();
        mixer.hasStarted = false;
    }
    SetSoundSource(nullptr, nullptr);
    SignalEvent(mixer.roomEvent);
}

void WaitForSoundFrame() {
    Mixer& mixer = GetMixer();
    while (true) {
        Nanoseconds time = 0;
        {
            const std::lock_guard lock(mixer.mutex);
            const Nanoseconds now = GetTime();
            if (!Audio::IsOpen()) {
                while (!mixer.ready.empty() && mixer.nextTime <= now) {
                    mixer.ready.pop_front();
                    mixer.nextTime += kBlockTime;
                }
            }
            if (mixer.ready.size() < kBlocksAhead) {
                mixer.nextTime = std::max(mixer.nextTime, now);
                return;
            }
            time = mixer.nextTime - std::min(mixer.nextTime, now);
        }
        if (Audio::IsOpen()) {
            Wait(mixer.roomEvent, kDeviceTimeout);
        } else {
            SleepFor(static_cast<Timeout>(std::max<Nanoseconds>(time, 1)));
        }
    }
}

void UpdateSound() {
    Mixer& mixer = GetMixer();
    std::unique_lock lock(mixer.mutex);
    if (!mixer.hasStarted) {
        return;
    }
    for (Voice& voice : mixer.voices) {
        for (const Sound::QueuedBuffer& buffer : voice.buffers) {
            voice.playback.Add(buffer);
        }
        voice.buffers.clear();
        voice.playback.SetSettings(voice.settings, voice.state == kVoicePlays);
    }
    if (mixer.ready.size() < kBlocksAhead) {
        Mix mixes[kMixCount] = {};
        MixVoices(mixer, mixes);
        BusEffect effects[kBusCount];
        void* arguments[kBusCount];
        for (int i = 0; i < kBusCount; i++) {
            effects[i] = mixer.buses[i].effect;
            arguments[i] = mixer.buses[i].argument;
        }
        mixer.isMaking = true;
        lock.unlock();
        for (int i = 0; i < kBusCount; i++) {
            if (effects[i]) {
                RunProgramEffect(effects[i], arguments[i], mixes[1 + i]);
            }
        }
        lock.lock();
        mixer.isMaking = false;
        if (mixer.hasStarted) {
            mixer.ready.push_back(FinishBlock(mixer, mixes));
        }
    }
    for (Voice& voice : mixer.voices) {
        voice.playback.UpdateStates();
        voice.position = voice.playback.GetPosition();
    }
}

void Sound::TakeBlock(short* samples) {
    Mixer& mixer = GetMixer();
    {
        const std::lock_guard lock(mixer.mutex);
        Block block{};
        if (!mixer.ready.empty()) {
            block = mixer.ready.front();
            mixer.ready.pop_front();
        } else if (mixer.hasStarted && !mixer.isMaking) {
            Mix mixes[kMixCount] = {};
            MixVoices(mixer, mixes);
            for (int i = 0; i < kBusCount; i++) {
                if (mixer.buses[i].effect) {
                    mixes[1 + i] = {}; // it can only run on the program's thread
                }
            }
            block = FinishBlock(mixer, mixes);
        }
        std::copy(std::begin(block.samples), std::end(block.samples), samples);
    }
    if (mixer.roomEvent) {
        SignalEvent(mixer.roomEvent);
    }
}

Voice* TakeVoice(int priority, VoiceTaken taken, void* argument) {
    if (priority < 0 || priority > kHighestVoicePriority) {
        return nullptr;
    }
    Mixer& mixer = GetMixer();
    while (true) {
        std::unique_lock lock(mixer.mutex);
        if (!mixer.hasStarted) {
            return nullptr;
        }
        Voice* found = nullptr;
        for (Voice& voice : mixer.voices) {
            if (!voice.isTaken) {
                found = &voice;
                break;
            }
            if (!found || voice.priority < found->priority ||
                (voice.priority == found->priority && voice.order < found->order)) {
                found = &voice;
            }
        }
        if (found->isTaken) {
            if (found->priority == kHighestVoicePriority || found->priority > priority) {
                return nullptr;
            }
            GiveBack(*found);
            if (found->taken) {
                lock.unlock();
                found->taken(found, found->argument);
                continue; // the owner may have used the chance to give more back, or to take this one again
            }
        }
        found->isTaken = true;
        found->priority = priority;
        found->order = mixer.nextOrder++;
        found->taken = taken;
        found->argument = argument;
        found->state = kVoicePaused;
        found->settings = {};
        found->position = 0;
        return found;
    }
}

void GiveVoiceBack(Voice* voice) {
    const std::lock_guard lock(GetMixer().mutex);
    if (voice->isTaken) {
        GiveBack(*voice);
    }
}

void SetVoicePriority(Voice* voice, int priority) {
    Mixer& mixer = GetMixer();
    const std::lock_guard lock(mixer.mutex);
    voice->priority = std::clamp(priority, 0, kHighestVoicePriority);
    voice->order = mixer.nextOrder++;
}

int GetVoiceNumber(const Voice* voice) {
    return voice->number;
}

Voice* GetVoice(int number) {
    return number >= 0 && number < kVoiceCount ? &GetMixer().voices[number] : nullptr;
}

void SetVoiceState(Voice* voice, VoiceState state) {
    const std::lock_guard lock(GetMixer().mutex);
    voice->state = state;
    if (state == kVoiceStopped) {
        ClearBuffers(*voice);
    }
}

void AddVoiceBuffer(Voice* voice, SoundBuffer* buffer) {
    const std::lock_guard lock(GetMixer().mutex);
    if (buffer->length == 0 || !buffer->samples) {
        buffer->state = kBufferDone;
        return;
    }
    buffer->state = kBufferWaits;
    voice->buffers.emplace_back(buffer);
}

void ClearVoiceBuffers(Voice* voice) {
    const std::lock_guard lock(GetMixer().mutex);
    ClearBuffers(*voice);
}

unsigned int GetVoicePosition(const Voice* voice) {
    return voice->position;
}

void SetVoiceFormat(Voice* voice, SampleFormat format) {
    voice->settings.format = format;
}

void SetVoiceChannelCount(Voice* voice, int count) {
    voice->settings.channelCount = std::clamp(count, 1, 2);
}

void SetVoiceCoefficients(Voice* voice, const short* sixteen) {
    std::copy_n(sixteen, voice->settings.coefficients.size(), voice->settings.coefficients.begin());
}

void SetVoiceSampleRate(Voice* voice, int rate) {
    voice->settings.rate = std::max(rate, 0);
}

void SetVoiceSpeed(Voice* voice, float speed) {
    voice->settings.speed = speed;
}

void SetVoiceInterpolation(Voice* voice, Interpolation interpolation) {
    voice->settings.interpolation = interpolation;
}

void SetSoundCurves(const short* numbers) {
    const std::lock_guard lock(GetMixer().mutex);
    GetMixer().curves = numbers;
}

void SetVoiceVolume(Voice* voice, float volume) {
    voice->settings.volume = CheckVolume(volume);
}

void SetVoiceMix(Voice* voice, const float* twelve) {
    std::transform(twelve, twelve + voice->settings.mix.size(), voice->settings.mix.begin(), CheckVolume);
}

void TurnVoiceLowPass(Voice* voice, bool isOn) {
    voice->settings.hasLowPass = isOn;
}

// The filter that is 3 dB quieter at the frequency.
void SetVoiceLowPass(Voice* voice, unsigned int frequency) {
    constexpr double kTurn = 2 * 3.14159265358979;
    const double middle = 2 - std::cos(kTurn * std::min(frequency, kHighestFrequency) / kSoundRate);
    const double keeps = middle - std::sqrt(middle * middle - 1);
    voice->settings.keeps = static_cast<float>(keeps);
    voice->settings.passes = static_cast<float>(1 - keeps);
}

void TurnVoiceFilter(Voice* voice, bool isOn) {
    voice->settings.hasFilter = isOn;
}

void SetVoiceFilter(Voice* voice, const FilterNumbers* numbers) {
    voice->settings.filter = *numbers;
}

void SetSoundOutput(SoundOutput output) {
    const std::lock_guard lock(GetMixer().mutex);
    GetMixer().output = output;
}

SoundOutput GetSoundOutput() {
    return GetMixer().output;
}

void SetMainVolume(float volume) {
    const std::lock_guard lock(GetMixer().mutex);
    GetMixer().volume.wanted = CheckVolume(volume);
}

void SetBusVolume(int bus, float volume) {
    const std::lock_guard lock(GetMixer().mutex);
    if (IsBus(bus)) {
        GetMixer().buses[bus].volume.wanted = CheckVolume(volume);
    }
}

void SetBusEffect(int bus, BusEffect effect, void* argument) {
    const std::lock_guard lock(GetMixer().mutex);
    if (IsBus(bus)) {
        GetMixer().buses[bus].effect = effect;
        GetMixer().buses[bus].argument = argument;
    }
}

void GetBusEffect(int bus, BusEffect* effect, void** argument) {
    *effect = IsBus(bus) ? GetMixer().buses[bus].effect : nullptr;
    *argument = IsBus(bus) ? GetMixer().buses[bus].argument : nullptr;
}

// The old ones are freed after the lock is, because the parameters outlive it.
static void SetEffects(int bus, std::unique_ptr<Sound::Reverb> reverb, std::unique_ptr<Sound::Echo> echo) {
    const std::lock_guard lock(GetMixer().mutex);
    std::swap(GetMixer().buses[bus].reverb, reverb);
    std::swap(GetMixer().buses[bus].echo, echo);
}

bool StartReverb(int bus, const ReverbSettings* settings) {
    if (!IsBus(bus) || !Sound::Reverb::IsInRange(*settings)) {
        return false;
    }
    SetEffects(bus, std::make_unique<Sound::Reverb>(*settings), nullptr);
    return true;
}

bool StartEcho(int bus, const EchoSettings* settings) {
    if (!IsBus(bus) || !Sound::Echo::IsInRange(*settings)) {
        return false;
    }
    SetEffects(bus, nullptr, std::make_unique<Sound::Echo>(*settings));
    return true;
}

void StopReverbAndEcho(int bus) {
    if (IsBus(bus)) {
        SetEffects(bus, nullptr, nullptr);
    }
}

} // namespace Imamura
