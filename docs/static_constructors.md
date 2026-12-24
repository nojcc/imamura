# Static constructors

The game builds some of its global objects with constructors that run before its main function. One of them calls the
system in a way libimamura cannot answer yet. This page describes the problem and proposes a solution, which is not
built in.

## What the 3DS does

The game's start-up code calls `__cpp_initialize__aeabi_` (`0x1009E0`), which walks a table of 144 constructors, one for
each file that has any, and then calls the main function. All of this happens on the game's first thread.

The constructor at `0x619000`, in mm3d-decomp's `src/game/unsorted/duplicate_thread_handle.cpp`, builds the thread
object at `0x6A4054`. It asks the system for a copy of the handle that stands for the current thread, so the object
names the first thread. A failure ends the game.

Followed through the direct calls in the game's code, it is the only one of the 144 that makes a system call when
nothing goes wrong. Seven others set up a lock, which only writes to the lock itself. None of them waits, takes a lock
or starts a thread. Calls through pointers and calls made by Thumb code are not covered.

## What goes wrong

On other systems the same constructors run before `main`, on the thread the system started the program with.

- **There is no first thread yet.** `RunProgram` makes it later, so `CopyHandle(kCurrentThread)` returns 0, and the
  game's constructor treats that as fatal.
- **The library may not be ready.** Its table of handles and its scheduler are global objects too, and C++ does not say
  which file's are built first. When the game's come first, the call crashes. That is what happens on macOS with the
  game's file linked before the library.
- **Destructors run at the end.** The 3DS's compiler registers them with a function that does nothing. Other compilers
  run them when the program exits, and this one would wait for the first thread and close its handle after the program
  has ended.

## Proposal

**The library makes the first thread's object when it is first asked for, and `RunProgram` starts that one.** The game's
constructors then run where they do now, before `main`.

1. `CopyHandle(kCurrentThread)`, called before `RunProgram`, returns a handle for the program's first thread, and makes
   the object it names if there is none. This is what the 3DS answers, because that code runs on the first thread there.
2. `RunProgram` gives that object its function, priority and number, in place of making a new one.
3. The scheduler and the table of handles become objects made on first use, inside a function, so that they exist
   whichever file comes first.
4. The game's files are compiled with clang's `-fno-c++-static-destructors`, so that nothing of the game runs after the
   end, as on the 3DS.

A trial of this with the unmodified `duplicate_thread_handle.cpp` linked first:

| | The library now | With the proposal |
|---|---|---|
| **The constructor** | crashes before `main` | gets its copy |
| **What the handle names** | | the first thread, for itself and for another thread |
| **The game's destructor at exit** | | does not run with the option, and runs without it |

Of the library's 71 tests, one fails with it: `os_test.copy_of_current_thread` expects 0 from a copy made before the
program starts, which is the behaviour that changes. That test has to expect a handle there and still expect 0 on a
thread of the host's once the program runs.

**What it does not cover:**

- **Order.** The 3DS runs the 144 in the order of its table, and other systems in the order the files are linked, on
  macOS and Linux, which holds only within one program or library. Where one constructor needs another file's object,
  the files have to be linked in the table's order. mm3d-decomp has matched 3 of the 144, and those 3 do not depend on
  each other.
- **Waiting.** A constructor that waits or takes a lock still cannot run before `main`. The library stops with a message
  that names the function, so such a case is noticed.
- **Failures.** libimamura's own report works before `main`, but no window is open yet.

## Other ways

| | How | Why not |
|---|---|---|
| **Run the constructors on the first thread** | keep the compiler from registering them, collect them in a table and walk it from the first thread, as the 3DS does | the closest to the 3DS, with its order as well, but every object format needs its own way to collect them. Worth it if a constructor turns out to wait |
| **Put the game in a shared library** | load it from the first thread, which runs its constructors there | on Windows they run under the loader's lock, where starting a thread and waiting for it hangs; the game and the port also call each other, which needs exports in both directions |
| **Start the first thread before `main`** | the library makes it in a constructor of its own | that constructor would have to come before the game's, which is the ordering problem again |
| **Change the game's file** | make the object when it is first used | it is matched code, and its constructor is part of what matches |
