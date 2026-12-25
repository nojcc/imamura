// The work a program leaves in the shared memory
#include <atomic>
#include <cstdio>
#include <mutex>

#include "graphics/copies.h"
#include "graphics/service.h"
#include "imamura/graphics.h"
#include "imamura/graphics_requests.h"
#include "imamura/memory.h"

namespace Imamura {

using namespace Graphics;

namespace {

constexpr unsigned kBadMemory = 0xE0E02BF5;
constexpr unsigned kNoSuchKind = 0xE0C02BF4;
constexpr int kNoInterrupt = -1;

enum Kind { kCopy, kList, kFill, kTransfer, kRowCopy, kFlush };

enum Status : unsigned { kStopped = 1, kFailed = 0x80 };

struct Outcome {
    unsigned result;
    int interrupt;
};

// The two halves of a word
unsigned GetLow(unsigned word) {
    return word & 0xFFFF;
}

unsigned GetHigh(unsigned word) {
    return word >> 16;
}

bool FillArea(unsigned start, unsigned value, unsigned end, unsigned control) {
    if (start >= end || !GetProgramMemory(start, end - start)) {
        std::fprintf(stderr, "Memory could not be filled: 0x%08X to 0x%08X is not in the graphics memory\n", start,
                     end);
        return false;
    }
    const unsigned address = GetChipAddress(start);
    const int size = control & 0x100 ? 3 : control & 0x200 ? 4 : 2;
    return FillGraphicsMemory(address, address + (end - start), value, size);
}

// A fill of two areas sends one interrupt, that of the first area.
Outcome Fill(const unsigned (&words)[8]) {
    const bool hasFirst = words[1] != 0;
    const bool hasSecond = words[4] != 0;
    if ((hasFirst && !FillArea(words[1], words[2], words[3], GetLow(words[7]))) ||
        (hasSecond && !FillArea(words[4], words[5], words[6], GetHigh(words[7])))) {
        return {kBadMemory, kNoInterrupt};
    }
    return {0, hasFirst ? kFillInterrupt : hasSecond ? kSecondFillInterrupt : kNoInterrupt};
}

void TransferPictures(const unsigned (&words)[8]) {
    const unsigned flags = words[5];
    const bool isFromTiled = (flags & 1 << 1) == 0;
    const bool staysSame = flags & 1 << 5; // tiles stay tiles, and rows stay rows
    if (flags & 1 << 0 && flags & 1 << 2 && GetLow(words[4]) < GetLow(words[3])) {
        // The 3DS shifts each row by some pixels.
        std::fprintf(stderr, "The transfer from 0x%08X is flipped and cut, which will look different\n", words[1]);
    }
    TransferMemory({GetChipAddress(words[1]), GetChipAddress(words[2]), GetLow(words[3]), GetHigh(words[3]),
                    GetLow(words[4]), GetHigh(words[4]), flags >> 8 & 7, flags >> 12 & 7, isFromTiled,
                    isFromTiled == staysSame, (flags & 1 << 0) != 0, flags >> 24 & 3});
}

// Work that can't be done is left out, with the reason on the error output. The program still gets the interrupt it
// waits for, except where the 3DS says that the work failed.
Outcome Run(const unsigned (&words)[8]) {
    switch (words[0] & 0xFF) {
    case kCopy:
        CopyMemory(GetChipAddress(words[1]), GetChipAddress(words[2]), words[3]);
        return {0, kCopyInterrupt};
    case kList:
        RunCommandList(GetChipAddress(words[1]), words[2]);
        return {0, kListInterrupt};
    case kFill:
        return Fill(words);
    case kTransfer:
        TransferPictures(words);
        return {0, kPictureInterrupt};
    case kRowCopy:
        // The widths and gaps are in units of 16 bytes.
        CopyRows({GetChipAddress(words[1]), GetChipAddress(words[2]), words[3] & ~15u, GetLow(words[4]) * 16,
                  GetHigh(words[4]) * 16, GetLow(words[5]) * 16, GetHigh(words[5]) * 16});
        return {0, kPictureInterrupt};
    case kFlush:
        for (int i = 1; i < 7; i += 2) {
            if (GetProgramMemory(words[i], words[i + 1])) {
                FlushGraphicsMemory(GetChipAddress(words[i]), words[i + 1]);
            }
        }
        return {0, kNoInterrupt};
    default:
        std::fprintf(stderr, "There is no graphics work of kind %u\n", words[0] & 0xFF);
        return {kNoSuchKind, kNoInterrupt};
    }
}

// Changes one byte of a head that the program may change meanwhile.
void SetStatus(std::atomic<unsigned>& head, unsigned status) {
    unsigned old = head;
    while (!head.compare_exchange_weak(old, (old & ~0xFF0000u) | status << 16)) {
    }
}

// Takes the oldest item. False when there is none or the program wants to stop.
bool TakeItem(WorkQueue& queue, WorkItem* item) {
    std::atomic<unsigned>& head = GetHead(queue.head);
    unsigned old = head;
    unsigned next;
    do {
        if (GetByte(old, 1) == 0 || GetByte(old, 2) == kStopped) {
            return false;
        }
        if (GetByte(old, 3) & 1) {
            SetStatus(head, kStopped);
            return false;
        }
        const unsigned slot = GetByte(old, 0) % kWorkSlots;
        *item = queue.items[slot];
        next = (old & 0xFFFF0000) | (GetByte(old, 1) - 1) << 8 | (slot + 1) % kWorkSlots;
    } while (!head.compare_exchange_weak(old, next));
    return true;
}

} // namespace

std::mutex& Graphics::GetChipMutex() {
    static std::mutex& mutex = *new std::mutex;
    return mutex;
}

int GSPGPU_TriggerCmdReqQueue() {
    WorkQueue& queue = GetQueues().work[0];
    // An interrupt can let another thread of the program run, which may leave more work and call this again. Then either
    // of the two calls does the next item.
    while (HasRight()) {
        std::unique_lock lock(GetChipMutex()); // from taking an item until it is done, so that they stay in order
        WorkItem item;
        if (!TakeItem(queue, &item)) {
            break;
        }
        const Outcome outcome = Run(item.words);
        if (outcome.result != 0) {
            queue.result = outcome.result;
            SetStatus(GetHead(queue.head), kFailed);
        }
        if (GetByte(item.words[0], 2) == 1) {
            SetStatus(GetHead(queue.head), kStopped);
        }
        lock.unlock();
        if (outcome.interrupt != kNoInterrupt) {
            SendInterrupt(static_cast<GraphicsInterrupt>(outcome.interrupt));
        }
    }
    return 0;
}

} // namespace Imamura
