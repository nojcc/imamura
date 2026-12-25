#include "imamura/sound_requests.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <thread>
#include <vector>

#include <SDL3/SDL_hints.h>

#include "audio/chip.h"
#include "audio/requests.h"
#include "imamura/audio.h"
#include "imamura/memory.h"
#include "imamura/sound_memory.h"
#include "imamura/time.h"
#include "test.h"

using namespace Imamura;
using namespace Imamura::Sound;

constexpr unsigned kPlace = kMainMemory + 0x1000;
constexpr unsigned kLength = 100000;

// Curves that are straight lines and add up to about 1, after some other bytes
static std::vector<short> MakeProgram(int before) {
    std::vector<short> program(static_cast<std::size_t>(before), 0x1234);
    for (int i = 0; i < kCurveCount * kCurvePlaces; i++) {
        const int place = i % kCurvePlaces;
        const short edge = static_cast<short>(i / kCurvePlaces * 100); // to tell them apart
        const short weights[] = {edge, static_cast<short>((127 - place) * 258), static_cast<short>(place * 258), edge};
        program.insert(program.end(), weights, weights + 4);
    }
    program.insert(program.end(), 50, 0x4321);
    return program;
}

// Does with the chip what the game's sound driver does.
struct Driver {
    Handle turn = NewEvent(false);
    Handle semaphore = 0;
    Region* regions[2] = {};
    unsigned short count = 4;
    short samples[kSoundBlockLength * 2] = {};

    void Load() {
        const std::vector<short> program = MakeProgram(100);
        bool isLoaded = false;
        CHECK(dspInit() == 0);
        CHECK(DSP_LoadComponent(program.data(), static_cast<unsigned>(program.size() * 2), 0xFF, 0xFF, &isLoaded) == 0);
        CHECK(isLoaded);
        CHECK(DSP_RegisterInterruptEvents(turn, kPipeInterrupt, 2) == 0 && DSP_GetSemaphoreHandle(&semaphore) == 0);
        CHECK(DSP_SetSemaphoreMask(0x2000) == 0);
    }
    static void Send(unsigned command) {
        CHECK(DSP_WriteProcessPipe(2, &command, 4) == 0 && DSP_SetSemaphore(0x4000) == 0);
    }
    void ReadAddresses() {
        unsigned short number = 0;
        unsigned short read = 0;
        CHECK(DSP_ReadPipeIfPossible(2, 0, &number, 2, &read) == 0 && number == 15 && read == 2);
        unsigned short addresses[16];
        CHECK(DSP_ReadPipeIfPossible(2, 0, addresses, 32, &read) == 0 && read == 0); // more than there is
        CHECK(DSP_ReadPipeIfPossible(2, 0, addresses, 30, &read) == 0 && read == 30);
        for (unsigned i = 0; i < 2; i++) {
            const auto find = [&](int block) {
                void* pointer = nullptr;
                CHECK(DSP_ConvertProcessAddressFromDspDram(addresses[block] | i << 16, &pointer) == 0);
                return pointer;
            };
            Region* region = reinterpret_cast<Region*>(static_cast<char*>(find(1)) - offsetof(Region, voices));
            CHECK(find(0) == &region->count && find(2) == region->statuses && find(3) == region->coefficients);
            CHECK(find(4) == &region->mixer && find(5) == region->chipStatus && find(6) == region->heard);
            CHECK(find(7) == region->buses && find(9) == region->debug);
            regions[i] = region;
        }
    }
    void Start() {
        Load();
        Send(0);
        ReadAddresses();
        count = 4;
        MixerRecord& mixer = Get().mixer;
        mixer.volume = 0.5f;
        mixer.output = 2;
        mixer.changes = MixerRecord::kVolume | MixerRecord::kOutput;
        Finish();
    }
    // The region the program writes to, which also has what the chip said last.
    Region& Get() { return *regions[count & 1]; }
    void Finish() {
        Get().count = count;
        count++;
        CHECK(SignalEvent(semaphore));
    }
    void Make() { MakeNextBlock(samples); }
    // Finishes, and lets the chip read it and then play a block with it.
    void Play() {
        Finish();
        Make();
        Finish();
        Make();
    }
    int Hear(int i, int side = 0) const { return samples[i * 2 + side]; }

