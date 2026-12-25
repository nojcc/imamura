# Sound and save data

How libimamura takes the place of the 3DS's save memory and of its sound chip. The addresses and figures are for the USA
1.1 version. They come from the game's code and from mm3d-decomp. No content of the game is in this page.

## In short

- On the 3DS, a program reaches both through **requests** to a service: small functions such as `FSFILE_Write` or
  `DSP_LoadComponent`, each of which sends one message. libimamura answers these requests.
- Everything above them comes from mm3d-decomp: the game's own code and the parts of Nintendo's library in it. The port
  does not write those again. `src/bindings/functions.csv` marks the 26 functions for sound and the 4 for files that the
  game calls there, and the build refuses a replacement for one.
- One level lower is the system call that carries every message. It cannot be used, because a message holds addresses in
  32 bits and half of a 64-bit pointer would be lost before it arrives.

## What is built

- The folder for save data, `imamura/save.h` in libimamura.
- The requests for it, `imamura/file_requests.h`.
- What the game's sound driver needs besides its requests: the system calls that signal an event (`0x18`) and wait for one
  (`0x24`), in `src/compat`, and whether headphones are in use (`HasHeadphones`). The 3DS keeps that in memory all
  programs can read. SDL cannot tell, so the answer is always no.
- What the sound chip does with sound, in `libimamura/src/audio`: the voices with their samples, speed and filters, and
  the mixer.
- The requests to the sound chip, `imamura/sound_requests.h`, and the memory it shares with the program,
  `imamura/sound_memory.h`.
- `imamura_sounds`, a program that plays the game's recorded music with those requests.

Nothing of the game uses any of this yet, because the functions between are not matched. Until a program loads the sound
chip, libimamura plays silence or a test tone.

## Sound

### Samples

The chip plays samples of 8 bits, of 16 bits, and in ADPCM, which keeps 14 samples in 8 bytes. The game's copy has 801
short sounds and 137 streams. Four of the short sounds have 8 bits, and everything else is ADPCM.

A sound recorded at another rate than the chip's 32,728 samples a second is played by taking its samples faster or
slower. Between two samples the chip can follow a curve through four, follow a line between two, or stay at the last one.
It is always two samples late, because the curve needs one sample ahead of the place it is at.

The curve is made of 1,536 numbers that are in the chip's program. The program is part of the game, so they are not in
this repository: libimamura finds them in the program that the game loads, by what they look like, and follows lines if
there are none. The tests use made-up ones.

### Voices

The chip has 24 voices. Each plays one buffer of samples, and has a queue of four more that it goes on to by itself. That
is how a stream plays without a gap: the program fills one buffer while the voice plays another. A buffer can also loop.
The chip works in blocks of 160 samples, about 205 a second. After each it says where every voice is, and then takes the
new settings.

- **Filters.** A voice has two. The game uses the first, which takes away high tones, whenever a sound's own limit is
  below 16,000 Hz (`0x1B57F4`), and it sets that limit for its sound effects. The second can change a sound in more ways.
  None of the game's sequences asks for it, but the code for sounds in space can turn it on by distance (`0x5D137C`). A
  number in that code's settings decides, and what it is while the game runs is not known. So both filters are here.
- **Volumes.** A voice has twelve: left, right, rear left and rear right for each of three mixes. A new volume is reached
  over one block.

### The mixer

The first mix is heard as it is. The other two are for effects: the chip leaves each in shared memory, the program puts
the effect in its place, and the chip adds that to what is heard two blocks later.

The chip can also make an effect itself:

- **Reverb.** The game turns it on for the first of the two mixes when it starts its sound (`0x13B7E4`). In its music, 20
  of 32 sequences send something there. The sound comes back once early, and then from two loops of different lengths, one
  of them the other way round. A delay spreads these echoes, and a filter takes away high or low tones. The delays are in
  libimamura's own memory and not in the memory the game gives the chip for them, and none is longer than 10 seconds.
- **Delay.** Nothing in the game turns it on: the command for it is never sent, and the only call that remains turns it
  off. It is not here. If a program turns it on, the error output says that it is left out.

What is played is plain stereo. The game asks for surround sound (mode 2), and gets the rear channels added to the left and
right ones instead, as the chip does in its stereo mode. The chip's own setting says how much of them. Soft clipping, which
the game turns on, presses loud sounds together where they would be cut off. It can differ from the chip in the last
places of a number, because the order of the roundings is libimamura's own.

### Requests to the chip

The game's sound driver starts the chip like this, and libctru's does the same:

1. `dspInit`, then `DSP_LoadComponent` with the chip's program. libimamura does not run it. It only takes the curves.
2. `DSP_RegisterInterruptEvents` names an event the chip signals, and `DSP_GetSemaphoreHandle` gives one for the program to
   signal.
3. `DSP_WriteProcessPipe` sends the command to start. The answer, read with `DSP_ReadPipeIfPossible`, is where 15 blocks of
   shared memory are, and `DSP_ConvertProcessAddressFromDspDram` turns each into a pointer.

After that they take turns. There are two regions of shared memory. The program writes its settings to one, with a count
that goes up by one, and signals. The chip makes a block, reads the region with the higher count, writes to the other what
the voices are doing and what they sent to the effects, and signals. Every setting has a bit that says it changed, which
the chip clears.

