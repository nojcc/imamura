#include "os/handles.h"

#include <unordered_map>
#include <utility>

namespace Imamura {
namespace Os {
namespace {

struct Event : Object {};

struct SharedMemory : Object {
    void* memory = nullptr;
    unsigned size = 0;
};

// Made on first use and never destroyed, for the same reasons as the scheduler.
std::unordered_map<Handle, std::shared_ptr<Object>>& GetHandles() {
    static auto& handles = *new std::unordered_map<Handle, std::shared_ptr<Object>>;
    return handles;
}

Handle lastHandle = 0;

} // namespace

Handle AddHandle(std::shared_ptr<Object> object) {
    // Below 0x80000000, where negative numbers and kCurrentThread are, and not one that is in use.
    do {
        lastHandle = lastHandle % 0x7FFFFFFF + 1;
    } while (GetHandles().contains(lastHandle));
    GetHandles().emplace(lastHandle, std::move(object));
    return lastHandle;
}

std::shared_ptr<Object> FindObject(Handle handle) {
    const auto& handles = GetHandles();
    const auto found = handles.find(handle);
    return found == handles.end() ? nullptr : found->second;
}

} // namespace Os

using namespace Os;

Handle NewEvent(bool sticky) {
    Call call;
    auto event = std::make_shared<Event>();
    event->clearsItself = !sticky;
    return AddHandle(std::move(event));
}

bool SignalEvent(Handle handle) {
    Call call;
    const auto event = std::dynamic_pointer_cast<Event>(FindObject(handle));
    if (event) {
        Signal(*event);
    }
    return event != nullptr;
}

bool ClearEvent(Handle handle) {
    Call call;
    const auto event = std::dynamic_pointer_cast<Event>(FindObject(handle));
    if (event) {
        event->isSignalled = false;
    }
    return event != nullptr;
}

Handle NewSharedMemory(void* memory, unsigned size) {
    Call call;
    auto shared = std::make_shared<SharedMemory>();
    shared->memory = memory;
    shared->size = size;
    return AddHandle(std::move(shared));
}

void* GetSharedMemory(Handle handle, unsigned* size) {
    Call call;
    const auto shared = std::dynamic_pointer_cast<SharedMemory>(FindObject(handle));
    if (size) {
        *size = shared ? shared->size : 0;
    }
    return shared ? shared->memory : nullptr;
}

Handle CopyHandle(Handle handle) {
    Call call;
    std::shared_ptr<Object> object = FindObject(handle);
    if (handle == kCurrentThread) {
        object = call.GetThread() ? call.GetThread()->shared_from_this() : GetFirstThread();
    }
    return object ? AddHandle(std::move(object)) : 0;
}

bool CloseHandle(Handle handle) {
    Call call;
    return GetHandles().erase(handle) != 0;
}

WaitResult Wait(Handle handle, Timeout timeout) {
    return WaitMany(&handle, 1, false, timeout, nullptr);
}

WaitResult WaitMany(const Handle* waited, int count, bool all, Timeout timeout, int* index) {
    Call call;
    Thread& self = call.NeedThread("WaitMany");
    std::vector<std::shared_ptr<Object>> objects;
    for (int i = 0; i < count; i++) {
        objects.push_back(FindObject(waited[i]));
        if (!objects.back()) {
            return kBadHandle;
        }
    }
    int signalled = TryFinishWait(objects, all);
    if (signalled < 0) {
        if (timeout == 0 || !call.WaitForObjects(std::move(objects), all, DeadlineAfter(timeout))) {
            return kTimedOut;
        }
        signalled = self.index;
    }
    if (index) {
        *index = signalled;
    }
    return kSignalled;
}

} // namespace Imamura