    // A voice that plays 16-bit samples as they are, at full volume on the left.
    VoiceRecord& StartVoice(int number, unsigned address, unsigned length, unsigned short id) {
        VoiceRecord& record = Get().voices[number];
        record.volumes[0][0] = 1;
        record.rate = 1;
        record.interpolation = 2;
        record.isOn = 1;
        record.address = address;
        record.length = length;
        record.position = 0;
        record.form = 1 | 1 << 2;
        record.bufferFlags = 0;
        record.id = id;
        record.changes = VoiceRecord::kVolumes | VoiceRecord::kRate | VoiceRecord::kInterpolation | VoiceRecord::kOn |
                         VoiceRecord::kNewBuffer | VoiceRecord::kPosition;
        return record;
    }
};

static short* Fill(unsigned address, unsigned length, short value) {
    short* samples = static_cast<short*>(GetGraphicsMemory(address, length * 2));
    std::fill_n(samples, length, value);
    return samples;
}

static std::unique_ptr<Driver> StartByHand() {
    UseManualClock();
    auto driver = std::make_unique<Driver>();
    driver->Start();
    driver->Make();
    return driver;
}

static void Start() {
    const auto driver = StartByHand();
    CHECK(std::count(driver->samples, driver->samples + 320, 0) == 320);
    Fill(kPlace, 1000, 8000);
    driver->StartVoice(3, kPlace, 1000, 7);
    driver->Finish();
    driver->Make();
    CHECK(driver->Hear(100) == 0);
    // What the chip says is there at once; the sound begins with the next block.
    const StatusRecord& status = driver->Get().statuses[3];
    CHECK(status.isOn && status.id == 7 && status.position == 0 && !status.hasNewId);
    driver->Finish();
    driver->Make();
    CHECK(driver->Hear(1) == 0 && driver->Hear(2) == 4000 && driver->Hear(2, 1) == 0);
    CHECK(driver->Get().statuses[3].position == 160 && !driver->Get().statuses[2].isOn);
    CHECK(driver->Get().heard[5][0] == 4000);
    // The chip clears what it has read, so nothing starts again.
    CHECK(driver->regions[0]->voices[3].changes == 0 && driver->regions[1]->voices[3].changes == 0);
    CHECK(driver->regions[0]->mixer.changes == 0);
}

