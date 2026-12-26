// Plays made-up streams block by block, without a sound device, and compares every sample.
#include "sounds/player.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <string>
#include <vector>

#include "audio/voices.h"
#include "imamura/audio.h"
#include "stream_builder.h"
#include "test.h"

using namespace Imamura;

typedef std::array<int, 2> Sides; // left and right

// The player and what is heard of it.
struct Session {
    void Take() {
        short samples[kSoundBlockLength * 2];
        Sound::TakeBlock(samples);
        for (int i = 0; i < kSoundBlockLength; i++) {
            heard.push_back({samples[i * 2], samples[i * 2 + 1]});
        }
    }
    void Run(int blocks) {
        for (int i = 0; i < blocks; i++) {
            player.RunTurn();
            Take();
        }
    }
    void Play(const std::string& data) { CHECK(player.Play(MakeSource(data)) == ""); }
    bool IsSilent(std::size_t from) const {
        return std::all_of(heard.begin() + static_cast<std::ptrdiff_t>(from), heard.end(),
                           [](const Sides& sample) { return sample == Sides{0, 0}; });
    }

    Sounds::Player player;
    std::vector<Sides> heard;
};

// What a stream gives from a block on: the channels are pairs, and the first of an odd number is on both sides.
static std::vector<Sides> Expect(const MadeStream& made, unsigned block, std::size_t count) {
    std::vector<Sides> sum;
    for (unsigned channel = 0; channel < made.channels; channel++) {
        const std::vector<int> samples = made.Decode(channel, block, count);
        sum.resize(samples.size());
        const bool isAlone = made.channels % 2 == 1 && channel == 0;
        const bool isLeft = (channel - made.channels % 2) % 2 == 0;
        for (std::size_t i = 0; i < samples.size(); i++) {
            const int sample = made.channels > 2 ? samples[i] / 2 : samples[i];
            sum[i][0] += isAlone || isLeft ? sample : 0;
            sum[i][1] += isAlone || !isLeft ? sample : 0;
        }
    }
    return sum;
}

static int GetPart(int sample, std::size_t count) {
    return sample * static_cast<int>(count) / kSoundBlockLength;
}

// From a place on, the samples are heard, and silence after their end. What was heard before gets quiet within a block.
static void Compare(const std::vector<Sides>& heard, const std::vector<Sides>& expected, std::size_t from = 0) {
    CHECK(heard.size() > from);
    for (std::size_t i = 0; from + i < heard.size(); i++) {
        for (std::size_t side = 0; side < 2; side++) {
            int sample = i < expected.size() ? expected[i][side] : 0;
            if (from > 0 && i < kSoundBlockLength) {
                sample += GetPart(heard[from - 1][side], kSoundBlockLength - 1 - i);
            }
            if (std::abs(heard[from + i][side] - sample) > 1) {
                std::fprintf(stderr, "sample %zu of side %zu is %d and not %d\n", i, side, heard[from + i][side],
                             sample);
                CHECK(false);
            }
        }
    }
}

static void Reads() {
    MadeStream made;
    made.loops = true;
    made.loopBlock = 2;
    const std::string data = MakeStream(made);
    Assets::Stream stream;
    CHECK(Assets::ReadStream(MakeSource(data), stream) == "");
    CHECK(stream.rate == 32728 && stream.length == made.length && stream.loops && stream.loopStart == 24 * 14 * 2);
    CHECK(stream.GetChannelCount() == 2 && stream.blockCount == 4 && stream.blockLength == 24 * 14);
    CHECK(stream.GetBlockLength(2) == 24 * 14 && stream.GetBlockLength(3) == 73);
    CHECK(stream.GetBlockSize(2) == 192 && stream.GetBlockSize(3) == 64);
    CHECK(stream.channels[1].coefficients[2] == 2048 && stream.channels[1].coefficients[3] == 0);
    CHECK(stream.channels[1].start.last == 2100 && stream.channels[1].loop.last == -3100);
    CHECK(stream.blockStates[1].last == 2100 && stream.blockStates[7].last == 1230);
    CHECK(stream.GetSeconds(32728 * 3) == 3);
    std::string bytes;
    CHECK(Assets::ReadBlock(MakeSource(data), stream, 1, bytes) && bytes == data.substr(stream.firstBlock + 384, 384));
    CHECK(Assets::ReadBlock(MakeSource(data), stream, 3, bytes) && bytes == data.substr(stream.firstBlock + 1152));
}

