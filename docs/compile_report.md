# What compiles for 64-bit ARM

How much of [mm3d-decomp](https://github.com/nojcc/mm3d-decomp)'s matched code Apple clang compiles for 64-bit ARM, and
what stops the rest. The figures are for mm3d-decomp `dccf2a5` and Apple clang 17.0.0, target `arm64-apple-macos11`.

```bash
python3 tools/compile_report.py --errors
```

| | Bytes | % | Functions | % |
|---|---:|---:|---:|---:|
| Matched code | 755,768 | 100.00 | 7,567 | 100.00 |
| **Compiles** | **740,208** | **97.94** | **7,404** | **97.85** |
| Compiles, but uses moved fields | 616,216 | 81.54 | 4,475 | 59.14 |
| Does not compile | 15,560 | 2.06 | 163 | 2.15 |

Sizes are the functions' code sizes in the original game, as in mm3d-decomp's own progress report. The code is compiled
unchanged, without `NON_MATCHING`, as C++98 with signed `char`, no RTTI and no exceptions.
[src/compat/decomp.h](../src/compat/decomp.h) is included ahead of each file. It supplies the armcc intrinsics and the
`__svc` keyword clang lacks, from [src/compat/armcc.h](../src/compat/armcc.h), and gives `size_t`, `uintptr_t` and
`intptr_t` the size they have on a 64-bit system.

An error counts against its whole file: 18 of the 3,192 files with matched code fail, and one error keeps out every
function in the file, so the code that does not compile includes functions with nothing wrong in them.

## What fails

Each file that fails does so for one of these causes only.

| Group | Cause | Files | Bytes | Functions |
|---|---|---:|---:|---:|
| 32-bit assumptions | pointer cast to a 32-bit integer | 14 | 6,660 | 70 |
| 32-bit assumptions | array sized from a 32-bit layout | 1 | 116 | 1 |
| armcc-only code | inline assembly | 2 | 412 | 6 |
| anything else | conflicting declarations | 1 | 296 | 2 |
| compiles, under another name | functions the compiler adds | 0 | 8,056 | 82 |
| compiles, under another name | the game's `operator new` and `operator new[]` | 0 | 20 | 2 |

### armcc-only code

- **Inline assembly.** One file uses armcc's `__asm { }` blocks, and one reads the 3DS's thread register through a
  register variable.

`src/compat/armcc.h` supplies the rest. Eight files declare 3DS system calls with armcc's `__svc(number)` syntax. Seven
of them clear an event or close a handle, and compile: the header turns each declaration into another name for a
function in [src/compat/system_calls.cpp](../src/compat/system_calls.cpp), which calls libimamura and returns the 3DS's
result codes. The eighth sends a request to a service and is the one that reads the thread register. It is a part of
Nintendo's library that libimamura replaces, so its system call has no such name.

`__fabsf` and `__sqrtf` are the same single instructions as in the original. `__current_pc`, which the game only passes
to its error reports, gives the low 32 bits of the address on a 64-bit system.

### 32-bit assumptions

- **Pointer casts.** Some code keeps or compares addresses as `u32` or `s32`. clang rejects a cast that loses half the
  pointer.
- **Array sizes.** One structure pads itself with `char p[0x568 - 0x20C - sizeof(ColliderTris)]` and similar. With
  8-byte pointers the members are larger than the space, and the size goes below zero.

`include/types.h` also declares `size_t`, `uintptr_t` and `intptr_t` with 32 bits. The system's headers and
`operator new` need the compiler's own, so `src/compat/decomp.h` reads that file with the three under other names and
then declares them with 64 bits. Without that, 69 more files do not compile.

### Compiles, under another name

The script looks a function up by the name it has in the original.

- **Functions the compiler adds.** 75 of them move the object's address before they call one of its virtual functions,
  and the distance, which is a part of their names, changes with the size of a pointer. Five run a file's static
  constructors, which clang names its own way. Two are armcc's helpers for clearing and copying memory.
- **`operator new` and `operator new[]`.** The game defines the two that return null when there is no memory. The name
  of one says how wide `size_t` is. Besides, `src/compat/decomp.h` calls them `Game_operator_new` and
  `Game_operator_new_array`, because under their usual names they would take the place of the C++ library's in the whole
  program.

### Anything else

- **Conflicting declarations.** `z_en_dt.cpp` defines a `static` array `sTextIds` that `z_en_muto.h`, which it includes,
  declares `extern`. C++ does not allow both; armcc accepts it.

## What compiles but is not right yet

Pointers grow from 4 to 8 bytes, so the fields after a pointer move and structures get larger:

| Structure | 32-bit size | 64-bit size |
|---|---:|---:|
| `Actor` | 504 | 568 |
| `DynaPolyActor` | 524 | 592 |
| `SkelAnime` | 140 | 192 |
| `CollisionContext` | 5,632 | 6,256 |
| `PlayState` | 69,652 | 72,144 |
| `Player` | 76,984 | 77,472 |

Of the code that compiles, 83% of the bytes use a field that moves or index an array whose elements change size.
`Actor` and `PlayState` account for most of it. This is harmless where every user of a structure is compiled the same way,
because they all agree on the new layout. It breaks code that:

- reads the structure from the game's files, whose layout is fixed;
- reaches a field by a number instead of its name, or pads a structure by hand to a known size;
- stores a pointer in a 32-bit field.

The script finds moved fields by compiling each file for the 3DS's 32-bit ARM as well and comparing the offsets each
function uses. It does not compare sizes passed as plain numbers, the contents of data tables, or casts from a 32-bit
integer to a pointer, which clang allows: the files that compile have 66 of those, in 32 files.
[64bit_layouts.md](64bit_layouts.md) lists the places known to break.
