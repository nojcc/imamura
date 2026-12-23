# What compiles for 64-bit ARM

How much of [mm3d-decomp](https://github.com/nojcc/mm3d-decomp)'s matched code Apple clang compiles for 64-bit ARM, and
what stops the rest. The figures are for mm3d-decomp `f9da03b` and Apple clang 17.0.0, target `arm64-apple-macos11`.

```bash
python3 tools/compile_report.py --errors
```

| | Bytes | % | Functions | % |
|---|---:|---:|---:|---:|
| Matched code | 586,984 | 100.00 | 6,217 | 100.00 |
| **Compiles** | **484,408** | **82.52** | **5,602** | **90.11** |
| Compiles, but uses moved fields | 403,612 | 68.76 | 3,042 | 48.93 |
| Does not compile | 102,576 | 17.48 | 615 | 9.89 |

Sizes are the functions' code sizes in the original game, as in mm3d-decomp's own progress report. The code is compiled
unchanged, without `NON_MATCHING`, as C++98 with signed `char`, no RTTI and no exceptions.

An error counts against its whole file: 120 of the 2,575 files with matched code fail, and one error keeps out every
function in the file. The number is therefore a lower bound on the code that is itself a problem.

## What fails

A file can fail for more than one reason, so the rows add up to more than the total. *Only cause* is the code that would
compile if that cause alone were gone.

| Group | Cause | Files | Bytes | Functions | Only cause, bytes |
|---|---|---:|---:|---:|---:|
| armcc-only code | intrinsics clang does not have | 58 | 68,308 | 383 | 60,360 |
| armcc-only code | `__svc` declarations | 5 | 920 | 23 | 920 |
| 32-bit assumptions | pointer cast to a 32-bit integer | 41 | 38,936 | 203 | 30,988 |
| 32-bit assumptions | `size_t` and `uintptr_t` declared as 32-bit | 18 | 1,948 | 37 | 1,948 |
| 32-bit assumptions | array sized from a 32-bit layout | 1 | 116 | 1 | 116 |
| anything else | conflicting declarations | 1 | 296 | 2 | 296 |

### armcc-only code

- **Intrinsics.** `__fabsf` (93 uses) and `__sqrtf` (33 uses) are armcc's names for single instructions; clang's are
  `__builtin_fabsf` and `__builtin_sqrtf`. `__current_pc` (7 uses) reads the program counter, which has no portable
  equivalent.
- **`__svc`.** Five files declare 3DS system calls with armcc's `__svc(number)` syntax. The calls themselves mean
  nothing outside the 3DS.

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
integer to a pointer, which clang allows: there are 51 of those, in 22 files.