static void Refused() {
    const auto refuse = [](std::size_t offset, unsigned value, int size, const char* reason) {
        MadeStream made;
        made.loops = true;
        std::string data = MakeStream(made);
        Put(data, offset, value, size);
        Assets::Stream stream;
        const std::string error = Assets::ReadStream(MakeSource(data), stream);
        if (error != reason) {
            std::fprintf(stderr, "0x%zX: %s\n", offset, error.c_str());
            CHECK(false);
        }
    };
    constexpr std::size_t kNumbers = 0x68;
    const char* blocks = "its blocks make no sense";
    const char* length = "its length does not fit its blocks";
    refuse(0, 'X', 1, "it is not a stream");
    refuse(4, 0xFFFE, 2, "it is not a stream"); // the other byte order
    refuse(0x30, 0x7FFFFFFF, 4, "its blocks are not where they can be");
    refuse(0x30, 0, 4, "its blocks are not where they can be");
    refuse(0x18, 0xFFFFFFF0, 4, "an offset is outside it");
    refuse(0x24, 0xFFFFFFF0, 4, "an offset is outside it");
    refuse(kNumbers, 1, 1, "its samples are not ADPCM");
    refuse(kNumbers + 2, 0, 1, "it has no channel or too many");
    refuse(kNumbers + 2, 25, 1, "it has no channel or too many");
    refuse(kNumbers + 4, 0, 4, "its sample rate makes no sense");
    refuse(kNumbers + 4, 0xFFFFFFFF, 4, "its sample rate makes no sense");
    refuse(kNumbers + 8, 14, 4, "it does not loop to the start of a block");
    refuse(kNumbers + 8, 24 * 14 * 4, 4, "it does not loop to the start of a block");
    refuse(kNumbers + 12, 24 * 14 * 3, 4, length);
    refuse(kNumbers + 12, 24 * 14 * 5, 4, length);
    refuse(kNumbers + 12, 24 * 14 * 3 + 14 * 8 + 1, 4, length); // more than its last bytes hold
    refuse(kNumbers + 16, 0, 4, blocks);
    refuse(kNumbers + 16, 0xFFFFFFFF, 4, length);
    refuse(kNumbers + 20, 0, 4, blocks);
    refuse(kNumbers + 20, 196, 4, blocks);
    refuse(kNumbers + 24, 14, 4, blocks);
    refuse(kNumbers + 36, 200, 4, "its last block is too large");

    const std::string whole = MakeStream({});
    Assets::Stream stream;
    const std::string cut = whole.substr(0, whole.size() - 1);
    CHECK(Assets::ReadStream(MakeSource(cut), stream) == "its end is missing");
    // A size that makes no sense is refused before anything of that size is made.
    std::string huge = whole;
    Put(huge, 0x30, 0x40000000, 4);
    CHECK(Assets::ReadStream({0x50000000, MakeSource(huge).read}, stream) == "its blocks are not where they can be");
    CHECK(Assets::ReadStream({whole.size(), [](auto...) { return false; }}, stream) == "it is not a stream");
}

// Cut off anywhere or with any byte changed, a stream is refused or played, and nothing outside it is read.
static void Damaged() {
    Session session;
    const std::string whole = MakeStream({});
    for (std::size_t size = 0; size < whole.size(); size++) {
        const std::string cut = whole.substr(0, size);
        CHECK(session.player.Play(MakeSource(cut)) != "");
    }
    Assets::Stream stream;
    CHECK(Assets::ReadStream(MakeSource(whole), stream) == "");
    int playedCount = 0;
    for (std::size_t i = 0; i < stream.firstBlock; i++) {
        for (const int change : {0x01, 0x80, 0xFF}) {
            std::string data = whole;
            data[i] = static_cast<char>(data[i] ^ change);
            if (session.player.Play(MakeSource(data)) == "") {
                playedCount++;
                session.Run(4);
            }
        }
    }
    CHECK(playedCount > 100);
}

