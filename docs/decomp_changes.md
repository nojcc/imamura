# Changes mm3d-decomp needs for a 64-bit system

These changes to mm3d-decomp's source remove the cases in [64bit_layouts.md](64bit_layouts.md), under the same numbers.
Cases 8 and 9 are what the graphics and sound chips and shared memory need, and are described here alone. None of the
changes is made here: `mm3d-decomp/` is a submodule and is never changed in this repository.

**Every change marked "same bytes" was compiled with the compilers of the original,** armcc 5.04 build 82, or 4.1 build
1049 for `src/sdk/`, with mm3d-decomp's own options. The 95 files the changes touch or could affect, and a sample of 30
others, gave the same code, data and relocations before and after. One name changes: see case 5. The figures are for
mm3d-decomp `dc994ff`; file names are in its `src/game/unsorted/` unless a folder is given.

With all of them, 99.85% of the matched bytes compile for 64-bit ARM, up from 92.62%. What is left is inline assembly in
3 files and a table declared twice in `z_en_dt.cpp`. Compiling does not make a file correct; the notes under each table
say what else a case needs.

## Types used by every case

| File | Now | Change | 3DS |
|---|---|---|---|
| `include/types.h` | `uintptr_t`, `size_t` and `intptr_t` are always 32 bits wide | keep those under `#ifdef __ARMCC_VERSION`; otherwise use `__UINTPTR_TYPE__`, `__SIZE_TYPE__` and `__INTPTR_TYPE__` | same bytes |

This one change repairs most of the files that cast a pointer to a 32-bit integer, because `OFFSETOF`, and with it every
`ICHAIN_` macro, goes through `size_t`. It also ends the conflict with the system's own declarations.

## 1. Pointers stored too close together

| File | Now | Change | 3DS |
|---|---|---|---|
| `global_byte_loads.cpp` | `FUN_001150ac`, `FUN_00115150` and `FUN_0013f428` take `void*` and store it at `D_006A3DF8` +24, +20 and +16 | take and store `u32`: they are numbers, and `global_word_loads.cpp` already reads them as such | same bytes |
| `global_byte_loads.cpp` | `FUN_0012ff88` and `FUN_0012febc` store `void*` at `D_006A4540` +4 and +8 | declare `D_006A4540` as a structure with two `u8` and the two pointers, and use its fields; this is right whether they turn out to be pointers or numbers | same bytes |

## 2. Fields reached by a number

| File | Now | Change | 3DS |
|---|---|---|---|
| `input_touch_after_116630.cpp` | `self + 0x28` | a structure of a `TouchInput` followed by the pad's part | same bytes |
| `offset_tails.cpp`, `FUN_001cc85c` | `(char*)self + 4` | a structure of a pointer and an `OsLightEvent` | same bytes |
| `offset_tails.cpp`, the functions with 504 | `self + 504` | `self + sizeof(Actor)`, or the actor's own structure where it is known | same bytes |
| `offset_tails.cpp`, `FUN_0048e6d0` | `self + 524` | `self + sizeof(DynaPolyActor)` | same bytes |
| `offset_tails.cpp`, the 14 below | a number past the actor or inside an unknown object | a field of the object's own structure | not tried: needs the structure |
| `src/sdk/first_of_queue.cpp` | `first - 4` | `first - OFFSETOF(Entry, link)`, with an entry of a pointer and the link | same bytes |
| `list_18_first_owner.cpp` | `self->first - 0x1C` | `self->first - OFFSETOF(Owner, link)` | same bytes |
| `lock_then_14952c.cpp` | `(u8*)self + 0x38` and `+ 0x6C` | two fields after the lock | same bytes |
| 6 files that pad with `sizeof` | `char p[0x568 - 0x20C - sizeof(ColliderTris)]` | the 3DS's size as a number, `0x20` here, since `sizeof` grows and the padding then shrinks or turns negative | same bytes |

