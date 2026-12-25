// Makes streams whose every sample is known.
#pragma once

#include <algorithm>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#include "assets/stream.h"

constexpr unsigned kGroup = 14; // samples in 8 bytes

struct MadeStream {
    unsigned channels = 2;
    unsigned rate = 32728; // the chip's own, so that it plays every sample as it is
    unsigned blockGroups = 24;
    unsigned length = 24 * kGroup * 3 + 73;
    bool loops = false;
    unsigned loopBlock = 0;
    int seed = 1;

    unsigned GetBlockLength() const { return blockGroups * kGroup; }
    unsigned GetBlockCount() const { return (length - 1) / GetBlockLength() + 1; }
    short GetStartState(unsigned channel) const { return static_cast<short>(2000 + 100 * channel); }
    short GetLoopState(unsigned channel) const { return static_cast<short>(-3000 - 100 * channel); }
    short GetBlockState(unsigned block, unsigned channel) const {
        return static_cast<short>(1000 + 10 * block + 200 * channel);
    }
    // The first group of a block repeats the sample before it, which shows where a decoder goes on from.
    bool Repeats(unsigned position) const { return position % GetBlockLength() < kGroup; }
    // From -8 to 7, as if by chance
    int GetNumber(unsigned channel, unsigned position) const {
        if (Repeats(position)) {
            return 0;
        }
        unsigned number = position * 2654435761u ^ (channel * 40503u + static_cast<unsigned>(seed) * 977u) * 69069u;
        number ^= number >> 15;
        return static_cast<int>(number * 2246822519u >> 28) - 8;
    }

    // The samples of a channel from the start of a block on, going round the loop until there are enough of them. Where
    // it loops, the state of the loop also takes the place of the last two samples, which the chip has read but not
    // played by then. In a real recording they are nearly the same.
    std::vector<int> Decode(unsigned channel, unsigned block, std::size_t count) const {
        std::vector<int> samples;
        int last = block ? GetBlockState(block, channel) : GetStartState(channel);
        for (unsigned position = block * GetBlockLength(); samples.size() < count; position++) {
            if (position == length) {
                if (!loops) {
                    break;
                }
                position = loopBlock * GetBlockLength();
                last = GetLoopState(channel);
                samples[samples.size() - 2] = 0;
                samples.back() = last;
            }
            last = Repeats(position) ? last : GetNumber(channel, position) * 512;
            samples.push_back(last);
        }
        return samples;
    }
};

inline void Put(std::string& data, std::size_t offset, unsigned value, int size) {
    for (int i = 0; i < size; i++) {
        data[offset + static_cast<std::size_t>(i)] = static_cast<char>(value >> 8 * i);
    }
}

inline std::string MakeStream(const MadeStream& made) {
    const unsigned blockCount = made.GetBlockCount();
    const unsigned blockSize = made.blockGroups * 8;
    const unsigned lastLength = made.length - (blockCount - 1) * made.GetBlockLength();
    const unsigned lastBytes = (lastLength + kGroup - 1) / kGroup * 8;
    const unsigned lastSize = std::min((lastBytes + 31) / 32 * 32, blockSize);
    constexpr std::size_t kInfo = 0x40;
    constexpr std::size_t kNumbers = 0x20; // from here on everything counts from 8 bytes after the start of the section
    constexpr std::size_t kTable = 0x60;
    const std::size_t entries = kTable + 4 + 8 * std::size_t{made.channels};
    const std::size_t states = (kInfo + 8 + entries + made.channels * std::size_t{8 + 48} + 31) / 32 * 32;
    const std::size_t blocks = (states + 8 + std::size_t{4} * blockCount * made.channels + 31) / 32 * 32;

    std::string data(blocks + 0x20, '\0');
    std::memcpy(data.data(), "CSTM\xFF\xFE", 6);
    Put(data, 0x10, 3, 2);
    Put(data, 0x18, kInfo, 4);
    Put(data, 0x24, static_cast<unsigned>(states), 4);
    Put(data, 0x30, static_cast<unsigned>(blocks), 4);
    std::memcpy(&data[kInfo], "INFO", 4);
    std::memcpy(&data[states], "SEEK", 4);
    std::memcpy(&data[blocks], "DATA", 4);
    const std::size_t info = kInfo + 8;
    Put(data, info + 4, kNumbers, 4);
    Put(data, info + 0x14, kTable, 4);
    const std::size_t numbers = info + kNumbers;
    Put(data, numbers, 2, 1);
    Put(data, numbers + 1, made.loops, 1);
    Put(data, numbers + 2, made.channels, 1);
    const unsigned values[] = {made.rate, made.loopBlock * made.GetBlockLength(), made.length, blockCount, blockSize,
                               made.GetBlockLength(), lastBytes, lastLength, lastSize};
    for (std::size_t i = 0; i < std::size(values); i++) {
        Put(data, numbers + 4 + i * 4, values[i], 4);
    }
    const std::size_t table = info + kTable;
    Put(data, table, made.channels, 4);
    for (unsigned channel = 0; channel < made.channels; channel++) {
        const std::size_t entry = info + entries + channel * std::size_t{8 + 48};
        Put(data, table + 8 + channel * 8, static_cast<unsigned>(entry - table), 4);
        Put(data, entry + 4, 8, 4);
        Put(data, entry + 8 + 2 * 2, 2048, 2); // the second pair of coefficients: the sample before
        Put(data, entry + 8 + 17 * 2, static_cast<unsigned>(made.GetStartState(channel)), 2);
        Put(data, entry + 8 + 20 * 2, static_cast<unsigned>(made.GetLoopState(channel)), 2);
        for (unsigned block = 0; block < blockCount; block++) {
            Put(data, states + 8 + (std::size_t{block} * made.channels + channel) * 4,
                static_cast<unsigned>(made.GetBlockState(block, channel)), 2);
        }
    }
    for (unsigned block = 0; block < blockCount; block++) {
        const bool isLast = block + 1 == blockCount;
        for (unsigned channel = 0; channel < made.channels; channel++) {
            std::string bytes(isLast ? lastSize : blockSize, '\0');
            const unsigned length = isLast ? lastLength : made.GetBlockLength();
            for (unsigned i = 0; i < length; i++) {
                const unsigned position = block * made.GetBlockLength() + i;
                bytes[i / kGroup * 8] = static_cast<char>(made.Repeats(position) ? 0x10 : 0x09);
                const unsigned number = static_cast<unsigned>(made.GetNumber(channel, position)) & 15;
                char& byte = bytes[i / kGroup * 8 + 1 + i % kGroup / 2];
                byte = static_cast<char>(byte | (i % 2 ? number : number << 4));
            }
            data += bytes;
        }
    }
    return data;
}

// Reads from the text itself, so that a test can change it or cut it off while it plays.
inline Assets::StreamSource MakeSource(const std::string& data) {
    return {data.size(), [&data](std::uint64_t offset, void* buffer, std::size_t size) {
                if (offset > data.size() || size > data.size() - offset) {
                    return false;
                }
                std::memcpy(buffer, data.data() + offset, size);
                return true;
            }};
}
