// The graphics service's side of the memory it shares with the program
#pragma once

#include <atomic>
#include <mutex>

#include "imamura/graphics_queues.h"

namespace Imamura::Graphics {

GraphicsQueues& GetQueues();

// A head as both sides have to use it
inline std::atomic<unsigned>& GetHead(unsigned& head) {
    static_assert(sizeof(std::atomic<unsigned>) == sizeof(unsigned) && std::atomic<unsigned>::is_always_lock_free);
    return reinterpret_cast<std::atomic<unsigned>&>(head);
}

inline unsigned GetByte(unsigned head, int number) {
    return head >> (8 * number) & 0xFF;
}

// Whether the program may use the chip
bool HasRight();

// For the memory as the chip uses it and for what it has drawn. No function that takes the scheduler's lock runs under
// it.
std::mutex& GetChipMutex();

// Tells the program, if it is registered.
void SendInterrupt(GraphicsInterrupt interrupt);

// What happens at the start of a frame. It is called for the program, except when the clock is moved by hand.
void RefreshScreens();

// Shows a picture that is in memory on a screen: 0 the top one, 1 the touch screen.
void ShowPicture(int screen, const ScreenPicture& picture);

} // namespace Imamura::Graphics
