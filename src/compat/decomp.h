// What the game's code needs on a 64-bit system besides compat/armcc.h, which this includes. It goes ahead of every file
// of the decompilation (-include), under the same rules.
//
// include/types.h in the decompilation declares size_t, uintptr_t and intptr_t with the 3DS's 32 bits. The compiler's own
// are needed here: `operator new` takes nothing else, the system's headers declare them too, and a pointer has to fit in
// uintptr_t. So types.h is read here first, with its three under other names.
#ifndef IMAMURA_COMPAT_DECOMP_H
#define IMAMURA_COMPAT_DECOMP_H

#include "armcc.h"

#define size_t Game3dsSize
#define uintptr_t Game3dsAddress
#define intptr_t Game3dsSignedAddress
#include "types.h"
#undef size_t
#undef uintptr_t
#undef intptr_t
typedef __SIZE_TYPE__ size_t;
typedef __UINTPTR_TYPE__ uintptr_t;
typedef __INTPTR_TYPE__ intptr_t;

// The game defines the `operator new` and the `operator new[]` that return null when there is no memory. Under their
// usual names they would take the place of the C++ library's in the whole program, and blocks of one heap would be given
// back to the other. So the game's code defines and calls them as Game_operator_new and Game_operator_new_array.
namespace std {
struct nothrow_t;
}
#ifdef __APPLE__
#define GAME_SYMBOL(name) __asm__("_" name)
#else
#define GAME_SYMBOL(name) __asm__(name)
#endif
void* operator new(size_t size, const std::nothrow_t&) throw() GAME_SYMBOL("Game_operator_new");
void* operator new[](size_t size, const std::nothrow_t&) throw() GAME_SYMBOL("Game_operator_new_array");
#undef GAME_SYMBOL

#endif
