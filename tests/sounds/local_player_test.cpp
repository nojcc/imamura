// Plays every stream in the player's own copy of the game, which IMAMURA_IMAGE names, through the sound chip and
// without a sound device. Without it, the test is skipped. Prints counts only.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>

#include "assets/extract.h"
#include "assets/version.h"
#include "audio/requests.h"
#include "imamura/audio.h"
#include "imamura/file.h"
#include "imamura/time.h"
#include "sounds/player.h"
#include "test.h"

using namespace Imamura;

struct Counts {
    int streams = 0;
    int loops = 0;
    int ends = 0;
    int buffers = 0;
    int gaps = 0;
    int silent = 0;
    unsigned long long samples = 0;
    unsigned long long atLimit = 0; // the largest or smallest a sample can be
};

// To the end, or to the end of the loop and the first block of it again.
static void Play(Sounds::Player& player, const Assets::StreamSource& source, Counts& counts) {
    CHECK(player.Play(source) == "");
    const Assets::Stream stream = player.GetStream();
    const double seconds = stream.GetSeconds(stream.length);
    const int most = static_cast<int>(seconds * kSoundRate / kSoundBlockLength) + 200;
    bool isHeard = false;
    int turns = 0;
    for (; turns < most; turns++) {
        player.RunTurn();
        short samples[kSoundBlockLength * 2];
        Sound::MakeNextBlock(samples);
        for (const short sample : samples) {
            isHeard = isHeard || sample != 0;
            counts.atLimit += sample == 32767 || sample == -32768;
        }
        counts.samples += kSoundBlockLength;
        const Sounds::Player::Status status = player.GetStatus();
        if (status.hasEnded || (status.loops == 1 && status.position > stream.loopStart + stream.blockLength)) {
            break;
        }
    }
    const Sounds::Player::Status status = player.GetStatus();
    CHECK(turns < most && !status.isBroken);
    // It takes as long as it should.
    CHECK(turns > static_cast<int>(seconds * kSoundRate / kSoundBlockLength));
    CHECK(status.hasEnded != stream.loops && status.loops == (stream.loops ? 1 : 0));
    CHECK(status.buffers == static_cast<int>(stream.blockCount) - (stream.loops ? -1 : 1));
    counts.streams++;
    counts.loops += status.loops;
    counts.ends += status.hasEnded;
    counts.buffers += status.buffers;
    counts.gaps += status.gaps;
    counts.silent += !isHeard;
}

int main() {
    const char* path = std::getenv("IMAMURA_IMAGE");
    if (!path) {
        Skip("IMAMURA_IMAGE is not set");
    }
    const char* error = nullptr;
    Image* image = OpenImage(path, &error);
    CHECK(image && Assets::CheckVersion(image, Assets::kUsa11) == "");
    UseManualClock();
    Counts counts;
    {
        const auto player = std::make_unique<Sounds::Player>();
        for (int i = 0; i < GetImageFileCount(image); i++) {
            char magic[4];
            CHECK(ReadImageFile(image, i, 0, magic, 4));
            if (std::string(magic, 4) == "CSTM") {
                Play(*player, {GetImageFileSize(image, i), [=](std::uint64_t offset, void* buffer, std::size_t size) {
                                   return ReadImageFile(image, i, offset, buffer, size);
                               }}, counts);
            }
        }
    }
    CloseImage(image);
    std::printf("%d streams, %.0f seconds: %d played to their end, %d looped\n", counts.streams,
                static_cast<double>(counts.samples) / kSoundRate, counts.ends, counts.loops);
    std::printf("%d changes of the buffer, %d gaps, %d silent, %llu samples at the limit\n", counts.buffers,
                counts.gaps, counts.silent, counts.atLimit);
    CHECK(counts.streams == 137 && counts.gaps == 0 && counts.silent == 0);
    return 0;
}
