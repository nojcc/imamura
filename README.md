# Imamura

[![CI](https://github.com/nojcc/imamura/actions/workflows/main.yml/badge.svg)](https://github.com/nojcc/imamura/actions/workflows/main.yml)

Imamura is a port of *The Legend of Zelda: Majora's Mask 3D*, built on the
[mm3d-decomp](https://github.com/nojcc/mm3d-decomp) decompilation. It is cross-platform by design; macOS on Apple
Silicon is the first supported platform.

**The game does not run yet.** The build produces a program, `imamura`, that finds the files of your copy and stops
there, and a [sample program](libimamura/README.md#the-sample-program) that shows the two screens, the input and the
sound working.

Imamura needs your own copy of the game. This repository contains no game code, models, textures, sounds or other
game data, and none may be added to it; CI checks every commit with `tools/check_game_files.py`.

## How it works

Imamura is a native port, not an emulator. It starts from a decompilation: source code, written by studying the finished
game, that does what the game's own code does. The game's code is compiled from that source for your computer. It is not
translated from the 3DS's machine code.

The game also has a few small graphics programs, called shaders, made for the 3DS's graphics chip. Imamura converts
those so your computer's graphics chip can run them. One of them can't be converted yet.

**This is not finished.** Much of the game's code is still being decompiled, and the program `imamura` contains none of
it yet. Today only tests compile and run parts of it.

- **The game's code** comes from [mm3d-decomp](https://github.com/nojcc/mm3d-decomp). A function there is *matched* when
  the compiler the game was built with turns its source into the same bytes as in the game. Imamura uses matched
  functions only, and waits for the missing ones. Some of the source still needs changes for a 64-bit computer.
- **What the game asks of the 3DS**, such as a thread, a file or a button press, is answered by libimamura, a library
  written for this project. It takes over at the functions the game calls, so the 3DS's system does not run underneath.
  It follows the 3DS where the game's own code depends on it: one thread runs at a time, and drawing commands keep the
  graphics chip's format and its 32-bit addresses. Not every function is joined to the game's code yet.
- **Graphics.** The game writes lists of drawing commands. libimamura can read such lists and draw them with Metal, on
  macOS only. The programs below that show models and scenes draw this way, with lists they write themselves. The game's
  own frames are not drawn yet. libimamura is to draw them by taking the place of Nintendo's graphics library, at the
  functions the game calls, and most of those are not written yet.
- **Sound.** libimamura has voices that play sounds, and it mixes them and adds effects. `imamura_sounds` plays the
  game's recorded music with them. Other music is stored as notes. In the game, a library of Nintendo's reads those and
  decides what to play. Its code is to come from mm3d-decomp, and is not joined to libimamura yet.
- **The game's files** come from your own copy. None of them are in this repository.

The pages in [docs](docs) say where their facts come from. Many come from the game's own code and from
[libctru](https://github.com/devkitPro/libctru), a public library for 3DS programs. Some come from the source of Azahar,
an emulator, and the pages name it where they do.

| Path | What it holds |
|---|---|
| `mm3d-decomp/` | the decompilation, as a git submodule; never changed here |
| `libimamura/` | the library that answers the game's calls to the 3DS's functions; it builds on its own and never refers to the game |
| `src/` | the port: what joins the game to libimamura, and the programs that read, show and play the game's files |
| `tests/` | tests; `tests/game/` runs files of the decompilation against libimamura |
| `tools/` | scripts that check the table of 3DS functions, keep game files out and measure what compiles |
| `docs/` | how the game and the port work, and the sources |
| `CMake/` | build modules |

## Building

You need CMake 3.26 or later, a C++20 compiler and Python 3.9 or later. On macOS, the Xcode command line tools provide
the compiler. CMake downloads [SDL3](https://www.libsdl.org) and builds it.

```bash
git clone --recurse-submodules https://github.com/nojcc/imamura
cd imamura
cmake -S . -B build
cmake --build build
ctest --test-dir build
```

## Reading your copy of the game

`imamura_extract` takes a decrypted `.3ds`, `.cci` or `.cxi` image of the USA 1.1 version and refuses any other. It
unpacks the game's files, 711 MB, to a folder outside the repository, and never changes the image:

```bash
./build/imamura_extract game.3ds
```

The folder is `Imamura/game` where the system keeps applications' data: `~/Library/Application Support` on macOS,
`~/.local/share` on Linux. `--output FOLDER` names another, and then every program that reads it needs `--game FOLDER`
or the variable `IMAMURA_GAME`. `--list` shows the files without copying them.

[docs/asset_tools.md](docs/asset_tools.md) describes the formats of the files. To run the tests that need the game
too, name the image. They print counts only, and are skipped without it:

```bash
IMAMURA_IMAGE=game.3ds ctest --test-dir build -L local --verbose
```

## Looking at the textures

`imamura_textures` shows the textures in that folder. The arrow keys go to the next texture or file, and the touch
screen lists the other keys. A name, or part of one, starts at the first texture that has it:

```bash
./build/imamura_textures z2_town_0
```

[docs/textures.md](docs/textures.md) describes the keys, where the textures are and how they are decoded.

## Looking at models

`imamura_models` shows the logo of the title screen in 3D, drawn on the graphics card with the game's own vertex
program. It runs on macOS only. W, A, S and D turn it, I and U make it larger and smaller, K turns fog on and off, and
Return puts it back:

```bash
./build/imamura_models
```

With a file of the game it shows a model from there, lit by a light of its own:

```bash
./build/imamura_models actors/zelda2_gi_shield_01.gar.lzs
```

It does not run the game's code. [docs/graphics.md](docs/graphics.md) says what comes from the game and what does not.

## Looking at scenes

`imamura_scenes` shows a scene with all its rooms, in the light and fog the game gives it. It runs on macOS only. The
camera starts where the player would come in. W, A, S and D fly, the arrow keys look around, and the lower screen lists
the other keys:

```bash
./build/imamura_scenes z2_clocktower
```

The names are those of the files in `scenes`. Many scenes look different by the time of day:

```bash
./build/imamura_scenes z2_clocktower --day 2 --time 18:30
```

The sky, the sun and the moon go by the day and the time, and water flows as in the game, but nobody is there.
[docs/scenes.md](docs/scenes.md) says what else is missing and how the game chooses the light.

## Listening to the recorded music

`imamura_sounds` plays the game's recorded music with libimamura's voices. The arrow keys go to other streams, K
pauses, and J goes to four seconds before the end, to hear how a stream loops. A name, or part of one, starts at the
first stream that has it:

```bash
./build/imamura_sounds clock_tower
```

`--list` prints the streams. The program has no way to save a sound. [docs/sound_and_saves.md](docs/sound_and_saves.md)
says how it plays them and what differs from the 3DS.

## How much of the decompilation compiles

`tools/compile_report.py` compiles the decompilation's matched code for 64-bit ARM and prints how much of it compiles,
in bytes and functions. It needs clang.

```bash
python3 tools/compile_report.py
```

CI runs it on every pull request and shows the result in the run's summary.
[docs/compile_report.md](docs/compile_report.md) explains what fails and why.

## Which 3DS functions are provided

[libimamura](libimamura/README.md) provides what the game's code asks of the 3DS, as native code.
`src/bindings/functions.csv` gives, for every 3DS function the game calls, the part of the library it belongs to, the
library function that provides it, and the source that shows what it does. A function that has nothing to do on a
computer has an answer there instead, which it always gives. One that nothing provides yet gets a stand-in, which records
the call. The build fails when a function is missing from the table.

A few of them are not the library's to provide. They are parts of Nintendo's code above the functions that libimamura
replaces, such as its sound library, so their code is to come from mm3d-decomp. The `owner` column marks them, and the
build fails when one of them is given a provider, an answer or a function here.

The game's code reaches the library through `src/bindings/game_calls.cpp`, which has a function for each 3DS function
that is provided or answered, under its address. A few need nothing of the 3DS, and the game's own code for them in
mm3d-decomp is used. The build takes the names from mm3d-decomp, so they follow it when it renames one.

```bash
python3 tools/bindings.py
```

prints how many functions are provided, answered, only recorded or left to mm3d-decomp.

## Inside `src/` and `docs/`

| Path | Contents |
|---|---|
| `src/assets/` | reads the game's own file formats |
| `src/extract/` | the program that reads your copy of the game |
| `src/viewer/` | the program that shows the textures in it |
| `src/models/` | writes the command lists for the game's models, and the program that shows one |
| `src/scenes/` | chooses the light of the game's scenes and what moves in them, and the program that shows one |
| `src/sounds/` | plays the game's recorded music, and the program for it |
| `src/drawing/` | text and frames for the programs' lower screen |
| `src/bindings/` | joins the game's functions to libimamura |
| `src/compat/` | what the decompilation needs from its original compiler, for clang and GCC |
| `src/platform/` | the platform interface, with one directory per platform; the only place for platform-specific code |
| `docs/` | [what compiles](docs/compile_report.md), [what a 64-bit system breaks](docs/64bit_layouts.md), [the changes mm3d-decomp needs for it](docs/decomp_changes.md), [static constructors](docs/static_constructors.md), [what the game's start needs](docs/start_up.md), [reading the game's files](docs/asset_tools.md), [the game's textures](docs/textures.md), [how the game draws](docs/graphics.md), [rooms and scenes](docs/scenes.md), [sound and save data](docs/sound_and_saves.md) and [the 3DS functions the game calls](docs/3ds_functions.md) |

## Name

Named in tribute to Takaya Imamura, who designed Majora's Mask and coined the name Majora. Not affiliated with him or with Nintendo.

## License

Imamura's own work is dedicated to the public domain under [CC0 1.0](LICENSE), like mm3d-decomp. That covers only what
this project wrote: *Majora's Mask 3D*, its code, data and assets belong to Nintendo and Grezzo, and nothing here grants
any rights to them.

A few names, records and tables in libimamura come from [libctru](https://github.com/devkitPro/libctru) and are under
[its license](libimamura/licenses/libctru.txt).