| Request | What it does here |
|---|---|
| `DSP_LoadComponent`, `DSP_UnloadComponent` | starts and ends the chip's thread |
| `DSP_WriteProcessPipe` | takes the commands to start, stop, sleep and wake |
| `DSP_RecvDataIsReady`, `DSP_RecvData` | say when a command to stop or sleep is done: 2 or 3 blocks after its last one |
| `DSP_SetSemaphoreMask`, `DSP_SetSemaphore`, `DSP_FlushDataCache`, `ForceHeadphoneOut` | nothing, and succeed |

### Time

The chip has a thread of the host. It keeps 8 blocks ready, about 39 ms, and makes the next one when the sound device has
taken one and the program has signalled. Without a device it follows the clock, so that the program goes on as usual.

A program can be late, because only one of its threads runs at a time. The chip then waits until 2 blocks are left. After
that it goes on without the program: the voices play as they were set, and the effects the program makes are silent. The
3DS's chip never waits, but it also does not need to keep blocks ready.

A command to sleep keeps everything in the chip, so nothing is lost if a program does not put the memory back that it
saved. The 3DS forgets some settings, which a program then sends again.

### The recorded music

The 137 streams are CSTM files in `/sound/streaming/stream`. `src/assets/stream.h` reads them. A stream is cut into blocks
of 8,192 bytes for each channel, which are 14,336 samples or a little less than half a second at 32,000 a second. In the
file, a block of every channel comes after the other. 74 of the streams loop, always to the start of a block.

The game's own code for streams (`0x5D6350`, `0x5D6BF8`, `0x1CC588`) loads one block of all channels at a time and puts it
in the queues of its voices, one voice for each channel. After the last block, which is shorter, comes the one the loop
starts with. Only the first buffer and the first of the loop bring the decoder's state with them; the others go on with the
one the voice has.

`imamura_sounds` does the same with the same requests. Like the game's code it reads a stream block by block while it
plays. Only what it says to the chip is its own, in `src/sounds/player.h`:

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

- **Between two samples** the chip follows lines and not the curve. The curve is in the game's program, which is not
  among the files `imamura_extract` copies.
- **How loud** each stream is, and on which side its channels are, stands in the archive `JokerStreaming.bcsar`, which the
  program does not read. It plays all of them equally loud, and takes the channels as pairs of left and right. If their
  number is odd, the first is in the middle. The archive says the same of the two streams with more than two channels, but
  gives their parts different volumes. Those two play at half the volume, so that their parts together are not too loud.
- **How many blocks are loaded ahead** was not found in the game's code. Here it is four, which is the whole queue.
- **Soft clipping and the reverb** are off.

### Tests

- **Streams:** made-up ones with 1, 2, 3, 7 and 8 channels, whose samples are known. Each is played through the requests and
  compared with what is heard, sample by sample, across every buffer and loop. Others pause, jump, change to another stream,
  have too short blocks, become shorter while they play, or are damaged: cut off at every length, and with every byte before
  the samples changed.
- **The requests:** a small driver starts the chip in the game's order, uses each setting, and stops it. Most of it runs
  block by block. Two tests run the thread, with the clock and with SDL's device that plays nothing.
- **The reverb:** a single sample, whose echoes were worked out by hand for each part.
- **Voices and the mixer:** looping, the queue, every setting at the moment it counts, the exact samples at the borders
  between buffers, both filters, loud sounds, and buffers that are not in memory.
- **Samples** of each kind that were worked out by hand, with the largest and smallest numbers, and rates from 0 to not a
  number.
- **On a machine with the game,** a test labelled `local` decodes every sound. Sounds that loop keep the decoder's state
  at the place they loop to: all 305 of these are the same as here, to the last bit. A stream also keeps two samples of
  every block. They are of the recording from before it was packed, so those are only compared roughly. Another plays all
  137 streams through the requests, without a sound device and much faster than they last: 2 hours and 15 minutes with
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

### The requests

| Request | What it does here |
|---|---|
| `FSUSER_OpenArchive` | opens the save data. Every other archive does not exist |
| `FSUSER_CloseArchive` | the last one drops what was not committed |
| `FSUSER_FormatSaveData` | formats. The numbers of files and folders the program asks for are not used |
| `FSUSER_OpenFile`, `FSUSER_DeleteFile` | a path is a slash and a name, in ASCII or UTF-16. There are no folders |
| `FSUSER_ControlArchive` | commits |
| `FSFILE_Read`, `FSFILE_Write`, `FSFILE_GetSize`, `FSFILE_SetSize`, `FSFILE_Close` | on an open file, whose handle is one of libimamura's |

They return the 3DS's own results, because the game's code decides by the number what to do. A folder that cannot be
used, or that another program uses, gives `0xD9004676`. The 3DS has nothing like either, so that is a choice: the
description in it, 630, is not one that makes the game format its save data. The flag of `FSFILE_Write` that asks for
the bytes to be on the disk is not followed, since only a commit makes them count.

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
- **The requests** are made in the order in which the game makes them for each job, and with wrong handles, flags and
  paths.

## Sources

| For | Source |
|---|---|
| what the game does | the game's code and mm3d-decomp |
| commits, flags and names of the requests | libctru |
| the kinds of samples, and how they are decoded and played at another speed | libctru and the behaviour of Azahar |
| the requests, the shared memory and the commands | the game's code, libctru and the behaviour of Azahar |
| voices, volumes, filters, the mixer and the reverb | libctru and the behaviour of Azahar |
| which filters and effects the game uses | the game's code and its sequences |
| the files that hold them | the game's files |
| the numbers of the results | the game's code and the behaviour of Azahar |

Two things here are choices of this project, because the 3DS has nothing like them: the backups, and refusing a second
program.
