// Fails to compile when a structure of the game's code that calls libimamura does not have the size or the offsets this
// lists. The first number is the 3DS's and the second a 64-bit system's. The build checks the second, and the test
// layouts_3ds compiles this file for the 3DS's processor to check the first.
//
// A structure that changes in mm3d-decomp has to be changed here as well, after checking what it means for
// game_calls.cpp, graphics_calls.cpp and for the cases in docs/64bit_layouts.md.
#include "global.h"
#include "grezzo/class_0063acdc.h"
#include "grezzo/class_0063ba7c.h"
#include "grezzo/class_0063bc30.h"
#include "grezzo/locked_heap.h"
#include "grezzo/locked_list.h"
#include "grezzo/movie_player.h"
#include "sdk/fs.h"
#include "sdk/sound.h"
#include "sound/unk_63b344.h"
#include "unk_15cc28.h"
#include "unk_16b5ac.h"
#include "unk_5c718c.h"
#include "unk_6a3e14.h"
#include "z3Daudio.h"

// These structures are only defined in the files that use them.
#include "../src/game/unsorted/close_handle_after_17c73c.cpp"
#include "../src/game/unsorted/close_handle_word.cpp"
#include "../src/game/unsorted/flag_28_then_182468.cpp"
#include "../src/game/unsorted/lock_then_14952c.cpp"
#include "../src/game/unsorted/locked_166ba0.cpp"
#include "../src/game/unsorted/locked_block_size.cpp"
#include "../src/game/unsorted/locked_list_max.cpp"
#include "../src/game/unsorted/locked_lookup_166c7c.cpp"
#include "../src/game/unsorted/locked_word_170.cpp"
#include "../src/game/unsorted/loop_until_byte_14.cpp"
#include "../src/game/unsorted/return_to_pool.cpp"
#include "../src/game/unsorted/store_and_init_lock_110.cpp"
#include "../src/sdk/first_of_queue.cpp"

#include "bindings/game_types.h"

