# Reading the game's files

How Imamura reads the files in the player's own copy of the game, and turns the ones a 64-bit system cannot use into
ones it can. This page is the design. What of it exists is listed under "What is built".

The figures are for the USA 1.1 version and mm3d-decomp `dc994ff`. Addresses are that version's. They come from the
game's code and from counting names, sizes and headers in a copy of the game. No content of the game is in this page.

## In short

- The game's file system holds 1,851 files, 645 MB. Nearly every format in it can be read as it is.
- **One format has to be converted: `ZSI`,** which holds scenes, rooms and collision. The game writes real addresses
  over 32-bit words inside the loaded file, and a 64-bit address does not fit.
- A program, `imamura_extract`, takes a decrypted image of the game, copies its files to a folder on the player's
  machine and unpacks the compressed ones. Converting the `ZSI` files belongs there too.
- The port reads that folder.

## What is built

- `tools/check_game_files.py`, the check that keeps the game's files out of the repository. CI runs it on every commit.
- The image reader in `libimamura/`, and `imamura_extract --list IMAGE`, which recognises the game and lists its files.
- `imamura_extract IMAGE`, which copies the files to the folder below and unpacks the compressed ones.
- Reading and writing `GAR\2` archives, in `src/assets/`. Nothing changes an archive yet; converting the `ZSI` files in
  them will need it.
- The port's side: `imamura` finds the folder, and the game's functions for files open the ones in it. Those that only
  serve save data record their calls and do nothing else.

The `ZSI` conversion does not exist. It depends on which fields of the scene commands become pointers in mm3d-decomp.

The rest of this page describes the whole design.

## The formats

"Offsets" are 32-bit numbers counted from the start of the file or a block. The 3DS's layout of those is harmless as
long as the code reads them as numbers. What breaks is a file the game **writes addresses into**.

"Matched" means mm3d-decomp has the function as C. The other readers were followed in the disassembly.

### Containers

| Format | Files | Read by | 32-bit content | On 64-bit |
|---|---|---|---|---|
| `GAR\2` archive (`.gar`, `.gar.lzs`) | 623, of them 108 inside `LzS` | constructor `0x1D4614`; matched: seven functions that return a file by index (`z_zar.cpp`) | offsets of its tables and files | works: the addresses go in the game's own `ZARInfo`, which mm3d-decomp declares with real pointers. **Except its `zsi` files,** which the constructor writes into |
| `LzS\1` compression | 400 | `0x5E2A18`, called by `0x5A0D70` while the file is being read | two sizes | works |

An archive names its file types. The game knows 16 and finds each by name (the table at `0x65676C`): `cmb`, `csab`,
`anb`, `ctxb`, `ptxb`, `zsi`, `cmab`, `qdb`, `faceb`, `tbd`, `ccb`, `linkb`, `colb`, `gfb`, `vwx` and `unknown`. The
game's archives have no `anb`, `ptxb`, `qdb` or `faceb`.

### Scenes, rooms and collision

| Format | Files | Read by | 32-bit content | On 64-bit |
|---|---|---|---|---|
| `ZSI\9` scene | 111 | the 32 scene commands, table at `0x692758`; matched: command 17 (`0x43A984`) | offsets that the game turns into addresses **in the file** | **breaks** |
| `ZSI\9` room | 313 | the same commands; models through command 0A (`0x50C968`) and `0x4DD538` | the same | **breaks** |
| `ZSI\9` collision of an object | 188, in 103 archives | the archive's constructor, `0x1D4614` | the same | **breaks** |
| cutscene script, inside a scene | 334 | command 17; `Cutscene_ProcessCommands` | none; read a byte at a time | works |

### Models, animations and textures

