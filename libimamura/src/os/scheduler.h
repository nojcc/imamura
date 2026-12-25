// The one processor the program's threads share. Everything here but Call needs the scheduler's lock, which Call holds.
#pragma once

#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "imamura/os.h"
#include "imamura/time.h"

namespace Imamura::Os {

// What a handle names.
struct Object {
    virtual ~Object() = default;
    bool isSignalled = false;
    bool clearsItself = false; // when a wait ends because of it
    void (*onSignal)() = nullptr; // for a part of the library. It runs with the scheduler's lock held
};

constexpr Nanoseconds kNever = ~0ull;

struct Thread : Object, std::enable_shared_from_this<Thread> {
    enum class State { Ready, Running, Waiting, Ended };

    std::string name;
    unsigned int number = 0;
    int priority = 0;
    ThreadEntry entry = nullptr;
    void* argument = nullptr;
    bool isFirst = false;

    State state = State::Ready;
    long long order = 0; // among threads of the same priority, the lowest goes first
    std::condition_variable turn;

    // While it waits
    const char* waitsFor = "";
    const void* address = nullptr; // for something at this address
    std::vector<std::shared_ptr<Object>> objects;
    bool needsAll = false;
    Nanoseconds deadline = kNever;
    // How the wait ended
    bool timedOut = false;
    int index = 0;
};

// Every public function makes one of these first. It holds the scheduler's lock, and on the way out lets a thread with
// a higher priority run.
class Call {
  public:
    Call();
    ~Call();
    Call(const Call&) = delete;
    Call& operator=(const Call&) = delete;

    // The calling thread, or null for one of the host's.
    Thread* GetThread() const {
        return self;
    }
    // The calling thread, for a function the host's threads may not call.
    Thread& NeedThread(const char* function);

    // Makes the calling thread wait, and returns when it runs again. False when the deadline passed.
    bool WaitAt(const void* address, const char* waitsFor, Nanoseconds deadline = kNever);
    bool WaitForObjects(std::vector<std::shared_ptr<Object>> objects, bool all, Nanoseconds deadline);
    void GiveWay();

  private:
    bool Block(const char* waitsFor, Nanoseconds deadline);
    void AwaitTurn();

    std::unique_lock<std::mutex> lock;
    Thread* self;
};

// The thread RunProgram will start, made here if there is none yet. Null once it has been called.
std::shared_ptr<Thread> GetFirstThread();

Nanoseconds DeadlineAfter(Timeout timeout);

// Readies up to count of the threads waiting at an address, the highest priority first.
void WakeAt(const void* address, int count);

// Signals an object and readies the threads whose waits that ends.
void Signal(Object& object);

// If the wait would end now, clears what clears itself and returns the index of the first signalled object; else -1.
int TryFinishWait(const std::vector<std::shared_ptr<Object>>& objects, bool all);

// Readies the threads whose deadline has passed, after the clock was moved by hand.
void OnClockAdvanced();

} // namespace Imamura::Os
