# What the game's start needs of the 3DS

The table of [3DS functions the game calls](3ds_functions.md) has 103 that belong to the system, to input or to threads
and memory, or to no known part, and that are more than a call to libimamura. This page says which of them the game's
start reaches, and what each gives. Files, sound, graphics and video are not part of it. Addresses are for the USA 1.1
version.

**The start reaches 67 of the 103. All but three of the 67 have an answer, and two of those cannot be used yet.** The
three need a structure that mm3d-decomp does not declare. Of the other 36, two belong to the sound and the rest have an
answer too.

## What counts as the start

| | From | What it does |
|---|---|---|
| Before main | `0x100000` | takes the 3DS's memory, makes the heap of the C++ library and the game's normal heap `0x72F7F0`, runs the static constructors |
| Main | `0x103ED4` | makes the main heap, starts the file thread, opens graphics, input and motion, takes the screens over, loads the first files |
| The loop | `0x104444` (`Game_Loop`) | runs each frame, and looks whether the HOME Menu or the end of the game is due |
| The first screen | `0x106700` | loads layouts, sound effects and messages, on threads of their own, and then goes to the next at `0x1102C0` |

The list comes from the game's disassembly: every direct call from these four, and from the threads, jobs and callbacks
whose addresses they pass on. It cannot see a call through a table of functions or a pointer that is set elsewhere. It
also does not say that a function runs each time, only that the code can get there.

## What each function gives

An answer is what the function always gives, because there is nothing for it to do here. "Its own code" is the game's
matched code in mm3d-decomp. The rest are in `src/bindings/game_calls.cpp`, and `src/bindings/functions.csv` has the
source of each.

### Errors

| Function | On the 3DS | Here |
|---|---|---|
| `0x13CAF0` | shows an error and stops, unless the result only says how things are | the same, with the program's report in place of the error screen |
| `0x192E1C`, `0x114420` | the same for any result | stop the program with a report |

The top five bits of a result are its level. Levels 1 and 25 say how things are and do not stop the program. `0x114420`
can also show other kinds of errors, but the game only asks for one.

### Settings and services

| Function | On the 3DS | Here |
|---|---|---|
| `0x15209C`, `0x16356C`, `0x193954` | open the manager of services, open one, tell another program something | success. There are no services, and no session with one |
| `0x1219B4`, `0x121B8C` | open and close the service for settings | nothing |
| `0x12DC84` | reads one of the 3DS's settings | two of the four the game asks for, below. For any other, and for now for the camera settings of the picture in 3D (`0x50005`), -1. That number was chosen: the five places that call this only ask whether it failed. It is not one of the 3DS's |
| `0x13C784` | the language | its own code, with the setting above |
| `0x151BAC` | the region | the USA, because the port reads the USA version |

- **Language:** the first of the player's preferred languages that the USA version has: English, French or Spanish. It
  is English when none of them is. `SDL_PREFERRED_LOCALES=fr` in the environment takes the place of the system's list.
- **Sound:** stereo. A 3DS can also be set to mono or surround.
- **The fourth, `0x130000`** (`0x114338`, `0x1143B0`), is not provided. The game only asks for it when the lowest bit of
  the byte at `0x1FF80014` is 0, and stops when it fails.
- **The camera for the picture in 3D:** not provided.

### The HOME Menu, sleep and the end

Here the game is the only program. It has the screens and the buttons from the start and never hands them over. When the
computer sleeps, the whole program does, without being asked.

| Function | On the 3DS | Here |
|---|---|---|
| `0x1302EC` | tells the HOME Menu that the game is ready | success |
| `0x13F6F4`, `0x13F74C`, `0x13F59C` | begin and end a request to the HOME Menu, and send several small ones | nothing, and success with an answer of 0 |
| `0x124090` | waits until the game has the screens again | returns at once, without a message |
| `0x13F3FC`, `0x154270` | whether the program is an application, or one of the system's | true, false |
| `0x123794`, `0x1245E8` | open the HOME Menu when it is asked for, and say whether they did | false |
| `0x123750`, `0x12384C`, `0x124698`, `0x1246B8`, `0x12F868`, `0x12F8C0`, `0x13F438`, `0x1303C0` | what the messages of the HOME Menu have set, for example that the game should close (`0x1246B8`) | their own code, which gives 0 because nothing sets them |
| `0x12F858`, `0x12F878`, `0x13F39C`, `0x123770`, `0x123838` | keep a value or a function for those messages | their own code, which nothing looks at |
| `0x12F814` | answers whether the 3DS may sleep | nothing |
| `0x1246D8` | tells the HOME Menu that the game is about to end | success |
| `0x124488` | ends the game | ends the program |

**The game is not asked when the window is closed.** The program is to end at once, and the flag that `0x1246B8` reads
stays 0. Setting it instead would let the game close itself the way it does on a 3DS.

These are not reached by the start:

| Function | On the 3DS | Here |
|---|---|---|
| `0x1043D4`, `0x1087B8` | open the connection to the HOME Menu, start the thread that waits for the system's messages | success |
| `0x114B88`, `0x122B88` | decide what runs in the background | success |
| `0x12F7F0`, `0x12F804` | read what the connection to the HOME Menu has set | 0. The second is its own code |
| `0x12F940`, `0x5D0398` | keep a value or a function for messages | their own code, which nothing looks at |
| `0x1547E0` | sends a message to another program | success |
| `0x1549D4`, `0x5D03E4` | whether another program runs | false. The second is its own code |
| `0x5D07FC`, `0x5D0B24`, `0x5D0698`, `0x115420` | load, prepare, start and end one of the system's programs over the game | success, and the program ends at once |
| `0x1D8804`, `0x12DA54`, `0x1C1254` | share memory with another program, and end that | success without a handle, and nothing |

