#include "assets/stream.h"

namespace Assets {
namespace {

constexpr std::size_t kHeaderSize = 0x40;
constexpr std::size_t kLargestStart = 1 << 20; // of what comes before the blocks. The game's have less than 10 KB
constexpr unsigned kMostChannels = 24; // as many as the 3DS has voices
constexpr unsigned kAdpcm = 2;
constexpr unsigned kGroupSize = 8; // bytes, for 14 samples
constexpr unsigned kGroupLength = 14;

Stream Parse(std::string_view data, std::uint64_t size) {
    const CheckedBytes file(data);
    const std::size_t info = std::size_t{file.Get32(0x18)} + 8;
    const std::size_t states = std::size_t{file.Get32(0x24)} + 8;
    const std::size_t numbers = info + file.Get32(info + 4);
    const std::size_t table = info + file.Get32(info + 0x14);
    Stream stream;
    const unsigned channelCount = file.Get8(numbers + 2);
    stream.loops = file.Get8(numbers + 1) != 0;
    stream.rate = file.Get32(numbers + 4);
    stream.loopStart = file.Get32(numbers + 8);
    stream.length = file.Get32(numbers + 12);
    stream.blockCount = file.Get32(numbers + 16);
    stream.blockSize = file.Get32(numbers + 20);
    stream.blockLength = file.Get32(numbers + 24);
    stream.lastSize = file.Get32(numbers + 36);
    stream.firstBlock = std::uint64_t{file.Get32(0x30)} + 0x20;

    Require(file.Get8(numbers) == kAdpcm, "its samples are not ADPCM");
    Require(channelCount >= 1 && channelCount <= kMostChannels, "it has no channel or too many");
    Require(stream.rate >= 1000 && stream.rate <= 192000, "its sample rate makes no sense");
    Require(stream.blockCount >= 1 && stream.blockSize >= kGroupSize && stream.blockSize % kGroupSize == 0 &&
                stream.blockLength == std::uint64_t{stream.blockSize} / kGroupSize * kGroupLength,
            "its blocks make no sense");
    const std::uint64_t before = std::uint64_t{stream.blockCount - 1} * stream.blockLength;
    Require(stream.length > before && stream.length - before <= stream.blockLength &&
                stream.length - before <= std::uint64_t{stream.lastSize} / kGroupSize * kGroupLength,
            "its length does not fit its blocks");
    Require(!stream.loops || (stream.loopStart < stream.length && stream.loopStart % stream.blockLength == 0),
            "it does not loop to the start of a block");
    Require(stream.lastSize <= stream.blockSize, "its last block is too large");
    const std::uint64_t blocks =
        (std::uint64_t{stream.blockCount - 1} * stream.blockSize + stream.lastSize) * channelCount;
    Require(stream.firstBlock <= size && blocks <= size - stream.firstBlock, "its end is missing");

    for (unsigned channel = 0; channel < channelCount; channel++) {
        const std::size_t entry = table + file.Get32(table + 8 + channel * 8);
        stream.channels.push_back(ReadAdpcmInfo(file, entry + file.Get32(entry + 4)));
    }
    const std::size_t count = std::size_t{stream.blockCount} * channelCount;
    file.Get(states, count * 4); // before anything of that size is made
    stream.blockStates.reserve(count);
    for (std::size_t i = 0; i < count; i++) {
        stream.blockStates.push_back({static_cast<short>(file.GetSigned16(states + i * 4)),
                                      static_cast<short>(file.GetSigned16(states + i * 4 + 2))});
    }
    for (unsigned channel = 0; channel < channelCount; channel++) {
        stream.blockStates[channel] = stream.channels[channel].start;
    }
    return stream;
}

} // namespace

// The coefficients, then the state at the start and at the loop, each after the first byte of its group.
AdpcmInfo ReadAdpcmInfo(const CheckedBytes& file, std::size_t offset) {
    const auto get = [&](std::size_t index) { return static_cast<short>(file.GetSigned16(offset + index * 2)); };
    AdpcmInfo info;
    for (std::size_t i = 0; i < 16; i++) {
        info.coefficients[i] = get(i);
    }
    info.start = {get(17), get(18)};
    info.loop = {get(20), get(21)};
    return info;
}

std::string ReadStream(const StreamSource& source, Stream& stream) {
    char header[kHeaderSize];
    const std::string_view start(header, kHeaderSize);
    if (source.size < kHeaderSize || !source.read(0, header, kHeaderSize) || start.substr(0, 6) != "CSTM\xFF\xFE") {
        return "it is not a stream";
    }
    const std::size_t size = Read32(start, 0x30);
    if (size < kHeaderSize || size > kLargestStart || size > source.size) {
        return "its blocks are not where they can be";
    }
    std::string data(size, '\0');
    if (!source.read(0, data.data(), size)) {
        return "it cannot be read";
    }
    try {
        stream = Parse(data, source.size);
    } catch (const char* error) {
        return error;
    }
    return "";
}

bool ReadBlock(const StreamSource& source, const Stream& stream, unsigned block, std::string& bytes) {
    const std::uint64_t channelCount = stream.channels.size();
    bytes.resize(static_cast<std::size_t>(stream.GetBlockSize(block) * channelCount));
    return source.read(stream.firstBlock + block * channelCount * stream.blockSize, bytes.data(), bytes.size());
}

} // namespace Assets
