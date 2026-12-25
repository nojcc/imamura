// The memory a 3DS program shares with the graphics service. The program leaves work and new pictures for the screens in
// it, and finds there what has happened. Both sides may change it at the same moment, so a head is only ever read and
// replaced whole, with the processor's exclusive or atomic operations. All addresses are the program's, as in memory.h.
#ifndef IMAMURA_GRAPHICS_QUEUES_H
#define IMAMURA_GRAPHICS_QUEUES_H

namespace Imamura {

// Up to four programs can use the service. The library has one, which is the first.
const int kQueueUsers = 4;
const int kInterruptSlots = 52;
const int kWorkSlots = 15;

enum GraphicsInterrupt {
    kFillInterrupt = 0, // of the first area, or of both
    kSecondFillInterrupt = 1, // of the second area alone
    kTopRefreshInterrupt = 2,
    kTouchRefreshInterrupt = 3,
    kPictureInterrupt = 4,
    kListInterrupt = 5,
    kCopyInterrupt = 6,
};

struct InterruptQueue {
    // From the lowest byte: the slot of the oldest, how many there are, 1 after one was lost because the queue was full,
    // and 1 to leave out the refreshes.
    unsigned head;
    unsigned missedTop; // refreshes that were not put in, because there were many others
    unsigned missedTouch;
    unsigned char slots[kInterruptSlots];
};

struct ScreenPicture {
    unsigned buffer; // which of the screen's two sets of settings it is for
    unsigned leftAddress; // for the left eye, or for both
    unsigned rightAddress;
    unsigned rowSize; // in bytes. A row is a column of the screen, from the bottom up
    unsigned format; // the lowest three bits: 0 RGBA8, 1 RGB8, 2 RGB565, 3 RGB5A1, 4 RGBA4
    unsigned shownBuffer;
    unsigned unused;
};

struct ScreenPictures {
    unsigned head; // the lowest byte: which picture is the newest. The next one: 1 until the screen has taken it
    ScreenPicture pictures[2];
    unsigned unused;
};

struct WorkItem {
    unsigned words[8]; // the lowest byte is the kind, and the third one is 1 to stop after it
};

struct WorkQueue {
    // From the lowest byte: the slot of the oldest, how many there are, how it went (1 stopped, 0x80 failed), and 1 to
    // stop.
    unsigned head;
    unsigned result; // of the last one that failed
    unsigned unused[6];
    WorkItem items[kWorkSlots];
};

struct GraphicsQueues {
    InterruptQueue interrupts[kQueueUsers];
    unsigned char unused[0x100];
    ScreenPictures screens[kQueueUsers][2]; // the top screen, then the touch screen
    unsigned char unused2[0x400];
    WorkQueue work[kQueueUsers];
};

} // namespace Imamura

#endif