static void Records() {
    const auto driver = StartByHand();
    short* samples = Fill(kPlace, kLength, 8000);
    using Record = VoiceRecord;
    VoiceRecord& record = driver->StartVoice(0, kPlace, kLength, 7);
    record.syncCount = 99;
    record.lowPass[0] = 1 << 14;
    record.changes |= Record::kSyncCount | Record::kLowPass; // set, but not turned on
    driver->Play();
    CHECK(driver->Hear(9) == 4000 && driver->Get().statuses[0].syncCount == 99);
    const auto change = [&](unsigned changes, auto set) {
        set(driver->Get().voices[0]);
        driver->Get().voices[0].changes = changes;
        driver->Play();
        return driver->Hear(100);
    };
    CHECK(change(Record::kFilters, [](Record& r) { r.filters = 1; }) == 2000);
    CHECK(change(Record::kFilters | Record::kTwoPole, [](Record& r) {
              r.filters = 2;
              r.twoPole[4] = 1 << 12;
          }) == 1000);
    // The four others, in the chip's order. The samples before are the same, so all of them count: 1/4 + 1/4 + 1/4 in,
    // and 1/4 of what was played before, which settles at 1.
    CHECK(change(Record::kTwoPole, [](Record& r) { r.twoPole[2] = r.twoPole[3] = r.twoPole[1] = 1 << 12; }) == 3999);
    CHECK(change(Record::kFilters, [](Record& r) { r.filters = 0; }) == 4000);
    // Which number is for which sample: after a single loud one, each is heard by itself.
    for (int number = 0; number < 5; number++) {
        std::fill_n(samples, 200, static_cast<short>(0));
        samples[50] = 16000;
        VoiceRecord& single = driver->StartVoice(1, kPlace, 200, 9);
        single.filters = 2;
        std::fill_n(single.twoPole, 5, static_cast<short>(0));
        single.twoPole[4] = 1 << 14;
        single.twoPole[number] = 1 << 13;
        single.changes |= Record::kFilters | Record::kTwoPole;
        driver->Get().voices[0].changes = Record::kReset;
        driver->Play();
        const int before = number == 0 || number == 2 ? 2 : number == 4 ? 0 : 1;
        CHECK(driver->Hear(52) == (number == 4 ? 4000 : 8000));
        CHECK(driver->Hear(53) == (before == 1 ? 4000 : 0));
        CHECK(driver->Hear(54) == (before == 2 ? 4000 : number == 1 ? 2000 : 0));
    }
    std::fill_n(samples, 200, static_cast<short>(8000));
    record.changes = 0;
    VoiceRecord& back = driver->StartVoice(0, kPlace, kLength, 7);
    back.filters = 0;
    back.changes |= Record::kFilters;
    driver->Play();
    CHECK(driver->Hear(100) == 4000);
    CHECK(change(Record::kRate, [](Record& r) { r.rate = 0; }) == 0);
    CHECK(change(0, [](Record& r) { // not named, so not read
              r.rate = 1;
              r.syncCount = 5;
          }) == 0);
    CHECK(driver->Get().statuses[0].syncCount == 99);
    CHECK(change(Record::kRate, [](Record&) {}) == 4000);
    CHECK(change(Record::kOn, [](Record& r) { r.isOn = 0; }) == 0 && !driver->Get().statuses[0].isOn);

    // A line, and the curve that is one: from 0 to 8000 at half the speed
    samples[0] = 0;
    for (const unsigned char kind : {0, 1, 2}) {
        VoiceRecord& again = driver->StartVoice(0, kPlace, 1000, 8);
        again.rate = 0.5f;
        again.interpolation = kind;
        driver->Play();
        CHECK(driver->Hear(5) == (kind == 2 ? 0 : kind == 1 ? 2000 : 2015));
    }
    // The last two curves also take some of the samples around.
    std::fill_n(samples, 10, static_cast<short>(32000));
    int heard[3];
    for (const unsigned char curve : {0, 1, 0x82}) {
        VoiceRecord& again = driver->StartVoice(0, kPlace, 1000, 8);
        again.interpolation = 0;
        again.curve = curve;
        driver->Play();
        heard[curve & 3] = driver->Hear(4);
    }
    CHECK(heard[0] == 15999 && heard[1] == 16096 && heard[2] == 16194);

    // Reset turns it off and forgets everything it had to play.
    CHECK(change(Record::kReset, [](Record&) {}) == 0);
    CHECK(!driver->Get().statuses[0].isOn && driver->Get().statuses[0].id == 0);
}

static void Volumes() {
    const auto driver = StartByHand();
    Fill(kPlace, kLength, 8000);
    VoiceRecord& record = driver->StartVoice(0, kPlace, kLength, 1);
    record.volumes[0][3] = 0.5f; // rear right
    MixerRecord& mixer = driver->Get().mixer;
    mixer.rearVolume = 0x8000;
    mixer.changes = MixerRecord::kRearVolume;
    driver->Play();
    CHECK(driver->Hear(9) == 4000 && driver->Hear(9, 1) == 2000);
    driver->Get().mixer.output = 0;
    driver->Get().mixer.changes = MixerRecord::kOutput;
    driver->Play();
    CHECK(driver->Hear(9) == 3000 && driver->Hear(9, 1) == 3000);
    driver->Get().mixer.volume = 0.25f;
    driver->Get().mixer.changes = MixerRecord::kVolume;
    driver->Play();
    CHECK(driver->Hear(9) == 1500);
    // Soft clipping, which makes loud sounds a little quieter
    Fill(kPlace, kLength, 32000);
    driver->Get().mixer.volume = 1;
    driver->Get().mixer.output = 1;
    driver->Get().mixer.clipping = 1;
    driver->Get().mixer.changes = MixerRecord::kVolume | MixerRecord::kClipping | MixerRecord::kOutput;
    driver->Play();
    CHECK(driver->Hear(9) > 27000 && driver->Hear(9) < 28000);
}

