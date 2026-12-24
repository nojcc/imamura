// Locks, events and queues in the program's own memory. The scheduler's lock makes each function here one indivisible
// action, and threads wait at the object's address.
#include "os/scheduler.h"

namespace Imamura {

using Os::Call;
using Os::WakeAt;

void InitLock(Lock* lock) {
    Call call;
    lock->state = 1;
    lock->holder = 0;
    lock->count = 0;
}

void EnterLock(Lock* lock) {
    Call call;
    const unsigned int number = call.NeedThread("EnterLock").number;
    if (lock->holder != number) {
        // A thread that is woken takes its turn like any other: the lock may have been taken again before it runs.
        while (lock->state <= 0) {
            lock->state--;
            call.WaitAt(lock, "the lock");
            lock->state += lock->state > 0 ? -1 : 1;
        }
        lock->state = -lock->state;
        lock->holder = number;
    }
    lock->count++;
}

bool TryEnterLock(Lock* lock) {
    Call call;
    const unsigned int number = call.NeedThread("TryEnterLock").number;
    if (lock->holder != number) {
        if (lock->state <= 0) {
            return false;
        }
        lock->state = -lock->state;
        lock->holder = number;
    }
    lock->count++;
    return true;
}

void LeaveLock(Lock* lock) {
    Call call;
    call.NeedThread("LeaveLock");
    if (--lock->count == 0) {
        lock->holder = 0;
        lock->state = -lock->state;
        if (lock->state > 1) {
            WakeAt(lock, 1);
        }
    }
}

void InitLightEvent(LightEvent* event, bool sticky) {
    Call call;
    event->state = sticky ? -2 : -1;
    event->lock = 1;
}

void SignalLightEvent(LightEvent* event) {
    Call call;
    if (event->state == -1) {
        event->state = 0;
        WakeAt(event, 1);
    } else if (event->state == -2) {
        event->state = 1;
        WakeAt(event, 0x7FFFFFFF);
    }
}

void ClearLightEvent(LightEvent* event) {
    Call call;
    if (event->state >= 0) {
        event->state = event->state == 1 ? -2 : -1;
    }
}

static bool TryPass(LightEvent* event) {
    if (event->state == 0) {
        event->state = -1;
        return true;
    }
    return event->state == 1;
}

void WaitLightEvent(LightEvent* event) {
    Call call;
    call.NeedThread("WaitLightEvent");
    // A sticky event that is cleared before the woken thread runs makes it wait again, as on the 3DS.
    while (!TryPass(event)) {
        call.WaitAt(event, "the light event");
    }
}

bool TryWaitLightEvent(LightEvent* event) {
    Call call;
    return TryPass(event);
}

void InitQueue(Queue* queue, void** entries, int capacity) {
    Call call;
    *queue = Queue{entries, capacity, 0, 0, 0, 0};
}

static bool Add(Queue* queue, void* entry) {
    if (queue->count >= queue->capacity) {
        return false;
    }
    queue->entries[(queue->first + queue->count++) % queue->capacity] = entry;
    if (queue->takersWaiting > 0) {
        WakeAt(&queue->takersWaiting, 1);
    }
    return true;
}

static bool Remove(Queue* queue, void** entry) {
    if (queue->count <= 0) {
        return false;
    }
    *entry = queue->entries[queue->first];
    queue->first = (queue->first + 1) % queue->capacity;
    queue->count--;
    if (queue->puttersWaiting > 0) {
        WakeAt(&queue->puttersWaiting, 1);
    }
    return true;
}

void Put(Queue* queue, void* entry) {
    Call call;
    call.NeedThread("Put");
    while (!Add(queue, entry)) {
        queue->puttersWaiting++;
        call.WaitAt(&queue->puttersWaiting, "room in the queue");
        queue->puttersWaiting--;
    }
}

bool TryPut(Queue* queue, void* entry) {
    Call call;
    return Add(queue, entry);
}

void* Take(Queue* queue) {
    Call call;
    call.NeedThread("Take");
    void* entry;
    while (!Remove(queue, &entry)) {
        queue->takersWaiting++;
        call.WaitAt(&queue->takersWaiting, "an entry in the queue");
        queue->takersWaiting--;
    }
    return entry;
}

bool TryTake(Queue* queue, void** entry) {
    Call call;
    return Remove(queue, entry);
}

} // namespace Imamura
