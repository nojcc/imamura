// Reads the game's recorded music, the CSTM files. A stream is cut into blocks, so that it can be played without having
// all of it in memory: one block of every channel after the other.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "assets/bytes.h"

namespace Assets {

// The two samples before a place, which ADPCM needs to go on from there.
struct AdpcmState {
    short last = 0;
    short beforeLast = 0;
};

struct AdpcmInfo {
    short coefficients[16];
    AdpcmState start;
    AdpcmState loop;
};

// The short sounds of the game keep a channel's numbers in the same form. Throws when they are outside the file.
AdpcmInfo ReadAdpcmInfo(const CheckedBytes& file, std::size_t offset);

// Where a stream comes from: reads all of the bytes or returns false.
struct StreamSource {
    std::uint64_t size = 0;
    std::function<bool(std::uint64_t offset, void* buffer, std::size_t size)> read;
};

struct Stream {
    unsigned rate = 0; // samples a second
    unsigned length = 0; // in samples, as everything here that does not say bytes
    bool loops = false;
    unsigned loopStart = 0; // where it goes on after its end; the start of a block
    unsigned blockCount = 0;
    unsigned blockLength = 0; // of all but the last block
    unsigned blockSize = 0;   // in bytes, for one channel
    unsigned lastSize = 0;    // the same for the last block, with what fills it up
    std::uint64_t firstBlock = 0; // where the blocks start in the file
    std::vector<AdpcmInfo> channels;
    std::vector<AdpcmState> blockStates; // for each block, that of each channel. Only near, except for the first block

    unsigned GetChannelCount() const { return static_cast<unsigned>(channels.size()); }
    unsigned GetBlockLength(unsigned block) const {
        return block + 1 < blockCount ? blockLength : length - block * blockLength;
    }
    unsigned GetBlockSize(unsigned block) const { return block + 1 < blockCount ? blockSize : lastSize; }
    float GetSeconds(unsigned long long samples) const {
        return static_cast<float>(static_cast<double>(samples) / rate);
    }
};

// Reads what comes before the blocks. Returns why it is not a stream that can be played, or an empty string.
std::string ReadStream(const StreamSource& source, Stream& stream);

// Reads one block: that of the first channel, then that of the next. False when the source no longer has it.
bool ReadBlock(const StreamSource& source, const Stream& stream, unsigned block, std::string& bytes);

} // namespace Assets