- **The 14 offsets that need a structure:** 508 in `FUN_002db72c`, `FUN_0038eb5c`, `FUN_0038f23c` and `FUN_003b4b7c`;
  512 in `FUN_0045e168`; 516 in `FUN_00450224`; 540 in `FUN_0040384c`; 544 in `FUN_004248f4` and `FUN_00464848`; 580 in
  `FUN_00414f1c`; 596 in `FUN_003c8200`; 608 in `FUN_004c81e4`; 452 in `FUN_00155d7c`; and 44 in `FUN_005dcb24`. The
  bytes between the actor and the field may hold a pointer, so `sizeof(Actor) + 4` would be a guess.
- **The 6 padded files** are `free_collider_and_22_models.cpp`, `free_collider_and_23_models.cpp`,
  `remove_floor_and_22_models.cpp`, `remove_floor_collider_and_models.cpp`, `remove_floor_tris_and_quads.cpp` and
  `turn_home_then_offer_talk.cpp`.
- **What the entry and owner hold before the link** is not known. The entry's first word is written as a pointer because
  the lock around it guards a list of objects; if it is a number, only its type changes.

## 3. Structures known only in part

A `char` array that hides a pointer cannot be found by compiling. The change is the same for each file: give the object
one declaration in a header, name each pointer in the bytes before the lock, and use that header everywhere. Replacing
bytes by a field of the same size and offset does not change what the 3DS's compiler produces, but each one has to be
compiled to confirm it.

| File | Structure | Lock or event at | Bytes before it that are not known |
|---|---|---|---|
| `locked_list_max.cpp` | `Unk116DB8` | 0x58, a pointer to a lock | 0x00-0x3F, 0x44-0x57 |
| `locked_store_to_other.cpp` | `Unk5D1E08` | 0x168 | 0x000-0x163 |
| `locked_block_size.cpp` | `Unk60A15C` | 0x58, a pointer to a lock | 0x00-0x57 |
| `locked_word_170.cpp` | `Unk136240` | 0x17C | 0x000-0x16F, 0x174-0x17B |
| `locked_byte_8.cpp` | `Unk146360` | 0x17C | 0x000-0x007, 0x009-0x17B |
| `locked_166ba0.cpp` | `Unk156274` | 0x04 | none, but the `s32` at 0x00 |
| `locked_lookup_166c7c.cpp` | `Unk1562C0` | 0x04 | 0x00-0x03 |
| `loop_until_byte_14.cpp` | `Unk165970` | 0x08 | 0x00-0x07 |
| `store_and_init_lock_110.cpp` | `Unk165378` | 0x110 | 0x000-0x003, 0x008-0x10B |
| `return_to_pool.cpp` | `Unk5C67ACPool` | 0x30 | 0x00-0x23 |
| `return_to_pool.cpp` | `Unk5C6260Owner` | 0xE8, in its pool | 0x00-0xB7 |
| `src/game/grezzo/movie_player.cpp` | `MoviePlayer` | in the heap at 0x18C | 0x000-0x18B |
| `close_handle_after_17c73c.cpp` | `Unk1659FC` | none; a thread's handle at 0x00 | none |

`calls_on_d4_and_e0.cpp`, `object_d4_call_140804.cpp`, `src/sdk/sound.cpp` and `src/game/grezzo/class_0063b344_2.cpp`
use structures that already have a header; only the `char` arrays in those are left to name.

`Unk136240` and `Unk146360` both have a lock at 0x17C and `Unk156274` and `Unk1562C0` both have one at 0x04. If either
pair is one object, one declaration for both also makes sure that they agree.

## 4. Message queues

| File | Now | Change | 3DS |
|---|---|---|---|
| `ring_take.cpp` | the entries are `s32`, and `FUN_0015cc28` returns one through `s32*` | `void*` and `void**`: the callers at `0x155C90` and `0x17CFF8` use the entry as an object's address | same bytes |
| `ring_take.cpp` | the queue's structure is defined in the file | move it to a header | same bytes |
| `flag_28_then_182468.cpp` | the queue at +0x38 is `char[4]` | that structure | same bytes |
| `include/functions.h` | `FUN_00182468` takes the entry as `s32` | `void*` | same bytes |

