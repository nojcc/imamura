# Structure layouts on a 64-bit system

mm3d-decomp's structures are written for the 3DS, where a pointer is 4 bytes. On a 64-bit system it is 8, so the fields
after a pointer move. [compile_report.md](compile_report.md) counts how much matched code uses fields that move. That is
harmless where all the code agrees on the new layout. This page lists the places where it does not agree, found in the
matched code that calls the functions in [src/bindings/game_calls.cpp](../src/bindings/game_calls.cpp), makes system
calls itself, or keeps the state those functions work with. None of them is fixed;
[decomp_changes.md](decomp_changes.md) gives a change for each.

The figures are for mm3d-decomp `dc994ff`. File names are in its `src/game/unsorted/` unless a folder is given.

## What works as it is

- **Locks and light events** hold no pointers. They are 12 and 8 bytes in the game and in libimamura, with the same
  fields, so the game's are used directly.
- **Handles, result codes, touch and motion readings** hold no pointers either.
- **Structures one file defines and uses alone,** such as the thread object of `start_thread_115770.cpp` and
  `end_thread_124df0.cpp` (28 bytes, 40 on a 64-bit system), work with their new layout.

## Cases

### 1. Pointers stored too close together

`global_byte_loads.cpp` stores pointers in the bytes at `D_006A3DF8`, at +16, +20 and +24, one function each
(`FUN_0013f428`, `FUN_00115150`, `FUN_001150ac`). `global_word_loads.cpp` reads the three back as 32-bit words. The same
file stores two more at +4 and +8 of `D_006A4540`.

**What breaks:** each store writes 8 bytes and overwrites half of its neighbour.

The three at `D_006A3DF8` are numbers declared as pointers. The game passes the one at +20 to system calls as an
application's number (`report_failure_with_pc.cpp`), tests a bit of the one at +24, and takes the one at +16 from a
system call. What the two at `D_006A4540` are is not settled.

### 2. Fields reached by a number

| File | What it does | On a 64-bit system |
|---|---|---|
| `input_touch_after_116630.cpp` | passes the pad's part of the input as `self + 0x28`, after the touch part | the touch part is 48 bytes, not 40, so the pad's part starts at its repeat timer |
| `offset_tails.cpp`, `FUN_001cc85c` | signals the event at `self + 4`, after a pointer to a virtual table | the event is at +8, so this changes half of that pointer |
| `offset_tails.cpp`, 30 or so functions | pass the skeleton or model at `self + 504` and up, after an `Actor` | `Actor` is 656 bytes, not 504, so this points inside it |
| `src/sdk/first_of_queue.cpp`, `FUN_0019410c` | goes back 4 bytes from a link to the entry that holds it | wrong if a pointer comes before the link |
| `list_18_first_owner.cpp` | goes back 0x1C bytes from a link to its owner | the same |
| `lock_then_14952c.cpp` | passes the parts at `self + 0x38` and `self + 0x6C`, after a lock at +0x2C | wrong if the object holds a pointer before them |

**What breaks:** the code reads or writes the wrong field, with no error from the compiler.

### 3. Structures known only in part

Many files describe only the fields they use and fill the rest with `char` arrays of the 3DS's sizes. These hold a lock
or an event: `locked_list_max.cpp`, `locked_store_to_other.cpp`, `locked_block_size.cpp`, `locked_word_170.cpp`,
`locked_byte_8.cpp`, `locked_166ba0.cpp`, `locked_lookup_166c7c.cpp`, `loop_until_byte_14.cpp`,
`store_and_init_lock_110.cpp`, `return_to_pool.cpp`, `calls_on_d4_and_e0.cpp`, `object_d4_call_140804.cpp`,
`close_handle_after_17c73c.cpp`, `src/sdk/sound.cpp`, `src/game/grezzo/class_0063b344_2.cpp` and
`src/game/grezzo/movie_player.cpp`.

**What breaks:** a pointer hidden in one file's `char` array is a real field in another's, and then the two put the lock
at different offsets. `locked_list_max.cpp` shows how far they move: its lock pointer goes from 88 to 96. Which files
describe the same object is often not known yet, so each pair has to be checked when it is.

`call_15b4c4_by_byte.cpp` has such a pair that is known. It releases the buffers of `unk_140c08.h` and `unk_1996cc.h`,
and looks for the number of names at +0x14 and +0x18. Behind the pointer to the data, that byte is at +0x18 and +0x1C
on a 64-bit system, so only one of two names would be released.

### 4. Message queues

