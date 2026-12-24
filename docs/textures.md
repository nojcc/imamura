# The game's textures

Where the textures of the game are, how they are turned into plain pixels, and a program to look at them. This page is
the design. What of it exists is listed under "What is built". The counts are of the USA 1.1 version.

## In short

- The game's files hold **9,259 textures**, 5,986 of them different, and the three sheets of the font.
- They use 10 of the 14 pixel formats of the 3DS's graphics chip, and the font one more. **88% are ETC1 or ETC1A4.**
- Every one is described by the same 36-byte entry, whatever file it is in, so one reader finds them all.
- The decoder goes in libimamura, because the formats belong to the 3DS. Finding textures in the game's files goes in
  `src/assets/`.

## What is built

- The decoder, in libimamura.
- The reader, in `src/assets/`.

The viewer does not exist yet.

## Where they are

| Holder | Files | Textures | Read by |
|---|---:|---:|---|
| models of rooms: `cmb` inside `ZSI\9` | 311 models | 5,365 | `0x5E1B04` |
| models in archives: `cmb` | 1,477 | 3,081 | `0x5E1B04` |
| `ctxb`, as a file of its own | 446 | 446 | `Texture_InitFromCtxb` (`0x124D6C`), `0x1406CC` |
| `ctxb` in an archive | 272 | 272 | the same |
| hint slides: a `ctxb` inside `JSLD` | 83 | 83 | not followed past `0x1438F0` |
| `gfb`: a `ctxb` inside | 8 | 12 | not found |
| font: `GZFX` | 1 | 3 sheets | `GzfFont_Init` (`0x133908`) |

112 of the 1,788 models have no texture of their own.

Not in the table:

- **`.ptxb`, 5 files.** These are settings for the chip's procedural textures, not pixels. They belong to the graphics
  work.
- **`.raw`, 2 files,** in `/os/`. Their sizes fit small images of 16 bits a pixel, 48 by 48 and 40 by 40, but the code
  that reads them was not found.
- **Hint videos,** and pictures the game draws while it runs.

### The entry

A block that starts with `tex `, its size and the number of entries, then 36 bytes for each texture:

| Offset | Content |
|---|---|
| +0x00 | size of the pixels in bytes, all levels together |
| +0x04 | number of levels: the texture, then copies of half the size each (16 bits) |
| +0x06 | 1 for ETC1 and ETC1A4, otherwise 0 |
| +0x08, +0x0A | width and height (16 bits each) |
| +0x0C, +0x0E | format and type of the pixels (16 bits each) |
| +0x10 | where the pixels start, from the start of all pixels |
| +0x14 | name, 16 bytes; often empty in a `ctxb` |

A `cmb` gives the block's offset at +0x30 and that of the pixels at +0x44. A `ctxb` gives them at +0x10 and +0x14. The
functions above read these fields, except the first `ctxb` one, the flag and the name, which come from the files.

The other holders lead to a `cmb` or a `ctxb`, by offsets in the file:

| Holder | Where the model or texture is |
|---|---|
| `ZSI\9` | Command 0A names the mesh header, in the file's own header or in one that command 18 lists. The mesh header has the number of entries at +1 and their offset at +4. An entry is 16 bytes, with the offsets of up to two models at +8 and +0x0C. All of them count from 0x10. In an archive, a file of this format holds the collision of an actor and no model |
| `JSLD` | The `ctxb` is at 0x14, and its size at +0x10 |
| `gfb` | The number of parts is at +4 and their offsets start at +0x10. A part has the size of its `ctxb` at +0x20 and the offset at +0x2C, counted from the part |
| `GZFX` | A table of sheets in place of the entry: an offset, a width and a height each. The offset of the table is at +8, the size of a row at +0x0A and the number of rows at +0x10. The number at +0x1C stands for the format, and is 2 in the only font |

In all 9,259, the size is exactly what the format, width, height and levels give. Both sides are powers of two, from 8
by 8 to 512 by 1024. 5,841 have two to four levels.

## Which formats

The game's function `0x15AF78` turns the pair in the entry into the chip's own number, so the table is the game's and
not a guess. The names are libctru's.

| Chip | Name | Pair in the file | Bits a pixel | Textures | Different |
|---:|---|---|---:|---:|---:|
| 0 | `RGBA8` | `6752`, `1401` | 32 | 15 | 12 |
| 1 | `RGB8` | `6754`, `1401` | 24 | 0 | |
| 2 | `RGBA5551` | `6752`, `8034` | 16 | 21 | 17 |
| 3 | `RGB565` | `6754`, `8363` | 16 | 525 | 335 |
| 4 | `RGBA4` | `6752`, `8033` | 16 | 33 | 24 |
| 5 | `LA8` | `6758`, `1401` | 16 | 34 | 28 |
| 6 | `HILO8` | `6759`, any | 16 | 0 | |
| 7 | `L8` | `6757`, `1401` | 8 | 497 | 314 |
| 8 | `A8` | `6756`, `1401` | 8 | 14 | 12 |
| 9 | `LA4` | `6758`, `6760` | 8 | 2 | 2 |
| 10 | `L4` | `6757`, `6761` | 4 | 0 | |
| 11 | `A4` | `6756`, `6761` | 4 | the font's 3 sheets | 3 |
| 12 | `ETC1` | `675A`, `0` | 4 | 6,142 | 3,861 |
| 13 | `ETC1A4` | `675B`, `0` | 8 | 1,976 | 1,381 |

By holder:

| Holder | `RGBA8` | `RGBA5551` | `RGB565` | `RGBA4` | `LA8` | `L8` | `A8` | `LA4` | `ETC1` | `ETC1A4` |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| rooms | | | 10 | | | 76 | | | 4,236 | 1,043 |
| models in archives | | 19 | 510 | 23 | 18 | 372 | 13 | | 1,447 | 679 |
| `ctxb` | 15 | 2 | 5 | 10 | 16 | 48 | 1 | 2 | 369 | 250 |
| hint slides | | | | | | | | | 83 | |
| `gfb` | | | | | | 1 | | | 7 | 4 |

## The decoder

`libimamura/include/imamura/texture.h`, with no part of SDL and nothing about windows:

```cpp
enum TextureFormat { kRgba8, kRgb8, /* ... in the chip's order */ kEtc1, kEtc1A4 };

// How many bytes one level takes, or 0 when the size is not one the chip can use.
unsigned long long GetTextureSize(TextureFormat format, int width, int height);

// Writes 4 bytes a pixel: red, green, blue, alpha, from the top left along the rows.
bool DecodeTexture(TextureFormat format, int width, int height, const void* data, unsigned long long size,
                   unsigned char* pixels);
```

- One level a call. The caller goes through the levels, whose sizes `GetTextureSize` gives.
- All 14 formats, because the game's own code accepts them. No file uses `RGB8`, `HILO8` or `L4`, so only made data can
  test those.
- Both sides have to be multiples of 8, the size of a block, and fit the chip's 11 bits.
- The result is what the chip gives a shader: `L8` repeats its value in red, green and blue, `A8` and `A4` are black
  with alpha, formats without alpha have 255. Showing it differently is up to the caller.

`src/assets/textures.h` lists the textures in a file, of any holder above, with the name, size, levels, format and
where the pixels are. It checks every offset and size and returns an error for a damaged file.

### Sources

| Formats | What | Source |
|---|---|---|
| all | which number is which format | the game (`0x15AF78`); libctru (`enums.h`) and Azahar (`regs_texturing.h`) agree |
| all | blocks of 8 by 8 pixels, in Z order inside, rows from the top | Azahar; mm3d-decomp's notes on the font |
| `RGBA8`, `RGB8`, `RGBA5551`, `RGB565`, `RGBA4` | the width of each channel | the game (`0x15AF78`) |
| the same | the order of the channels, and widening to 8 bits by repeating the highest bits | Azahar |
| `LA8`, `HILO8`, `L8`, `A8`, `LA4` | which byte or half is which | Azahar |
| `L4` | the low half of a byte comes first | Azahar |
| `A4` | the same | mm3d-decomp's notes on the font; Azahar |
| `ETC1`, `ETC1A4` | everything inside the 64 bits of a block of 4 by 4: the two modes, the halves, the colours, the table of changes and the order of the pixels | Khronos, [OES_compressed_ETC1_RGB8_texture](https://registry.khronos.org/OpenGL/extensions/OES/OES_compressed_ETC1_RGB8_texture.txt) |
| the same | what the 3DS does its own way: the 8 bytes of a block are in the opposite order, and four blocks make one of 8 by 8, row by row | Azahar |
| `ETC1A4` | the 8 bytes of alpha ahead of the colours, 4 bits a pixel in the order of ETC1's pixels | Azahar |

Azahar is under the GPL and this project is under CC0, so Azahar is a source for behaviour and constants alone. None of
its code is copied or translated.

The specification leaves one case undefined: a second colour that goes out of range. No texture in the game has one. The
decoder limits the colour to the range.

## The viewer

`imamura_textures`, in `src/viewer/`. It uses libimamura's window and input, the reader in `src/assets/` and the
decoder.

```bash
imamura_textures [--game FOLDER] [NAME]
```

The folder is the one `imamura_extract` made: `--game`, then `IMAMURA_GAME`, then the default. `NAME` starts at the
first texture whose path contains it. Every texture is listed when it starts, and decoded when it is shown.

- **Upper screen:** the texture, over a checkerboard so that alpha shows. Small ones are enlarged by whole numbers.
  2,081 are larger than the screen; they start at full size and can be moved.
- **Touch screen:** the file, the name in it, size, format, level and position in the list, and a small picture of the
  whole texture with the visible part marked. Touching the picture moves there.

| 3DS button | Key | Does |
|---|---|---|
| D-pad left, right | arrow keys | previous, next texture |
| D-pad up, down | arrow keys | previous, next file |
| L, R | Q, E | 100 back, 100 on |
| Circle Pad | W A S D | move over a large texture |
| X, Y | I, U | larger, smaller |
| A | K | colour with alpha, colour alone, alpha alone |
| B | J | next level |

The keys are those of the library's input table, so controllers work and the table can be changed. Held keys repeat.

It has no way to save a picture. `tools/check_game_files.py` refuses pictures in the repository as well.

## Tests

**In CI, on data the tests make:**

- **Each format:** a small encoder in the tests writes known colours, and the decoder has to give them back. For ETC1,
  the blocks are put together by hand: both modes, both directions, every row of the table, and clamping at 0 and 255.
- **Pixel order:** textures of up to three blocks each way, in which every pixel is different.
- **Limits:** sizes the chip cannot use, too little data, and nothing written past the end, under the address
  sanitizer.
- **Finding textures:** made `ctxb`, `cmb`, `JSLD`, `gfb` and `GZFX` files, alone and in an archive, whole and damaged
  at every byte.
- **The viewer:** it runs without a screen on a made folder, steps through the textures with simulated keys, and the
  test compares what the window shows.

**On a machine with the game,** labelled `local` and skipped without `IMAMURA_IMAGE`: every level of every texture is
decoded, 20,442 images and 272 million pixels, plus the font. It checks the counts on this page and prints only them.
