// Decodes every sound in the player's own copy of the game, which IMAMURA_IMAGE names. Without it, the test is skipped.
// Prints counts only.
//
// A looping sound in ADPCM keeps the two samples before its loop, so that the loop can start there. Decoding up to that
// place has to give the same two. A stream keeps two samples of every block, but of the recording from before it was
// packed, so those can only be near.
#include <cstdlib>
#include <string>
#include <string_view>

#include "assets/bytes.h"
#include "assets/extract.h"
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

struct Adpcm {
    short coefficients[16];
    AdpcmState start;
    AdpcmState loop;
};

// Both kinds of file keep a channel's numbers in the same form: the coefficients, then the state at the start and at
// the loop, each after the first byte of its group.
static Adpcm ReadAdpcmInfo(const CheckedBytes& file, std::size_t offset) {
    const auto get = [&](std::size_t index) { return static_cast<short>(file.GetSigned16(offset + index * 2)); };
    Adpcm info;
    for (std::size_t i = 0; i < 16; i++) {
        info.coefficients[i] = get(i);
    }
    info.start = {get(17), get(18)};
    info.loop = {get(20), get(21)};
    return info;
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
        const Adpcm adpcm = ReadAdpcmInfo(file, entry + file.Get32(entry + 12));
        AdpcmState state = adpcm.start;
        for (unsigned i = 0; i < length; i++) {
            if (loops && i == loopStart) {
                counts.loops++;
                counts.differentLoops += state != adpcm.loop;
            }
            Sound::ReadAdpcm(adpcm.coefficients, AsBytes(bytes), i, state);
        }
    }
}

static void DecodeStream(std::string_view data, Counts& counts) {
    const CheckedBytes file(data);
    const std::size_t info = file.Get32(0x18) + 8;
    const std::size_t blockStates = file.Get32(0x24) + 8;
    const std::size_t samples = file.Get32(0x30) + 0x20;
    const std::size_t stream = info + file.Get32(info + 4);
    const std::size_t table = info + file.Get32(info + 0x14);
    const bool loops = file.Get8(stream + 1);
    const unsigned channels = file.Get8(stream + 2);
    const unsigned loopStart = file.Get32(stream + 8);
    const unsigned length = file.Get32(stream + 12);
    const unsigned blockCount = file.Get32(stream + 16);
    const unsigned blockSize = file.Get32(stream + 20);
    const unsigned blockLength = file.Get32(stream + 24);
    const unsigned lastSize = file.Get32(stream + 36); // with what fills it up
    CHECK(file.Get8(stream) == 2 && blockLength == blockSize / 8 * 14);
    counts.files++;
    for (unsigned channel = 0; channel < channels; channel++) {
        const std::size_t entry = table + file.Get32(table + 8 + channel * 8);
        const Adpcm adpcm = ReadAdpcmInfo(file, entry + file.Get32(entry + 4));
        AdpcmState state = adpcm.start;
        counts.channels++;
        counts.samples += length;
        for (unsigned block = 0; block < blockCount; block++) {
            const unsigned size = block + 1 < blockCount ? blockSize : lastSize;
            const std::string_view bytes =
                file.Get(samples + static_cast<std::size_t>(block) * blockSize * channels + channel * size, size);
            const std::size_t stored = blockStates + (block * channels + channel) * 4;
            counts.blocks++;
            counts.farBlocks += std::abs(state.last - file.GetSigned16(stored)) > 1024 ||
                                std::abs(state.beforeLast - file.GetSigned16(stored + 2)) > 1024;
            const unsigned first = block * blockLength;
            for (unsigned i = 0; i < blockLength && first + i < length; i++) {
                if (loops && first + i == loopStart) {
                    counts.loops++;
                    counts.differentLoops += state != adpcm.loop;
                }
                Sound::ReadAdpcm(adpcm.coefficients, AsBytes(bytes), i, state);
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
            data.resize(GetImageFileSize(image, i));
            CHECK(ReadImageFile(image, i, 0, data.data(), data.size()));
            if (kind == "CSTM") {
                DecodeStream(data, streams);
                continue;
            }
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