static void Buffers() {
    const auto driver = StartByHand();
    using Record = VoiceRecord;
    // One that loops, then the queue, each buffer with its own state
    short* samples = Fill(kPlace, 1000, 1000);
    std::fill_n(samples + 500, 500, static_cast<short>(3000));
    driver->StartVoice(0, kPlace, 100, 1).bufferFlags = 2;
    driver->Play();
    CHECK(driver->Get().statuses[0].position == 60 && driver->Hear(159) == 500);
    Record& record = driver->Get().voices[0];
    record.queue[0].address = kPlace + 1000;
    record.queue[0].length = 120;
    record.queue[0].id = 2;
    record.queue[1].id = 3; // not named
    record.queue[1].length = 100;
    record.queued = 1;
    record.id = 1;
    record.length = 100;
    record.bufferFlags = 0;
    record.changes = Record::kQueue | Record::kSameBuffer;
    driver->Finish();
    driver->Make();
    CHECK(record.queued == 0);
    driver->Finish();
    driver->Make();
    // 80 samples were left of the first.
    CHECK(driver->Get().statuses[0].hasNewId && driver->Get().statuses[0].id == 2);
    CHECK(driver->Get().statuses[0].position == 80 && driver->Hear(81) == 500 && driver->Hear(82) == 1500);
    driver->Play();
    CHECK(!driver->Get().statuses[0].hasNewId && !driver->Get().statuses[0].isOn);
    CHECK(driver->Get().statuses[0].lastId == 2);

    // Clearing the queue
    driver->StartVoice(0, kPlace, 500, 4);
    driver->Get().voices[0].queue[1].address = kPlace; // the second place has its turn
    driver->Get().voices[0].queue[1].length = 1000;
    driver->Get().voices[0].queued = 1 << 1;
    driver->Get().voices[0].changes |= Record::kQueue;
    driver->Play();
    driver->Get().voices[0].changes = Record::kNoQueue;
    driver->Play();
    driver->Play();
    CHECK(!driver->Get().statuses[0].isOn && driver->Get().statuses[0].lastId == 4);

    // ADPCM: with the state and the coefficients, the last sample stays.
    std::fill_n(samples, 100, static_cast<short>(0));
    Record& packed = driver->StartVoice(0, kPlace, 100, 5);
    packed.form = 1 | 2 << 2;
    packed.last = 600;
    packed.beforeLast = 400;
    packed.bufferFlags = 1;
    packed.changes |= Record::kCoefficients;
    driver->Get().coefficients[0][0] = 2048;
    driver->Play();
    CHECK(driver->Hear(0) == 200 && driver->Hear(1) == 300 && driver->Hear(90) == 300);

    // Two channels, from the middle, and fading in
    for (int i = 0; i < 1000; i++) {
        samples[i] = static_cast<short>(i % 2 ? 4000 : i < 100 ? 0 : 2000);
    }
    driver->Get().voices[0].changes = Record::kReset;
    driver->Play();
    Record& stereo = driver->StartVoice(0, kPlace, 500, 6);
    stereo.form = 2 | 1 << 2;
    stereo.position = 50;
    stereo.volumes[0][1] = 1;
    driver->Play();
    CHECK(driver->Hear(2) == 1000 && driver->Hear(2, 1) == 2000);
    Record& fading = driver->StartVoice(1, kPlace, 500, 6);
    fading.form = 2 | 1 << 2 | 0x20;
    fading.volumes[0][0] = 0.5f;
    driver->Get().voices[0].changes = Record::kReset;
    driver->Play();
    CHECK(driver->Hear(80) > 200 && driver->Hear(80) < 300 && driver->Hear(159) > 450);
}

static void Effects() {
    const auto driver = StartByHand();
    Fill(kPlace, kLength, 8000);
    VoiceRecord& record = driver->StartVoice(0, kPlace, kLength, 1);
    record.volumes[0][0] = 0;
    record.volumes[1][1] = 1; // not named
    record.volumes[2][1] = 1;
    record.changes |= VoiceRecord::kVolumes << 2;
    MixerRecord& mixer = driver->Get().mixer;
    mixer.isBusOn[1] = 1;
    mixer.returnVolumes[1] = 0.5f;
    mixer.changes = MixerRecord::kBus << 1 | MixerRecord::kReturnVolume << 1;
    driver->Play();
    CHECK(driver->Hear(9, 1) == 0 && driver->Get().buses[1].channels[1][9] == 8000);
    CHECK(driver->Get().buses[0].channels[1][9] == 0);
    // The program's effect: the other way round, and on the other side
    for (int i = 0; i < kSoundBlockLength; i++) {
        driver->Get().buses[1].channels[0][i] = -driver->Get().buses[1].channels[1][i];
        driver->Get().buses[1].channels[1][i] = 0;
    }
    driver->Finish();
    driver->Make();
    CHECK(driver->Hear(9) == 0 && driver->Hear(9, 1) == 0); // the block between, from before the voice played
    driver->Finish();
    driver->Make();
    CHECK(driver->Hear(9) == -2000 && driver->Hear(9, 1) == 0);
}

