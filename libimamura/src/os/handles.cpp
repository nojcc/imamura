#include "os/handles.h"

#include <unordered_map>
#include <utility>

namespace Imamura {
namespace Os {
namespace {

struct Event : Object {};

// Never destroyed, for the same reason as the scheduler.
std::unordered_map<Handle, std::shared_ptr<Object>>& handles = *new std::unordered_map<Handle, std::shared_ptr<Object>>;
Handle lastHandle = 0;

} // namespace

Handle AddHandle(std::shared_ptr<Object> object) {
    // Below 0x80000000, where negative numbers and kCurrentThread are, and not one that is in use.
    do {
        lastHandle = lastHandle % 0x7FFFFFFF + 1;
    } while (handles.contains(lastHandle));
    handles.emplace(lastHandle, std::move(object));
    return lastHandle;
}

std::shared_ptr<Object> FindObject(Handle handle) {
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

Handle CopyHandle(Handle handle) {
    Call call;
    std::shared_ptr<Object> object = FindObject(handle);
    if (handle == kCurrentThread && call.GetThread()) {
        object = call.GetThread()->shared_from_this();
    }
    return object ? AddHandle(std::move(object)) : 0;
}

bool CloseHandle(Handle handle) {
    Call call;
    return handles.erase(handle) != 0;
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