| Format | Files | Read by | 32-bit content | On 64-bit |
|---|---|---|---|---|
| `cmb` model | 1,477 in archives, and one in each room with geometry | `ZARInfo_GetCMBByIndex` (`0x1F59F0`), `0x5E1B04` | offsets of its blocks | works: they are added to the file's address as they are used |
| `csab` skeleton animation | 3,245 | the archive's constructor, `Unk63BF7C_SetAnim` (`0x5EC6B4`) | offsets | works |
| `cmab` material animation | 629 | matched: `0x1F269C`, `0x2292D0`, `0x22DE10` | offsets | works |
| `linkb` player animation track | 949 | `0x21B404`, `0x21B2B0` | none: 8 bytes for some of the frames, with what the eyes, the mouth and the hands do | works |
| `ctxb` texture | 446 loose, 272 in archives | `Texture_InitFromCtxb` (`0x124D6C`) | offsets, in a 72-byte header the game copies | works |
| `colb` colours for vertices | 632 | the sky: `0x17EF04`, `0x2BA6DC` | its size and a count | works |
| `tbd` table | 3 | `0x5967C4` and others | offsets | works |
| `ccb` cutscene camera | 5 | `0x60A74C`, then `0x60FD70` | offsets of its tracks and their curves | works |
| `gfb` particles | 8 | `0x60A778`, then `0x5DB548` | offsets | the file works, but code that copies a part of it does not: see below |
| `vwx` water surface | 2 | `0x60A7A4`, then `0x3C5F64` and `0x493AB8` | none: how many entries each part has, from which the game finds the next one | works |
| `unknown` | 3 | `0x60A720`, then `0x3F6C5C` and `0x484974` | none | works |
| `ptxb` procedural texture, `.raw` | 5, 2 | nothing | | not needed |

Some of these need a few more words:

- **`gfb`** holds one or two emitters. The game keeps their addresses in objects of its own. But `0x5E0644` copies 460
  bytes of an emitter, or 292 in a file of version 5, over a structure with pointers at +0, +4, +8 and +16, and then
  sets those. With 8-byte pointers the structure has another layout, so this has to become a copy field by field.
  mm3d-decomp does not have the function yet.
- **`linkb`:** 37 files say that they have 7 or 8 entries and have one. The game reads on into what follows, which is
  the next file, or for two of them up to 48 bytes after the end of the archive. That does no harm in the game's own
  memory, but a checker of memory accesses would report it.
- **`unknown`** is the archives' name for files without a type: the numbers for the fishing pond, a table of hints that
  goes by day and time, and a text file that nothing reads.
- **`ptxb` and `.raw`** lie in `/os/`. No function takes a `ptxb` from an archive, and the paths of these seven files
  are not in the executable.

### Text and layouts

| Format | Files | Read by | 32-bit content | On 64-bit |
|---|---|---|---|---|
| `GMSG` messages | 3 | `0x15A0F8`, then `Message_ParseText` (`0x17EB24`) | an offset and a length for each language | works |
| `GZFX` font | 1 | `GzfFont_Init` (`0x133908`) | offsets | works |
| `MFPJ`, `MFPK`, `MFL` layout project, package, layout | 1, 19, 152 | `0x169D64`, `0x12C8F0`, `0x15A5B0` | offsets | expected to work: the checks at the start read them as numbers; the rest is not matched |
| `scd` notebook schedule | 1 | `ScheduleData_Load` (`0x5B4E24`) | counts | works |
| `JHNT` hint list, `JSLD` hint slide | 1, 83 | `0x1349C0`, `0x1438F0` | offsets and sizes | expected to work; not matched |

### Sound, video and shaders

| Format | Files | Read by | 32-bit content | On 64-bit |
|---|---|---|---|---|
| `CSAR` sound archive | 2 | `0x16677C`, which copies its header | offsets | expected to work |
| `CSEQ`, `CBNK`, `CWSD`, `CWAR`, `CGRP`, `CWAV`, inside it | not counted | `0x1CC0F0`; `0x17C978`, `0x1CBFA4`; `0x17CF94`; `0x194668`, `0x1CC048`; `0x17C9DC`; `0x5D5440` | offsets | expected to work; only the checks of their headers were followed |
| `CSTM` streamed music | 137, 294 MB | `0x5D5E20`; matched: `0x60CC98` | offsets | works, for the header |
| `.moflex` hint video | 117, 122 MB | not found | not known | not known |
| `DVLB` shader (`.shbin`) | 5 | `0x103ED4` gives the paths | offsets | works: read by the graphics part of the port, not by the game's code |

### What the game does to a ZSI file

`Scene_CommandCollisionHeader` (`0x48AD28`) shows it. It takes the offset in the command, adds the address of the file,
and stores the result where the offset was. It does the same to five fields of the collision header and to one field of
every camera entry, and then sets a bit so that it is done once.

| Command | Writes addresses into |
|---|---|
| 00, 01, 1B, 1E, 1F | the command |
| 02 | the command and each entry of its list |
| 03 | the command, the collision header (+0x18 to +0x28), each camera entry (+4) |
| 0A | the command, the mesh header (+4, +8), and the two models of each mesh entry |
| 0D | each path (+4) |
| 17 | each script's entry |
| 1C | the command and the first word of what it names |