// The program may write to all of the shared memory until it says that it is done. The thread sanitizer sees it if the
// chip reads or writes any of it before.
static void Untouched() {
    const auto driver = StartByHand();
    driver->Make();
    std::thread chip([&] { driver->Make(); });
    // One at a time, because the sanitizer does not see memset on every system
    for (Region* region : driver->regions) {
        volatile unsigned short* numbers = reinterpret_cast<unsigned short*>(region);
        for (std::size_t i = 0; i < sizeof(Region) / 2; i++) {
            numbers[i] = 0x101;
        }
    }
    chip.join();
    for (const Region* region : driver->regions) {
        const unsigned char* bytes = reinterpret_cast<const unsigned char*>(region);
        CHECK(std::count(bytes, bytes + sizeof(Region), 1) == sizeof(Region));
    }
}

static void ReverbOfChip() {
    const auto driver = StartByHand();
    std::fill_n(Fill(kPlace, 1000, 0) + 10, 1, static_cast<short>(16000));
    VoiceRecord& record = driver->StartVoice(0, kPlace, 1000, 1);
    record.volumes[0][0] = 0;
    record.volumes[1][0] = 1;
    record.changes |= VoiceRecord::kVolumes << 1;
    MixerRecord& mixer = driver->Get().mixer;
    mixer.returnVolumes[0] = 0.5f;
    mixer.changes = MixerRecord::kReverb | MixerRecord::kReturnVolume;
    // Every number has another effect. The second loop is too long to be heard.
    mixer.reverbs[0] = {ReverbRecord::kOn | ReverbRecord::kSettings, 1, 0, 2, {}, 1, 2, {1, 50}, 1, 64, 32, 64, {64, 0},
                        96, 32};
    driver->Finish();
    driver->Make();
    CHECK(driver->regions[1]->mixer.reverbs[0].changes == 0);
    driver->Get().mixer.reverbs[1].isOn = 1; // not named
    std::vector<int> heard;
    for (int i = 0; i < 7; i++) {
        driver->Finish();
        driver->Make();
        heard.insert(heard.end(), driver->samples, driver->samples + 320);
    }
    const auto hear = [&](int block, int sample) {
        return heard[static_cast<std::size_t>(block * 320 + sample * 2)];
    };
    // 16000 is heard at a quarter. The early one is half of it. The rest comes after 2 + 1 blocks: a quarter of it,
    // times 3/4 for the low-pass, and -1/2 for the delay that spreads it. A quarter follows in the next sample. In the
    // next block there is 3/4 of it, and half of the first again.
    CHECK(hear(0, 12) == 0 && hear(1, 12) == 2000 && hear(2, 12) == 0);
    CHECK(std::abs(hear(3, 12) + 375) <= 1 && std::abs(hear(3, 13) + 94) <= 1);
    CHECK(std::abs(hear(4, 12) - 375) <= 1);

    // Only what is named changes: first the settings, so that it stays on, then only whether it is on.
    std::fill_n(static_cast<short*>(GetGraphicsMemory(kPlace, 2000)), 1000, static_cast<short>(8000));
    VoiceRecord& steady = driver->StartVoice(0, kPlace, 1000, 2);
    steady.bufferFlags = 2;
    steady.volumes[0][0] = 0;
    ReverbRecord& other = driver->Get().mixer.reverbs[0];
    other = {ReverbRecord::kSettings, 0, 0, 1, {}, 1, 1, {1, 1}, 1, 128, 0, 0, {0, 0}, 0, 0};
    driver->Get().mixer.reverbs[1].changes = ReverbRecord::kOn; // but not named by the mixer
    driver->Get().mixer.reverbs[1].isOn = 1;
    driver->Get().mixer.changes = MixerRecord::kReverb;
    driver->Play();
    CHECK(driver->Get().mixer.reverbs[1].changes == ReverbRecord::kOn);
    driver->Play();
    CHECK(driver->Hear(100) == 2000);
    ReverbRecord& off = driver->Get().mixer.reverbs[0];
    off = {ReverbRecord::kOn, 1, 0, 1, {}, 1, 1, {1, 1}, 1, 0, 0, 0, {0, 0}, 0, 0}; // these would be silent
    driver->Get().mixer.changes = MixerRecord::kReverb;
    driver->Play();
    driver->Play();
    CHECK(driver->Hear(100) == 2000);
    driver->Get().mixer.reverbs[0].isOn = 0;
    driver->Get().mixer.reverbs[0].changes = ReverbRecord::kOn;
    driver->Get().mixer.changes = MixerRecord::kReverb;
    driver->Play();
    CHECK(driver->Hear(100) == 0); // the bus is off as well
}

