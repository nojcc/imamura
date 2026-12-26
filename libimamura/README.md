# libimamura

A library that stands in for the Nintendo 3DS, so that code written for it can run on other systems. It uses
[SDL3](https://www.libsdl.org) for everything it needs from the system it runs on, and knows nothing of any game.

**Drawing and playing sounds do not work for now.** The program that colours the pixels, the sound chip with its shared
memory, and most requests to the graphics service were removed, because they followed the source of the emulator Azahar
too closely. They are to be written again.

| Header | Provides |
|---|---|
| `imamura/os.h` | threads, locks, events, message queues and handles, with the 3DS's scheduling: one thread runs at a time, the highest priority first |
| `imamura/time.h` | the 3DS's tick counter and screen frames, on the host's clock or on one moved by hand |
| `imamura/video.h` | the two screens, in one window at a whole-number scale. The graphics card draws it where it draws the pictures too |
| `imamura/graphics.h` | the graphics chip: runs command lists, with vertex programs translated for the graphics card, on macOS only. **Draws nothing for now** |
| `imamura/memory.h` | the memory a program shares with the graphics and sound chips, and the 32-bit addresses both sides have for it |
| `imamura/commands.h` | the registers of the graphics chip, and a writer of command lists for it |
| `imamura/graphics_requests.h` | the requests to the 3DS's graphics service: the right to use the chip, changed memory, black screens. **Interrupts, queued work and registers fail for now** |
| `imamura/graphics_queues.h` | the memory the graphics service shares with a program: interrupts, pictures for the screens and work |
| `imamura/texture.h` | turns textures from the forms the 3DS's graphics chip takes into plain pixels |
| `imamura/input.h` | the buttons, Circle Pad, touch screen and motion sensors, from a keyboard, a mouse and controllers, by a table the user can change |
| `imamura/applet_requests.h` | the requests that start another program of the 3DS over this one. The keyboard is a panel over the touch screen. **Its answer cannot be received for now** |
| `imamura/file.h` | files found by the 3DS's names, such as `rom:/a.bin`, in folders of this system |
| `imamura/image.h` | reads the files of a game from a decrypted image of its cartridge |
| `imamura/sha256.h` | the SHA-256 of a stream of bytes |
| `imamura/system.h` | the player's language |
| `imamura/storage.h` | the folder the system keeps an application's data in |
| `imamura/save.h` | a program's save data in a folder, where a commit replaces a file in one go |
| `imamura/file_requests.h` | the 3DS's requests for save data, answered with `imamura/save.h` |
| `imamura/audio.h` | sound output, in blocks of the size and rate the 3DS's sound processor uses |
| `imamura/sound_requests.h` | the requests to the 3DS's sound chip. **They play nothing for now** |
| `imamura/sound_memory.h` | records in the memory the sound chip shares with a program, with the settings of its voices |
| `imamura/record.h` | stand-ins that record the calls to console functions nothing provides yet |

The public headers use only the compiler's own types and include no system header, so they can be used next to code that
declares its own.

## Building

You need CMake 3.26 or later and a C++20 compiler. CMake downloads SDL3 and builds it.

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build
```

Set `LIBIMAMURA_SANITIZER` to `thread` or `address` to build the library and its tests with that sanitizer. This also
turns on the standard library's own checks, which stop the program at an index outside a string, view, span or vector.

## The sample program

`imamura_sample` shows both screens, everything the input does and, while A is held or the touch screen's TONE box is
touched, a tone.

```bash
./build/sample/imamura_sample
```

| 3DS | Keyboard and mouse | Controller |
|---|---|---|
| Circle Pad | W, A, S, D | left stick |
| D-pad | arrow keys | D-pad |
| A, B, X, Y | K, J, I, U | the four buttons on the right, by position |
| L, R | Q, E | shoulder buttons and triggers |
| Start, Select | Return, Backspace | Start, Back |
| Touch screen | click on it | the touchpad, or the right stick, which moves a pointer and touches when pressed |
| Motion | hold Left Shift and move the mouse | its own sensors |

`--map FILE` writes that table to a file, if the file does not exist, and uses what it says from then on.

## Entering a name

When a program asks for the 3DS's keyboard, a panel opens over the touch screen. `imamura_name` asks for a name the way a
3DS program does, prints it and asks again until the panel is cancelled. `--length COUNT` sets how long the name may be.

```bash
./build/sample/imamura_name
```

| | Keyboard | Mouse, or a touchpad | Controller |
|---|---|---|---|
| A letter | type it | click on it | D-pad or left stick, then A |
| Delete | Backspace | Delete | B |
| Capitals | Shift | Capitals | X |
| OK | Return | OK | Start |
| Cancel | Escape | Cancel | Cancel on the panel |

The panel has the letters, digits and signs of ASCII, and the accented letters of Western Europe. OK is grey while the
program does not allow the text, for example because it is empty. The panel speaks English, French or Spanish, as the
system does, with letters drawn by the library itself. It does not look for bad words.

While it is open, the program gets no input. A key or button that is still held when it closes only reaches the program
once it was let go. Closing the window ends the program, as always.

## License

Dedicated to the public domain under [CC0 1.0](LICENSE), except for the names, records and tables that come from
[libctru](https://github.com/devkitPro/libctru). Those are under [its license](licenses/libctru.txt), which lists the
files.
