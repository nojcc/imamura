# The game's graphics

How the game draws on the 3DS, and how libimamura draws the same on other systems, first on macOS. The counts are of the
USA 1.1 version. "The parts" says what of it exists.

## In short

- The game drives the graphics chip with lists of register writes. **The graphics library writes some of them, and the
  game's own model code writes the rest itself**, into the same list, down to the write that starts a draw.
- The chip has no fragment programs. How a pixel gets its colour is set by registers, and the models use 1,190 different
  settings of its colour stages.
- There are only seven shader programs, and the game loads five of them.
- libimamura translates the lists, because that is the one place where everything the game draws passes. It is to take
  the place of the graphics library too, at the 78 functions the game calls. [Which ones exist](#the-librarys-functions)
  is below.
- Shader programs are translated when the port starts, on the player's machine, from the player's copy.

## How the game draws

### A frame

| Function | What it does |
|---|---|
| `Play_Draw` (`0x15E9EC`) | records what the scene draws |
| `Graph_DrawFrame` (`0x106750`) | turns that into command lists: `Graph_DrawTopScreen` (`0x1109F8`), called from two places, one for each eye, and then the touch screen |
| `0x125A74`, `0x1255D4` | in the top screen's pass, copy the picture into a texture and draw with it again |
| `Graph_FrameEnd` (`0x124EC0`) | ends the frame, and calls the next one last |
| `Graph_RunBoundCmdlist` (`0x140B10`) | runs the list that was filled and selects the other one: there are two, used in turn |

A list also has requests, which the chip or its driver carries out in order. `0x148FAC` sends them:

| Kind | Request | In a tick in South Clock Town |
|---:|---|---:|
| 0 | copy memory (DMA) | 2 |
| 1 | run a command list | 23 |
| 2 | fill memory, which clears a buffer | 1 |
| 3 | display transfer: a drawn picture to a screen's buffer or, halved, to a texture | 2 |
| 4 | copy rows of memory, with gaps between them: a drawn picture to a part of a texture | 0 |

The last column and the size of the lists, about 31 KB a tick, are measurements in mm3d-decomp's `docs/frame.md`.

### Commands

A command is a value and then a header: the register, which of its 4 bytes to write, how many more values follow, and
whether those go to the registers after it. Two variables hold where the next command goes (`0x6A3A88`) and the end of
the buffer (`0x6A3A8C`).

The code writes at least **228 different registers**. Names and numbers are libctru's (`registers.h`):

| Registers | For | All | Library | Game |
|---|---|---:|---:|---:|
| `010` | end of a list | 1 | 1 | |
| `040`-`06F` | viewport, scissor, culling, depth range, what a vertex program puts out | 34 | 32 | 15 |
| `080`-`0B7` | the three textures, the procedural one | 27 | 19 | 21 |
| `0C0`-`0FD` | the six colour stages, fog | 33 | 1 | 32 |
| `100`-`130` | blending, alpha test, stencil, depth, the buffers drawn to | 23 | 23 | 18 |
| `140`-`1D9` | lighting | 18 | 10 | 10 |
| `200`-`25F` | vertices, indices, starting a draw, jumping to another list | 61 | 57 | 15 |
| `280`-`2AD` | geometry program | 18 | 15 | 9 |
| `2B0`-`2DD` | vertex program and its constants | 13 | 10 | 8 |

The library's count includes the ranges it clears when it starts. A header that is put together from parts the count
can't follow is missing, so the true number is higher.

Three things about the game's own commands matter for the port:

- **Draws.** `0x156F98` writes a whole draw of a model: the indices, their number, the kind of triangles, the start
  (`22F`) and the clean-up after it.
- **Lists made ahead.** `0x5EA6EC` and `0x5E495C` record the commands of each material of a model into a buffer, end
  them with a jump, and copy them into memory of their own. Using them is a jump into that list and back (`0x16B8BC`,
  registers `238` to `23D`). The two are called through pointers, so when they run was not followed.
- **Physical addresses.** Textures, vertices and lists are given to the chip as physical addresses divided by 8.
  `0x13EF14` turns an address into a physical one, for exactly two areas: the memory at `0x14000000` and video memory
  at `0x1F000000`.

### Shader programs

They are in `/shaders/`, in the form libctru's `shbin.h` describes. No other file has one, nor has the executable.

| File | Programs | Instructions | Loaded by | For |
|---|---|---:|---|---|
| `GzwShader` | 1 vertex | 507 | `0x103ED4`, `0x105B40` | models, with two other modes: flat boards and Miis |
| `LayoutShader` | 1 vertex | 67 | `0x103ED4` | layouts and text: the vertices come from the constants, and the only input says which |
| `LineShader` | 1 vertex, 1 geometry | 169 | `0x105B40` | turns lines into triangles; what draws with it was not found |
| `DummyShader` | 1 vertex | 4 | `0x105B40` | passes the position on |
| `DebugShader` | 2 vertex | 25 | nothing names it | |

- The five that are loaded have 747 instructions in all.
- `GzwShader` does most of the work: up to 10 bones, 4 lights at the vertices, three ways to make texture coordinates
  and the rotation that the lighting of a pixel needs. Eleven switches and a mode choose among them.
- The game loads `GzwShader` and `LayoutShader` with code of its own: `0x107F08` and `0x113488` read the file, and
  `0x10A244` writes the registers. The library's functions load the other two.

### Models and materials

| | |
|---|---:|
| Models | 1,788 |
| Materials | 8,278 |
| Draws, if every model were drawn once | 10,475, all of separate triangles |
| Different settings of the colour stages | 1,190 |
| The same with fog, lighting and alpha test | 1,421 |
| Different settings of culling, depth, blending and depth offset | 47 |
| Different vertex layouts | 73 |

How many materials use what:

| Stages | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---:|---:|---:|---:|---:|---:|
| Materials | 683 | 5,196 | 1,774 | 501 | 112 | 12 |

| Textures | 0 | 1 | 2 | 3 |
|---|---:|---:|---:|---:|
| Materials | 177 | 5,697 | 1,929 | 475 |

- **Lighting of each pixel:** 7,895 materials. The models have 753 tables for it. **Lighting at the vertices:** 122.
- **Fog:** 6,528. **Alpha test:** 932. **Blending:** 1,322. **Depth offset:** 414.
- **Texture settings:** the materials use a texture 10,980 times, with 23 different sets of filter and wrap. Wrapping is
  repeat, mirror or clamp to the edge. The coordinates come from the model 9,290 times. They are computed from the
  normal or the position the other 1,696 times.
- **Vertices:** 8,739 of 10,027 shapes have normals of 3 bytes. 8,065 of 10,475 draws have indices of 8 bits.
- **Bones:** 1,364 draws are marked as moving with several bones. 159 of them have only one after all. In 96 each vertex
  moves with one bone of several, and in 1,109 with two to four. A draw never has more than 10.

The offsets of a material's fields are the ones the game's code reads (`0x5E63E0`, `0x5E373C`, `0x5E9C7C`,
`0x5EA6EC`). Some of a shape's fields are read at `0x5EAA5C` and `0x5EBD68`: which attributes it has, their scales and
how many bones a vertex has. The rest of its layout comes from the files, and all 1,788 fit it.

**Several bones:** for each draw the game writes the matrices of its bones to the constants from 20 on (`0x5E38E0`,
`0x1259B4`), and turns on two of the vertex program's switches (`0x5EABB0`): one when the vertices say which of these
bones they move with, the other when they also say how much of each.

- Where a vertex moves with one bone, the file has it as that bone sees it. The bone's own matrix puts it in its place
  (`0x5EDF74`).
- Where a vertex moves with several, the file has it in its place, with all bones at rest. The game first takes the way
  back from where each bone is at rest and then the bone's matrix (`0x5EDC64`). It makes the ways back once for a model
  (`0x5EE0CC`).

These functions turn a material into commands:

| Function | What it writes |
|---|---|
| `0x5E63E0` | nothing itself: it goes through the parts of a material and calls the others |
| `0x1675B0`, `0x1677D0` | a texture's size, filter, wrap and address; which textures are on |
| `0x157384` | the colour stages; the ones that are off pass the colour on |
| `0x1565E4` | culling, depth, alpha test, stencil, depth range |
| `0x610078`, `0x167910` | how a texture's coordinates are turned, moved and scaled |
| `0x5EAA5C`, `0x5EABB0`, `0x157328` | the switches of the vertex program, and the scales of the attributes |
| `0x156F98` | the draw |

The files number the settings in another way than the chip. Tables at `0x6308A0`-`0x630A24` say which number of the chip
each one is.

### Lighting and fog

The chip can light every pixel with up to eight lights. The game sets up to four. A colour stage takes the result as one
of its sources: the diffuse light, or the highlights.

| Function | What it writes |
|---|---|
| `0x136010`, `0x60AFB4`, `0x60B224` | what the material asks for: the kind of lighting, which tables it uses, with which input and scale, the bump map |
| `0x5E6EE4` | the colours: a light's times the material's, in whole bytes |
| `0x60B364`, `0x60B3AC` | a light: its colours, place or direction, spot and kind |
| `0x1DFAC4`, `0x1212F8` | a table of 256 values from a curve of the model (`luts`), and how it is packed |
| `0x157860` | no lighting |
| `0x5E6948`, `0x5ECE98`, `0x5ECF30` | the fog's colour, and its table of 128 values over the depth |

- **What the models use.** Of the 7,895 lit materials, 7,550 have the simplest of the chip's kinds of lighting, and 345
  have one of the next three. 43 have a bump map. 7,008 use the diffuse light alone, 608 both, 26 the highlights alone,
  and 253 turn the lighting on and use neither.
- **Tables.** 799 materials turn tables on. Eight of them name no curve for one, so the chip uses what an earlier
  material left there.
- **Lights and fog come from the scene**, not from the model. The game puts a light's place into the camera's space
  first. The values a light has before a scene sets them were not found, nor what makes a light shine on both sides.
- **Fog** gets less or more by distance in one of three ways: evenly, or by one of two exponential curves. The table
  goes by depth, which is close together far away, so the game works back from it to the distance.

### Screens

| | Size | Format |
|---|---|---|
| What the top screen is drawn into | 512 by 400, of which 480 by 400 are shown | colour, and depth of 24 bits with 8 of stencil |
| Top screen, for each eye | 240 by 400 | `RGB8`, two buffers |
| Touch screen | 240 by 320 | `RGB8`, two buffers |

Both screens lie on their side, so the picture has to be turned. The top one is drawn at twice the height and halved by
the display transfer, which smooths the edges.

### Drawn pictures as textures

The top screen's picture is used again in three places. The chip makes the copies, `0x136BEC` asks for the halved ones
and `0x1368B4` for the others:

| Function | What is copied | What for |
|---|---|---|
| `0x125A74` | the whole picture, halved to 256 by 200, into a texture of 256 by 256 | A glow. The copy goes on into pictures of 64 by 128, 32 by 64 and 16 by 32, and the last two are drawn over the screen's picture |
| `0x1255D4` | the same, into a texture for each eye | The picture of the frame before is drawn over the new one |
| `0x1107F8`, `0x11E50C` | the 480 by 400 that are shown, as they are, into the last 400 rows of a texture of 512 by 512 | was not followed |

All of these textures are `RGBA8` with a single size. The small pictures of the glow have no depth. The registers then
keep the address of the depth that was used last, and every test that needs it is off.

## How the port could draw

| | Translate the lists | Replace the drawing code | Both, by kind |
|---|---|---|---|
| How | read the registers as the chip does, and draw the same with SDL's GPU API | write new code for models, materials, layouts and effects, and never make a list | lists for some things, new code for others |
| Covers | everything, whoever wrote the command | only what was replaced | everything, if nothing falls between the two |
| Needs matched code | to run, the game's own drawing code has to be matched | less of it, but what it does has to be known just as well | in between |
| Same picture | as good as the registers are understood | each material needs its own check | differs where the two meet |
| Work | large, once: 228 registers | large, for every kind of thing drawn | the most |
| 64-bit | the lists keep 32-bit addresses, so memory needs a map | no addresses of the chip | both |
| Later: more resolution | yes | yes | yes |
| Later: wide screen, more frames a second | needs help from the game's code | easier | easier |

**The port translates the lists.** Replacing the library's functions alone would not do: the models don't use them to
draw. Replacing the model code means writing 51 KB of code again before the first model is right.

New code at a higher level stays possible later, one thing at a time, for what a list can't express, such as a wider
view.

## Where libimamura takes over

| Layer | Whose code | Size | Where it comes from |
|---|---|---:|---|
| Models, materials, layouts, passes | the game's | see below | mm3d-decomp |
| The graphics library: shaders, textures, state, the lists and their work | Nintendo's | 140 functions, 85,436 bytes | libimamura, at the 78 functions the game calls |
| The service layer: requests, shared memory, the thread for interrupts | Nintendo's | 54 functions, 4,928 bytes | nowhere: nothing calls it any more |
| The chip and the screens | the 3DS's | | libimamura |

- **Not higher:** the game writes commands itself, through the pointer at `0x6A3A88`, and jumps to lists it has stored.
  So there has to be a real list behind that pointer, and something that reads it.
- **Not lower:** what is below only passes the work on to the chip: a queue, interrupts, and memory shared with the
  service. Nothing of the game looks at them, and a copy or a list can simply be done when the game asks for it.

`src/bindings/functions.csv` lists the 78 functions. Those that nothing provides yet have a stand-in, which records the
call, or matched code in mm3d-decomp.

The copies the game asks for stay a part of the library, because they decide what a texture or a screen shows:

| Function | Copy |
|---|---|
| `0x136868` | a drawn picture to a screen's buffer, in the form the screen has, halved in one direction, both or none, turned over or not. The game only asks for the whole picture or half its width, and never turns it over (`0x115A30`) |
| `0x136BEC` | a drawn picture to a texture, halved in both |
| `0x1368B4` | the start of every row of a picture, [see below](#copies-of-rows) |
| `0x13ECEC` | bytes, as they are |

## The parts

All but one belong in libimamura, because they are about the 3DS and not about this game.

| Part | What it does | Exists |
|---|---|---|
| Graphics memory | One block that stands for the two areas above. A pointer into it has a physical address of 32 bits and the other way round, so the lists stay as they are on 64-bit | yes |
| Copies | From one place in the graphics memory to another: bytes, rows, and pictures in another form, turned over or halved | yes |
| The library's functions | The 78 functions the game calls, which use the other parts. They are in `src/bindings/`, because their numbers and structures are the game's | [some of them](#the-librarys-functions) |
| List reader | Follows a list and its jumps, keeps the registers, and gives a description of each draw. It checks every address and number | yes |
| Vertex programs | Reads a `DVLB` and decodes its instructions. Writing them for a graphics card is a part of its own, one for each language | yes, for Metal |
| Pixel program | One program for all materials. It gets the stages, the lighting and the fog as data | yes, for Metal. [How it works](#how-a-pixel-gets-its-colour) |
| Drawing | Pipelines, buffers and textures of SDL's GPU API, copies of pictures, the display transfers and the window | yes |

- **One pixel program, not 1,421.** Making a program while the game runs stops the picture for a moment. With one, only
  the 47 fixed settings and the programs for vertices make different pipelines. Special versions for common materials
  can come later if speed needs them.
- **Vertices** are unpacked into one common layout, since SDL has no formats of 3 bytes and no indices of 8 bits. That
  also makes the 73 layouts one. What a second list draws again stays on the graphics card, because most of what the
  game draws is the same in every picture. It is given up when its memory changes, or when no list has drawn it for a
  while.
- **Textures** go through the decoder that exists and are kept by address, size and format.
- **Changed memory.** The game says which memory it changed (`0x13F2E8`), because the chip does not see what is still in
  the processor's cache. Copies name theirs. Those are the moments to decode a texture and to read
  vertices again.
- **Pictures drawn earlier** can be textures later. A texture whose memory has a drawn picture shows it: the picture
  itself when it covers the whole texture, and otherwise a copy at its place in the texture. `CopyPicture` does what the
  chip's copies do. No program of the port draws this way yet. The game's effects above will, once their code runs.
- **The memory of a drawn picture stays as it was.** The pixels are on the graphics card alone, so the processor can't
  read them there. A new picture takes the place of all others in its memory, and what those showed is lost unless a
  texture has it.
- **A picture without depth** is told by its draws: nothing they do needs the depth, and there is no depth of their
  picture's size at the address in the register.
- **The window** is drawn by the graphics card where the card draws the pictures too. A finished picture for a screen
  stays on the card, under the address it was made for, and goes from there to the window. It is only written to the
  memory when something reads it there, and the memory counts once the program has changed it. Without a card, or when no
  program of the port opens one, SDL's simpler renderer draws the window from pixels.
- **What is missing is named.** A draw that needs something that does not exist, such as shadows, is left out, and the
  library says what it needed. It is not drawn wrongly. That includes textures that would show a drawn picture in
  another format or width or with smaller sizes, or that show depth, and draws that read the picture they go to.
- **Light and fog tables** of all draws of a list are in one buffer for the pixel program. A table that did not change
  between two draws is there once.
- **Rotations that point opposite ways.** The lighting needs to know how each pixel is turned, which the vertex program
  gives as four numbers. The same turn can be written with all four signs changed, and blending one with the other gives
  nonsense. The chip compares each corner of a triangle with the first one and changes the signs. A graphics card can't,
  so a lit draw gets three vertices of its own for each triangle, and each vertex also works out the first one's.
- **Depth** has 32 bits as a floating-point number where the card has no 24-bit format, as on Apple's. Two surfaces that
  are almost in the same place can come out in another order than on the 3DS.

## The library's functions

`src/bindings/graphics_calls.cpp` has those that exist. Each does what the function at its address does, by the game's
own code, as far as the game can tell.

- **The state is shared.** What the library remembers (`0x7B2700`) and the two functions it takes memory with
  (`0x6A3DB0`) are where the game's own code expects them. What only the library itself looks at, such as its tables
  from a name to a thing, is kept in the port's own memory.
- **Addresses.** Where the game keeps an address in 32 bits, it gets the 3DS's: `0x14000000` and up for the main memory
  and `0x1F000000` for the video memory. The game's own code makes the chip's addresses of them (`0x13EF14`). Memory the
  chip could not reach stops the program.
- **A case the game never asks for** stops the program with a report, instead of a guess at what the library would do.
- **Commands and requests.** A list has one block of memory, with the requests behind the commands. The three commands
  that end a part of it are the library's own, with a fourth in front when the size would not be a multiple of 16.
  Where the library leaves out what does not fit, the port stops the program, because the list would have no end.
- **Running a list.** The 3DS's chip works while the game goes on, and tells it when each request is done. The port
  does all of them when the game runs the list, in the same order. Of the kinds of requests, commands, copies
  of memory and copies of rows are here. Something that can't be done stops the program.
- **Buffers.** The game's code only asks for the heap, or for video memory that the processor doesn't write to. So
  copies to a buffer in the video memory are requests in the command list, and the others are made at once. Other
  places, a second time for the same buffer, and vertex array objects (`0x6800`) are refused.
- **The library's start** (`0x11B184`) is not written. The tests leave the state as it does.

| Function | What it does |
|---|---|
| `0x14867C` | the start of an area of video memory, as a pointer. The second area starts in the middle. Each starts later once the game has given a part up (`0x114FDC`) |
| `0x11ADD0` | chooses the screen the next four are about: the top one, the same for the right eye, or the touch screen |
| `0x1297D8` | makes names for finished pictures, the lowest that are free |
| `0x129288` | gives the screen a picture by its name, or none for 0. A name that is new gets a picture without memory |
| `0x129910` | the address of the screen's picture. The game asks for nothing else, so its format and size are refused |
| `0x11B050` | makes names for command lists, the lowest that are free |
| `0x1369F4` | chooses the list that commands go to, by its name, or none for 0. It remembers how far the last one got, and goes on where this one was left |
| `0x11AE00` | gives the list memory for commands and requests, in place of what it had |
| `0x136B5C` | empties the list, with its requests |
| `0x136C28` | how many bytes of the list are used, its name, or where the next command goes. The other questions are refused, because the matched code only asks them together with functions that don't exist yet |
| `0x1486E4` | ends the commands since the last request, and adds a request to run them |
| `0x12961C` | the same, but only when there are any |
| `0x1367AC` | the same, and then a request to run commands that are somewhere else |
| `0x15BAB8` | runs what the list asks for. What is added to the list later runs at once, until another list runs |
| `0x148A14` | waits for the list that runs. Nothing is left to wait for, because `0x15BAB8` returns when all is done |
| `0x1368B4` | copies the start of every row of a picture. Different rows on the two sides are refused, because the game always gives both the same |
| `0x147FC8` | makes names for buffers of vertices or indices, the lowest that are free |
| `0x16AF44` | chooses the buffer of vertices or of indices to work on, by its name |
| `0x147750` | gives that buffer memory in the heap or in one of the two parts of the video memory, and fills it |
| `0x148234` | the address of the buffer. The game asks for nothing else (`0x132814`, `0x140C08`), so its size and use are refused |
| `0x1BDE88` | replaces a part of what is in the buffer |
| `0x15B4C4` | gives back buffers with their memory |
| `0x1175E8` | turns on the depth test or the culling of faces. The other switches are refused |
| `0x10EEA0`, `0x10F000`, `0x10EDD8` | when a depth passes the test, which side of a face is the front, and which one is left out. The game only asks for "less", counterclockwise and the back (`0x105F08`). The library starts with all three (`0x127C7C`), so nothing has to change, and anything else is refused |
| `0x137634` | waits for the next frame. In the original it waits until counters change that the refreshes of the screens raise |
| `0x154020` | turns the screens black or not |

The game's matched code in mm3d-decomp is used where it only works with the state:

| Function | What it does |
|---|---|
| `0x1299A4` | the size of an area of video memory |
| `0x129390` | gives the screen's picture memory of a size and format, in place of what it had |
| `0x11BE70` | keeps the functions to call when a screen is refreshed. Nothing in the port calls them yet |
| `0x129A04` | sets the state of the list of commands, or one of its bytes |

## Copies of rows

What the copy has to do. libctru has the request (`GX_TextureCopy`): two addresses, a size, and for each side the bytes
of a row and of the gap after it. The game counts both in steps of 16 bytes (`0x1368B4`, `0x13EEAC`). It asks for this
copy in two places, `0x1107F8` and `0x11E50C`, with the same numbers:

| The setting at `0xC5` | Bytes of a row | Gap | Size | Which is |
|---|---:|---:|---:|---|
| off | `0x3C00` | `0x400` | `0xBB800` | 50 rows of tiles, 480 of 512 pixels wide |
| on | `0x1E00` | `0x2200` | `0x5DC00` | 50 rows of tiles, 240 of 512 pixels wide |

- Both sides always have the same width and gap. The rows go to `0x38000` bytes into a texture, which is at the
  start of its row of tiles 14, counted from 0.
- So a copy has one width and one gap for both sides, its size is a number of whole rows, and the gap is never 0.
- What is in the gaps stays as it was.
- The source is a drawn picture, so the copy has to stay on the graphics card where the rows are rows of tiles.

**Refused**, because the game never asks for it: a width, gap or size of 0, a size that is not a number of whole rows,
numbers that are not steps of 16, and two areas that overlap. **Chosen:** only the bytes from the first row to the end of
the last one have to be in the memory, without the last gap.

**Halving and turning over.** No source says how the chip rounds the mean of two or four pixels, or whether it turns a
picture over before or after making it smaller. **Chosen:** the mean is rounded down, on the processor and on the
graphics card, so that both give the same bytes. The picture is made smaller first. The order only shows for an odd
height.

**The game never turns a picture over.** `0x148FAC` sends the transfers that wait in a queue, and takes this from bit 6 of
an entry's settings. Four functions put transfers there. `0x11B184`, `0x136BEC` (through `0x148E8C`) and `0x16AE84` always
clear the bit. `0x136868` (through `0x148AB0`) sets it when its caller asks for it, and its only caller, `0x1254B0`, passes
on what `0x115A30` gives, which is 0 in all three places.

## Arrays of vertices

What the reader has to do. libctru names the registers `0x200` to `0x226` and has the numbers for an attribute's kind
(`GPU_ATTRIBFMT`), but does not explain the rest. The game's code that fills them does:

| Register | Content | Source |
|---|---|---|
| `0x200` | an address, divided by 8, that all arrays count from | `0x156B98` |
| `0x201`, `0x202` | 4 bits for each attribute: the kind of its numbers, and how many less 1 | `0x141818`, `0x156B98` |
| `0x202` from bit 16 | a bit for each attribute that has one value for all vertices | `0x156B98` |
| `0x202` from bit 28 | how many attributes there are, less 1 | `0x156B98` |
| `0x203`, then every third | where an array starts, from the address above | `0x156B98` |
| the next one | the numbers of the array's attributes, 4 bits each | `0x156B98`, `0x10AD7C` |
| the one after | the same for more of them; from bit 16 the bytes from one vertex to the next; from bit 28 how many attributes the array has, 0 for an array that is not used | `0x156B98`, `0x10AD7C` |

**Each array of the game has one attribute.** `0x156B98` makes them that way for all its callers, and so do the models'
files. An attribute starts where its array does, and no bytes are skipped before it.

Nintendo's library can also put several attributes into one array, with bytes between them that are skipped
(`0x10AD7C`). That is for programs that give the library its arrays one by one, which the game never does: nothing but
the start (`0x127C7C`) writes that list. So this library **refuses** an array with several attributes. It also refuses a
number that is not one of the 12 attributes, and an attribute that has two arrays or an array and a fixed value.

## How a pixel gets its colour

The program is in `libimamura/src/graphics/metal.cpp`. It comes from the game's code, libctru and OpenGL's formulas, and
from a few facts that are known from Azahar alone, which are in the third list below. The tests in `pixel_test.cpp`
compare the program with numbers worked out by hand.

**From the game's code:**

| What | Where |
|---|---|
| In a lighting table for inputs from -1 to 1, the first half is for 0 to 1 and the second for -1 to 0 | `0x5E5858` fills it that way |
| The size of a table's numbers: 4,096 stands for 1, and 2,048 for a change of 1. The fog has 2,048 for both | `0x1212F8`, `0x195168`, `0x1951B8` |
| The fog's table starts at the nearest depth | `0x194E74` |
| The rotation turns (0, 0, 1), or the direction in the bump map, to where the surface faces | `GzwShader` |
| No model asks its first stage for the stage before it or for the buffer, and none uses the two dot products | counted over all 8,278 materials |
| No light of the game has a cone. One of the third kind would turn the table for it on (`0x5E6C30`), but nothing writes its direction (`0x5E6EE4`) | so a draw with one is left out, and named |
| The flag for another kind of depth in the fog is off when the fog is made (`0x156A58`) | the same |

**Chosen for this library.** The 3DS may do these differently:

| What | Choice |
|---|---|
| Rounding in and between stages, and in the fog | none: fractions as they are |
| "The stage before" for the first stage | the vertices' colour, as in OpenGL |
| The buffer in the first stage | the colour it starts with |
| Adding, then multiplying | the sum may be above 1 before it is multiplied |
| An alpha for the test | rounded to a whole number from 0 to 255 |
| A colour of the vertices below 0 or above 1 | becomes 0 or 1. The game's program gives none below 0 |
| A constant past the last one, through the address register | zeros. All offsets count |
| A lighting table that is missing or off | changes nothing, as if it had 1 everywhere |
| The light that the Fresnel table is read for | the first one. The game reads it by the view alone, where all lights give the same |
| A light's ambient colour | gets weaker with the distance, as in OpenGL |
| The two flags that make highlights narrower | the highlight times how far the surface faces the light. 108 materials have one |
| A direction from a bump map, and a rotation | brought to the length 1 |
| A texture that is off | black, with an alpha of 0 |

**From Azahar.** Neither the game's code nor libctru says these:

| What | Fact |
|---|---|
| When a stage changes the buffer | the stage right after it still gets the old colour, and the one after that the new one |
| Which tables each of the eight kinds of lighting has | the highlights, spot, Fresnel and reflection of each kind, in `settings.cpp` |
| An input below 0 for a table that has no place for it | counts as 0, or by its size alone for a light that reaches both sides |
| Bit 27 of register `0x1C3` | a surface that faces away from a light gets no highlight from it |
| Bit 30 of the same register | the third part of a bump map's direction is read from the texture. Without it, it follows from the other two |
| Bit 1 of a light's four flags | the light reaches both sides of a surface |
| The signs of a rotation | a corner of a triangle whose rotation points away from the first corner's gets all four signs changed |
| Fog and alpha | fog changes the colour alone |
| A vertex output that no program sets | 1 |

## Translating the shader programs

**On the player's machine, when the port starts.** Extraction leaves the `.shbin` files as they are.

- There are five programs, so it takes no time worth saving.
- The result depends on the graphics card's API and on the port's version, and not on the game. Files made at
  extraction would be out of date after an update.
- Nothing made from the game's programs is in the repository.

The result is text in Metal's shading language, which SDL takes as it is, so no other compiler or library is needed.
**Only macOS can draw with it.** SDL's other drivers need other languages. Each would be a second writer beside the one
for Metal, fed by the same decoded program.

- **Structure.** A program's calls name a range of instructions, and each range becomes a function. There are four jumps
  in the five programs, all forward: two in `GzwShader`, and two in the geometry program, which is not translated. The
  two in `GzwShader` overlap, so they can't be written as branches: a jump sets the position to go on at, and each part
  after it checks that.
- **Numbers.** The chip's numbers have 24 bits and the graphics card's 32, so the last digits can differ. The chip also
  gives 0 for 0 times infinity, and the translation has to as well.
- **The larger and the smaller of two numbers** (`max`, `min`). nihstro has the instructions' names, which say what they
  do. When neither number is the larger one, they are equal, or one of them is not a number. **Chosen:** the result is
  the one that is a number, which is what Metal's precise `fmax` and `fmin` give. The game's five programs have `max` in
  nine places and `min` in none. `GzwShader` has five: four against 0, and one that takes a depth without its sign.
  `LayoutShader` has one and the geometry program in `LineShader` three, all to take numbers without their signs.
- **Depth.** The chip's depth goes from -1 to 0 where the card's goes from 0 to 1. The last instruction of every
  translated program converts it.
- **The geometry program** can't be translated, because SDL's GPU API has vertex and fragment programs only. It would
  have to run on the processor.

### How instructions are encoded

An instruction is 32 bits, and what an operand's parts and signs are is in a second table, the operand descriptors. The
source for both is nihstro. Read its way, all 772 instructions of the game's five files are ones it knows, and every
register, descriptor and jump in them is in range.

What nihstro leaves out or says differently:

| | nihstro | Used here |
|---|---|---|
| `rcp`, `rsq`, `exp`, `log` | its notes work on each component | the first component, written to all, which was taken from Azahar. All 17 in the game's files read a single component, so both give the same |
| The lowest bit of the count of `jmpu` | not mentioned | turns the condition round, which was taken from Azahar. It is 0 in all four jumps of the game |
| An output's meaning 4 | not mentioned | the third part of the first texture coordinate, as in libctru |

## Looking at a model

`imamura_models` shows the logo of the title screen, or another model, on the upper screen. It is for macOS only. **It
runs no code of the game.** It uses files of the game, read from the player's copy, and commands that the port's code
writes.

| From the game | Made by the port's code |
|---|---|
| The model, its materials, textures, bones and curves, for the logo `/actors/zelda2_mag.gar.lzs` | **The command list.** The port writes it (`src/models/commands.cpp`), because the game's code that does is not matched. It sets the registers that the game's functions above set, to the values they would give them for this model |
| The vertex program: `GzwShader` in `/shaders/`, translated, and not written again | The program that colours pixels. The chip has none, so there is nothing of the game's to translate |
| | **The light and the fog**, because the game takes them from the scene: one white light from the upper left that stays with the camera, an even light on all sides, and a fog in the colour of the background |
| | The camera, the background, and the turning by hand |
| | Reading the files, following the list, decoding textures, halving and turning the picture, the window |

It shows the folder `imamura_extract` made:

```bash
./build/imamura_models
```

Another model is named by its file in the folder's `romfs` and, if it is not the first in there, by its own name. The
program lists the names it finds:

```bash
./build/imamura_models actors/zelda2_gi_shield_01.gar.lzs
```

| Key | Button | Does |
|---|---|---|
| W, A, S, D | Circle Pad | turns the model |
| I, U | X, Y | larger, smaller |
| K | A | fog on or off, for the materials that take it |
| Return | Start | puts it back |

- What the code of the port does was learned from the game's code, as described above. None of it is copied from there.
- **The values were worked out by reading the game's code.** They have not been compared with a list that the running
  game made, and the picture not with a 3DS.
- Each shape of the logo moves with one bone. The game then turns both of the vertex program's switches for bones off,
  and the program takes the bone's matrix from the constants 20 to 22.
- The logo has 8 materials, 9 textures, up to four stages, blending and 13 bones. Its materials turn lighting on, but
  **no stage uses the result**, so the picture is complete without it.
- Where the logo stands, how large it is and what moves is up to the game's code, and is not shown.
- **All 1,788 models can be shown**, 253 of them with shapes that move with several bones. All their bones are at rest,
  because animations are not played.
- Layouts, rooms and the touch screen are left out.

### Tests

| Where | What |
|---|---|
| Everywhere, without a graphics card | Lists built by the tests: registers, bytes left alone, repeated and following values, jumps, draws. Damaged ones: addresses outside the memory, lists that never end |
| the same | Shader files built by the tests, read and translated. Damaged ones are refused |
| the same | Models built by the tests, whole and damaged, with light settings and curves, and the registers and constants that the list for one of them sets. The matrices of a shape with several bones, at rest and with a bone moved. The order of the shapes of two models |
| the same | What the registers say about lights, tables and fog |
| macOS, with a graphics card | The tests' own shaders, triangles and textures, drawn into a picture without a window and compared with known pixels: instructions, blending, alpha and depth tests |
| the same | The colour stages, the lighting with its tables, bump maps and the fog, compared with numbers worked out by hand |
| Everywhere | Copies of memory, rows and pictures, and pictures in the memory on a screen, in every form |
| macOS, with a graphics card | Drawn pictures as textures, whole or in part, their copies, halved or not, and what happens when their memory changes |
| the same | The tests' own models in `imamura_models`: where bones put, turn and bend them, order, offsets to the depth, sides, textures, also from the position, kept colours, turning, light, also at the vertices, and fog |
| Local only | All 1,788 models of the player's copy are read and drawn, without comparing the pictures. Prints counts only |

SDL's Metal driver needs the normal video driver; there is no graphics card with the `dummy` or `offscreen` ones. It
draws without opening a window. A test that finds no graphics card is reported as skipped, not as passed. On Linux that
is every drawing test.

## What depends on unmatched code

Looking at a model depends on none. The game's own frames depend on nearly all of it: of the functions below, few are
matched.

| Area, most important first | Functions | Bytes | Matched bytes |
|---|---:|---:|---:|
| Model and material classes, `0x5E0000`-`0x5ECF00` | 270 | 51,436 | 9.3% |
| The graphics library | 140 | 85,436 | 2.6% |
| The frame and the passes of the screens | 14 | 9,720 | 0.8% |
| Writing commands, `0x1565AC`-`0x157900` and `0x16756C`-`0x168000` | 51 | 7,744 | 6.9% |
| The service layer | 54 | 4,928 | 4.4% |
| A material's fields and lights, `0x60AF00`-`0x611000` | 218 | 25,108 | 16.4% |
| Start: screens, buffers and shaders | 14 | 8,600 | 0% |
| Layouts and text, from `LayoutDrawManager_DrawQueue` (`0x1267E8`) | 67 | 11,974 | 7.2% |

- The matched bytes are those of mm3d-decomp `a7045cd`. The sizes come from following direct calls.
- The areas given by addresses can include functions that have nothing to do with graphics.
- `Graph_DrawFrame` reaches 605 functions by direct calls, 82,936 bytes, without the two Nintendo layers. 14.6% of those
  bytes are matched. Most of the model classes are not among them, because they are called through pointers.
- `Play_Draw`, `Player_Draw` (`0x1F8E28`), the effects and the vertex blend at `0x1971E0` decide what is drawn
  in each scene.

## 64-bit

These are on top of the cases in [64bit_layouts.md](64bit_layouts.md):

- What the chip reads keeps addresses of 32 bits, which are in the commands. There is one kind of address for that, the
  physical one, and `GetGraphicsAddress` gives it for a pointer.
- `0x13EF14` is where the game makes one, by adding a number to an address of the 3DS's programs. Here the function has
  to be the port's own and call `GetGraphicsAddress`.
- `0x14867C` returns the start of video memory as a fixed number. The port's returns a pointer.

[decomp_changes.md](decomp_changes.md) lists what mm3d-decomp has to change for that.

## Sources

| What | Source |
|---|---|
| Registers and their names | libctru (`registers.h`, `enums.h`); Azahar was read for behaviour |
| The work in a list, the frame, the two lists | mm3d-decomp (`docs/frame.md`, `include/z3Dgfx.h`) |
| The library's functions | the game's code at their addresses, and `0x11B184` for how they start |
| Copies of rows | libctru (`gx.h`) and the game's code (`0x1368B4`, `0x13EEAC`, `0x1107F8`, `0x11E50C`). What neither says was chosen, [see above](#copies-of-rows) |
| The other copies, and the forms of pictures for a screen | libctru (`gspgpu.h`, `gx.c`) and the game's code; Azahar was read for behaviour. The rounding, and the order of halving and turning over, were chosen |
| Arrays of vertices, and that no bytes are skipped between attributes | libctru (`registers.h`, `enums.h`) for the names and the kinds of numbers; the game's code for the rest (`0x156B98`, `0x10AD7C`, `0x141818`), [see above](#arrays-of-vertices) |
| Shader files | libctru (`shbin.h`, `shbin.c`) |
| How an instruction is encoded | [nihstro](https://github.com/neobrain/nihstro) |
| What an instruction does | nihstro; Azahar was read for its edges, such as 0 times infinity |
| The larger and the smaller of two numbers | nihstro for what they do; what they give when neither number is larger was chosen |
| A material's fields and what they become | the game's code |
| Depth range | Azahar was read for it |
| What the game writes for them | the game's code |
| Metal's language | Apple's Metal Shading Language specification |
| What SDL's GPU API can do | SDL 3.4.22's headers and source |

Azahar is an emulator under the GPL, and this project is under CC0. Its source was read while the drawing was written,
and the program that colours the pixels followed it too closely. That program was removed and written again without its
source, from this table, OpenGL's specification and the plain facts in
[the third list above](#how-a-pixel-gets-its-colour), which come from Azahar. The copy of rows, the reading of vertex
arrays, and the instructions for the larger and the smaller of two numbers were replaced for the same reason. No
emulator's source is read for new code here. nihstro is under the BSD license and was read for the encoding. The table
of what an output means is written after libctru, whose license is in `libimamura/licenses/libctru.txt`.

Drawing on Linux and Windows needs a second language, which the library does not have.
