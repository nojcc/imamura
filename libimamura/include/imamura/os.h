// Threads and what they use to wait for each other, with the 3DS's rules.
//
// The program's threads share one processor: only one of them runs at a time, always the one with the highest priority
// among those that are not waiting. Threads of the same priority take turns only when the running one waits or gives way.
// The running thread is switched inside the functions declared here and nowhere else, so a thread that calls none of
// them keeps the processor; the watchdog reports it when that lasts.
//
// Threads that StartThread did not start are the host's. They may signal, clear, put without waiting and exit, but they
// may not call anything that waits or takes a lock.
#ifndef IMAMURA_OS_H
#define IMAMURA_OS_H

namespace Imamura {

typedef void (*ThreadEntry)(void* argument);

// Names an event or a thread. 0 is never a valid one.
typedef unsigned int Handle;
const Handle kCurrentThread = 0xFFFF8000;

// A lower number is a higher priority.
const int kHighestPriority = 0;
const int kLowestPriority = 63;

// In nanoseconds. Any negative number waits for ever.
typedef long long Timeout;
const Timeout kForever = -1;

// The program

// Runs the program: starts its first thread and returns when that thread does, or when ExitProgram is called, with the
// exit code. Meanwhile the calling thread calls hostLoop about every millisecond, if there is one. Threads that have not
// ended by then never run again. A process can do this once.
int RunProgram(ThreadEntry entry, void* argument, int priority, void (*hostLoop)());

// Ends the program. It does not return on one of the program's threads.
void ExitProgram(int code);

// Prints the reason and what every thread is doing, and aborts.
void StopWithReport(const char* reason);

// Receives what the watchdog finds. By default it is printed to the error output.
void SetReportHandler(void (*handler)(const char* report));

// The watchdog reports a thread that keeps the processor from the others for this long, and a program in which every
// thread waits for something only another could do. 5 seconds unless set; 0 turns it off. Set it before RunProgram.
void SetWatchdogLimit(Timeout limit);

// Threads

// Starts a thread, which runs at once if its priority is higher than the caller's. Returns 0 when that fails.
Handle StartThread(const char* name, ThreadEntry entry, void* argument, int priority);

// The number of a thread, which no other thread of the program has had. 0 when the handle is not a thread's.
unsigned int GetThreadNumber(Handle thread);

// Lets other threads run for that long. 0 or less gives way only to threads of the same priority that are ready.
void SleepFor(Timeout time);

// Waits until the next screen frame starts, and returns its number.
unsigned long long WaitForNextFrame();

// Events and waiting by handle

enum WaitResult { kSignalled, kTimedOut, kBadHandle };

// An event is not signalled at first. A sticky one stays signalled until it is cleared; any other lets one wait
// through and clears itself.
Handle NewEvent(bool sticky);
bool SignalEvent(Handle event);
bool ClearEvent(Handle event);

// Memory that programs share. It stays where it is, and must exist for as long as a handle names it. A program is told
// the place, because nothing can choose it here. GetSharedMemory returns null for all other handles.
Handle NewSharedMemory(void* memory, unsigned int size);
void* GetSharedMemory(Handle memory, unsigned int* size);

// Another handle for the same object. A copy of kCurrentThread names the thread that made it, on every thread. One
// made before RunProgram, by a constructor that runs before main for example, names the program's first thread. Returns
// 0 when the handle names nothing.
Handle CopyHandle(Handle handle);

// The object lasts until its last handle is closed. Closing a thread's handle does not end the thread.
bool CloseHandle(Handle handle);

// Waits until an event is signalled or a thread has ended.
WaitResult Wait(Handle handle, Timeout timeout);

// Waits for one of the handles, or for all of them at the same moment. index, if given, receives the first one that is
// signalled.
WaitResult WaitMany(const Handle* handles, int count, bool all, Timeout timeout, int* index);

// Locks, which live in the program's own memory

// The thread that holds it may enter again, and leaves it as many times.
struct Lock {
    int state;           // free: 1 + the threads waiting. Held: the same, negated
    unsigned int holder; // its number, or 0
    int count;           // how many times the holder has entered
};

void InitLock(Lock* lock);
void EnterLock(Lock* lock);
bool TryEnterLock(Lock* lock);
void LeaveLock(Lock* lock);

// Events in the program's own memory

struct LightEvent {
    int state; // signalled: 0, or 1 if sticky. Not signalled: -1, or -2 if sticky
    int lock;  // the 3DS guards sticky events with it; here it stays 1, free
};

void InitLightEvent(LightEvent* event, bool sticky);
void SignalLightEvent(LightEvent* event);
void ClearLightEvent(LightEvent* event);
void WaitLightEvent(LightEvent* event);
bool TryWaitLightEvent(LightEvent* event);

// Queues of pointers, oldest first

struct Queue {
    void** entries;
    int capacity;
    int first;
    int count;
    int takersWaiting;
    int puttersWaiting;
};

void InitQueue(Queue* queue, void** entries, int capacity);
void Put(Queue* queue, void* entry);    // waits for room
bool TryPut(Queue* queue, void* entry); // false when there is none
void* Take(Queue* queue);               // waits for an entry
bool TryTake(Queue* queue, void** entry);

} // namespace Imamura

#endif
