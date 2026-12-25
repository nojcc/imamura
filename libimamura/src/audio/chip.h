// The 3DS's sound chip: makes one block of sound after the other from what the program writes to the shared memory. It
// has no thread and no clock of its own.
#pragma once

#include <memory>
#include <optional>
#include <vector>

#include "audio/mixer.h"
#include "audio/voice.h"
#include "imamura/sound_memory.h"

namespace Imamura::Sound {

// Curves for the voices. The chip has three.
constexpr int kCurveCount = 3;

// Finds the curves in a program for the chip. The four numbers for a place add up to about 1, and those for the places
// from the other end are the same in reverse. False when no part of it is like that.
bool FindCurves(const void* program, unsigned size, Curve* curves);

class Chip {
  public:
    Chip();

    // Turns the chip off and starts over.
    void Load(const void* program, unsigned size);

    // The memory at an address of the chip, which counts 16-bit numbers. Null when it is not shared.
    void* GetMemory(unsigned address);

    // A pipe carries bytes. The program writes commands to pipe 2: 0 starts, 1 stops, 2 wakes, 3 puts to sleep. True
    // when there is something to read as an answer.
    bool Write(unsigned pipe, const void* bytes, unsigned size);
    // All of the bytes or none. Returns how many there were.
    unsigned Read(unsigned pipe, void* bytes, unsigned size);

    // After a command to stop or sleep: whether it is done, which takes a few blocks.
    bool HasReply() const { return !next && !blocksToReply; }
    // 0 while the chip is on, else 1.
    unsigned short GetReply() const { return HasReply() && state == State::kOn ? 0 : 1; }
    bool IsOn() const { return state == State::kOn; }

    struct Made {
        bool isOn; // and so the program has its turn
        bool hasReplied;
    };
    // Makes a block. It uses the shared memory only when the program has finished with it since the last one. Until
    // then the voices go on as they are, and the program's effects are silent.
    Made MakeBlock(bool isMemoryReady, short* samples);

  private:
    enum class State { kOff, kOn, kAsleep };

    void ClearMemory();
    void SendAddresses();
    void Play(Region* read, Region* write, short* samples);
    void Apply(int number, VoiceRecord& record, const short* coefficients);
    void Apply(MixerRecord& record);
    static void Apply(ReverbRecord& record, Reverb& reverb);

    struct Memory {
        unsigned char unused[0x10000];
        Region first;
        unsigned char unused2[0x18000];
        Region second;
        unsigned char unused3[0x8000];
    };
    std::unique_ptr<Memory> memory;

    State state = State::kOff;
    std::optional<State> next; // from the end of the next block on
    int blocksToReply = 0;
    std::vector<unsigned char> answer;

    bool hasCurves = false;
    Curve curves[kCurveCount];
    Voice voices[kVoiceCount];
    unsigned short syncCounts[kVoiceCount] = {};
    bool hasNewIds[kVoiceCount] = {}; // that the program was not told yet
    Mixer mixer;
};

} // namespace Imamura::Sound
