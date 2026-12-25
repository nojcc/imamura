#include "audio/chip.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace Imamura::Sound {

// Where the 3DS's own programs expect them. The public header cannot check it, because it includes no system header.
static_assert(offsetof(VoiceRecord, queue) == 76 && offsetof(VoiceRecord, isOn) == 160);
static_assert(offsetof(ReverbRecord, earlyLength) == 28 && offsetof(MixerRecord, reverbs) == 84);
static_assert(offsetof(Region, mixer) == 0x2860 && offsetof(Region, voices) == 0x3D24);

namespace {

constexpr unsigned kCommands = 2; // the pipe

// Is like the curves of the chip's own program, whose sums are within 224 of 1.
bool IsCurve(const Curve& curve) {
    for (int place = 0; place < kCurvePlaces; place++) {
        const short* weights = curve.weights[place];
        const short* mirrored = curve.weights[kCurvePlaces - 1 - place];
        if (std::abs(weights[0] + weights[1] + weights[2] + weights[3] - 32768) > 512) {
            return false;
        }
        for (int i = 0; i < 4; i++) {
            if (weights[i] != mirrored[3 - i]) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

bool FindCurves(const void* program, unsigned size, Curve* curves) {
    constexpr unsigned kSize = sizeof(Curve) * kCurveCount;
    for (unsigned place = 0; size >= kSize && place <= size - kSize; place += 2) {
        std::memcpy(curves, static_cast<const unsigned char*>(program) + place, kSize);
        if (std::all_of(curves, curves + kCurveCount, IsCurve)) {
            return true;
        }
    }
    return false;
}

Chip::Chip() : memory(std::make_unique<Memory>()) {}

void Chip::Load(const void* program, unsigned size) {
    state = State::kOff;
    next.reset();
    blocksToReply = 0;
    answer.clear();
    ClearMemory();
    hasCurves = FindCurves(program, size, curves);
    if (!hasCurves) {
        std::fprintf(stderr, "The sound chip's program has no curves, so sounds follow lines instead.\n");
    }
}

void Chip::ClearMemory() {
    std::memset(memory.get(), 0, sizeof(Memory));
}

void* Chip::GetMemory(unsigned address) {
    return address < sizeof(Memory) / 2 ? reinterpret_cast<unsigned char*>(memory.get()) + address * 2 : nullptr;
}

void Chip::SendAddresses() {
    constexpr std::size_t kSurround = offsetof(Region, surround);
    // The five blocks at the end are for surround sound. Their sizes in 16-bit numbers are 256, 192, 384, 10 and 10.
    constexpr std::size_t kPlaces[] = {
        offsetof(Region, count),      offsetof(Region, voices), offsetof(Region, statuses),
        offsetof(Region, coefficients), offsetof(Region, mixer), offsetof(Region, chipStatus),
        offsetof(Region, heard),      offsetof(Region, buses),  offsetof(Region, compressor),
        offsetof(Region, debug),      kSurround,                kSurround + 512,
        kSurround + 896,              kSurround + 1664,         kSurround + 1684,
    };
    answer.clear();
    const auto send = [this](std::size_t number) {
        answer.push_back(static_cast<unsigned char>(number));
        answer.push_back(static_cast<unsigned char>(number >> 8));
    };
    send(std::size(kPlaces));
    for (const std::size_t place : kPlaces) {
        send((offsetof(Memory, first) + place) / 2);
    }
}

bool Chip::Write(unsigned pipe, const void* bytes, unsigned size) {
    enum Command { kStart, kStop, kWake, kSleep };
    const int command = pipe == kCommands && size == 4 ? *static_cast<const unsigned char*>(bytes) : -1;
    if (command < kStart || command > kSleep) {
        std::fprintf(stderr, "The sound chip was sent %u bytes on pipe %u, which mean nothing to it.\n", size, pipe);
        return false;
    }
    if (command == kStop || command == kSleep) {
        next = command == kStop ? State::kOff : State::kAsleep;
        return false;
    }
    next.reset();
    blocksToReply = 0;
    ClearMemory();
    if (command == kStart) {
        std::fill(std::begin(voices), std::end(voices), Voice());
        std::fill(std::begin(syncCounts), std::end(syncCounts), 0);
        std::fill(std::begin(hasNewIds), std::end(hasNewIds), false);
        mixer = {};
    }
    state = State::kOn;
    SendAddresses();
    return true;
}

unsigned Chip::Read(unsigned pipe, void* bytes, unsigned size) {
    if (pipe != kCommands || size > answer.size()) {
        return 0;
    }
    std::copy_n(answer.begin(), size, static_cast<unsigned char*>(bytes));
    answer.erase(answer.begin(), answer.begin() + size);
    return size;
}

void Chip::Apply(int number, VoiceRecord& record, const short* coefficients) {
    using Record = VoiceRecord;
    Voice& voice = voices[number];
    const unsigned changes = record.changes;
    const auto makeBuffer = [](unsigned address, unsigned length, bool hasState, short last, short beforeLast,
                               bool loops, unsigned short id) {
        const AdpcmState adpcm = {last, beforeLast};
        return Buffer{address, length, hasState ? std::optional(adpcm) : std::nullopt, loops, id};
    };
    if (changes & Record::kReset) {
        voice.Reset();
    }
    if (changes & Record::kNoQueue) {
        voice.ClearQueue();
    }
    if (changes & Record::kOn) {
        voice.SetOn(record.isOn);
    }
    if (changes & Record::kSyncCount) {
        syncCounts[number] = record.syncCount;
    }
    if (changes & Record::kRate) {
        voice.SetRate(record.rate);
    }
    if (changes & Record::kInterpolation) {
        const int curve = record.curve & 0x7F;
        const Interpolation kind = record.interpolation == 0   ? Interpolation::kCurve
                                   : record.interpolation == 1 ? Interpolation::kLine
                                                               : Interpolation::kNone;
        voice.SetInterpolation(kind == Interpolation::kCurve && !hasCurves ? Interpolation::kLine : kind,
                               &curves[curve < kCurveCount ? curve : 0]);
    }
    if (changes & Record::kFilters) {
        voice.ChooseFilters(record.filters & 1, record.filters & 2);
    }
    if (changes & Record::kLowPass) {
        voice.SetLowPass(record.lowPass[0], record.lowPass[1]);
    }
    if (changes & Record::kTwoPole) {
        const short* numbers = record.twoPole;
        voice.SetTwoPole({numbers[4], {numbers[3], numbers[2]}, {numbers[1], numbers[0]}});
    }
    for (int mix = 0; mix < kMixCount; mix++) {
        if (changes & Record::kVolumes << mix) {
            voice.SetVolumes(mix, record.volumes[mix]);
        }
    }
    if (changes & Record::kCoefficients) {
        voice.SetCoefficients(coefficients);
    }
    if (changes & (Record::kFormat | Record::kChannels | Record::kNewBuffer)) {
        const int kind = record.form >> 2 & 3;
        voice.SetFormat(kind < 3 ? static_cast<Encoding>(kind) : Encoding::kPcm8, (record.form & 3) == 2 ? 2 : 1);
    }
    if (changes & Record::kNewBuffer) {
        const bool hasPosition = changes & Record::kPosition;
        voice.Start(makeBuffer(record.address, record.length, record.bufferFlags & 1, record.last, record.beforeLast,
                               record.bufferFlags & 2, record.id),
                    hasPosition ? std::optional<unsigned>(record.position) : std::nullopt, record.form & 0x20);
    } else if (changes & Record::kSameBuffer) {
        voice.ChangeBuffer(record.id, record.length, record.bufferFlags & 2);
    }
    if (changes & Record::kQueue) {
        for (int i = 0; i < Voice::kQueueLength; i++) {
            const QueuedBuffer& queued = record.queue[i];
            if (record.queued & 1 << i) {
                voice.Queue(i, makeBuffer(queued.address, queued.length, queued.hasState, queued.last,
                                          queued.beforeLast, queued.loops, queued.id));
            }
        }
        record.queued = 0;
    }
    record.changes = 0;
}

void Chip::Apply(ReverbRecord& record, Reverb& reverb) {
    if (record.changes & ReverbRecord::kOn) {
        reverb.Turn(record.isOn);
    }
    if (record.changes & ReverbRecord::kSettings) {
        reverb.Set({record.channels,
                    record.earlyLength,
                    record.lateLength,
                    {record.loopLengths[0], record.loopLengths[1]},
                    record.spreadLength,
                    record.earlyVolume,
                    record.lateVolume,
                    record.spread,
                    {record.loopVolumes[0], record.loopVolumes[1]},
                    record.lowPassInput,
                    record.lowPassLast});
    }
    record.changes = 0;
}

void Chip::Apply(MixerRecord& record) {
    using Record = MixerRecord;
    const unsigned changes = record.changes;
    if (changes & Record::kVolume) {
        mixer.SetVolume(record.volume);
    }
    if (changes & Record::kOutput) {
        mixer.SetMono(record.output == 0);
    }
    if (changes & Record::kClipping) {
        mixer.SetSoftClipping(record.clipping != 0);
    }
    if (changes & Record::kRearVolume) {
        mixer.SetRearVolume(record.rearVolume);
    }
    for (int bus = 0; bus < kBusCount; bus++) {
        if (changes & Record::kReturnVolume << bus) {
            mixer.SetReturnVolume(bus, record.returnVolumes[bus]);
        }
        if (changes & Record::kBus << bus) {
            mixer.TurnBus(bus, record.isBusOn[bus]);
        }
        unsigned short* delay = record.delays[bus];
        if (changes & Record::kDelay << bus) {
            if (delay[0] & 1 && delay[1]) {
                std::fprintf(stderr, "The sound chip's delay was turned on for bus %d. It is left out.\n", bus);
            }
            delay[0] = 0;
        }
        if (changes & Record::kReverb << bus) {
            Apply(record.reverbs[bus], mixer.GetReverb(bus));
        }
    }
    record.changes = 0;
}

void Chip::Play(Region* read, Region* write, short* samples) {
    static_assert(sizeof(Mix) == sizeof(int) * kChannelCount * kSoundBlockLength);
    Mix mixes[kMixCount] = {};
    for (Voice& voice : voices) {
        voice.Play(mixes);
    }
    Mix silence[kBusCount] = {};
    mixer.Play(mixes, write ? write->buses : silence, samples);
    if (read) {
        for (int i = 0; i < kVoiceCount; i++) {
            Apply(i, read->voices[i], read->coefficients[i]);
        }
        Apply(read->mixer);
    }
    for (int i = 0; i < kVoiceCount; i++) {
        const VoiceStatus status = voices[i].Finish();
        hasNewIds[i] |= status.hasNewId;
        if (write) {
            StatusRecord& record = write->statuses[i];
            record.isOn = status.isOn;
            record.hasNewId = std::exchange(hasNewIds[i], false);
            record.syncCount = syncCounts[i];
            record.position = status.position;
            record.id = status.id;
            record.lastId = status.lastId;
        }
    }
    if (write) {
        std::memcpy(write->heard, samples, sizeof(write->heard));
    }
}

Chip::Made Chip::MakeBlock(bool isMemoryReady, short* samples) {
    std::fill_n(samples, kSoundBlockLength * 2, static_cast<short>(0));
    Made made = {IsOn(), blocksToReply > 0 && --blocksToReply == 0};
    if (IsOn()) {
        Region* read = nullptr;
        Region* write = nullptr;
        // Until it is ready, the program may be writing to any part of it, and that includes the counts.
        if (isMemoryReady) {
            read = &memory->first;
            write = &memory->second;
            // After 65535 the count begins again.
            if (static_cast<short>(write->count - read->count) > 0) {
                std::swap(read, write);
            }
        }
        Play(read, write, samples);
    }
    if (next) {
        blocksToReply = *next == State::kOff ? 2 : 3;
        state = *next;
        next.reset();
    }
    return made;
}

} // namespace Imamura::Sound