static void Plays() {
    // One channel is in the middle, and so is the first of three.
    for (const unsigned channels : {1u, 2u, 3u, 7u, 8u}) {
        MadeStream made;
        made.channels = channels;
        const std::string data = MakeStream(made);
        Session session;
        session.Play(data);
        CHECK(session.player.GetStream().GetChannelCount() == channels);
        session.Run(5);
        CHECK(!session.player.GetStatus().hasEnded && session.player.GetStatus().position > 0);
        session.Run(10);
        const std::vector<Sides> expected = Expect(made, 0, 100000);
        CHECK(expected.size() == made.length);
        // All of it, once, and then nothing
        CHECK(session.heard.size() > made.length);
        Compare(session.heard, expected);
        const Sounds::Player::Status status = session.player.GetStatus();
        CHECK(status.hasEnded && !status.isBroken && status.position == made.length);
        CHECK(status.gaps == 0 && status.loops == 0 && status.buffers == 3);
    }
}

// Half as many samples a second take twice as long, with one more between every two, on a curve through four.
static void Rates() {
    MadeStream made;
    made.rate = 32728 / 2;
    const std::string data = MakeStream(made);
    Session session;
    session.Play(data);
    session.Run(20);
    std::vector<Sides> samples = Expect(made, 0, 100000);
    samples.insert(samples.begin(), Sides{});
    samples.resize(samples.size() + 2);
    std::vector<Sides> expected;
    for (std::size_t i = 1; i + 2 < samples.size(); i++) {
        expected.push_back(samples[i]);
        Sides& middle = expected.emplace_back();
        for (std::size_t side = 0; side < 2; side++) {
            middle[side] = (9 * (samples[i][side] + samples[i + 1][side]) - samples[i - 1][side] -
                            samples[i + 2][side]) / 16;
        }
    }
    Compare(session.heard, expected);
    CHECK(session.player.GetStatus().hasEnded && session.player.GetStatus().position == made.length);
}

static void Loops() {
    for (const unsigned loopBlock : {0u, 1u, 3u}) {
        MadeStream made;
        made.loops = true;
        made.loopBlock = loopBlock;
        made.length += loopBlock == 3 ? 200 : 0; // only the last block repeats
        const std::string data = MakeStream(made);
        Session session;
        session.Play(data);
        session.Run(60);
        Compare(session.heard, Expect(made, 0, 60 * 160));
        const Sounds::Player::Status status = session.player.GetStatus();
        // The last turn has seen what the 59 before it played.
        const unsigned again = made.length - loopBlock * 336;
        const unsigned read = 59 * 160 - made.length;
        CHECK(!status.hasEnded && status.gaps == 0 && status.loops == static_cast<int>(read / again) + 1);
        CHECK(status.position == loopBlock * 336 + read % again);
        CHECK(status.buffers > status.loops);
    }
}

