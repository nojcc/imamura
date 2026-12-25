# What the game's start needs of the 3DS

The table of [3DS functions the game calls](3ds_functions.md) has 103 that belong to the system, to input or to threads
and memory and that libimamura had nothing for. This page says which of them the game's start reaches, and what each
gives now. Files, sound, graphics and video are not part of it. Addresses are for the USA 1.1 version.

**The start reaches 67 of the 103. 54 have an answer now, and two of those cannot be used yet.** The other 13 are ten
that only run before the game's main function, and three that need a structure mm3d-decomp does not declare.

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
| `0x12DC84` | reads one of the 3DS's settings | the three the game asks for, below. For any other, the 3DS's error for one it does not have |
| `0x13C784` | the language | its own code, with the setting above |
| `0x151BAC` | the region | the USA, because the port reads the USA version |

- **Language:** the first of the player's preferred languages that the USA version has: English, French or Spanish. It
  is English when none of them is. `SDL_PREFERRED_LOCALES=fr` in the environment takes the place of the system's list.
- **Sound:** stereo. A 3DS can also be set to mono or surround.
- **The camera for the picture in 3D:** the values every 3DS starts with.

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

### Input

| Function | On the 3DS | Here |
|---|---|---|
| `0x108328` | opens the input devices, and gives an event for each | success, and an event for the gyroscope that is always signalled, because the game waits for it once |
| `0x108518` | makes the gyroscope's reader | puts the motion back to its start |
| `0x114618` | sets how strongly the zero drift works | nothing. The game only asks for the strength the library has |
| `0x13C47C`, `0x13C4BC`, `0x1CABE4`, `0x1CB5F4` | end the connection to a Circle Pad Pro | the 3DS's error for no connection. The last is its own code |

The program itself opens the window and the input, on the thread the system starts it with.

### Memory

| Function | On the 3DS | Here |
|---|---|---|
| `0x2FF594`, `0x300238` | take and give back a block for the C++ library | the computer's memory, filled with zeros as on the 3DS |
| `0x17A9B8`, `0x192C60` | the address and the size of the memory for graphics | **not usable yet.** Their code in mm3d-decomp gives the address as a number of 32 bits. [decomp_changes.md](decomp_changes.md), case 5, has the change |
| `0x162258`, `0x162278`, `0x1218F0` | whether addresses have to be reserved for a thread's stack, reserve them, give them back | 0, success, nothing |
| `0x140600`, `0x19410C` | take the first entry of a queue | their own code |
| `0x107E78`, `0x12D64C` | make files load as slowly as from a card, on a 3DS for developers | nothing |

## What is still missing

These only record that they were called:

- **Before main:** `0x10590C`, `0x105960`, `0x105A40`, `0x1081D4`, `0x1082D0`, `0x108314`, `0x10894C`, `0x10F5D0`,
  `0x10FDF8` and `0x114328`. They take the 3DS's memory and make the heap and the lock of the C++ library, which this
  system's own does for itself, so the port does not need to run them. **It has to make the game's normal heap before it
  calls main,** with the game's own function at `0x10650C`. On the 3DS that heap gets what is left of the program's
  memory after 32,579,584 bytes for graphics.
- **Heaps:** `0x17BC34` and `0x17BC60` fill a new or a freed block with a value, if the heap is set to, and `0x165028`
  takes a heap out of the list it is in. They need the heap's structure, which mm3d-decomp does not declare.

Nothing has run the whole start yet. The tests `game_start.*` run the parts of it that mm3d-decomp has matched.

## Not reached by the start

These 36 also record their calls:

| Reached by | Functions |
|---|---|
| the pedometer's screen | `0x162294`, `0x162568`, `0x162874` |
| the settings for the Circle Pad Pro | `0x1CFD04`, `0x1D016C`, `0x1D536C`, `0x1D55AC`, `0x1D5A00`, `0x1D5CA8`, `0x1D5D00`, `0x1D5D44`, `0x1D5E64` |
| another screen, the one for state 9 | `0x1CDC6C` |
| the game's end | `0x12DA54`, `0x1C1254` |
| nothing that was found | `0x1043D4`, `0x1087B8`, `0x114B88`, `0x115420`, `0x121904`, `0x121950`, `0x122A84`, `0x122B88`, `0x12F7F0`, `0x12F804`, `0x12F940`, `0x1547E0`, `0x1549D4`, `0x15AF6C`, `0x1D8804`, `0x1DCCC4`, `0x5D0398`, `0x5D03E4`, `0x5D0698`, `0x5D07FC`, `0x5D0B24` |