An entry of the game's queue is a 32-bit word (`ring_take.cpp`), and the queue is 52 bytes, or 56 on a 64-bit system.
`flag_28_then_182468.cpp` puts an entry in a queue it declares as 4 bytes at +0x38.

**What breaks:** an entry cannot hold a pointer. libimamura's queue holds pointers and has another layout, so the game's
three queue functions at `0x15CCB4`, `0x16BC0C` and `0x182468` are not bound to it and only record their calls. The one
at `0x15CC28` is matched code, which works for whole numbers.

### 5. Addresses kept in 32-bit fields

- `src/game/grezzo/class_0063b28c.cpp` hands out memory from a range it keeps as two `u32` addresses.
- `src/game/grezzo/class_0063b314.cpp` and `free_flagged_object_4.cpp` keep an object's address in a `u32`, with a flag
  in the lowest bit, and free it from there.
- `include/grezzo/class_0063acdc.h` declares an open file, `Unk13C184File`, with the address of the object that reads it
  in a `u32`, again with a flag in the lowest bit. The functions that open and read a file with it are not matched. The
  port's functions for writing (`GameOpenFile`) already expect an address that fits.
- `global_word_loads.cpp` reads the address of the memory for graphics as 32 bits, and its size from the word behind it
  (`FUN_0017a9b8`, `FUN_00192c60`). The two are not bound to the library.
- The code that casts a pointer to a 32-bit integer does not compile: 42 files, in compile_report.md.

**What breaks:** the upper half of the address is lost, and using the rest crashes.

The other 19 files that cast an integer to a pointer pass an animation's number where a pointer is declared. Those are
small numbers and arrive whole.

### 6. Starting a thread

The game's function at `0x162168` takes the thread's stack as a structure of pointers and functions, which mm3d-decomp
does not declare yet. It is not bound to `StartThread`.

**What breaks:** nothing yet. Its layout has to be settled together with the code that fills it in.

### 7. Sizes written as numbers

`src/game/actors/En_Jso/z_en_jso.cpp` and `src/game/grezzo/map_screen.cpp` allocate a model as `0x59C` bytes.

**What breaks:** the model is larger if it holds pointers, and its constructor then writes past the end of the block.

## Decision: real 64-bit pointers

Pointers in the game's structures are the system's own, 8 bytes on a 64-bit system, and the structures get the layout
the compiler gives them. Each case above is corrected where it is, and checks in the build guard the sizes and offsets.

| | A. Real 64-bit pointers (chosen) | B. 32-bit pointers in the game's structures | C. Build the game's code as 32-bit |
|---|---|---|---|
| **How** | correct each case in the code | the game's memory lies in one 4 GB range, and its pointer fields hold 32-bit offsets into it | compile for a 32-bit processor and translate or emulate it |
| **Cases it solves** | each one by hand | all seven, since every structure keeps the 3DS's layout | all seven |
| **Files read from the game** | converted when loaded | used as they are, where they hold offsets or no pointers | used as they are |
| **Cost** | a change for each case, including those found later | every pointer field needs a type of its own, so the structures have to change or be generated | macOS runs no 32-bit programs, so it needs an emulator |
| **Risk** | a missed case is a silent error | a pointer from outside the range, such as the stack or a system library, cannot be stored | slow, and no longer a native port |

The reasons for A:

- **Most code already works.** Code that reaches fields by name needs no change, and 92.62% of the matched bytes compile
  as they are.
- **The cases are few and small.** The changes in [decomp_changes.md](decomp_changes.md) raise that to 99.85%, and the
  3DS code they compile to stays the same.
- **Ordinary tools work.** Debuggers, sanitizers and the system's libraries understand the pointers, and nothing depends
  on where memory lies, which each platform decides differently.
- **It is proven.** Ship of Harkinian and 2 Ship 2 Harkinian do the same for the Nintendo 64 games.

Its weakness is the silent error, which the checks below are for.

## The checks

[src/bindings/layouts.cpp](../src/bindings/layouts.cpp) lists the size and field offsets of the structures used by the
matched code that calls the functions in `game_calls.cpp`, for the 3DS and for a 64-bit system. It also checks that the
structures of `game_types.h` have the game's layout. A difference stops the build. The test `layouts_3ds` compiles
the same file with 4-byte pointers, so that the 3DS's numbers are checked too.

The checks notice a structure that changes. They cannot notice a pointer that mm3d-decomp still describes as `char` or
`u32`, or a field reached by a number, so a new structure has to be compared with the cases above when it is added.
