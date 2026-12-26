// Plays a stream the way the game does: with a voice for each channel, and a queue of buffers that is filled while the
// voices play.
#pragma once

#include <string>
#include <vector>

#include "assets/stream.h"
#include "imamura/voices.h"

namespace Sounds {

// Only one can exist at a time, because it has the library's voices for itself.
class Player {
  public:
    Player();
    ~Player();
    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;

    // One sound frame: sees how far the voices are, and tells them what to do next.
    //
    // The functions below may be called on another of the program's threads. They need no lock, because a thread only
    // gives way to another inside a function of imamura/os.h, and neither they nor RunTurn call one.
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
    // The one that plays, and four that wait
    static constexpr int kBuffers = 5;

    struct Track {
        Assets::StreamSource source;
        Assets::Stream stream;
    };
    // The same block of every channel
    struct Block {
        unsigned start; // its first sample's place in the stream
        int loops;
        std::string bytes;
        Imamura::SoundBuffer buffers[Imamura::kVoiceCount];
    };

    void ReadVoices();
    void Start();
    void TakeVoices(unsigned count);
    // Reads the next block and hands it to the voices. False when there is none.
    bool AddBlock();

    Track now;
    Track next;
    bool wanted = false; // to start, at the block below
    bool changesTrack = false; // and with the next track
    unsigned wantedBlock = 0;
    bool isPaused = false;

    std::vector<Imamura::Voice*> voices;
    bool hasEnded = false;

    // Counted from each start
    int made = 0;
    int playing = 0;
    Block blocks[kBuffers] = {};
    bool hasNextBlock = false;
    unsigned nextBlock = 0;
    bool isAfterLoop = false; // the next block is the first of the loop, come to from the end
    int nextLoops = 0;

    unsigned position = 0;
    int loops = 0;
    int played = 0;
    int gaps = 0;
    bool isBroken = false;
};

} // namespace Sounds
