# What compiles for 64-bit ARM

How much of [mm3d-decomp](https://github.com/nojcc/mm3d-decomp)'s matched code Apple clang compiles for 64-bit ARM, and
what stops the rest. The figures are for mm3d-decomp `dc994ff` and Apple clang 17.0.0, target `arm64-apple-macos11`.

```bash
python3 tools/compile_report.py --errors
```

| | Bytes | % | Functions | % |
|---|---:|---:|---:|---:|
| Matched code | 601,372 | 100.00 | 6,375 | 100.00 |
| **Compiles** | **556,980** | **92.62** | **6,105** | **95.76** |
| Compiles, but uses moved fields | 459,612 | 76.43 | 3,340 | 52.39 |
| Does not compile | 44,392 | 7.38 | 270 | 4.24 |

Sizes are the functions' code sizes in the original game, as in mm3d-decomp's own progress report. The code is compiled
unchanged, without `NON_MATCHING`, as C++98 with signed `char`, no RTTI and no exceptions.
[src/compat/armcc.h](../src/compat/armcc.h) is included ahead of each file to supply the armcc intrinsics
and the `__svc` keyword clang lacks.

An error counts against its whole file: 72 of the 2,678 files with matched code fail, and one error keeps out every
function in the file, so the code that does not compile includes functions with nothing wrong in them.

## What fails

Each file that fails does so for one of these causes only.

| Group | Cause | Files | Bytes | Functions |
|---|---|---:|---:|---:|
| 32-bit assumptions | pointer cast to a 32-bit integer | 42 | 38,988 | 204 |
| 32-bit assumptions | `size_t` and `uintptr_t` declared as 32-bit | 25 | 4,432 | 55 |
| 32-bit assumptions | array sized from a 32-bit layout | 1 | 116 | 1 |
| armcc-only code | inline assembly | 3 | 464 | 6 |
| armcc-only code | functions armcc adds | 0 | 96 | 2 |
| anything else | conflicting declarations | 1 | 296 | 2 |

### armcc-only code

- **Inline assembly.** Two files use armcc's `__asm { }` blocks, and one reads the 3DS's thread register through
  a register variable.
- **Functions armcc adds.** `__ARM_common_memclr4_8` is a helper armcc puts in the file it compiles, and
  `__sti___27_duplicate_thread_handle_cpp_7a688c05` is its name for a file's static constructors. No source defines
  them, and clang does without the first and names the second its own way.

`src/compat/armcc.h` supplies the rest. Eight files declare 3DS system calls with armcc's `__svc(number)` syntax. Seven
of them clear an event or close a handle, and compile: the header turns each declaration into another name for a
function in [src/compat/system_calls.cpp](../src/compat/system_calls.cpp), which calls libimamura and returns the 3DS's
result codes. The eighth sends a request to a service and is the one that reads the thread register. It is a part of
Nintendo's library that libimamura replaces, so its system call has no such name.

`__fabsf` and `__sqrtf` are the same single instructions as in the original. `__current_pc`, which the game only passes
to its error reports, gives the low 32 bits of the address on a 64-bit system.

### 32-bit assumptions

- **Pointer casts.** Code that aligns or compares addresses casts pointers to `size_t`, `uintptr_t`, `u32` or `s32`,
  all 32 bits wide in `include/types.h`. clang rejects a cast that loses half the pointer.
- **`size_t` and `uintptr_t`.** `include/types.h` declares them as `unsigned int`. That conflicts with the system's
  own declarations in files that include `<new>`, `<string.h>` or `<stdarg.h>`, and with `operator new`, whose parameter
  must be the compiler's `size_t`.
- **Array sizes.** One structure pads itself with `char p[0x568 - 0x20C - sizeof(ColliderTris)]` and similar. With
  8-byte pointers the members are larger than the space, and the size goes below zero.

### Anything else

- **Conflicting declarations.** `z_en_dt.cpp` defines a `static` array `sTextIds` that `z_en_muto.h`, which it includes,
  declares `extern`. C++ does not allow both; armcc accepts it.

## What compiles but is not right yet

Pointers grow from 4 to 8 bytes, so the fields after a pointer move and structures get larger:

| Structure | 32-bit size | 64-bit size |
|---|---:|---:|
| `Actor` | 504 | 568 |
| `DynaPolyActor` | 524 | 592 |
| `SkelAnime` | 140 | 184 |
| `CollisionContext` | 5,632 | 6,256 |
| `PlayState` | 69,652 | 71,640 |
| `Player` | 76,984 | 77,392 |

Of the code that compiles, 83% of the bytes use a field that moves or index an array whose elements change size.
`Actor` and `PlayState` account for most of it. This is harmless where every user of a structure is compiled the same way,
because they all agree on the new layout. It breaks code that:

- reads the structure from the game's files, whose layout is fixed;
- reaches a field by a number instead of its name, or pads a structure by hand to a known size;
- stores a pointer in a 32-bit field.

The script finds moved fields by compiling each file for the 3DS's 32-bit ARM as well and comparing the offsets each
function uses. It does not compare sizes passed as plain numbers, the contents of data tables, or casts from a 32-bit
integer to a pointer, which clang allows: the files that compile have 51 of those, in 22 files.
[64bit_layouts.md](64bit_layouts.md) lists the places known to break.
