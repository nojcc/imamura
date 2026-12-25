// Decodes every sound in the player's own copy of the game, which IMAMURA_IMAGE names. Without it, the test is skipped.
// Prints counts only.
//
// A looping sound in ADPCM keeps the two samples before its loop, so that the loop can start there. Decoding up to that
// place has to give the same two. A stream keeps two samples of every block, but of the recording from before it was
// packed, so those can only be near.
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "assets/bytes.h"
#include "assets/extract.h"
#include "assets/stream.h"
#include "assets/version.h"
#include "audio/samples.h"
#include "imamura/file.h"
#include "test.h"

using namespace Imamura;
using Assets::CheckedBytes;
using Sound::AdpcmState;

struct Counts {
    int files = 0;
    int channels = 0;
    int loops = 0;
    int differentLoops = 0;
    int blocks = 0;
    int farBlocks = 0;
    unsigned long long samples = 0;
};

static const unsigned char* AsBytes(std::string_view data) {
    return reinterpret_cast<const unsigned char*>(data.data());
}

static AdpcmState Start(const Assets::AdpcmState& state) {
    return {state.last, state.beforeLast};
}

static void DecodeWave(std::string_view data, Counts& counts) {
    const CheckedBytes file(data);
    const std::size_t info = file.Get32(0x18);
    const std::size_t samples = file.Get32(0x24) + 8;
    const auto encoding = static_cast<Sound::Encoding>(file.Get8(info + 8));
    const bool loops = file.Get8(info + 9);
    const unsigned loopStart = file.Get32(info + 0x10);
    const unsigned length = file.Get32(info + 0x14);
    const std::size_t table = info + 0x1C;
    CHECK(encoding == Sound::Encoding::kPcm8 || encoding == Sound::Encoding::kAdpcm);
    counts.files++;
    for (unsigned channel = 0; channel < file.Get32(table); channel++) {
        const std::size_t entry = table + file.Get32(table + 8 + channel * 8);
        const std::string_view bytes =
            file.Get(samples + file.Get32(entry + 4), Sound::GetEncodedSize(encoding, 1, length));
        counts.channels++;
        counts.samples += length;
        if (encoding != Sound::Encoding::kAdpcm) {
            continue;
        }
        const Assets::AdpcmInfo adpcm = Assets::ReadAdpcmInfo(file, entry + file.Get32(entry + 12));
        AdpcmState state = Start(adpcm.start);
        for (unsigned i = 0; i < length; i++) {
            if (loops && i == loopStart) {
                counts.loops++;
                counts.differentLoops += state != Start(adpcm.loop);
            }
            Sound::ReadAdpcm(adpcm.coefficients, AsBytes(bytes), i, state);
        }
    }
}

static void DecodeStream(const Assets::StreamSource& source, Counts& counts) {
    Assets::Stream stream;
    const std::string error = Assets::ReadStream(source, stream);
    if (!error.empty()) {
        std::fprintf(stderr, "%s\n", error.c_str());
        CHECK(false);
    }
    counts.files++;
    const unsigned channels = stream.GetChannelCount();
    counts.channels += static_cast<int>(channels);
    std::vector<AdpcmState> states;
    for (const Assets::AdpcmInfo& adpcm : stream.channels) {
        states.push_back(Start(adpcm.start));
        counts.samples += stream.length;
    }
    std::string bytes;
    for (unsigned block = 0; block < stream.blockCount; block++) {
        CHECK(Assets::ReadBlock(source, stream, block, bytes));
        for (unsigned channel = 0; channel < channels; channel++) {
            AdpcmState& state = states[channel];
            const Assets::AdpcmInfo& adpcm = stream.channels[channel];
            const Assets::AdpcmState& stored = stream.blockStates[std::size_t{block} * channels + channel];
            counts.blocks++;
            counts.farBlocks +=
                std::abs(state.last - stored.last) > 1024 || std::abs(state.beforeLast - stored.beforeLast) > 1024;
            if (stream.loops && block * stream.blockLength == stream.loopStart) {
                counts.loops++;
                counts.differentLoops += state != Start(adpcm.loop);
            }
            const unsigned char* samples = AsBytes(bytes) + std::size_t{channel} * stream.GetBlockSize(block);
            for (unsigned i = 0; i < stream.GetBlockLength(block); i++) {
                Sound::ReadAdpcm(adpcm.coefficients, samples, i, state);
            }
        }
    }
}

static void Print(const char* name, const Counts& counts) {
    std::printf("%s: %d files, %d channels, %llu samples\n", name, counts.files, counts.channels, counts.samples);
    std::printf("  %d loops, %d different; %d blocks, %d far\n", counts.loops, counts.differentLoops, counts.blocks,
                counts.farBlocks);
}

int main() {
    const char* path = std::getenv("IMAMURA_IMAGE");
    if (!path) {
        Skip("IMAMURA_IMAGE is not set");
    }
    const char* error = nullptr;
    Image* image = OpenImage(path, &error);
    CHECK(image && Assets::CheckVersion(image, Assets::kUsa11) == "");
    Counts waves, streams;
    std::string data;
    try {
        for (int i = 0; i < GetImageFileCount(image); i++) {
            char magic[4];
            CHECK(ReadImageFile(image, i, 0, magic, 4));
            const std::string_view kind(magic, 4);
            if (kind != "CSAR" && kind != "CSTM") {
                continue;
            }
            if (kind == "CSTM") {
                DecodeStream({GetImageFileSize(image, i), [&](std::uint64_t offset, void* buffer, std::size_t size) {
                                  return ReadImageFile(image, i, offset, buffer, size);
                              }}, streams);
                continue;
            }
            data.resize(GetImageFileSize(image, i));
            CHECK(ReadImageFile(image, i, 0, data.data(), data.size()));
            // The archive's waves are whole files inside it.
            constexpr std::string_view kWave = "CWAV\xFF\xFE";
            for (std::size_t at = data.find(kWave); at != data.npos; at = data.find(kWave, at + 1)) {
                DecodeWave(std::string_view(data).substr(at), waves);
            }
        }
    } catch (const char* problem) {
        std::fprintf(stderr, "%s\n", problem);
        return 1;
    }
    CloseImage(image);
    Print("waves", waves);
    Print("streams", streams);
    CHECK(waves.files == 801 && streams.files == 137);
    CHECK(waves.differentLoops == 0 && streams.differentLoops == 0 && streams.farBlocks == 0);
    return 0;
}