The functions at `0x15CCB4` and `0x16BC0C` are not declared yet; they need the same queue and entry types. The game's
queue is 52 bytes and libimamura's has another layout, so binding the three also needs their matched code, or an adapter
that works on the game's structure.

## 5. Addresses kept in 32-bit fields

| File | Now | Change | 3DS |
|---|---|---|---|
| `include/grezzo/class_0063b28c.h` and `.cpp` | the ends of the range are `u32` | `u8*`, rounded up through `uintptr_t` | same bytes |
| `include/grezzo/class_0063b314.h`, `free_flagged_object_4.cpp` | an address with a flag in its lowest bit, in a `u32` | `uintptr_t` | same bytes |
| `include/grezzo/class_0063acdc.h` | `Unk13C184File`, an open file, has the address of the object that reads it in a `u32`, with a flag in its lowest bit | `uintptr_t` | same bytes |
| `global_word_loads.cpp` | `FUN_0017a9b8` returns the address of the memory for graphics as a `u32`, and `FUN_00192c60` the size in the word behind it | a structure of a `void*` and two `u32` at `D_006A403C`; `FUN_0017a9b8` returns the `void*` | same bytes |
| `byte_reader.cpp` | casts the cursor to `u32` to align it | `uintptr_t` | same bytes |
| `flags_80_400_800.cpp` | keeps its `void*` argument in an `s32` | a `void*` field | same bytes |
| `include/functions.h` and the 8 files that pass tables to it | `FUN_00222064` takes the joint and morph tables as `s32` | `void*`, and no cast in the callers | same bytes |
| `include/functions.h`, `include/z3Daudio.h`, `seq_player_mgr_wrappers.cpp` and 2 callers | `FUN_00486fdc` and `SeqPlayerMgr::FUN_005a9bc4` take a position as `s32` | `Vec3f*` | same bytes, but see below |
| `z_en_gg2_4.cpp`, `anim_then_next_then_action.cpp`, `blink_and_wait_for_message.cpp` | compare an animation's number, kept in a pointer, through `s32` | `intptr_t` | same bytes |
| `scene_pairs_command.cpp` | adds the scene's address to a `u32` in the scene itself | `uintptr_t` | same bytes |

- **One name changes.** `FUN_005a9bc4` is a C++ member, so its mangled name goes from `...Eii` to `...EP5Vec3fi`, and
  mm3d-decomp's symbol tables have to follow.
- **`scene_pairs_command.cpp` needs more than a type.** The list is part of a file of the game, where a pair is 8 bytes.
  On a 64-bit system the pairs have to be copied to a list with real pointers when the scene is loaded.

## 6. Starting a thread

`0x162168` has no matched code, so this only adds declarations. Read from the game's code, it takes the thread object, a
description of the argument, the function, the argument, the end of the stack, the priority, the processor and whether
the stack is to be freed:

```cpp
typedef struct ThreadArgumentType {
    /* 0x0 */ u32 size;                              // taken off the end of the stack
    /* 0x4 */ void (*copy)(const void* from, void* to); // copies the argument there
    /* 0x8 */ void* unk_8;                           // these two go to the start of ThreadStart
    /* 0xC */ void* unk_C;
} ThreadArgumentType; // size = 0x10

// Written to the thread's stack, below the argument
typedef struct ThreadStart {
    /* 0x00 */ void* unk_00;
    /* 0x04 */ void* unk_04;
    /* 0x08 */ void* entry;
    /* 0x0C */ void* argument;
    /* 0x10 */ uintptr_t stackToFree; // 0 when it is not freed
} ThreadStart; // size = 0x14
```

armcc gives both the 3DS's sizes. With them the function can be bound to `StartThread`, because its adapter only has to
copy the argument and call the entry; the 3DS's stack is not needed.

## 7. Sizes written as numbers

| File | Now | Change | 3DS |
|---|---|---|---|
| `z_en_jso.cpp`, `src/game/grezzo/map_screen.cpp`, `build_object_59c.cpp`, `request_model_59c.cpp` | allocate `0x59C` bytes | `sizeof(Unk1D7194)` | same bytes |

