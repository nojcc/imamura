// The armcc intrinsics and keywords mm3d-decomp uses, for clang and GCC. It is included ahead of every file of the decompilation
// (-include), so it must stay valid C++98 and include no system header: include/types.h in the decompilation declares
// size_t and uintptr_t itself.
#ifndef IMAMURA_COMPAT_ARMCC_H
#define IMAMURA_COMPAT_ARMCC_H

#ifndef __ARMCC_VERSION

#if !defined(__clang__) && !defined(__GNUC__)
#error "compat/armcc.h needs clang or GCC"
#endif

// One VABS.
static inline float __fabsf(float x) {
    return __builtin_fabsf(x);
}

// One VSQRT.
static inline float __sqrtf(float x) {
    return __builtin_sqrtf(x);
}

// The address of the code that calls it. armcc's is 32 bits wide, so on a 64-bit host this is the low half: enough to
// tell call sites apart in an error report, which is all the game uses it for, but not an address to follow.
__attribute__((noinline, unused)) static unsigned int __current_pc(void) {
    __asm__ volatile(""); // keeps the compiler from merging calls: each has its own result
    return (unsigned int)(__UINTPTR_TYPE__)__builtin_return_address(0);
}

// __svc(number) declares a function whose call is that 3DS system call. Here the declared function is another name for
// the one in compat/system_calls.cpp that does the same with libimamura. Only the numbers the game's own matched code
// declares this way are here, so a new one is a compile error. Requests to the 3DS's services (0x32) are not among them:
// what sends one is replaced as a whole.
//
// A reference made this way does not take a file out of a static library, so system_calls.cpp has to be linked as an
// object file.
#define __svc(number) IMAMURA_SYSTEM_CALL_##number
#define IMAMURA_SYSTEM_CALL_0x19 static __attribute__((weakref("Imamura_ClearEvent")))
#define IMAMURA_SYSTEM_CALL_0x23 static __attribute__((weakref("Imamura_CloseHandle")))

#endif

#endif