The program that sets a Circle Pad Pro up is one of them.

### The keyboard

The file selection (`0x5B9014`) asks for a name with the 3DS's keyboard. libimamura has a panel for that
(`imamura/keyboard.h`), which takes the place of three functions:

| Function | On the 3DS | Here |
|---|---|---|
| `0x5D0004` | sets up the record in which the game says what it wants | the same |
| `0x5D00E0` | how much memory the game has to give | what the text needs, in pages of 4,096 bytes |
| `0x5D017C` | shows the keyboard and returns when the player is done | shows the panel |

- The game sets the fields of the record itself, so the record has the 3DS's layout, which libctru describes.
- It asks for up to 8 characters, not empty and not only spaces, with two buttons. It sets the filter for bad words,
  which has no effect here.
- One of the game's messages is the usual name. The game gives it both as the hint and as the text to start with, so the
  player only has to confirm it.
- The game takes the text when the result is 2 and goes on without one after every other. The text starts at a place the
  record gives as a number of characters, which is always 0 here. libctru takes that place for a number of bytes.
- The panel can't give several lines, passwords, or more than 16 characters. A program that asks for these gets the
  result -2, and the error output says what it was.

The game's font for its messages has every letter the panel can enter.

### Input

| Function | On the 3DS | Here |
|---|---|---|
| `0x108328` | opens the input devices, and gives an event for each | success, and an event for the gyroscope that is always signalled, because the game waits for it once |
| `0x108518` | makes the gyroscope's reader | puts the motion back to its start |
| `0x114618` | sets how strongly the zero drift works | nothing. The game only asks for the strength the library has |
| `0x13C47C`, `0x13C4BC`, `0x1CABE4`, `0x1CB5F4` | end the connection to a Circle Pad Pro | the 3DS's error for no connection. The last is its own code |
| `0x1D536C` | opens the connection to a Circle Pad Pro | the same error. The game gives up then |
| `0x1D5A00`, `0x1D5D44`, `0x1D5E64`, `0x1D016C`, `0x1D5CA8` | look for one, send, receive, let go of what was received, and how the connection is | the same error, nothing received, and 0 for not connected |
| `0x1CFD04`, `0x1D55AC`, `0x1D5D00` | give the events of that connection | nothing |
| `0x122A84` | turns the accelerometer on | success |
| `0x162568`, `0x162294`, `0x162874` | open the pedometer, give the footsteps of each hour, close it | success, and no footsteps. The last is its own code |

The start does not reach the last five rows. The file selection asks for the footsteps of 24 hours.

The program itself opens the window and the input, on the thread the system starts it with.

### Memory

| Function | On the 3DS | Here |
|---|---|---|
| `0x2FF594`, `0x300238` | take and give back a block for the C++ library | the computer's memory, filled with zeros as on the 3DS. The game's own `operator new` (`0x2FF590`) takes its blocks here |
| `0x17A9B8`, `0x192C60` | the address and the size of the memory for graphics | **not usable yet.** Their code in mm3d-decomp gives the address as a number of 32 bits. [decomp_changes.md](decomp_changes.md), case 5, has the change |
| `0x162258`, `0x162278`, `0x1218F0` | whether addresses have to be reserved for a thread's stack, reserve them, give them back | 0, success, nothing |
| `0x140600`, `0x19410C` | take the first entry of a queue | their own code |
| `0x121904`, `0x121950` | clear a new thread's own memory, and prepare it for C++ exceptions | nothing, because the system does it |
| `0x15AF6C` | the place where a thread keeps those | a place for each thread |
| `0x107E78`, `0x12D64C` | make files load as slowly as from a card, on a 3DS for developers | nothing |

### Before main

The code before main takes the 3DS's memory and makes the heap and the lock of the C++ library. This system does that
for itself, so the port does not run it, and nothing here depends on what these give.

| Function | On the 3DS | Here |
|---|---|---|
| `0x10590C`, `0x105960`, `0x105A40` | how much memory the program has taken, take more for graphics and for the game | 0, success, nothing |
| `0x10FDF8` | the range of addresses around one | success, and zeros |
| `0x10F5D0`, `0x10894C`, `0x108314` | make an object for a block of memory and the C++ library's heap, and keep where the main thread's own memory is | nothing |
| `0x1081D4` | prepares the 3DS for locks | nothing |
| `0x1082D0`, `0x114328` | prepare a range of addresses, and give what `0x108314` keeps | their own code |

**The port has to make the game's normal heap before it calls main,** with the game's own function at `0x10650C`. On the
3DS that heap gets what is left of the program's memory after 32,579,584 bytes for graphics.

## What is still missing

These only record that they were called:

- **Heaps:** `0x17BC34` and `0x17BC60` fill a new or a freed block with a value, if the heap is set to, and `0x165028`
  takes a heap out of the list it is in. They read the heap's options and its place in the list. mm3d-decomp does
  not declare a structure with these, and where they are on a 64-bit system depends on how it will.
- **Sound:** `0x1CDC6C` reads the state of a piece of music, which Nintendo's library above the voices keeps. The start
  does not reach it.

Nothing has run the whole start yet. The tests `game_start.*` run the parts of it that mm3d-decomp has matched, and call
the other functions the way the game does.
