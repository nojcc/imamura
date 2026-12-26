# Sound and save data

How libimamura takes the place of the 3DS's save memory and of its sound chip. The addresses and figures are for the USA
1.1 version. They come from the game's code and from mm3d-decomp. No content of the game is in this page.

## In short

- **Sound** is played at the functions of Nintendo's sound driver, which gives a program 24 voices. libimamura has its own
  voices, mixer and effects in place of the driver and of the chip under it. Nintendo's library above the driver, which
  plays the game's sequences, comes from mm3d-decomp.
- **Save data** is a folder of this system. The game reaches it through a few functions of Nintendo's library and through
  objects for an archive and a file, which the port has its own of.
- `src/bindings/functions.csv` lists every function with what takes its place. The ones for voices can't be joined to the
  game yet, because mm3d-decomp doesn't declare the structure of a voice.

## What is built

- The voices, `imamura/voices.h` in libimamura: filters, two buses for effects, a reverb and an echo.
- `imamura_sounds`, a program for the game's recorded music.
- The folder for save data, `imamura/save.h`.
- What the game calls to use it, in `src/bindings`.

## Sound

### Samples

The chip plays samples of 8 bits, of 16 bits, and in ADPCM, which keeps 14 samples in 8 bytes. The game's copy has 801
short sounds and 137 streams. Four of the short sounds have 8 bits, and everything else is ADPCM.

A sound recorded at another rate than the output's 32,728 samples a second is played by taking its samples faster or
slower. Between two samples the chip can follow a curve through four, follow a line between two, or stay at the last one.

The curve is made of 1,536 numbers that are in the chip's program. The program is part of the game, so they are not in
this repository. `SetSoundCurves` takes them. Without them the library uses a curve of its own, which goes through all
samples.

### Voices

A voice plays a queue of buffers, one after the other and without a gap. That is how a stream plays: the program fills one
buffer while the voice plays another. A buffer can also loop.

A program asks for a voice with a priority. When all 24 are in use, the one with the lowest priority is taken from its
owner, and among equals the one that has had it for the longest time.

Time passes in blocks of 160 samples, about 205 a second. The program changes its voices and then calls `UpdateSound`. All
that was changed is heard from there on, at the same moment. Up to eight blocks are made ahead, 39 milliseconds. When the
program is late, the voices go on as they are and nothing is lost but the program's own effects.

- **Filters.** A voice has two. The game uses the first, which takes away high tones, whenever a sound's own limit is
  below 16,000 Hz (`0x1B57F4`), and it sets that limit for its sound effects. The second can change a sound in more ways.
  None of the game's sequences asks for it, but the code for sounds in space can turn it on by distance (`0x5D137C`). A
  number in that code's settings decides, and what it is while the game runs is not known.
- **Volumes.** A voice has twelve: left, right, rear left and rear right for each of three mixes.

### The mixer

The first mix is heard as it is. The other two are **buses** for effects. What voices send there goes through an effect of
the program, if it has set one, and then through one of the library's:

- **Reverb.** The game turns it on for the first bus when it starts its sound (`0x13B7E4`). In its music, 20 of 32
  sequences send something there. On the 3DS, the chip makes this one. The driver has a second one with the same settings
  that runs as ordinary code (`0x1D9B70`), and the library's is built like that: an early echo, and later ones from two
  repeating delays whose difference is spread by a third delay and then loses some of its high tones.
- **Echo.** The game uses it on the second bus, with 18 different settings for its places (`0x179B9C`). It is one
  repeating delay (`0x1D9A80`). The chip could make an echo as well, but the game never asks for that one.

The game asks for surround sound (mode 2). A computer mostly has two speakers, so what is meant for behind the player
comes from the same side in front, a little quieter.

### Found and chosen

The driver's code shows what each of its functions does, but the chip's program is not read here. **Found** in the game's
code:

| What | Where |
|---|---|
| priorities, and which voice is taken | `0x1D60D0`, `0x1D67C0`, `0x1DE188` |
| what a new voice is set to | `0x1DCB3C` |
| states, queues and when a buffer is done | `0x1D688C`, `0x1D698C`, `0x1DCCC4` |
| that all changes reach the chip together, once a block | `0x1D0628` |
| the speed, and that one below 0 is 0 | `0x1C1A14` |
| which of the three curves is used: for rates up to 1, up to 4/3 and above | `0x1CBB40` |
| the first filter: `y = (1 - a) x + a y'`, where `a = c - sqrt(c² - 1)` and `c = 2 - cos(2π f / rate)` | `0x1C1988` |
| the order of the second filter's five numbers | `0x1CBE28`, `0x1B4B98`, and libctru for the chip's side |
| the settings and the structure of the reverb and of the echo | `0x1930EC`, `0x1D9DA0`, `0x1D9B70`, `0x17B1A8`, `0x1D9A80` |

**From the emulator Azahar:**

- With both filters on, a sample goes through the second one, with five numbers, before the first one.
- The numbers of the three curves are at `0xAE10` in the chip's program, which is `0x6AF3A0` in the game's memory: three
  times 128 rows of four numbers of 16 bits. The player's copy bears this out, because the four numbers of each row add
  up to about 32,768 there.

**Chosen** for this library, because none of its sources says how the chip does it:

- **Numbers** are floating-point and not rounded until the end. Between two samples a voice looks at the one before, the
  two around the place and the one after. There is silence before the first and after the last. The start is not delayed.
- **The library's own curve** goes through every sample, in the direction from its neighbour on one side to the other one.
- **Speed.** 0 stands still, and so does a number that makes no sense. No sound is played faster than 64 samples for each
  one that is heard.
- **Volumes** change in a straight line over one block. A new sound begins at its full volume.
- **Pausing and stopping** let the last sample get quiet over one block. A sound that goes on gets louder over one.
- **Loud sounds** stay as they are up to three quarters of the loudest. Above that they come ever closer to it, on a
  hyperbolic tangent, and are never cut off. The game turns the chip's soft limit on; its form is not known.
- **Rear channels** are added to their side in front, 3 dB quieter.
- **Mono** is half of both sides together.
- **Effects** are heard in the same block. A bus without one is heard as it is. The reverb takes what a bus has behind
  with what it has in front.
- **The second filter** stays within 16 bits, because some numbers make it louder and louder.
- **How far ahead** blocks are made.

### The recorded music

The 137 streams are CSTM files in `/sound/streaming/stream`. `src/assets/stream.h` reads them. A stream is cut into blocks
of 8,192 bytes for each channel, which are 14,336 samples or a little less than half a second at 32,000 a second. In the
file, a block of every channel comes after the other. 74 of the streams loop, always to the start of a block.

The game's own code for streams (`0x5D6350`, `0x5D6BF8`, `0x1CC588`) loads one block of all channels at a time and puts it
in the queues of its voices, one voice for each channel. After the last block, which is shorter, comes the one the loop
starts with. Only the first buffer and the first of the loop bring the decoder's state with them; the others go on with the
one the voice has.

`imamura_sounds` does the same with libimamura's voices, in `src/sounds/player.h`. Like the game's code it reads a stream
block by block while it plays:

```bash
./build/imamura_sounds clock_tower
```

| Key | What it does |
|---|---|
| Up, Down | the stream before or after |
| Left, Right | 10 streams back or further |
| Touch (the mouse) | the stream in the list |
| K | pauses and goes on; plays a stream that is at its end again |
| J | goes to four seconds before the end, where a stream that loops goes back |
| U | goes to the start |

J goes to the start of the block that place is in, so it is up to half a second earlier. The upper screen shows the name,
the time, the sample rate, where the stream loops to and how often it has. A **gap** is counted when a voice had no next
buffer in time. `--list` prints all streams, `--game FOLDER` names another folder, and `--frames COUNT` ends the program
after so many frames.

What differs from the game:

- **Between two samples** it uses the library's own curve. The 3DS's is in the game's program, which is not among the
  files `imamura_extract` copies.
