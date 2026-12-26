#include "sounds/player.h"

#include <algorithm>
#include <cstring>
#include <type_traits>
#include <utility>

#include "imamura/audio.h"
#include "imamura/memory.h"
#include "imamura/sound_requests.h"

namespace Sounds {
namespace {

using namespace Imamura;
using Sound::MixerRecord;
using Sound::VoiceRecord;

constexpr unsigned kPipe = 2; // for commands and their answers
constexpr unsigned kStart = 0;
constexpr unsigned kSecondRegion = 0x10000; // from the first, in the chip's addresses

// Where the buffers are. Each start uses the other half, because the voices may still read the one they had.
constexpr unsigned kBufferMemory = kMainMemory + 0x100000;
constexpr unsigned kLargestBlock = 0x10000;

// The most that is not 1. With 1.0 itself the chip fades the wrong way round.
constexpr float kFull = 32767 / 32768.0f;

constexpr unsigned short kOneChannel = 1;
constexpr unsigned short kAdpcm = 2 << 2;
constexpr unsigned short kFadesIn = 0x20;

unsigned short GetId(int buffer) {
    return static_cast<unsigned short>(buffer % 0xFFFF + 1); // 0 is for none
}

} // namespace

Player::Player() {
    dspInit();
    // The chip's own program is not among the files the player has, and libimamura works without it.
    DSP_LoadComponent(nullptr, 0, 0xFF, 0xFF, nullptr);
    event = NewEvent(false);
    DSP_RegisterInterruptEvents(event, kPipeInterrupt, kPipe);
    DSP_GetSemaphoreHandle(&semaphore);
    DSP_WriteProcessPipe(kPipe, &kStart, sizeof(kStart));

    unsigned short number = 0;
    unsigned short addresses[15] = {};
    DSP_ReadPipeIfPossible(kPipe, 0, &number, sizeof(number), nullptr);
    DSP_ReadPipeIfPossible(kPipe, 0, addresses, sizeof(addresses), nullptr);
    for (unsigned i = 0; i < 2; i++) {
        const auto find = [&](int block, auto*& pointer) {
            void* found = nullptr;
            DSP_ConvertProcessAddressFromDspDram(addresses[block] + i * kSecondRegion, &found);
            pointer = static_cast<std::remove_reference_t<decltype(pointer)>>(found);
        };
        find(0, counts[i]);
        find(1, voices[i]);
        find(2, statuses[i]);
        find(3, coefficients[i]);
        find(4, mixers[i]);
    }
    if (!mixers[0]) {
        return; // libimamura has no sound chip for now, and said so
    }
    // The chip reads this with what the first turn adds.
    MixerRecord& mixer = *mixers[count & 1];
    mixer.volume = 1;
    mixer.output = 1; // stereo
    mixer.changes = MixerRecord::kVolume | MixerRecord::kOutput;
}

Player::~Player() {
    DSP_UnloadComponent();
    DSP_RegisterInterruptEvents(0, kPipeInterrupt, kPipe);
    CloseHandle(event);
    CloseHandle(semaphore);
}

std::string Player::Play(Assets::StreamSource source) {
    Track track{std::move(source), {}};
    if (std::string error = Assets::ReadStream(track.source, track.stream); !error.empty()) {
        return error;
    }
    if (track.stream.blockSize > kLargestBlock) {
        return "its blocks are too large";
    }
    next = std::move(track);
    wanted = changesTrack = true;
    wantedBlock = 0;
    isPaused = false;
    return "";
}

void Player::GoTo(unsigned sample) {
    const Assets::Stream& stream = GetStream();
    if (stream.blockCount) {
        wantedBlock = std::min(sample, stream.length - 1) / stream.blockLength;
        wanted = true;
    }
}

Player::Status Player::GetStatus() const {
    const unsigned heard = wanted ? wantedBlock * GetStream().blockLength : position;
    if (changesTrack) {
        return {isPaused, false, false, heard, 0, 0, 0};
    }
    return {isPaused, hasEnded && !wanted, isBroken, heard, loops, played, gaps};
}

void Player::RunTurn() {
    if (!mixers[0]) {
        return;
    }
    if (isKnown || statuses[count & 1][0].syncCount == starts) {
        isKnown = true;
        ReadStatus();
        // What stops is made silent first, which takes one block. Cut off, it would click.
        const bool shallPlay = !wanted && !isPaused && !hasEnded && voiceCount;
        if (areHeard && !shallPlay) {
            SetVolumes(false);
        } else if (wanted) {
            Start();
        } else if (areOn != shallPlay) {
            TurnVoices(shallPlay);
        } else if (shallPlay && !areHeard) {
            SetVolumes(true);
        }
        if (areOn && !hasEnded) {
            while (made < playing + kBuffers && AddBuffer(false)) {
            }
        }
    }
    Finish();
}

// Tells the chip that the region is ready.
void Player::Finish() {
    *counts[count & 1] = count;
    count++;
    SignalEvent(semaphore);
}

// All voices play buffers of the same length and start in the same block, so the first one speaks for all.
void Player::ReadStatus() {
    if (!areOn || hasEnded) {
        return;
    }
    const Sound::StatusRecord& status = statuses[count & 1][0];
    if (!status.isOn && !status.id) {
        played += made - 1 - playing;
        position = now.stream.length;
        if (hasNextBlock) {
            gaps++;
            wantedBlock = nextBlock;
            wanted = true;
        }
        hasEnded = true;
        areOn = areHeard = false;
        return;
    }
    int current = playing;
    while (current < made && status.id != GetId(current)) {
        current++;
    }
    if (current == made) {
        return; // an old answer
    }
    played += current - playing;
    playing = current;
    const Buffer& buffer = buffers[playing % kBuffers];
    position = buffer.start + status.position;
    loops = buffer.loops;
}

// The channels are pairs of a left and a right one. If their number is odd, the first is alone and in the middle.
void Player::SetVolumes(bool isHeard) {
    const unsigned alone = voiceCount % 2;
    for (unsigned i = 0; i < voiceCount; i++) {
        VoiceRecord& voice = GetVoices()[i];
        const bool isAlone = i < alone;
        const bool isLeft = (i - alone) % 2 == 0;
        // More than one pair are parts of the same music, which together would be too loud.
        const float volume = !isHeard ? 0 : voiceCount > 2 ? kFull / 2 : kFull;
        std::fill_n(voice.volumes[0], Sound::kChannelCount, 0.0f);
        voice.volumes[0][Sound::kFrontLeft] = isAlone || isLeft ? volume : 0;
        voice.volumes[0][Sound::kFrontRight] = isAlone || !isLeft ? volume : 0;
        voice.changes |= VoiceRecord::kVolumes;
    }
    areHeard = isHeard;
}

void Player::TurnVoices(bool newAreOn) {
    for (unsigned i = 0; i < voiceCount; i++) {
        VoiceRecord& voice = GetVoices()[i];
        voice.isOn = newAreOn;
        voice.changes |= VoiceRecord::kOn;
    }
    areOn = newAreOn;
    SetVolumes(newAreOn);
}

void Player::Start() {
    if (std::exchange(changesTrack, false)) {
        now = std::exchange(next, {});
        played = gaps = 0;
        isBroken = false;
    }
    wanted = false;
    hasEnded = false;
    for (unsigned i = now.stream.GetChannelCount(); i < voiceCount; i++) {
        GetVoices()[i].changes |= VoiceRecord::kReset;
    }
    voiceCount = now.stream.GetChannelCount();
    starts++;
    made = playing = 0;
    hasNextBlock = true;
    nextBlock = wantedBlock;
    isAfterLoop = false;
    nextLoops = loops = 0;
    position = nextBlock * now.stream.blockLength;
    if (!AddBuffer(true)) {
        hasEnded = true;
        areOn = false;
        voiceCount = 0;
        return;
    }
    isKnown = false;
    for (unsigned i = 0; i < voiceCount; i++) {
        VoiceRecord& voice = GetVoices()[i];
        voice.rate = static_cast<float>(now.stream.rate) / static_cast<float>(kSoundRate);
        voice.interpolation = 1; // lines
        voice.filters = 0;
        voice.syncCount = starts;
        std::memcpy(coefficients[count & 1][i], now.stream.channels[i].coefficients, sizeof(coefficients[0][0]));
        voice.changes |= VoiceRecord::kReset | VoiceRecord::kRate | VoiceRecord::kInterpolation |
                         VoiceRecord::kFilters | VoiceRecord::kSyncCount | VoiceRecord::kCoefficients;
    }
    TurnVoices(!isPaused);
}

bool Player::AddBuffer(bool isFirst) {
    if (!hasNextBlock) {
        return false;
    }
    const Assets::Stream& stream = now.stream;
    const unsigned block = nextBlock;
    if (!Assets::ReadBlock(now.source, stream, block, bytes)) {
        isBroken = true;
        hasNextBlock = false;
        return false;
    }
    const unsigned size = stream.GetBlockSize(block);
    const unsigned bank = starts % 2 * kBuffers + static_cast<unsigned>(made % kBuffers);
    for (unsigned i = 0; i < voiceCount; i++) {
        const unsigned address = kBufferMemory + (bank * Sound::kVoiceCount + i) * kLargestBlock;
        std::memcpy(GetGraphicsMemory(address, size), bytes.data() + std::size_t{i} * size, size);
        VoiceRecord& voice = GetVoices()[i];
        // Like the game's, a buffer only has a state where the samples before it are not those that were just played.
        const Assets::AdpcmState state =
            isAfterLoop ? stream.channels[i].loop : stream.blockStates[std::size_t{block} * voiceCount + i];
        if (isFirst) {
            voice.address = address;
            voice.length = stream.GetBlockLength(block);
            voice.position = 0;
            voice.form = kOneChannel | kAdpcm | kFadesIn;
            voice.last = state.last;
            voice.beforeLast = state.beforeLast;
            voice.bufferFlags = 1; // it has a state
            voice.id = GetId(made);
            voice.changes |= VoiceRecord::kNewBuffer | VoiceRecord::kPosition;
            continue;
        }
        const int place = (made - 1) % 4;
        Sound::QueuedBuffer& queued = voice.queue[place];
        queued = {};
        queued.address = address;
        queued.length = stream.GetBlockLength(block);
        queued.hasState = isAfterLoop;
        queued.last = state.last;
        queued.beforeLast = state.beforeLast;
        queued.id = GetId(made);
        voice.queued = static_cast<unsigned short>(voice.queued | 1 << place);
        voice.changes |= VoiceRecord::kQueue;
    }
    buffers[made % kBuffers] = {block * stream.blockLength, nextLoops};
    made++;

    isAfterLoop = block + 1 == stream.blockCount;
    nextBlock = block + 1;
    if (isAfterLoop) {
        hasNextBlock = stream.loops;
        nextBlock = stream.loops ? stream.loopStart / stream.blockLength : 0;
        nextLoops++;
    }
    return true;
}

} // namespace Sounds
