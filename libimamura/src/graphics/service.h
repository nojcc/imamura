// The graphics service's side of the memory it shares with the program
#pragma once

#include <atomic>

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

} // namespace Imamura::Graphics
