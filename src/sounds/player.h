// Plays a stream the way the game's sound driver does: with the requests to the sound chip, settings written to the
// memory it shares, one voice for each channel, and a queue of buffers that is filled while the voices play.
#pragma once

#include <string>

#include "assets/stream.h"
#include "imamura/os.h"
#include "imamura/sound_memory.h"

namespace Sounds {

// Only one can exist at a time, because there is one sound chip.
class Player {
  public:
    // Starts the chip. After that RunTurn has to be called whenever the event is signalled.
    Player();
    // Turns the chip off.
    ~Player();
    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;

    Imamura::Handle GetEvent() const { return event; }

    // Reads what the chip says, and writes what it is to do next.
    //
    // The functions below may be called on another of the program's threads. They need no lock, because a thread only
    // gives way to another inside a function of imamura/os.h, and neither they nor RunTurn call one halfway through a
    // change.
    void RunTurn();

    // Plays a stream from the start in place of the one before. Returns why it cannot, and then goes on as it was.
    std::string Play(Assets::StreamSource source);
    // Goes on from the block a sample is in.
    void GoTo(unsigned sample);
    void SetPaused(bool isPaused) { this->isPaused = isPaused; }

    struct Status {
        bool isPaused;
        bool hasEnded;
        bool isBroken; // it could not be read to its end
        unsigned position; // in samples
        int loops; // how often it has gone back
        int buffers; // how many the voices have gone on to
        int gaps; // how often there was no next buffer in time
    };
    Status GetStatus() const;
    const Assets::Stream& GetStream() const { return changesTrack ? next.stream : now.stream; }

  private:
    // The one that plays, and four that wait for it in the queue
    static constexpr int kBuffers = 5;

    struct Track {
        Assets::StreamSource source;
        Assets::Stream stream;
    };
    struct Buffer {
        unsigned start; // its first sample's place in the stream
        int loops;
    };

    Imamura::Sound::VoiceRecord* GetVoices() const { return voices[count & 1]; }
    void ReadStatus();
    void SetVolumes(bool isHeard);
    void TurnVoices(bool areOn);
    void Start();
    // Reads the next block into the shared memory and hands it to the voices. False when there is none.
    bool AddBuffer(bool isFirst);
    void Finish();

    Imamura::Handle event = 0;
    Imamura::Handle semaphore = 0;
    // Of the two regions
    unsigned short* counts[2] = {};
    Imamura::Sound::VoiceRecord* voices[2] = {};
    Imamura::Sound::StatusRecord* statuses[2] = {};
    short (*coefficients[2])[16] = {};
    Imamura::Sound::MixerRecord* mixers[2] = {};
    unsigned short count = 4;

    Track now;
    Track next;
    bool wanted = false; // to start, at the block below
    bool changesTrack = false; // and with the next track
    unsigned wantedBlock = 0;
    bool isPaused = false;

    // The voices, as the last settings leave them
    unsigned voiceCount = 0;
    bool areOn = false;
    bool areHeard = false;
    unsigned short starts = 0; // the chip repeats the number of the last one it knows about
    bool isKnown = true;
    bool hasEnded = false;

    // The buffers are counted from each start.
    int made = 0;
    int playing = 0;
    Buffer buffers[kBuffers] = {};
    bool hasNextBlock = false;
    unsigned nextBlock = 0;
    bool isAfterLoop = false; // the next block is the first of the loop, come to from the end
    int nextLoops = 0;
    std::string bytes;

    unsigned position = 0;
    int loops = 0;
    int played = 0;
    int gaps = 0;
    bool isBroken = false;
};

} // namespace Sounds