These are all the handlers in the table that do it, and the archive's constructor does what 03 does. The constructor
also writes an address into every `anb` file, at +4, but the game's archives have none.

To look for others, the whole executable was searched for code that loads a word, adds a register and stores the result
in the same object, there or at another offset, one at a time or several. It matches in 197 functions, and all places
were opened: apart from the 11 handlers and the constructor, they change objects of the game's or numbers on the stack.
**The search has a limit:** it does not see an address that one function makes and another one stores.

The offsets were checked on every file: all of them in the 111 scenes, the room models and the 188 collision files land
inside their file, and all 188 collision files are a single command 03 and its header.

## Convert, or read as it is

| Format | What to do | Why |
|---|---|---|
| `ZSI` | **convert once, at extraction** | the only one the game cannot use as it is |
| `GAR\2` with `zsi` in it, 103 | **rebuild once, at extraction** | the converted file is larger, so the files after it move |
| `LzS\1` | **unpack once, at extraction** | the game takes a plain file in place of a packed one. It costs 66 MB, and the port needs no decoder |
| `cmb`, `csab`, `cmab`, `linkb`, `ctxb`, `colb`, `tbd`, and the small ones | as they are | offsets read as numbers, little-endian like every system in view |
| `GMSG`, `GZFX`, `MFPJ`, `MFPK`, `MFL`, `scd`, `JHNT`, `JSLD` | as they are | the same |
| `CSAR`, `CSTM` and the rest of the sound | as they are | the same; 294 MB of music gains nothing from a copy in another form |
| textures' pixels, shaders | as they are | they are in the 3DS's own form, and turning them into what a graphics card takes belongs to the graphics part, which can cache its results |
| `.moflex` | as they are, not decoded | see "Sources" |

**What a converted `ZSI` looks like.** Each word that becomes an address is widened to 8 bytes, still holding an offset,
and the offsets are corrected for what moved. The game's own code then adds the file's address as it does now. The
result is the layout the compiler gives the same structures with real pointers, which is the choice already made in
[64bit_layouts.md](64bit_layouts.md). mm3d-decomp's `CollisionHeader` has pointers in these five fields today. In most
rooms the mesh header sits at an odd multiple of 2, so the converter also aligns what it widens.

**Why not at runtime.** The same conversion could run on each load. At extraction, a file that does not fit the format
is found once, on all files, and not in the middle of a game; and what the game loads can be looked at. The cost is that
a change of layout needs a new extraction, which the version in the manifest below takes care of. Keeping the files as
they are and changing the readers instead was also considered: it would mean a special type for every one of these
fields, which was rejected for the same reasons as 32-bit pointers.

**What it depends on:**

- The code that reads scenes has to agree with it. Of the 11 handlers above, only command 17 is matched, and its C keeps
  the address in a `u32` (`scene_pairs_command.cpp`), which is case 5 of [64bit_layouts.md](64bit_layouts.md). These
  structures need pointer fields in mm3d-decomp, or the port has to supply the handlers.
- A converted file is larger. Whether the game gives scenes and objects room by the size of the file, or a fixed amount,
  has not been settled.

## The tool

### What it needs

**One file: a decrypted image of the USA 1.1 cartridge, `.3ds` or `.cci`.** That is the file mm3d-decomp's
`tools/extract_code.py` already takes. A `.cxi`, which is the game's part of a cartridge image alone, works too.

- It recognises the game by its title ID and by the SHA-256 of its executable, which the image itself holds and which is
  computed again to compare. It refuses anything else, with a message that says what it found.
- **Every other version is refused, 1.0 included.** 110 of the files 1.0 and 1.1 share have different contents, and the
  port is built from 1.1's code.
- It checks a SHA-256 over all the files as well, so a damaged image is refused.
- It never decrypts. An encrypted image is refused.
- It only reads the image, and does not need it again afterwards.

```bash
imamura_extract "path/to/game.3ds"
```

### Where the output goes

A folder of ordinary files with the game's own paths. By default it is `game` in the folder SDL's `SDL_GetPrefPath`
gives for an application named `Imamura`, which is where each system keeps an application's data:

| System | Folder |
|---|---|
| macOS | `~/Library/Application Support/Imamura/game/` |
| Windows | `%APPDATA%\Imamura\game\` |
| Linux | `$XDG_DATA_HOME/Imamura/game/`, which is `~/.local/share/Imamura/game/` unless the variable is set |

No path is written into the program: libimamura asks SDL, and `--output FOLDER` names another folder.

```text
game/
  manifest.txt      the version of the game and of the format, then each file's size and path
  romfs/            the game's files, 711 MB
```

It is outside the repository, so it cannot be committed by accident. The files are written to a folder beside it, ending
in `.partial`, which takes the final name when everything has worked. A stopped extraction so never looks complete, and
the next one clears what it left. The program never replaces or clears a folder it did not make.

The ports of HarbourMasters pack the result into one archive. A folder needs no archive library, music can be read from
the middle of a file, and one file can be compared or replaced. Packing can be added without changing a format.

### How the port finds it

In this order: `--game FOLDER`, the variable `IMAMURA_GAME`, the folder above. The port reads the manifest and stops
with the command to run if the folder is missing, for another version of the game, or made by an older converter.

The game asks for `rom:/scenes/...`. The part of libimamura that provides the 3DS's file functions maps `rom:/` to
`romfs/`. It compares names exactly, as the 3DS does, so a name in the wrong case is missing on every system. Of the 727
complete names in the game's code, 676 are files in the copy. Of the others, 50 are archives of objects that the
cartridge does not have, and one is a folder.

### Its shape in the repository

| Where | What |
|---|---|
| `libimamura/` | reading a cartridge image and its file system, which every 3DS game has |
| `src/assets/` | the game's own formats and the converter, as a library with no system-specific code |
| `src/extract/` | the program `imamura_extract` |

It is C++ like the rest and needs no Python on the player's machine. As a library, the port can later run it itself the
first time it starts. The sizes and offsets it writes come from one header, which the build also checks against the
game's structures, next to the checks in `src/bindings/layouts.cpp`.

## Testing without the game's files

**In CI, on files the tests make themselves.** Small builders write each format in memory with invented names and
numbers: a cartridge image, a `GAR\2`, an `LzS\1` stream, a `ZSI` with every command that holds an address.

- **Reading:** what a builder wrote comes back the same, and replacing a file in an archive leaves the others alone.
- **Converting:** every offset names the same thing before and after, alignment is right, and data nothing points to is
  kept.
- **With the game's code:** matched functions of mm3d-decomp read the result: the archive's functions now, and the scene
  commands once they are matched with pointer fields. That is the test that the converter and the game agree.
- **Damaged files:** cut short, offsets past the end, loops, sizes that lie. Each has to give an error, under the
  address sanitizer.
- **The program:** a made image goes in, the folder comes out, a stopped run never looks
  complete, a wrong version is refused.

**On a machine with the game.** `IMAMURA_IMAGE` names an image, and a test labelled `local` then extracts it to the
build folder and checks all 1,851 files: each is recognised, each offset lands inside its file, and nothing in a file is
left unexplained. It prints counts only. Without the variable the test is skipped, and CI never sets it.

**Against accidents.** A CI check fails if a tracked file has one of the game's extensions or starts with one of its
magics, or is not text. It looks at every commit, not only the last one, because a file that was removed later is still
in the history. The builders write their magics from code, so there is no exception to make.

## Sources

| For | Source |
|---|---|
| the cartridge image | Azahar, and mm3d-decomp's `tools/extract_code.py` |
| the file system | libctru's `romfs.h`, and Azahar |
| shaders | libctru's `shbin.h` |
| the game's formats | the game's code and mm3d-decomp |

Three things to decide or to know:

- **Compression.** mm3d-decomp's note on `LzS\1` credits an outside project, Scarlet, and says the game's own decoder
  was not found. It is at `0x5E2A18`, and it does what the note describes, so this design relies on the game's code
  alone.
- **Models.** mm3d-decomp's notes on `cmb` take part of the layout from noclip.website. Nothing on this page needs it,
  because models are copied whole. Reading them will, and those fields should then be confirmed in the game's code.
- **Hint videos.** None of the sources above describes `.moflex`. The choices are to read the game's own decoder, or to
  approve another source, FFmpeg for example. The videos can wait: only the hint movies use them.

## Not covered

- **Tables in the game's executable,** such as the scene table at `0x69B340`, are not files. Those mm3d-decomp does not
  have as C will have to come from somewhere.
- **Save files,** which the game writes to `data:/`. Nothing is mounted there, so the game finds no save.