`include/unk_17f1f4.h` still declares that class as `char unk_000[0x59C]`, so its size does not grow until the pointers
in it are named. `z_en_guard_nuts.h` keeps one as `char[0x59C]` and should use the class.

## 8. Addresses the graphics and sound chips read

The chips and the graphics service read addresses of 32 bits from memory, and those stay that way. A pointer has to be
turned into one where it is stored, and back where it is read. That takes two conversions in `include/types.h`:

```cpp
#ifdef __ARMCC_VERSION
#define TO_ADDRESS(pointer) ((u32)(pointer))
#define FROM_ADDRESS(address) ((void*)(address))
#endif
```

On the 3DS both are plain casts. Elsewhere the port has to define them, with libimamura's `GetProgramAddress` and
`GetProgramMemory`. **The number is always the address a program on the 3DS would have,** so the game's own checks and
sums on it stay right, among them those that make the chip's address of it.

The figures and files in this case are for mm3d-decomp `a7045cd`.

| Place | Now | Change | 3DS |
|---|---|---|---|
| `virtual_to_physical.cpp`, `_2.cpp` and `_3.cpp`: `FUN_0013ef14`, `FUN_0013ef10`, `FUN_00148678` | take the address as `u32` | take `const void*`, and use `TO_ADDRESS` once, in the first | same bytes |
| the 8 callers of `0x148678`: `0x105F54`, `0x109B5C`, `0x141930`, `0x145D60`, `0x156B98`, `0x159ADC`, `0x1675B0`, `0x5E6688` | no matched code | pass the pointer | not tried |
| `0x14867C`, the start of a bank of video memory | no matched code; declared to return `char*`, which `set_up_two_heaps.cpp` uses | return `FROM_ADDRESS` of the fixed number | not tried |
| `D_006A403C`, the start and size of main graphics memory | see case 5 | see case 5 | same bytes |
| `GxRequest`, and `buffer` in `GxCmdlist`, in `include/z3Dgfx.h` | `u32` fields | what the service reads stays `u32`, stored with `TO_ADDRESS`. `buffer` is read by the program as well: a pointer if its code writes through it, and otherwise the same | not tried: the functions that use them are not matched |
| `0x13ECEC`, `0x13EDDC`, `0x13ED6C`, `0x13F18C`, `0x13EEAC`: put a copy, a list, a fill, a transfer or a copy of a picture into the queue | no matched code | take pointers, and store them with `TO_ADDRESS`; or take `u32` from `GxRequest` as it is | not tried |
| `0x164D90`, gives a screen its new picture | no matched code | the two addresses as pointers, stored with `TO_ADDRESS` | not tried |
| `0x1DE20C`, `0x1DE418`, give a voice its samples | no matched code | `TO_ADDRESS` before the sum that makes the chip's address | not tried |

- **The queues of the graphics service** are changed with the processor's exclusive reads and writes, in `0x164D90` and
  the functions around it. The matched code has to use armcc's intrinsics for them, `__ldrex` and `__strex`, and not
  inline assembly, so that another compiler can be given its own.
- **There will be more places,** because most records of the graphics library are not declared yet. The rule is the same
  for each: a field the chip or the service reads is a number, and every other one is a pointer.

## 9. Memory shared with the system and other programs

| Place | Now | Change | 3DS |
|---|---|---|---|
| `0x13C6C8`, maps the shared memory of a service | no matched code | The 3DS's program chooses the address, and the system call `0x1F` maps the memory there. A computer can't, so the function has to take the place from libimamura's `GetSharedMemory` outside the 3DS | not tried |
| `0x1D8804`, makes memory to share, for the keyboard | no matched code | the address in the system call `0x1E` is a pointer, which `NewSharedMemory` takes | not tried |
| `0x1D5FE8`, calls it | no matched code | checks the address's lowest 12 bits: `uintptr_t` instead of `u32` | not tried |
| the object all three work on: the address at `0x08`, the size at `0x0C` and the handle at `0x14` | not declared | one structure with a pointer | not tried |