// The chip does not wait for a program that is late, and leaves the shared memory alone.
static void Late() {
    const auto driver = StartByHand();
    Fill(kPlace, kLength, 8000);
    driver->StartVoice(0, kPlace, 200, 1);
    driver->Play();
    CHECK(driver->Get().statuses[0].position == 160);
    const Region before = driver->Get();
    driver->Get().voices[0].volumes[0][0] = 0;
    driver->Get().voices[0].changes = VoiceRecord::kVolumes;
    driver->Make();
    CHECK(driver->Hear(9) == 4000 && driver->Hear(100) == 0);
    CHECK(std::memcmp(&before.statuses, &driver->Get().statuses, sizeof(before.statuses)) == 0);
    CHECK(driver->Get().voices[0].changes == VoiceRecord::kVolumes);
    driver->Make();
    // That the buffer came to its end is said later.
    driver->Finish();
    driver->Make();
    CHECK(!driver->Get().statuses[0].isOn && driver->Get().statuses[0].hasNewId);
    driver->Finish();
    driver->Make();
    CHECK(!driver->Get().statuses[0].hasNewId);
}

static bool IsReady() {
    bool isReady = false;
    CHECK(DSP_RecvDataIsReady(0, &isReady) == 0);
    return isReady;
}

static int GetReply() {
    unsigned short value = 9;
    CHECK(DSP_RecvData(0, &value) == 0);
    return value;
}

static void Stop() {
    const auto driver = StartByHand();
    Fill(kPlace, kLength, 8000);
    driver->StartVoice(0, kPlace, kLength, 1);
    driver->Play();
    CHECK(IsReady() && GetReply() == 0);
    Driver::Send(1);
    CHECK(!IsReady());
    driver->Finish();
    driver->Make(); // one more
    CHECK(driver->Hear(9) == 4000 && !IsReady());
    driver->Make();
    CHECK(driver->Hear(9) == 0 && !IsReady());
    driver->Make();
    CHECK(IsReady() && GetReply() == 1);
    // Starting again begins with nothing.
    Driver::Send(0);
    CHECK(IsReady() && GetReply() == 0);
    driver->ReadAddresses();
    CHECK(driver->regions[0]->count == 0 && driver->regions[1]->count == 0);
    driver->count = 4;
    driver->Play();
    CHECK(driver->Hear(9) == 0 && !driver->Get().statuses[0].isOn);
    // What was signalled before a start is not for the memory after it.
    driver->Finish();
    Driver::Send(0);
    driver->regions[0]->voices[0].changes = VoiceRecord::kSyncCount;
    driver->Make();
    CHECK(driver->regions[0]->voices[0].changes == VoiceRecord::kSyncCount);
    // The second command counts when it comes before the first is done.
    Driver::Send(1);
    Driver::Send(0);
    driver->Make();
    CHECK(IsReady() && GetReply() == 0);
    Driver::Send(9); // no such command
    CHECK(GetReply() == 0);
}

static void Sleep() {
    const auto driver = StartByHand();
    Fill(kPlace, kLength, 8000);
    driver->StartVoice(0, kPlace, kLength, 1);
    driver->Play();
    Driver::Send(3);
    for (int i = 0; i < 3; i++) {
        driver->Make();
        CHECK(!IsReady());
    }
    driver->Make();
    CHECK(IsReady() && GetReply() == 1 && driver->Hear(9) == 0);
    Driver::Send(2);
    driver->ReadAddresses();
    driver->count = 4;
    driver->Play();
    CHECK(driver->Hear(9) == 4000 && driver->Get().statuses[0].isOn);
}