- **How loud** each stream is, and on which side its channels are, stands in the archive `JokerStreaming.bcsar`, which the
  program does not read. It plays all of them equally loud, and takes the channels as pairs of left and right. If their
  number is odd, the first is in the middle. The archive says the same of the two streams with more than two channels, but
  gives their parts different volumes. Those two play at half the volume, so that their parts together are not too loud.
- **How many blocks are loaded ahead** was not found in the game's code. Here it is four.

### Tests

- **Voices.** What is heard is compared with numbers that were worked out by hand: priorities, each kind of sample,
  buffers of all lengths, rates, both filters, volumes, both buses, the reverb and the echo sample by sample, the limit
  for loud sounds, and a program that is late or early.
- **Streams.** Made-up ones with 1, 2, 3, 7 and 8 channels, whose samples are known. Each is compared with what is heard,
  sample by sample, across every buffer and loop. Others pause, jump, change to another stream, have too short blocks,
  become shorter while they play, or are damaged: cut off at every length, and with every byte before the samples changed.
- **Samples** of each kind that were worked out by hand, with the largest and smallest numbers.
- **On a machine with the game,** a test labelled `local` decodes every sound. Sounds that loop keep the decoder's state
  at the place they loop to: all 305 of these are the same as here, to the last bit. A stream also keeps two samples of
  every block. They are of the recording from before it was packed, so those are only compared roughly. Another plays all
  137 streams through the voices, without a sound device and much faster than they last: 2 hours and 15 minutes with
  18,133 changes of the buffer, and no gap.

## Save data

### What the game does

A save is the first 79,384 bytes of the game's `gCommonData`, in one of three files: `data:/save0.bin` to `save2.bin`. It
holds a checksum of itself.

- **Every job** goes through a thread for files (`0x107B60`). It opens `data:`, does the one job and closes it. When
  opening fails because the save memory is not formatted or is damaged (descriptions 340 to 399 of the file service), it
  formats it for three files and tries again.
- **Write** (`0x5A4E9C`): open the file, or make it; set its size; write everything; close; **commit**. It then waits until
  a second has passed since it began.
- **Erase** (`0x5A5188`): delete the file and commit.
- **Read** (`0x5A08CC`): a missing file is an ordinary result. Most other errors stop the game.
- **A wrong checksum** makes the file selection (`0x5B671C`) fill the slot with fresh data. So a save that was written
  halfway would look like an empty slot and not like an error.

### Changes last when they are committed

On the 3DS, what a program writes to its save memory only counts once it commits. libimamura keeps that rule: changes
stay in memory, a commit writes them to the disk, and closing the save data without one drops them.

A commit changes one file like this:

1. The new contents go to a temporary file beside it, `save0.bin.tmp`. The program waits until the disk has them and reads
   them back.
2. The current file is copied to `save0.bin.bak` in the same way.
3. The temporary file takes the name `save0.bin`. The system does this in one go.

So `save0.bin` is always the whole old save or the whole new one, whenever the program ends. What an interrupted commit
left behind is removed at the next start. A file that is deleted also stays as its backup.

A commit with several files does this for one after the other. If it is interrupted, some may be new and others old. The
game changes one file for each commit.

- **Closing the window** never harms the save that is on the disk. One that the game had not committed is lost.
- **A full disk**, or any other failure, leaves the old save. The commit reports it, and the game's code then stops.
- **A backup is never loaded by itself.** When a file and its backup differ in size, which the game's files never do, the
  program says so on the error output.
- **Formatting** sets files aside as backups and does not erase them. Only a folder in which nothing was ever saved counts
  as not formatted. A folder that cannot be read or has disappeared is a failure of another kind, so the game does not
  format it.
- **Two programs** cannot use the same folder at once. The second is refused.
- Nothing else in the program runs while a commit waits for the disk.

### The functions

The game reaches its save data through these. `src/bindings/files.cpp` has what they do.