static void Pauses() {
    MadeStream made;
    made.length = 24 * 14 * 20;
    const std::string data = MakeStream(made);
    Session session;
    session.Play(data);
    session.Run(10);
    std::vector<Sides> expected = Expect(made, 0, 100000);
    Compare(session.heard, expected);
    session.player.SetPaused(true);
    const std::size_t pausedAt = session.heard.size();
    session.Run(10);
    // It gets quiet and stays where it is.
    Compare(session.heard, {}, pausedAt);
    CHECK(session.player.GetStatus().isPaused && !session.player.GetStatus().hasEnded);
    CHECK(session.player.GetStatus().position == pausedAt);
    session.player.SetPaused(false);
    const std::size_t resumedAt = session.heard.size();
    session.Run(10);
    // It goes on with the very next sample, and gets louder within a block.
    expected.erase(expected.begin(), expected.begin() + static_cast<std::ptrdiff_t>(pausedAt));
    for (std::size_t i = 0; i < kSoundBlockLength; i++) {
        expected[i] = {GetPart(expected[i][0], i + 1), GetPart(expected[i][1], i + 1)};
    }
    Compare(session.heard, expected, resumedAt);
    CHECK(!session.player.GetStatus().isPaused);
    // Pressed twice, while it gets quiet
    session.player.SetPaused(true);
    session.Run(1);
    session.player.SetPaused(false);
    session.Run(8);
    CHECK(session.player.GetStatus().position == 27 * 160 && session.player.GetStatus().gaps == 0);
    CHECK(!session.IsSilent(session.heard.size() - 160));
}

static void Jumps() {
    MadeStream made;
    made.length = 24 * 14 * 20;
    made.loops = true;
    made.loopBlock = 4;
    const std::string data = MakeStream(made);
    Session session;
    session.player.GoTo(5); // nothing is there to go to
    session.Run(2);
    session.Play(data);
    session.player.GoTo(336 * 18 + 100); // before it has begun
    CHECK(session.player.GetStatus().position == 336 * 18);
    session.Run(12);
    // From the start of the block, and then round the loop
    Compare(session.heard, Expect(made, 18, 10000), 2 * 160);
    CHECK(session.player.GetStatus().loops == 1);
    const std::size_t jumpedAt = session.heard.size();
    session.player.GoTo(336 * 7);
    CHECK(session.player.GetStatus().position == 336 * 7);
    session.Run(12);
    Compare(session.heard, Expect(made, 7, 10000), jumpedAt);
    CHECK(session.player.GetStatus().loops == 0);
    // While it is paused, it stays so.
    session.player.SetPaused(true);
    session.player.GoTo(0xFFFFFFFF);
    session.Run(4);
    CHECK(session.IsSilent(session.heard.size() - 160) && session.player.GetStatus().position == 336 * 19);
    const std::size_t resumedAt = session.heard.size();
    session.player.SetPaused(false);
    session.Run(8);
    // Nothing of it was heard yet, so it does not have to get louder.
    Compare(session.heard, Expect(made, 19, 10000), resumedAt);

    // After the end
    MadeStream other;
    const std::string ends = MakeStream(other);
    session.Play(ends);
    session.Run(20);
    CHECK(session.player.GetStatus().hasEnded);
    const std::size_t againAt = session.heard.size();
    session.player.GoTo(0);
    CHECK(!session.player.GetStatus().hasEnded);
    session.Run(20);
    Compare(session.heard, Expect(other, 0, 10000), againAt);
    CHECK(session.player.GetStatus().hasEnded && session.player.GetStatus().gaps == 0);
}

static void Switches() {
    std::vector<MadeStream> made(4);
    std::vector<std::string> data;
    for (std::size_t i = 0; i < made.size(); i++) {
        made[i].length = 336 * 30;
        made[i].seed = static_cast<int>(i) + 5;
        made[i].channels = i == 1 ? 5 : 2; // the voices that are too many go silent
        data.push_back(MakeStream(made[i]));
    }
    Session session;
    for (const std::size_t i : {0, 1, 2}) {
        const std::size_t startedAt = session.heard.size();
        session.Play(data[i]);
        CHECK(session.player.GetStream().GetChannelCount() == made[i].channels);
        CHECK(session.player.GetStatus().position == 0);
        session.Run(12);
        Compare(session.heard, Expect(made[i], 0, 100000), startedAt);
    }
    // Each takes the place of the one before, even if nothing of that was heard.
    session.Play(data[0]);
    session.Run(1);
    session.Play(data[1]);
    session.Run(1);
    session.Play(data[3]);
    session.Run(2);
    session.Play(data[0]);
    session.Play(data[3]);
    const std::size_t startedAt = session.heard.size();
    session.Run(12);
    Compare(session.heard, Expect(made[3], 0, 100000), startedAt);
    // One that is refused changes nothing.
    const std::string nothing = "nothing";
    CHECK(session.player.Play(MakeSource(nothing)) != "");
    session.Run(1);
    CHECK(session.player.GetStatus().position > 0 && !session.IsSilent(session.heard.size() - 160));
}

