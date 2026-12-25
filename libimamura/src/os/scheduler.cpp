#include "os/scheduler.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <utility>

#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_thread.h>

#include "os/handles.h"

namespace Imamura {
namespace Os {
namespace {

// 64-bit code needs larger stacks than the 3DS gives its threads.
constexpr int kStackSize = 2 * 1024 * 1024;

struct Scheduler {
    std::mutex mutex;
    std::vector<std::shared_ptr<Thread>> threads; // that have not ended
    Thread* running = nullptr;
    unsigned int lastNumber = 0;
    long long firstOrder = 0;
    long long lastOrder = 0;

    std::shared_ptr<Thread> first; // made by GetFirstThread, until RunProgram starts it
    bool hasStarted = false;
    bool hasEnded = false;
    int exitCode = 0;
    std::condition_variable ended;

    unsigned long long progress = 0; // changes whenever a thread calls the library or gets the processor
    Timeout watchdogLimit = 5000000000;
    void (*reportHandler)(const char*) = nullptr;
};

// Made on first use, because constructors of other files may call the library before main. Never destroyed, because
// threads that have not ended still wait on it while the process exits.
Scheduler& GetScheduler() {
    static Scheduler& instance = *new Scheduler;
    return instance;
}

thread_local Thread* current = nullptr;

void MakeReady(Thread& thread) {
    thread.state = Thread::State::Ready;
    thread.order = ++GetScheduler().lastOrder;
    thread.address = nullptr;
    thread.objects.clear();
    thread.deadline = kNever;
}

bool GoesBefore(const Thread& a, const Thread& b) {
    return std::pair(a.priority, a.order) < std::pair(b.priority, b.order);
}

template <typename Condition> Thread* FindFirst(Condition condition) {
    Thread* first = nullptr;
    for (const auto& thread : GetScheduler().threads) {
        if (condition(*thread) && (!first || GoesBefore(*thread, *first))) {
            first = thread.get();
        }
    }
    return first;
}

Thread* FindReady() {
    return FindFirst([](const Thread& t) { return t.state == Thread::State::Ready; });
}

void ExpireDeadlines() {
    const Nanoseconds now = GetTime();
    std::vector<Thread*> expired;
    for (const auto& thread : GetScheduler().threads) {
        if (thread->state == Thread::State::Waiting && thread->deadline <= now) {
            expired.push_back(thread.get());
        }
    }
    std::sort(expired.begin(), expired.end(), [](const Thread* a, const Thread* b) {
        return std::pair(a->deadline, a->order) < std::pair(b->deadline, b->order);
    });
    for (Thread* thread : expired) {
        thread->timedOut = true;
        MakeReady(*thread);
    }
}

// Gives the processor to the next thread if it is free.
void Dispatch() {
    if (GetScheduler().running || GetScheduler().hasEnded) {
        return;
    }
    if (Thread* next = FindReady()) {
        GetScheduler().running = next;
        next->state = Thread::State::Running;
        GetScheduler().progress++;
        next->turn.notify_one();
    }
}

void End(int code) {
    if (!GetScheduler().hasEnded) {
        GetScheduler().hasEnded = true;
        GetScheduler().exitCode = code;
        GetScheduler().ended.notify_all();
    }
}

std::string DescribeThreads() {
    std::string text;
    for (const auto& thread : GetScheduler().threads) {
        char line[256];
        const char* state = thread->state == Thread::State::Running ? "running"
                            : thread->state == Thread::State::Ready ? "ready"
                                                                    : "waiting for ";
        std::snprintf(line, sizeof(line), "  thread %u, %s, priority %d: %s%s", thread->number, thread->name.c_str(),
                      thread->priority, state, thread->state == Thread::State::Waiting ? thread->waitsFor : "");
        text += line;
        if (thread->state == Thread::State::Waiting && thread->address) {
            std::snprintf(line, sizeof(line), " at %p", thread->address);
            text += line;
        }
        text += "\n";
    }
    return text;
}

void Report(const std::string& text) {
    if (GetScheduler().reportHandler) {
        GetScheduler().reportHandler(text.c_str());
    } else {
        std::fputs(text.c_str(), stderr);
    }
}

// What is wrong, given that no thread has called the library or been switched for the watchdog's limit. Empty if
// nothing is.
std::string FindStall() {
    if (const Thread* running = GetScheduler().running) {
        ExpireDeadlines();
        return FindReady() ? "Thread " + std::to_string(running->number) + ", " + running->name +
                                 ", keeps the processor from threads that are ready:\n"
                           : "";
    }
    const bool canContinue = std::any_of(GetScheduler().threads.begin(), GetScheduler().threads.end(),
                                         [](const auto& t) { return t->deadline != kNever; });
    return canContinue ? "" : "Every thread waits for something only another could do:\n";
}

int SDLCALL RunThread(void* data) {
    const std::shared_ptr<Thread> self = std::move(*static_cast<std::shared_ptr<Thread>*>(data));
    delete static_cast<std::shared_ptr<Thread>*>(data);
    {
        std::unique_lock lock(GetScheduler().mutex);
        self->turn.wait(lock, [&] { return GetScheduler().running == self.get(); });
        current = self.get();
    }
    self->entry(self->argument);

    std::unique_lock lock(GetScheduler().mutex);
    current = nullptr;
    if (GetScheduler().hasEnded) {
        return 0;
    }
    self->state = Thread::State::Ended;
    GetScheduler().running = nullptr;
    std::erase(GetScheduler().threads, self);
    if (self->isFirst) {
        End(0);
    }
    Signal(*self);
    ExpireDeadlines();
    Dispatch();
    return 0;
}

std::shared_ptr<Thread> Start(const char* name, ThreadEntry entry, void* argument, int priority, bool isFirst) {
    auto thread = isFirst ? std::move(GetScheduler().first) : nullptr;
    if (!thread) {
        thread = std::make_shared<Thread>();
    }
    thread->name = name ? name : "unnamed";
    thread->number = ++GetScheduler().lastNumber;
    thread->priority = std::clamp(priority, kHighestPriority, kLowestPriority);
    thread->entry = entry;
    thread->argument = argument;
    thread->isFirst = isFirst;

    auto* data = new std::shared_ptr<Thread>(thread);
    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_SetPointerProperty(properties, SDL_PROP_THREAD_CREATE_ENTRY_FUNCTION_POINTER,
                           reinterpret_cast<void*>(RunThread));
    SDL_SetStringProperty(properties, SDL_PROP_THREAD_CREATE_NAME_STRING, thread->name.c_str());
    SDL_SetPointerProperty(properties, SDL_PROP_THREAD_CREATE_USERDATA_POINTER, data);
    SDL_SetNumberProperty(properties, SDL_PROP_THREAD_CREATE_STACKSIZE_NUMBER, kStackSize);
    SDL_Thread* host = SDL_CreateThreadWithProperties(properties);
    SDL_DestroyProperties(properties);
    if (!host) {
        delete data;
        return nullptr;
    }
    SDL_DetachThread(host);
    GetScheduler().threads.push_back(thread);
    MakeReady(*thread);
    return thread;
}

} // namespace

Call::Call() : lock(GetScheduler().mutex), self(current) {
    if (self) {
        GetScheduler().progress++;
        if (GetScheduler().hasEnded) {
            AwaitTurn();
        }
    }
}

Call::~Call() {
    ExpireDeadlines();
    if (self && GetScheduler().running == self) {
        const Thread* next = FindReady();
        if ((next && next->priority < self->priority) || GetScheduler().hasEnded) {
            // It was interrupted, so it goes before the others of its priority.
            self->state = Thread::State::Ready;
            self->order = --GetScheduler().firstOrder;
            GetScheduler().running = nullptr;
            Dispatch();
            AwaitTurn();
        }
    } else {
        Dispatch();
    }
}

Thread& Call::NeedThread(const char* function) {
    if (!self) {
        lock.unlock();
        StopWithReport((std::string(function) + " was called on a thread StartThread did not start.").c_str());
    }
    return *self;
}

void Call::AwaitTurn() {
    if (GetScheduler().hasEnded) {
        self->turn.wait(lock, [] { return false; });
    }
    while (GetScheduler().running != self) {
        if (self->deadline == kNever || IsClockManual()) {
            self->turn.wait(lock);
            continue;
        }
        const Nanoseconds now = GetTime();
        if (now < self->deadline) {
            // An hour at most, so that the host's clock cannot overflow.
            const Nanoseconds time = std::min(self->deadline - now, Nanoseconds{3600000000000});
            self->turn.wait_for(lock, std::chrono::nanoseconds(time));
        } else {
            ExpireDeadlines();
            Dispatch();
        }
    }
}

bool Call::Block(const char* waitsFor, Nanoseconds deadline) {
    self->state = Thread::State::Waiting;
    self->order = ++GetScheduler().lastOrder;
    self->waitsFor = waitsFor;
    self->deadline = deadline;
    self->timedOut = false;
    GetScheduler().running = nullptr;
    ExpireDeadlines();
    Dispatch();
    AwaitTurn();
    return !self->timedOut;
}

bool Call::WaitAt(const void* address, const char* waitsFor, Nanoseconds deadline) {
    self->address = address;
    return Block(waitsFor, deadline);
}

bool Call::WaitForObjects(std::vector<std::shared_ptr<Object>> objects, bool all, Nanoseconds deadline) {
    self->objects = std::move(objects);
    self->needsAll = all;
    return Block(all ? "all of its handles" : "one of its handles", deadline);
}

void Call::GiveWay() {
    self->state = Thread::State::Ready;
    self->order = ++GetScheduler().lastOrder;
    GetScheduler().running = nullptr;
    ExpireDeadlines();
    Dispatch();
    AwaitTurn();
}

std::shared_ptr<Thread> GetFirstThread() {
    Scheduler& scheduler = GetScheduler();
    if (!scheduler.hasStarted && !scheduler.first) {
        scheduler.first = std::make_shared<Thread>();
    }
    return scheduler.first;
}

Nanoseconds DeadlineAfter(Timeout timeout) {
    return timeout < 0 ? kNever : GetTime() + static_cast<Nanoseconds>(timeout);
}

void WakeAt(const void* address, int count) {
    while (count-- > 0) {
        Thread* thread = FindFirst(
            [address](const Thread& t) { return t.state == Thread::State::Waiting && t.address == address; });
        if (!thread) {
            return;
        }
        MakeReady(*thread);
    }
}

void Signal(Object& object) {
    object.isSignalled = true;
    if (object.onSignal) {
        object.onSignal();
    }
    std::vector<Thread*> waiting;
    for (const auto& thread : GetScheduler().threads) {
        if (thread->state == Thread::State::Waiting &&
            std::any_of(thread->objects.begin(), thread->objects.end(),
                        [&](const auto& waited) { return waited.get() == &object; })) {
            waiting.push_back(thread.get());
        }
    }
    std::sort(waiting.begin(), waiting.end(), [](const Thread* a, const Thread* b) { return GoesBefore(*a, *b); });
    for (Thread* thread : waiting) {
        const int index = TryFinishWait(thread->objects, thread->needsAll);
        if (index >= 0) {
            thread->index = index;
            MakeReady(*thread);
        }
    }
}

int TryFinishWait(const std::vector<std::shared_ptr<Object>>& objects, bool all) {
    const auto isSignalled = [](const auto& object) { return object->isSignalled; };
    const auto first = std::find_if(objects.begin(), objects.end(), isSignalled);
    if (first == objects.end() || (all && !std::all_of(objects.begin(), objects.end(), isSignalled))) {
        return -1;
    }
    for (auto object = first; object != (all ? objects.end() : first + 1); ++object) {
        if ((*object)->clearsItself) {
            (*object)->isSignalled = false;
        }
    }
    return static_cast<int>(first - objects.begin());
}

void OnClockAdvanced() {
    Call call; // readies them on its way out
}

} // namespace Os

using namespace Os;

int RunProgram(ThreadEntry entry, void* argument, int priority, void (*hostLoop)()) {
    std::unique_lock lock(GetScheduler().mutex);
    if (std::exchange(GetScheduler().hasStarted, true)) {
        lock.unlock();
        StopWithReport("RunProgram was called twice.");
    }
    if (!Start("main", entry, argument, priority, true)) {
        lock.unlock();
        StopWithReport("The program's first thread could not be started.");
    }
    Dispatch();

    using Clock = std::chrono::steady_clock;
    const std::chrono::nanoseconds limit(GetScheduler().watchdogLimit);
    std::chrono::nanoseconds pause = hostLoop ? std::chrono::milliseconds(1) : std::chrono::milliseconds(100);
    if (limit.count() > 0) {
        pause = std::min(pause, limit / 4);
    }
    unsigned long long progress = GetScheduler().progress;
    Clock::time_point since = Clock::now();
    bool isReported = false;
    while (!GetScheduler().hasEnded) {
        if (hostLoop) {
            lock.unlock();
            hostLoop();
            lock.lock();
        }
        GetScheduler().ended.wait_for(lock, pause, [] { return GetScheduler().hasEnded; });
        if (progress != GetScheduler().progress) {
            progress = GetScheduler().progress;
            since = Clock::now();
            isReported = false;
        } else if (limit.count() > 0 && !isReported && !GetScheduler().hasEnded && Clock::now() - since >= limit) {
            std::string stall = FindStall();
            if (!stall.empty()) {
                isReported = true;
                stall += DescribeThreads();
                lock.unlock();
                Report(stall);
                lock.lock();
            }
        }
    }
    return GetScheduler().exitCode;
}

void ExitProgram(int code) {
    Call call; // its destructor keeps the program's own threads from returning
    End(code);
}

void StopWithReport(const char* reason) {
    std::string text = std::string(reason) + "\n";
    {
        std::lock_guard lock(GetScheduler().mutex);
        text += DescribeThreads();
    }
    Report(text);
    std::abort();
}

void SetReportHandler(void (*handler)(const char* report)) {
    std::lock_guard lock(GetScheduler().mutex);
    GetScheduler().reportHandler = handler;
}

void SetWatchdogLimit(Timeout limit) {
    std::lock_guard lock(GetScheduler().mutex);
    GetScheduler().watchdogLimit = limit;
}

Handle StartThread(const char* name, ThreadEntry entry, void* argument, int priority) {
    Call call;
    const std::shared_ptr<Thread> thread = Start(name, entry, argument, priority, false);
    return thread ? AddHandle(thread) : 0;
}

unsigned int GetThreadNumber(Handle handle) {
    Call call;
    if (handle == kCurrentThread) {
        return call.GetThread() ? call.GetThread()->number : 0;
    }
    const auto thread = std::dynamic_pointer_cast<Thread>(FindObject(handle));
    return thread ? thread->number : 0;
}

void SleepFor(Timeout time) {
    Call call;
    call.NeedThread("SleepFor");
    if (time <= 0) {
        call.GiveWay();
    } else {
        call.WaitAt(nullptr, "its sleep to end", DeadlineAfter(time));
    }
}

unsigned long long WaitForNextFrame() {
    Call call;
    call.NeedThread("WaitForNextFrame");
    const unsigned long long frame = GetFrame() + 1;
    call.WaitAt(nullptr, "the next frame", GetFrameTime(frame));
    return frame;
}

} // namespace Imamura