static void Curves() {
    Curve curves[kCurveCount];
    const std::vector<short> program = MakeProgram(7);
    const unsigned size = static_cast<unsigned>(program.size() * 2);
    CHECK(FindCurves(program.data(), size, curves) && curves[2].weights[1][0] == 200 && curves[0].weights[1][2] == 258);
    CHECK(FindCurves(program.data(), size - 100, curves) && !FindCurves(program.data(), size - 102, curves));
    CHECK(!FindCurves(program.data(), 0, curves) && !FindCurves(nullptr, 0, curves));
    std::vector<short> damaged = program;
    damaged[7 + 500]++;
    CHECK(!FindCurves(damaged.data(), size, curves));
    // Mirrored, but they do not add up
    std::vector<short> zeros(4000);
    CHECK(!FindCurves(zeros.data(), 8000, curves));

    // A chip without them follows lines.
    UseManualClock();
    Chip chip;
    chip.Load(zeros.data(), 8000);
    const unsigned start = 0;
    CHECK(chip.Write(2, &start, 4));
    Region& region = *static_cast<Region*>(chip.GetMemory(0x8000));
    short* samples = Fill(kPlace, 100, 8000);
    samples[0] = 0;
    region.count = 4;
    region.mixer.volume = 0.5f;
    region.mixer.changes = MixerRecord::kVolume;
    VoiceRecord& record = region.voices[0];
    record.volumes[0][0] = 1;
    record.rate = 0.5f;
    record.isOn = 1;
    record.address = kPlace;
    record.length = 100;
    record.form = 1 | 1 << 2;
    record.changes = VoiceRecord::kVolumes | VoiceRecord::kRate | VoiceRecord::kInterpolation | VoiceRecord::kOn |
                     VoiceRecord::kNewBuffer | VoiceRecord::kPosition;
    short heard[320];
    chip.MakeBlock(true, heard);
    chip.MakeBlock(false, heard);
    CHECK(heard[10] == 2000);
    CHECK(chip.GetMemory(0x1FFFF));
    CHECK(!chip.GetMemory(0xFFFFFFFF) && !chip.GetMemory(0x20000));
}

static void Handles() {
    UseManualClock();
    Driver driver;
    CHECK(DSP_RegisterInterruptEvents(12345, 2, 2) == static_cast<int>(0xD8E007F7));
    driver.Load();
    CHECK(CloseHandle(driver.turn)); // the library has its own
    driver.turn = NewEvent(true);
    CHECK(DSP_RegisterInterruptEvents(driver.turn, 2, 2) == 0);
    const Handle reply = NewEvent(true);
    CHECK(DSP_RegisterInterruptEvents(reply, 0, 0) == 0);
    CHECK(CloseHandle(driver.semaphore) && DSP_GetSemaphoreHandle(&driver.semaphore) == 0);
    static Driver* shared = &driver;
    static Handle sharedReply = reply;
    const auto run = [](void*) {
        const auto isSignalled = [](Handle event) { return Wait(event, 0) == kSignalled; };
        CHECK(!isSignalled(shared->turn));
        Driver::Send(0);
        CHECK(isSignalled(shared->turn));
        shared->ReadAddresses();
        ClearEvent(shared->turn);
        shared->Make(); // without the program, which still has its turn
        CHECK(isSignalled(shared->turn));
        shared->Finish(); // so this one was not for the next block
        CHECK(!isSignalled(shared->turn));
        shared->Make();
        CHECK(isSignalled(shared->turn) && !isSignalled(sharedReply));
        ClearEvent(shared->turn);
        Driver::Send(1);
        shared->Make();
        ClearEvent(shared->turn);
        shared->Make();
        shared->Make();
        CHECK(!isSignalled(shared->turn) && isSignalled(sharedReply));
        CHECK(DSP_RegisterInterruptEvents(0, 2, 2) == 0);
        Driver::Send(0);
        shared->Make();
        CHECK(!isSignalled(shared->turn));
    };
    RunProgram(run, nullptr, 30, nullptr);
}