// What is left of a file that becomes shorter is played to its end.
static void Shortened() {
    MadeStream made;
    made.length = 336 * 30;
    std::string data = MakeStream(made);
    Session session;
    session.Play(data);
    session.Run(4);
    data.resize(data.size() - 192 * 2 * 22); // 8 blocks are left
    session.Run(30);
    const Sounds::Player::Status status = session.player.GetStatus();
    CHECK(status.isBroken && status.hasEnded && status.gaps == 0);
    Compare(session.heard, Expect(made, 0, 336 * 8));
    // Nothing is left of it.
    data.clear();
    session.player.GoTo(0);
    session.Run(4);
    CHECK(session.player.GetStatus().isBroken && session.player.GetStatus().hasEnded);
    const std::string other = MakeStream({});
    session.Play(other);
    session.Run(5);
    CHECK(!session.player.GetStatus().isBroken && !session.IsSilent(session.heard.size() - 160));
}

// Five blocks of 28 samples are shorter than what is heard in a turn. The player says so and goes on.
static void Gaps() {
    MadeStream made;
    made.blockGroups = 2;
    made.length = 28 * 40;
    const std::string data = MakeStream(made);
    Session session;
    session.Play(data);
    session.Run(10);
    std::vector<Sides> expected = Expect(made, 0, 100000);
    for (std::size_t start = 140; start < expected.size(); start += 160) {
        expected.insert(expected.begin() + static_cast<std::ptrdiff_t>(start), 20, Sides{});
    }
    Compare(session.heard, expected);
    const Sounds::Player::Status status = session.player.GetStatus();
    CHECK(status.gaps == 7 && status.hasEnded && status.position == made.length && status.buffers == 39);
}

// The device needs two blocks for each turn of the program. The voices make the second one by themselves. A turn sees
// where they were after the first one of the turn before.
static void Late() {
    MadeStream made;
    made.length = 336 * 80;
    const std::string data = MakeStream(made);
    Session session;
    session.Play(data);
    for (const unsigned block : {0u, 20u, 40u, 5u, 30u}) {
        session.player.GoTo(336 * block);
        const std::size_t startedAt = session.heard.size();
        for (int i = 0; i < 25; i++) {
            session.player.RunTurn();
            session.Take();
            session.Take();
        }
        Compare(session.heard, Expect(made, block, 100000), startedAt);
        CHECK(session.player.GetStatus().gaps == 0 && session.player.GetStatus().position == 336 * block + 47 * 160);
    }
}

// The program is five blocks ahead of the device, which changes nothing about what is heard.
static void Early() {
    MadeStream made;
    made.length = 336 * 30;
    const std::string data = MakeStream(made);
    Session session;
    session.Play(data);
    for (const unsigned block : {0u, 11u}) {
        session.player.GoTo(336 * block);
        const std::size_t startedAt = session.heard.size();
        for (int i = 0; i < 4; i++) {
            for (int turn = 0; turn < 5; turn++) {
                session.player.RunTurn();
            }
            for (int turn = 0; turn < 5; turn++) {
                session.Take();
            }
        }
        Compare(session.heard, Expect(made, block, 100000), startedAt);
        CHECK(session.player.GetStatus().gaps == 0 && session.player.GetStatus().position == 336 * block + 19 * 160);
    }
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"reads", Reads},     {"refused", Refused},   {"damaged", Damaged},
                              {"plays", Plays},     {"rates", Rates},     {"loops", Loops},       {"pauses", Pauses},
                              {"jumps", Jumps},     {"switches", Switches}, {"shortened", Shortened},
                              {"gaps", Gaps},       {"late", Late},         {"early", Early}};
    return RunCase(cases, argc, argv);
}