| Function | What it does here |
|---|---|
| `0x12D1F0` | opens the save data and gives it the place `data:` |
| `0x13C20C` | closes it, which drops what was not committed |
| `0x1514D0` | formats. The numbers of files and folders the game asks for are not used |
| `0x13C120` | commits |
| `0x5C6690` | deletes a file |
| `0x5C6EA0`, `0x5C6EE8` | set the size of an open file, and write to it where the last write ended |
| `0x129FD4` | finds the archive of a place, an object of the port whose functions the game calls by their position |

The archive opens a file as an object, which reads, writes, gives and sets the size, and closes. The game's functions
that use these objects to open a file and read it, `0x151548` and `0x13C184`, come from mm3d-decomp.

The game asks for bytes to be on the disk at once when it writes. That is not followed, since only a commit makes them
count.

### Found and chosen

**Found in the game's code:**

- Mounting fails with `0xC92044E7` when the save data is mounted already, and a place without an archive gives
  `0xC8804465`. A function of an open file gives `0xE0E046BC` when there is no file.
- After opening, the descriptions 100 to 179 of the file service mean that a file is missing. `0xC8804470`, which the
  game's own files give too, is one of them.
- Save data that is not formatted gives `0xC8A04554`. The game's own code has this number at `0x12D644`. It returns it
  at `0x12D2C4`, when the start of the archive with its files is too short. Its description, 340, is the lowest of those
  after which the game formats.
- The lowest bit of an open file's object says that something was written and not flushed. The game stops when it closes a
  file like that.

**Chosen:**

- Every other failure gives -1: no room, a folder that cannot be used, a file that was not opened for what is asked. It
  is not one of the 3DS's numbers. The game does not format after it or take the file for a missing one; it stops.
- A name that libimamura refuses names no file, so it gives the result for a missing one if it isn't ASCII or has no slash
  in front, and -1 otherwise.
- A commit for the place of the game's own files is refused.

### Names

The names may have the letters a to z, digits, `_`, `-` and `.`. Capital letters are refused, because some systems see
`A` and `a` as the same file and the 3DS does not. The game's names fit.

### Where it goes

`save` is a folder beside `game`, where [`imamura_extract`](asset_tools.md) puts the game's files. It is not inside it,
because extracting again replaces all of `game`.

| System | Folder |
|---|---|
| macOS | `~/Library/Application Support/Imamura/save/` |
| Windows | `%APPDATA%\Imamura\save\` |
| Linux | `$XDG_DATA_HOME/Imamura/save/`, which is `~/.local/share/Imamura/save/` unless the variable is set |

libimamura takes any folder. `imamura` does not choose one yet, because it does not run the game.

## Tests

None of these needs a file of the game, and each works in a folder inside the build folder.

- **Stopped programs.** The test starts itself again as a second program that saves, and ends that one without warning
  before every single operation on the disk. Each time the old or the new save has to be there, whole. The same is done
  for making, deleting and formatting. This cannot show what a power failure does: that depends on the disk keeping what
  it confirmed.
- **Refusals.** Every operation fails once, and the save has to survive and be possible to repeat.
- **The rest:** sizes, positions, names, two programs at once, unreadable and missing folders.
- **The game's jobs** (`game_saves.*`) are done with the functions the game calls, in its order: the first start,
  writing, reading and erasing. The rest is names, files that are not open, and a disk that fails.

## Sources

| For | Source |
|---|---|
| what the game does | the game's code and mm3d-decomp |
| commits, and the flags to open a file | libctru |
| the kinds of samples, and how they are decoded | libctru, and the behaviour of Azahar, when `samples.cpp` was written. That was before the parts below were written again. It was checked against the game's own sounds |
| the voices, buses and effects | the game's code, and two facts from Azahar; what they do not say was chosen, see above |
| which filters and effects the game uses | the game's code and its sequences |
| the files that hold them | the game's files |
| the numbers of the results | the game's code |

Azahar is an emulator under the GPL. The parts that followed its source too closely were removed, and no emulator's
source is read for new code here. The keyboard's record is from libctru, whose license is in
`libimamura/licenses/libctru.txt`.

Two things here are choices of this project, because the 3DS has nothing like them: the backups, and refusing a second
program.
