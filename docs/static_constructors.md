# Static constructors

The game builds some of its global objects with constructors that run before its main function. One of them asks the
system for the current thread. This page describes how libimamura answers it.

## What the 3DS does

The game's start-up code calls `__cpp_initialize__aeabi_` (`0x1009E0`), which walks a table of 144 constructors, one for
each file that has any, and then calls the main function. All of this happens on the game's first thread.

The constructor at `0x619000`, in mm3d-decomp's `src/game/unsorted/duplicate_thread_handle.cpp`, builds the thread
object at `0x6A4054`. It asks the system for a copy of the handle that stands for the current thread, so the object
names the first thread. A failure ends the game.

Followed through the direct calls in the game's code, it is the only one of the 144 that makes a system call when
nothing goes wrong. Seven others set up a lock, which only writes to the lock itself. None of them waits, takes a lock
or starts a thread. Calls through pointers and calls made by Thumb code are not covered.

## What differs on other systems

The same constructors run before `main`, on the thread the system started the program with.

- **There is no first thread yet.** `RunProgram` starts it later, but the constructor treats a missing handle as fatal.
- **The library may not be ready.** C++ does not say which file's global objects are built first, so the game's
  constructors may run before those of the library.
- **Destructors run at the end.** The 3DS's compiler registers them with a function that does nothing. Other compilers
  run them when the program exits, and this one would wait for the first thread and close its handle after the program
  has ended.

## How it works

**The library makes the first thread's object when it is first asked for, and `RunProgram` starts that one.** The game's
constructors run before `main`.

- `CopyHandle(kCurrentThread)`, called before `RunProgram`, returns a handle for the program's first thread, and makes
  the object it names if there is none. This is what the 3DS answers, because that code runs on the first thread there.
- `RunProgram` gives that object its function, priority and number, in place of making a new one. From then on, a thread
  of the host's that asks for a copy gets 0.
- The scheduler and the table of handles are made on first use, so they exist whichever file comes first.
- The game's files are compiled with clang's `-fno-c++-static-destructors`, so that nothing of the game runs after the
  end, as on the 3DS. GCC has no such option.

The test `static_constructor` links the unmodified `duplicate_thread_handle.cpp` ahead of the library and checks that
the handle names the first thread, and `os_test.copy_of_current_thread` checks the library alone.

## What it does not cover

- **The 3DS's order is not reproduced.** The 3DS runs the 144 in the order of its table. Here they run in the order the
  compiler and linker choose, which on macOS and Linux is the order the files are linked in. Where one constructor needs
  another file's object, the files have to be linked in the table's order. mm3d-decomp has matched 3 of the 144, and
  those 3 do not depend on each other.
- **Waiting.** A constructor that waits or takes a lock cannot run before `main`. The library stops with a message that
  names the function, so such a case is noticed.
- **Failures.** libimamura's own report works before `main`, but no window is open yet.

## Other ways

| | How | Why not |
|---|---|---|
| **Run the constructors on the first thread** | keep the compiler from registering them, collect them in a table and walk it from the first thread, as the 3DS does | the closest to the 3DS, with its order as well, but every object format needs its own way to collect them. Worth it if a constructor turns out to wait |
| **Put the game in a shared library** | load it from the first thread, which runs its constructors there | on Windows they run under the loader's lock, where starting a thread and waiting for it hangs; the game and the port also call each other, which needs exports in both directions |
| **Start the first thread before `main`** | the library makes it in a constructor of its own | that constructor would have to come before the game's, which is the ordering problem again |
| **Change the game's file** | make the object when it is first used | it is matched code, and its constructor is part of what matches |