#define CHECK_SIZE(type, size32, size64)                                                                              \
    static_assert(sizeof(type) == (sizeof(void*) == 4 ? size32 : size64), "the size of " #type " changed")
#define CHECK_FIELD(type, field, offset32, offset64)                                                                  \
    static_assert(__builtin_offsetof(type, field) == (sizeof(void*) == 4 ? offset32 : offset64),                      \
                  "the offset of " #type "::" #field " changed")
// A structure of game_types.h and the game's own
#define CHECK_SAME_FIELD(ours, field, theirs, their_field)                                                            \
    static_assert(__builtin_offsetof(ours, field) == __builtin_offsetof(theirs, their_field) &&                       \
                      sizeof(ours::field) == sizeof(theirs::their_field),                                             \
                  #ours "::" #field " is not " #theirs "::" #their_field)

static_assert(sizeof(GameTouch) == sizeof(TouchPanelStatus));
CHECK_SAME_FIELD(GameTouch, x, TouchPanelStatus, x);
CHECK_SAME_FIELD(GameTouch, y, TouchPanelStatus, y);
CHECK_SAME_FIELD(GameTouch, isTouched, TouchPanelStatus, touched);
static_assert(sizeof(GameThread) == sizeof(Unk5C718C));
CHECK_SAME_FIELD(GameThread, handle, Unk5C718C, handle);
CHECK_SAME_FIELD(GameThread, hasEnded, Unk5C718C, unk_4);
static_assert(sizeof(Imamura::Lock) == sizeof(OsCriticalSection));
CHECK_SAME_FIELD(Imamura::Lock, state, OsCriticalSection, event);
CHECK_SAME_FIELD(Imamura::Lock, holder, OsCriticalSection, ownerTls);
CHECK_SAME_FIELD(Imamura::Lock, count, OsCriticalSection, count);
static_assert(sizeof(Imamura::LightEvent) == sizeof(OsLightEvent));
CHECK_SAME_FIELD(Imamura::LightEvent, state, OsLightEvent, state);
CHECK_SAME_FIELD(Imamura::LightEvent, lock, OsLightEvent, lock);

// Graphics
static_assert(__is_same(GameAllocate, NngxAllocFunc) && __is_same(GameRelease, NngxFreeFunc));
static_assert(sizeof(GameScreenBuffer) == sizeof(NngxDisplayBuffer));
CHECK_SAME_FIELD(GameScreenBuffer, name, NngxDisplayBuffer, name);
CHECK_SAME_FIELD(GameScreenBuffer, data, NngxDisplayBuffer, data);
CHECK_SAME_FIELD(GameScreenBuffer, format, NngxDisplayBuffer, format);
CHECK_SAME_FIELD(GameScreenBuffer, width, NngxDisplayBuffer, width);
CHECK_SAME_FIELD(GameScreenBuffer, height, NngxDisplayBuffer, height);
CHECK_SAME_FIELD(GameScreenBuffer, place, NngxDisplayBuffer, location);
CHECK_SAME_FIELD(GameScreenBuffer, next, NngxDisplayBuffer, next);
static_assert(sizeof(GameCommandRequest) == sizeof(GxRequest));
CHECK_SAME_FIELD(GameCommandRequest, kind, GxRequest, type);
CHECK_SAME_FIELD(GameCommandRequest, values, GxRequest, args);
static_assert(sizeof(GameCommandList) == sizeof(GxCmdlist));
CHECK_SAME_FIELD(GameCommandList, name, GxCmdlist, unk_00);
CHECK_SAME_FIELD(GameCommandList, buffer, GxCmdlist, buffer);
CHECK_SAME_FIELD(GameCommandList, size, GxCmdlist, bufferSize);
CHECK_SAME_FIELD(GameCommandList, used, GxCmdlist, usedBytes);
CHECK_SAME_FIELD(GameCommandList, requests, GxCmdlist, requests);
CHECK_SAME_FIELD(GameCommandList, requestCapacity, GxCmdlist, requestCapacity);
CHECK_SAME_FIELD(GameCommandList, requestCount, GxCmdlist, requestCount);
CHECK_SAME_FIELD(GameCommandList, requestsDone, GxCmdlist, requestsDone);
CHECK_SAME_FIELD(GameCommandList, state, GxCmdlist, state);
CHECK_SAME_FIELD(GameCommandList, unknown38, GxCmdlist, unk_38);
CHECK_SAME_FIELD(GameCommandList, unknown3D, GxCmdlist, unk_3D);
static_assert(sizeof(GameGraphics) == sizeof(NngxState));
CHECK_SAME_FIELD(GameGraphics, width, NngxState, width);
CHECK_SAME_FIELD(GameGraphics, isBusy, NngxState, unk_011);
CHECK_SAME_FIELD(GameGraphics, isStarted, NngxState, unk_012);
CHECK_SAME_FIELD(GameGraphics, boundList, NngxState, boundCmdlist);
CHECK_SAME_FIELD(GameGraphics, runningList, NngxState, runningCmdlist);
CHECK_SAME_FIELD(GameGraphics, table, NngxState, displayBuffers);
CHECK_SAME_FIELD(GameGraphics, screen, NngxState, unk_124);
CHECK_SAME_FIELD(GameGraphics, screenBuffers, NngxState, unk_128);
CHECK_SAME_FIELD(GameGraphics, mode, NngxState, mode);
CHECK_SAME_FIELD(GameGraphics, unknown170, NngxState, unk_170);
CHECK_SAME_FIELD(GameGraphics, timeLimit, NngxState, unk_178);

// Threads
CHECK_SIZE(Unk5C718C, 8, 8);
CHECK_FIELD(Unk5C718C, handle, 0, 0);
CHECK_FIELD(Unk5C718C, unk_4, 4, 4);
CHECK_FIELD(Unk5C718C, unk_5, 5, 5);
CHECK_SIZE(Unk1659FC, 24, 24);
CHECK_FIELD(Unk1659FC, base, 0, 0);
CHECK_FIELD(Unk1659FC, unk_15, 21, 21);
CHECK_SIZE(Unk5C713C, 4, 4);
CHECK_FIELD(Unk5C713C, handle, 0, 0);
CHECK_SIZE(Unk124DF0, 28, 40);
CHECK_FIELD(Unk124DF0, lock, 0, 0);
CHECK_FIELD(Unk124DF0, unk_0C, 12, 12);
CHECK_FIELD(Unk124DF0, unk_14, 20, 24);
CHECK_FIELD(Unk124DF0, unk_18, 24, 32);
CHECK_SIZE(Unk63B4E4, 28, 32);
CHECK_FIELD(Unk63B4E4, unk_04, 4, 8);
CHECK_FIELD(Unk63B4E4, unk_08, 8, 12);
CHECK_FIELD(Unk63B4E4, event, 12, 16);
CHECK_FIELD(Unk63B4E4, unk_14, 20, 24);
CHECK_FIELD(Unk63B4E4, unk_18, 24, 28);
CHECK_SIZE(Unk6A3E14, 140, 280);
CHECK_FIELD(Unk6A3E14, unk_00, 0, 0);
CHECK_FIELD(Unk6A3E14, head, 4, 8);
CHECK_FIELD(Unk6A3E14, tail, 8, 16);
CHECK_FIELD(Unk6A3E14, funcs, 12, 24);
CHECK_FIELD(Unk6A3E14, args, 76, 152);

// Buttons, touch and motion. The game copies all of a GamePad as six words.
CHECK_SIZE(GamePad, 24, 24);
CHECK_FIELD(GamePad, secondX, 4, 4);
CHECK_FIELD(GamePad, held, 8, 8);
CHECK_FIELD(GamePad, pressed, 12, 12);
CHECK_FIELD(GamePad, released, 16, 16);
CHECK_FIELD(GamePad, battery, 20, 20);
CHECK_FIELD(GamePad, hasSecond, 21, 21);
CHECK_SIZE(TouchPanelStatus, 8, 8);
CHECK_FIELD(TouchPanelStatus, x, 0, 0);
CHECK_FIELD(TouchPanelStatus, y, 2, 2);
CHECK_FIELD(TouchPanelStatus, touched, 4, 4);
CHECK_SIZE(TouchInput, 40, 48);
CHECK_FIELD(TouchInput, reader, 16, 16);
CHECK_FIELD(TouchInput, status, 20, 24);
CHECK_FIELD(TouchInput, held, 28, 32);
CHECK_FIELD(TouchInput, pressed, 30, 34);
CHECK_FIELD(TouchInput, released, 32, 36);
CHECK_FIELD(TouchInput, holdTimer, 34, 38);
CHECK_FIELD(TouchInput, repeatTimer, 36, 40);
CHECK_FIELD(TouchInput, repeat, 38, 42);

// An open file. mm3d-decomp's own still has 32 bits for the object on every system.
CHECK_SIZE(GameOpenFile, 20, 24);
CHECK_FIELD(GameOpenFile, positionLow, 4, 8);
CHECK_FIELD(GameOpenFile, sizeLow, 12, 16);
CHECK_SIZE(Unk13C184File, 20, 20);
CHECK_FIELD(Unk13C184File, positionLo, 4, 4);
CHECK_FIELD(Unk13C184File, sizeLo, 12, 12);

// Lists and queues
CHECK_SIZE(Unk6A3E14Node, 20, 32);
CHECK_FIELD(Unk6A3E14Node, prev, 0, 0);
CHECK_FIELD(Unk6A3E14Node, next, 4, 8);
CHECK_FIELD(Unk6A3E14Node, unk_10, 16, 24);
CHECK_SIZE(LockedListNode, 16, 24);
CHECK_FIELD(LockedListNode, next, 0, 0);
CHECK_FIELD(LockedListNode, prev, 4, 8);
CHECK_FIELD(LockedListNode, unk_08, 8, 16);
CHECK_FIELD(LockedListNode, unk_0C, 12, 20);
CHECK_SIZE(LockedList, 24, 32);
CHECK_FIELD(LockedList, head, 8, 8);
CHECK_FIELD(LockedList, lock, 12, 16);
CHECK_SIZE(Unk116DB8Node, 52, 64);
CHECK_FIELD(Unk116DB8Node, next, 20, 24);
CHECK_FIELD(Unk116DB8Node, unk_30, 48, 56);
CHECK_SIZE(Unk116DB8, 92, 104);
CHECK_FIELD(Unk116DB8, list, 64, 64);
CHECK_FIELD(Unk116DB8, lock, 88, 96);
CHECK_SIZE(Unk19410CQueue, 12, 24);
CHECK_FIELD(Unk19410CQueue, head, 0, 0);
CHECK_FIELD(Unk19410CQueue, first, 4, 8);
CHECK_FIELD(Unk19410CQueue, unk_8, 8, 16);
CHECK_SIZE(Unk19410C, 56, 96);
CHECK_FIELD(Unk19410C, queues, 0, 0);
CHECK_FIELD(Unk19410C, lock, 44, 80);
CHECK_SIZE(Unk15CC28, 52, 56);
CHECK_FIELD(Unk15CC28, entries, 0, 0);
CHECK_FIELD(Unk15CC28, lock, 20, 24);
CHECK_FIELD(Unk15CC28, capacity, 32, 36);
CHECK_FIELD(Unk15CC28, first, 36, 40);
CHECK_FIELD(Unk15CC28, count, 40, 44);
CHECK_FIELD(Unk15CC28, unk_2C, 44, 48);
CHECK_FIELD(Unk15CC28, roomWaiters, 48, 52);
CHECK_SIZE(Unk16B5AC, 60, 60);
CHECK_FIELD(Unk16B5AC, capacity, 8, 8);
CHECK_FIELD(Unk16B5AC, head, 52, 52);
CHECK_FIELD(Unk16B5AC, count, 56, 56);
CHECK_SIZE(PoolNode, 4, 8);
CHECK_FIELD(PoolNode, next, 0, 0);
CHECK_SIZE(Unk5C67ACPool, 60, 72);
CHECK_FIELD(Unk5C67ACPool, free, 36, 40);
CHECK_FIELD(Unk5C67ACPool, unk_28, 40, 48);
CHECK_FIELD(Unk5C67ACPool, used, 44, 52);
CHECK_FIELD(Unk5C67ACPool, lock, 48, 56);
CHECK_SIZE(Unk5C6260Owner, 244, 256);
CHECK_FIELD(Unk5C6260Owner, pool, 184, 184);
CHECK_SIZE(Unk5C6260, 8, 16);
CHECK_FIELD(Unk5C6260, owner, 4, 8);
CHECK_SIZE(Unk6A3EE8, 20, 32);
CHECK_FIELD(Unk6A3EE8, unk_00, 0, 0);
CHECK_FIELD(Unk6A3EE8, pool, 4, 8);

// Objects that hold a lock or an event
CHECK_SIZE(Unk63BC30, 240, 256);
CHECK_FIELD(Unk63BC30, state, 197, 201);
CHECK_FIELD(Unk63BC30, timer, 198, 202);
CHECK_FIELD(Unk63BC30, unk_D4, 212, 216);
CHECK_SIZE(Unk1D6F7C, 404, 424);
CHECK_FIELD(Unk1D6F7C, unk_D4, 212, 232);
CHECK_FIELD(Unk1D6F7C, unk_E0, 224, 244);
CHECK_FIELD(Unk1D6F7C, list, 240, 260);
CHECK_FIELD(Unk1D6F7C, unk_190, 400, 420);
CHECK_SIZE(Unk63B548, 76, 128);
CHECK_FIELD(Unk63B548, event, 12, 16);
CHECK_FIELD(Unk63B548, entry, 60, 96);
CHECK_FIELD(Unk63B548, link, 68, 112);
CHECK_SIZE(Unk63B640, 136, 248);
CHECK_FIELD(Unk63B640, event, 12, 16);
CHECK_FIELD(Unk63B640, entry, 120, 216);
CHECK_FIELD(Unk63B640, link, 128, 232);
CHECK_SIZE(Unk63B148, 404, 416);
CHECK_FIELD(Unk63B148, unk_180, 384, 392);
CHECK_FIELD(Unk63B148, cs, 388, 400);
CHECK_SIZE(LockedHeap, 100, 112);
CHECK_FIELD(LockedHeap, lock, 88, 96);
CHECK_SIZE(MoviePlayer, 3208, 3264);
CHECK_FIELD(MoviePlayer, unk_008, 8, 8);
CHECK_FIELD(MoviePlayer, lock, 380, 380);
CHECK_FIELD(MoviePlayer, heap, 396, 400);
CHECK_SIZE(Unk162EC0, 64, 88);
CHECK_FIELD(Unk162EC0, unk_00, 0, 0);
CHECK_FIELD(Unk162EC0, unk_14, 20, 24);
CHECK_FIELD(Unk162EC0, unk_1C, 28, 40);
CHECK_FIELD(Unk162EC0, unk_30, 48, 68);
CHECK_FIELD(Unk162EC0, unk_32, 50, 70);
CHECK_FIELD(Unk162EC0, lock, 52, 72);
CHECK_SIZE(Unk19347C, 80, 120);
CHECK_FIELD(Unk19347C, unk_00, 0, 0);
CHECK_FIELD(Unk19347C, unk_14, 20, 24);
CHECK_FIELD(Unk19347C, unk_1C, 28, 40);
CHECK_FIELD(Unk19347C, unk_26, 38, 58);
CHECK_FIELD(Unk19347C, unk_34, 52, 72);
CHECK_FIELD(Unk19347C, lock, 68, 104);
CHECK_SIZE(Unk136240, 392, 392);
CHECK_FIELD(Unk136240, unk_170, 368, 368);
CHECK_FIELD(Unk136240, cs, 380, 380);
CHECK_SIZE(Unk140600, 32, 48);
CHECK_FIELD(Unk140600, unk_00, 0, 0);
CHECK_FIELD(Unk140600, lock, 4, 4);
CHECK_SIZE(Unk149508, 140, 140);
CHECK_FIELD(Unk149508, cs, 44, 44);
CHECK_SIZE(Unk156274, 20, 20);
CHECK_FIELD(Unk156274, unk_00, 0, 0);
CHECK_FIELD(Unk156274, lock, 4, 4);
CHECK_SIZE(Unk1562C0, 20, 20);
CHECK_FIELD(Unk1562C0, cs, 4, 4);
CHECK_SIZE(Unk165378, 284, 296);
CHECK_FIELD(Unk165378, unk_004, 4, 8);
CHECK_FIELD(Unk165378, unk_10C, 268, 276);
CHECK_FIELD(Unk165378, cs, 272, 280);
CHECK_SIZE(Unk165970, 24, 24);
CHECK_FIELD(Unk165970, lock, 8, 8);
CHECK_FIELD(Unk165970, unk_14, 20, 20);
CHECK_SIZE(Unk182454, 60, 60);
CHECK_FIELD(Unk182454, unk_28, 40, 40);
CHECK_FIELD(Unk63B204, unk_164, 356, 376);
CHECK_FIELD(Unk63B204, cs, 360, 384);
CHECK_SIZE(Unk60A15C, 92, 96);
CHECK_FIELD(Unk60A15C, cs, 88, 88);

// What offset_tails.cpp reaches past
CHECK_SIZE(SkelAnime, 140, 176);
CHECK_FIELD(SkelAnime, zarInfo, 4, 8);
CHECK_FIELD(SkelAnime, cmb, 8, 16);
CHECK_FIELD(SkelAnime, limbCallback, 44, 56);
CHECK_FIELD(SkelAnime, model, 52, 72);
CHECK_FIELD(SkelAnime, unk_38, 56, 80);
CHECK_FIELD(SkelAnime, unk_3C.animation, 60, 84);
CHECK_FIELD(SkelAnime, unk_3C.morphWeight, 64, 88);
CHECK_FIELD(SkelAnime, unk_3C.morphRate, 68, 92);
CHECK_FIELD(SkelAnime, unk_3C.curFrame, 72, 96);
CHECK_FIELD(SkelAnime, unk_3C.playSpeed, 76, 100);
CHECK_FIELD(SkelAnime, unk_3C.startFrame, 80, 104);
CHECK_FIELD(SkelAnime, unk_3C.endFrame, 84, 108);
CHECK_FIELD(SkelAnime, unk_3C.animLength, 88, 112);
CHECK_FIELD(SkelAnime, unk_3C.taper, 92, 116);
CHECK_FIELD(SkelAnime, unk_3C.unk_21, 93, 117);
CHECK_FIELD(SkelAnime, unk_3C.mode, 98, 122);
CHECK_FIELD(SkelAnime, unk_3C.update, 99, 123);
CHECK_FIELD(SkelAnime, limbCount, 124, 148);
CHECK_FIELD(SkelAnime, unk_7D, 125, 149);
CHECK_FIELD(SkelAnime, unk_7E, 126, 150);
CHECK_FIELD(SkelAnime, unk_7F, 127, 151);
CHECK_FIELD(SkelAnime, jointTable, 128, 152);
CHECK_FIELD(SkelAnime, morphTable, 132, 160);
CHECK_FIELD(SkelAnime, unk_88, 136, 168);
CHECK_FIELD(SkelAnime, unk_89, 137, 169);
CHECK_FIELD(SkelAnime, ownsTables, 138, 170);
CHECK_SIZE(Actor, 504, 656);
CHECK_SIZE(DynaPolyActor, 524, 680);
