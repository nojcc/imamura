# What compiles for 64-bit ARM

How much of [mm3d-decomp](https://github.com/nojcc/mm3d-decomp)'s matched code Apple clang compiles for 64-bit ARM, and
what stops the rest. The figures are for mm3d-decomp `f9da03b` and Apple clang 17.0.0, target `arm64-apple-macos11`.

```bash
python3 tools/compile_report.py --errors
```

| | Bytes | % | Functions | % |
|---|---:|---:|---:|---:|
| Matched code | 586,984 | 100.00 | 6,217 | 100.00 |
| **Compiles** | **544,752** | **92.81** | **5,950** | **95.71** |
| Compiles, but uses moved fields | 453,016 | 77.18 | 3,262 | 52.47 |
| Does not compile | 42,232 | 7.19 | 267 | 4.29 |

Sizes are the functions' code sizes in the original game, as in mm3d-decomp's own progress report. The code is compiled
unchanged, without `NON_MATCHING`, as C++98 with signed `char`, no RTTI and no exceptions.
[src/compat/armcc.h](../src/compat/armcc.h) is included ahead of each file to supply the armcc intrinsics clang lacks.

An error counts against its whole file: 66 of the 2,575 files with matched code fail, and one error keeps out every
function in the file, so the code that does not compile includes functions with nothing wrong in them.

## What fails

Each file that fails does so for one of these causes only.

| Group | Cause | Files | Bytes | Functions |
|---|---|---:|---:|---:|
| 32-bit assumptions | pointer cast to a 32-bit integer | 41 | 38,936 | 203 |
| 32-bit assumptions | `size_t` and `uintptr_t` declared as 32-bit | 18 | 1,948 | 37 |
| 32-bit assumptions | array sized from a 32-bit layout | 1 | 116 | 1 |
| armcc-only code | `__svc` declarations | 5 | 920 | 23 |
| armcc-only code | function from armcc's library | 0 | 16 | 1 |
| anything else | conflicting declarations | 1 | 296 | 2 |

### armcc-only code

- **`__svc`.** Five files declare 3DS system calls with armcc's `__svc(number)` syntax. The calls themselves mean
  nothing outside the 3DS.
- **Library function.** `__ARM_common_memclr4_8` is a helper armcc adds to the file it compiles. No source defines it,
  so clang's build of the file does not have it, and does not need it.

`src/compat/armcc.h` supplies the intrinsics. `__fabsf` and `__sqrtf` are the same single instructions as in the
original. `__current_pc`, which the game only passes to its error reports, gives the low 32 bits of the address on a
64-bit system.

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
integer to a pointer, which clang allows: the files that compile have 48 of those, in 19 files.
