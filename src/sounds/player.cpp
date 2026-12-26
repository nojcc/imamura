#include "sounds/player.h"

#include <algorithm>
#include <utility>

namespace Sounds {

using namespace Imamura;

Player::Player() {
    StartVoices();
}

Player::~Player() {
    StopVoices();
}

std::string Player::Play(Assets::StreamSource source) {
    Track track{std::move(source), {}};
    if (std::string error = Assets::ReadStream(track.source, track.stream); !error.empty()) {
        return error;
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
    ReadVoices();
    if (wanted) {
        Start();
    }
    while (!hasEnded && made < playing + kBuffers && AddBlock()) {
    }
    for (Voice* voice : voices) {
        SetVoiceState(voice, hasEnded ? kVoiceStopped : isPaused ? kVoicePaused : kVoicePlays);
    }
    UpdateSound();
}

// All voices play buffers of the same length and start at the same moment, so the first one speaks for all.
void Player::ReadVoices() {
    if (made == 0 || hasEnded) {
        return;
    }
    const int before = playing;
    while (playing < made && blocks[playing % kBuffers].buffers[0].state == kBufferDone) {
        playing++;
    }
    if (playing == made) {
        // The last one that was played has none after it.
        played += playing - before - 1;
        position = now.stream.length;
        if (hasNextBlock) {
            gaps++;
            position = nextBlock * now.stream.blockLength;
            played++;
        } else {
            hasEnded = true;
        }
        return;
    }
    played += playing - before;
    const Block& block = blocks[playing % kBuffers];
    position = block.start + GetVoicePosition(voices[0]);
    loops = block.loops;
}

// The channels are pairs of a left and a right one. If their number is odd, the first is alone and in the middle.
void Player::TakeVoices(unsigned count) {
    for (Voice* voice : voices) {
        GiveVoiceBack(voice);
    }
    voices.resize(count);
    const unsigned alone = count % 2;
    // More than one pair are parts of the same music, which together would be too loud.
    const float volume = count > 2 ? 0.5f : 1;
    for (unsigned i = 0; i < count; i++) {
        const bool isAlone = i < alone;
        const bool isLeft = (i - alone) % 2 == 0;
        const float mix[(1 + kBusCount) * kSoundChannelCount] = {isAlone || isLeft ? volume : 0,
                                                                 isAlone || !isLeft ? volume : 0};
        voices[i] = TakeVoice(kHighestVoicePriority, nullptr, nullptr);
        SetVoiceMix(voices[i], mix);
        SetVoiceFormat(voices[i], kAdpcm);
        SetVoiceSampleRate(voices[i], static_cast<int>(now.stream.rate));
        SetVoiceCoefficients(voices[i], now.stream.channels[i].coefficients);
    }
}

void Player::Start() {
    if (std::exchange(changesTrack, false)) {
        now = std::exchange(next, {});
        played = gaps = 0;
        isBroken = false;
    }
    wanted = false;
    hasEnded = false;
    TakeVoices(now.stream.GetChannelCount()); // the blocks are free again after this
    made = playing = 0;
    hasNextBlock = true;
    nextBlock = wantedBlock;
    isAfterLoop = false;
    nextLoops = loops = 0;
    position = nextBlock * now.stream.blockLength;
    hasEnded = !AddBlock();
}

bool Player::AddBlock() {
    if (!hasNextBlock) {
        return false;
    }
    const Assets::Stream& stream = now.stream;
    const unsigned index = nextBlock;
    Block& block = blocks[made % kBuffers];
    if (!Assets::ReadBlock(now.source, stream, index, block.bytes)) {
        isBroken = true;
        hasNextBlock = false;
        return false;
    }
    block.start = index * stream.blockLength;
    block.loops = nextLoops;
    const unsigned size = stream.GetBlockSize(index);
    for (std::size_t i = 0; i < voices.size(); i++) {
        // Like the game's, a buffer only has a history where the samples before it are not those that were just played.
        const Assets::AdpcmState state =
            isAfterLoop ? stream.channels[i].loop : stream.blockStates[index * voices.size() + i];
        const AdpcmHistory history = {0, state.last, state.beforeLast};
        const bool isNew = made == 0 || isAfterLoop;
        block.buffers[i] = {block.bytes.data() + i * size, stream.GetBlockLength(index), isNew ? &history : nullptr,
                            nullptr, false, kBufferNew};
        AddVoiceBuffer(voices[i], &block.buffers[i]);
    }
    made++;

    isAfterLoop = index + 1 == stream.blockCount;
    nextBlock = index + 1;
    if (isAfterLoop) {
        hasNextBlock = stream.loops;
        nextBlock = stream.loops ? stream.loopStart / stream.blockLength : 0;
        nextLoops++;
    }
    return true;
}

} // namespace Sounds