// The count of the blocks begins again after 65535.
static void Wrap() {
    const auto driver = StartByHand();
    Fill(kPlace, kLength, 8000);
    driver->StartVoice(0, kPlace, kLength, 1);
    driver->Play();
    unsigned position = driver->Get().statuses[0].position;
    driver->count = 65532;
    driver->regions[1]->count = 65531;
    for (int i = 0; i < 8; i++) {
        driver->Finish();
        if (driver->count == 0) {
            driver->count = 2; // as the game does
        }
        driver->Make();
        position += 160;
        CHECK(driver->Get().statuses[0].position == position);
    }
}

// The chip on its own thread, with the clock and no device
static void Thread() {
    static Driver driver;
    static int blocks;
    using Clock = std::chrono::steady_clock;
    static Clock::duration time;
    Fill(kPlace, kLength, 8000);
    driver.Start();
    const auto run = [](void*) {
        CHECK(Wait(driver.turn, 1'000'000'000) == kSignalled);
        driver.StartVoice(0, kPlace, kLength, 1);
        driver.Finish();
        const Clock::time_point start = Clock::now();
        unsigned last = 0;
        for (blocks = 0; blocks < 100; blocks++) {
            CHECK(Wait(driver.turn, 1'000'000'000) == kSignalled);
            const StatusRecord& status = driver.Get().statuses[0];
            CHECK(status.isOn && status.position >= last && status.position % 160 == 0);
            last = status.position;
            driver.Finish();
        }
        CHECK(last > 0);
        time = Clock::now() - start;
        // A program that is a little late misses nothing, because some blocks are ready. A few tries, for a busy
        // machine, each after enough turns in time to have them ready again.
        bool isWaitedFor = false;
        for (int i = 0; i < 20 && !isWaitedFor; i++) {
            for (int turn = 0; turn < 20; turn++) {
                CHECK(Wait(driver.turn, 1'000'000'000) == kSignalled);
                driver.Finish();
            }
            CHECK(Wait(driver.turn, 1'000'000'000) == kSignalled);
            last = driver.Get().statuses[0].position;
            std::this_thread::sleep_for(std::chrono::milliseconds(15)); // three blocks
            driver.Finish();
            CHECK(Wait(driver.turn, 1'000'000'000) == kSignalled);
            isWaitedFor = driver.Get().statuses[0].position == last + 160;
            driver.Finish();
        }
        CHECK(isWaitedFor);
        Driver::Send(1);
        while (!IsReady()) {
            SleepFor(1'000'000);
        }
        CHECK(GetReply() == 1);
    };
    RunProgram(run, nullptr, 30, nullptr);
    // 100 blocks last 489 ms, and a few are made ahead. A busy machine may take longer.
    CHECK(time > std::chrono::milliseconds(430));
    CHECK(DSP_UnloadComponent() == 0 && DSP_UnloadComponent() == 0);
    // It can be loaded again.
    driver.Load();
    CHECK(DSP_UnloadComponent() == 0);
}

// What the chip makes arrives at a device.
static void Device() {
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    CHECK(OpenSound());
    static Driver driver;
    Fill(kPlace, kLength, 8000);
    driver.Start();
    const auto run = [](void*) {
        CHECK(Wait(driver.turn, 1'000'000'000) == kSignalled);
        driver.StartVoice(0, kPlace, kLength, 1);
        driver.Finish();
        const unsigned long long before = GetSoundBlockCount();
        unsigned position = 0;
        while (position < 40 * 160) {
            CHECK(Wait(driver.turn, 1'000'000'000) == kSignalled);
            position = driver.Get().statuses[0].position;
            driver.Finish();
        }
        CHECK(GetSoundBlockCount() - before >= 25); // the device takes them, a few blocks behind
    };
    RunProgram(run, nullptr, 30, nullptr);
    CHECK(DSP_UnloadComponent() == 0);
    CloseSound();
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"start", Start},     {"records", Records}, {"volumes", Volumes}, {"buffers", Buffers}, {"effects", Effects},
        {"untouched", Untouched},
        {"reverb", ReverbOfChip},
        {"late", Late},       {"stop", Stop},       {"sleep", Sleep},     {"curves", Curves},   {"handles", Handles},
        {"wrap", Wrap},       {"thread", Thread},   {"device", Device},
    };
    return RunCase(cases, argc, argv);
}
