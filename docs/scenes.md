# Rooms and scenes

What the game needs to draw a room and a scene of several rooms, and how `imamura_scenes` shows them from the player's
copy. The counts are of the USA 1.1 version. The addresses are of the game's own functions.

## In short

- **A room is one model.** 311 of the 313 rooms have exactly one, and the other two have none.
- **All 311 can be drawn with all their settings**, and what flows or changes its colour in 146 of them does so.
- Light, fog and how far one can see come from the scene's file. How they are chosen, blended and given to the models
  was read from the game's code.
- **The sky** of all scenes is in one archive. The time of day chooses and mixes its colours, and moves the sun.
- **The moon** is an actor of the rooms it can be seen from. The day says how large it is, and it comes down on the last
  one.
- The files can be read as they are. Nothing has to be converted to look at a scene, because nothing writes addresses
  into them. The game's own code still needs converted files ([asset_tools.md](asset_tools.md)).

## What the files hold

`/scenes/` has 111 scenes (`<name>_info.zsi`) and 313 rooms (`<name>_<number>_info.zsi`).

| Rooms in a scene | 1 | 2 | 3 | 4 | 5 | 6 | 8 to 16 |
|---|---:|---:|---:|---:|---:|---:|---:|
| Scenes | 70 | 14 | 3 | 4 | 5 | 3 | 12 |

- The largest are `z2_sea`, with 16 rooms and 429 draws, and `z2_pirate`, with 7.6 MB of models.
- `spot00` is the one scene without any model. In three others the only room is a cube 2 units wide:
  `z2_32kamejimamae`, `z2_meganeana` and `z2_zolashop`.
- **The model** is named by command `0x0A`, which `0x50C968` runs. Its list can hold several models with a position
  each. In these files it holds one or none, and all but three are at 0, 0, 0: rooms are already where they belong in
  the scene. The game knows a second kind of list, without positions, which no file has.
- **Other headers.** Command `0x18` names further lists of commands, in 54 rooms and 32 scenes. `z2_02keikoku` and its
  room have their real commands only there. The 424 files have 636 lists.
- **Rooms:** command `0x04` names the files of a scene's rooms.
- **Where one starts:** command `0x06` pairs a place from command `0x00` with a room. The places have a position and
  a direction: nine bits of degrees, without a sign. Two entrances, the last ones of `kakusiana` and `z2_last_zora`, have a place that is not in the list.

## Light, fog and distance

Command `0x0F` lists the light settings, 32 bytes each. The scenes' first lists have 1,621, from 4 to 32 for a scene.
Nine more, in a further list of `z2_11goronnosato2`, are empty, with a distance of 0.

| Offset | What |
|---:|---|
| `00` | the even light for actors |
| `03` | the even light for rooms. It differs from the first in nearly all settings |
| `06`, `09` | the first light: direction (three signed bytes) and colour |
| `0C`, `0F` | the second light |
| `12` | the colour of the fog |
| `16` | the low 10 bits: where the fog starts. The rest: how fast one setting becomes the next |
| `18` | where the fog is thickest, a float |
| `1C` | how far one can see, a float |

**Choosing a setting** (`0x189698`, once a tick):

- 55 scenes use one setting until something in the game asks for another. The change is then blended. The floor under
  the player asks (`0x21C2C0`): its type has the number of a setting (`0x220B3C`), and 31 stands for the first one.
- 56 scenes go by the time of day. The table at `0x6886D0` has eight groups of nine spans of the day. Each span names
  two settings, and the time blends them. Colours, fog and distance are all blended.
- The day says which group: the first on the first day, the fourth on the second day and the fifth on the third
  (`Environment_NewDay`). They use the settings 0 to 3, 12 to 15 and 16 to 19. The game picks other groups at some
  places and events. There the number of a floor is that of a group, and 31, which nearly all of them have, asks for
  none. In six scenes some floors do ask for one.
- To the settings 4 to 7, those of the second group, `0x1ADA64` adds a correction of the colours, the fog and the
  distance on the second and third day.
- By the time of day, fog is never thickest nearer than 800. Colours and the fog's start are cut to whole numbers.
- In those scenes the directions in the file are not used. With *t* the time of day less half a day, the first light
  comes from (−120 sin *t*, 120 cos *t*, 20 cos *t*), and the second from the opposite side.
- In the others a light whose direction is 0, 0, 0 gets 1, 0, 0. A third of the lights in the files are like that.

**The camera** (`0x1393E0`, `0x1B63A8`) sees 60 degrees from top to bottom and nothing nearer than 5. The setting says
how far.

**From there to the models:**

| Function | What it does |
|---|---|
| `Play_Draw` (`0x15E9EC`) | sets the fog and the distance, then the lights, then draws both loaded rooms |
| `0x1EFC7C` | starts a list of lights with an even light. Rooms ask for the second one, actors for the first |
| `0x1E7244` | adds the scene's two lights, and those that actors put near |
| `0x1EEAA8` | gives a model the even light and up to four lights. A light's colour is used for its highlights too, and its direction is turned around and divided by 127 |
| `0x1792F4` | makes the fog's table from where it starts and where it is thickest |

**The order of drawing.** A room's model joins a list (`0x20A8B8`), the room the player is in before the one just left.
The game goes through the list twice, and never sorts the rooms in it:

1. `0x11EF14`, from the last model to the first: the solid shapes. A model's list of shapes starts with them and says
   how many there are.
2. `0x11EF60`, from the first model to the last: the other shapes. All 828 of them in the rooms blend. So do 28 of the
   solid ones, in the order the file has them.

A second list, sorted by the distance to the camera (`0x11125C`), is for models that ask for it. Rooms do not.

## The sky

A scene has none, a clear one or a foggy one. Each room says whether it hides the sky.

| Command | Byte | What |
|---|---:|---|
| `0x11` of a scene (`0x4ECCB8`) | 4 | the two lowest bits: 0 for no sky, 1 for a clear one, 2 for a foggy one |
| | 5 | the number of a clear sky's colours: 0 to 8 and 10 in the scenes' first lists |
| | 6 | the light goes by a number, and not by the time |
| `0x12` of a room (`0x4E65A8`) | 4 | the room hides the sky |
| | 5 | the room hides the sun and the stars |
| | 6 | how strong the fog in front of the sky is. The rooms' first lists all have 0 |

55 scenes have a clear sky, 11 a foggy one and 45 none. 217 rooms hide the sky and 223 the sun, so 60 scenes show their
sky in some room.

**The files** are in `/kankyo/sky.gar.lzs`: 13 models, 632 files with colours for their vertices (`colb`), 4 animations
and 6 textures. The first texture is the glow around the sun.

| Models | What | Vertices | `colb` files |
|---|---|---:|---|
| 0 to 2 | a dome that closes all around, for fine, cloudy and dark weather | 82 | 0 to 311 |
| 3 to 5 | clouds for the same weather | 69, and 96 in two shapes | 312 to 623 |
| 6 to 8 | the sun | 41 | |
| 9 | stars. One of them, a red one, only shines when an actor switches it on | | |
| 10 to 12 | the dome, clouds and sun of a foggy sky | | 624 to 631, which are empty |

The `colb` files of the domes and those of the clouds are in the same order: 26 sets, each for three kinds of weather,
each with the colours of a morning, a day, an evening and a night.

**Choosing the colours** (`0x175C74` and `0x173D8C`, with the table at `0x688880`). The time of day chooses two of the
four, in the same spans as for the light settings. The sky's number and the day choose the set:

| Number | First set | Which |
|---:|---:|---|
| 0, 1, 2, 3, 7, 8, 10 | 0, 3, 6, 9, 17, 20, 23 | one for each day. The night becomes the next day's morning, and the last night stays |
| 4, 5 | 14, 16 | one for all days |
| 6, 9 | 0, 2 | always the day of the first set, always the night of the other one |

- The second day has its longer morning only where there is a set for each day.
- The colours are mixed byte by byte, without what is behind the point (`0x1971D8`, `0x1996CC`), and written into the
  model's vertices.

**Drawing it** (`0x196C6C`), in this order: the dome, the stars, the sun, the clouds, and the glow around the sun.

- The dome, the stars and the clouds are at the camera's place and 320 times as large as in their files.
- Constant 4 of the materials is the strength of what is drawn. That of the stars is how much there is of a night in the
  mix, times a random number from 0.7 to 1 for every frame, so they twinkle.
- The clouds drift with the first of the four animations, which starts again after 6,000 frames.
- In the two scenes that are upside down the dome and the clouds are turned half around. The stars are turned too, but
  only by a hundredth of that. The sun's model and the glow are not.
- `Graph_DrawTopScreen` (`0x1109F8`) draws the sky before everything else, with a camera that sees up to 56,000, and
  keeps the depth it leaves. The same place has another depth for that camera than for the scene's. So the dome hides
  shapes that are a little nearer than the farthest that the light setting allows, although it is further away itself.
  With 12,800, the default, these are shapes from about 12,760 on at the horizon, and from 10,500 on where the dome is
  nearest.

**The sun** goes around the camera once a day, on the side that its light comes from (`0x1726C0`). It is on the horizon
at 6:00 and at 18:00, and almost straight above at noon.

- It is 3,000 to 3,041 units away. From 6:48 to 17:12 it has its full size and is as bright as it gets. Toward the
  horizon it gets smaller, down to six tenths, and fades. From 19:36 to 4:24 it is not drawn (`0x172D18`).
- It has two parts (`0x1C5BC4`), and both are added to what is behind them: the model, whose lower side is turned to the
  camera, and a square of 1,280 units with the glow, which stands straight in front of the camera (settings at
  `0x62164C`). Nothing in the sky hides them, but everything else does.
- It is there where the scene has a sky and the room does not hide the sun.
- In the two scenes that are upside down it is below when it is above elsewhere, and is brightest there.

**In a foggy sky** the dome is white in its file and its clouds are invisible. `0x172D18` then fills the screen with the
colour of the fog, in front of the sky and the sun and behind the rooms, also in rooms that hide the sky. It does what
`Environment_DrawSkyboxFilters` does in zeldaret's decomp, and leaves nothing of the sky as long as the fog starts where
the light setting says.

**Without a sky** what is behind the rooms is black: `0x115B8C` sets the colour that the game clears the picture with,
and nothing changes it. Where a sky is drawn, only the colour is cleared and not the depth (`0x176460`), because the
dome overwrites that everywhere.

## The moon

It is not part of the sky but an actor, number 276 in the lists of the rooms. Command `0x01` names such a list, which
`Actor_SpawnEntry` (`0x15DA78`) reads:

| Offset | What |
|---:|---|
| `00` | the low 13 bits: the number of the actor. The rest: for each angle, whether it is a plain number |
| `02` | where it is |
| `08` | three angles. The upper nine bits of each are degrees. The others say on which days and nights it is there |
| `0E` | its parameters |

The upper bits of the moon's parameters say which one it is. Four are there as one walks around, and are drawn here:

| Kind | Where | Rooms | Model |
|---:|---|---:|---|
| 0 | above Termina Field, `z2_00keikoku` and `z2_01keikoku` | 2 | the fourth of `/actors/zelda2_fall.gar.lzs` |
| 6 | above any other place outdoors | 41 | the second of `/actors/zelda2_lodmoon.gar.lzs` |
| 9 | above the roof of the clock tower, `z2_okujou` | 1 | the same as for 0 |
| 12 | below `z2_f41`, which is upside down | 1 | the same as for 6 |

- **Its size** is 0.16, times 2.4 on the first day and 3.6 on the other two (`EnFall_Moon_AdjustScaleAndPosition`,
  `0x316DDC`). Above the roof it is always times 3.
- **On the third day** it comes down by 6,700 from 6:00 to the end. That of `z2_f41` comes up, and the one above the
  roof stays.
- **Kinds 6 and 12** are never further from the camera than 9,000 (`0x47CAD4`). When they would be, they are brought
  nearer in the same direction, but not made smaller.
- **It is drawn** (`EnFall_Moon_Draw`, `0x3CE4AC`) with the scene's lights, fog and distance, and the even light for
  actors. The first constant of its materials is how bright the eyes are: 55 of 255, unless a cutscene changes it.
- Like every actor it is turned around Z first, then X, then Y (`0x1F0738`), unlike the bones of a model.
- In `z2_alley` one only sees as far as 6,000. So the moon comes into view there on the last evening.

## What the models need

These settings matter for rooms more than for other models. `src/models/commands.cpp` writes all of them.

| Setting | Rooms | Complete with it: rooms | scenes | What it takes |
|---|---:|---:|---:|---|
| *none of these* | | 157 | 31 | |
| Bones that are turned | 41 | 177 | 38 | `0x21AA24`: around X first, then Y, then Z, then moved. `0x5EB818` joins them to their parents |
| An offset to the depth | 126 | 278 | 95 | `0x1565E4`: the number in the file is in units of 1/2²⁴ of the depth |
| Stages that keep a colour | 19 | 296 | 102 | `0x157384`: a stage says whether the result in front of it is kept, and one register has that for the first four |
| Coordinates from the position | 10 | 306 | 107 | constants for the vertex program: the way back from the camera to the scene, and the matrix described below |
| Lighting at the vertices | 4 | 310 | 109 | `0x5E95D4`: constants for the vertex program, from the same lights. A colour goes up to 1, and its fourth number is 1 |
| Several bones for a shape | 1 | 311 | 110 | a list of matrices and two switches, as [graphics.md](graphics.md) describes. The room is in `z2_labo`, where two small shapes stay at rest in the middle of the floor. The scene's archive has an animation for them |

The columns add up from top to bottom, and the scenes are the 110 that have models. With all six, all of the game's 1,788
models are complete.

**Coordinates from the position** put a texture on a room the way a projector would. The vertex program takes a
vertex's place in the scene through the matrix of that texture, and moves the coordinates off the texture where the
surface faces away.

- The matrix is the material's own (`0x610078`), unless something gives the model another one (`0x5E7D24`). Only actors
  do: one that shines light (`0x59C1E0`) and two that follow a place on the ground (`0x2C0F84`, `0x508688`). They also
  set how strong the texture is.
- In eight of the ten rooms it has no strength until an actor gives it one, so a room without actors looks the same
  with any matrix. The other two are `z2_hakugin_bs` and `z2_sea_bs`, where the file has it at full strength. Without
  the actor all but a spot one unit wide gets the colour at the texture's edge.

**A bone's size** reaches the bones that hang from it, with their distances. A bone with the flag `0x1000` takes the
distance alone. Six bones hang from a bone with a size that way, none of them in a room.

## What moves

A scene's archive (`/scenes/<name>_info.gar`) has animations of its rooms' materials, `cmab` files: 155 for 146 rooms in
67 scenes. They move the coordinates of a texture, so that water flows, and change constants of a material, so that
something glows or goes dark. No room changes anything else.

| Function | What it does |
|---|---|
| `0x15D2AC` | takes the files whose name starts with `ROOM` and the room's number, in the order of the archive, for the room's first model |
| `0x229B94` | starts an animation: the materials get what their file says, and the frame is 0 |
| `Scene_UpdateRoomAnims` (`0x171C44`) | goes one frame further, 30 times a second. A room's animations always repeat |
| `0x1DFAC4` | gives the value of a curve at a frame |
| `0x223DB8` | makes bytes of a colour: 255 times the number, without what is behind the point |
| `0x5E9C7C` | gives the chip what has changed, but only for coordinates that the material has |

**The file** has a list of changes. Each names a material and what of it changes, and has a curve for every number of
that. A number without a curve stays as the model has it.

| Kind | What changes | Numbers | In rooms | In all 629 files |
|---:|---|---:|---:|---:|
| 1 | how far coordinates are moved | 2 | 902 | 1,773 |
| 2 | which texture is used, one of the animation's own | 1 | | 150 |
| 3 | the colour for diffuse light | 4 | | 4 |
| 4 | one of the six constants | 4 | 41 | 345 |
| 5 | how far coordinates are turned | 1 | 7 | 54 |
| 6 | how large coordinates are | 2 | 2 | 29 |
| 7 | the colour for even light | 4 | | 2 |
| 8, 9 | the colours of the two highlights | 4 | | 9 |
| 10 | the light it gives off | 4 | | |

- **A curve** has keys, each with a frame and a value. The way to the next key is straight (2,620 curves), smooth (705),
  where a key also has how steep the curve is on both sides, or there is none and the value jumps (150). Before the first
  key and after the last the value stays.
- The code can read a second, more compact way to store curves (`0x1DFD78`). No file has it.

**Some animations do not just go on.** The scenes in the game's list at `0x69B348` have a number each, and the table at
`0x69B098` has functions for every number. Those that change how a room's animations go:

| Scenes | Which animation | Frame |
|---|---|---|
| `z2_16goron_house` | the first of each room | `0x4192F4`: the time since 6:00 on the first day, 100 frames an hour. The windows get the light of that time |
| `z2_doujou`, `z2_sonchonoie` | the second of each room | `0x419310`: the same |
| `z2_secom` | that of room 1 | `0x388A4C`: 110 times a number the game keeps. What sets it was not found |
| `z2_sea` | one of each room with a current | `0x3888D8`: runs backwards once the player has turned the water |

**More in the same archives:** 15 models for the water of five scenes, 13 animations for them, and 8 animations of bones,
each for a room of another scene.

## How it is built

| Part | Where | What |
|---|---|---|
| Reader | `src/assets/scene.h` | reads a scene or room: its headers, rooms, light settings, starting places, actors and where the model is. It reads the file as it is, changes nothing, and refuses offsets outside it. The textures of rooms are found with it too. A later converter can use the same reader |
| Model settings | `src/models/commands.cpp` | the first five rows of the table above, for every model, and the order of the shapes of several |
| Animations | `src/assets/material_animation.h`, `src/models/animation.h` | the first reads a file, refuses one that is damaged and gives the value of a curve at a frame. The second gives a model's materials what they have at a frame |
| What moves a room | `src/scenes/animation.h` | finds a room's animations in the scene's archive, and says which frame each of them has |
| Surroundings | `src/scenes/light.h` | chooses and blends a light setting for a time of day, and gives the camera and the models what they need of it, without drawing, so that numbers can test it |
| Vertex colours | `src/assets/vertex_colors.h` | reads a `colb` file |
| Sky | `src/scenes/sky.h` | chooses and mixes a clear sky's colours, places the sun, and gives the models that are drawn behind the rooms |
| Moon | `src/scenes/moon.h` | finds the moon among a room's actors, and says where it is and how large |
| `imamura_scenes` | `src/scenes/viewer.h` | shows a scene |

`imamura_models` keeps its own light. What both programs need to draw models is in `src/models/picture.h`, and what
writes on the lower screen is in `src/drawing/`, which `imamura_textures` uses too.

### The program

```bash
./build/imamura_scenes z2_clocktower
./build/imamura_scenes z2_clocktower --day 2 --time 18:30
./build/imamura_scenes z2_yadoya --setting 2
```

It shows all rooms of a scene, or one of them, from a camera that flies freely. It starts at the scene's first entrance
that has a place, 50 above the ground, facing the way the player would. The lower screen names the scene, room and light
setting, how many animations there are, and what does not look as in the game: shapes that are left out, textures that
wait for an actor, and animations that wait for the game.

A scene that goes by the time of day starts at noon on the first day, and any other with its first light setting. The
options say otherwise. Where only the sky or a window goes by the time, `--day` and `--time` set it for them.

In the game the room that the player is in says whether there is a sky and a moon. The program goes by the room that is
shown, and with all rooms by the one at the entrance.

| Key | Button | Does |
|---|---|---|
| W, A, S, D | Circle Pad | flies forward, back and to the sides |
| Arrows | D-pad | looks around |
| Q, E | L, R | down, up |
| I | X | the next room alone, and after the last one all of them |
| J | B | the next light setting, or two hours later in a scene that goes by the time. At 6:00 the next day starts |
| K | A | fog on or off |
| U | Y | stops or starts what moves |
| Return | Start | back to the entrance and the light it started with |

| From the game | Made by the port's code |
|---|---|
| Models, textures, animations, light settings, starting places, the vertex program | the command list, the pixel program and the camera |
| How settings are chosen, blended and given to the models, as read from its code | which one a scene begins with |
| What moves, and how fast | which frame that starts with |
| How high and from how near the camera sees | where the camera is |
| The sky, its colours and the sun at a time of day, and what is behind everything without a sky | which room says whether there is a sky and a moon, when all are shown |
| The moon, its place, size and light | |
| How strong the stars twinkle | their random numbers |

- **Rooms are drawn in the game's order**: the solid shapes of all rooms from the last to the first, then the others
  from the first to the last. The rooms are in the order the scene lists them.
- A scene's first list of commands is used, and the first further one where that has no model.
- The game only ever has two rooms loaded. Showing all of them is for looking at a scene, and says nothing about
  what the game would draw at once.

### What is left out

- **The water that is a model of its own**: 15 models in five scenes. The files do not say where they are. The game puts
  them there with numbers in its code (`0x60A320`, `0x60A408`).
- **Animations of bones**, in eight rooms. The bones stay as the model has them.
- **What the player does to the water** in `z2_sea`: it flows as at the start.
- The floor's light setting, because collision is not read. `--setting` or J choose one.
- **The glare** over the picture when one looks toward the sun (`0x16FBF0`, `0x173848`).
- **The moon in cutscenes**, once it has been stopped, and what falls from it.
- **Other weather:** the sky is always that of fine weather. The game can change it to a cloudy or dark one, over 150
  frames. In rain the sun fades away.
- All other actors, lights that actors make, collision and sound. That includes the textures that only an actor gives a
  place: the program names the ten rooms that have them.
- In the two scenes that the game turns upside down (`Environment_IsSceneUpsideDown`, `0x18DA5C`) the rooms are shown as
  they are in the file. The light comes from the side the game gives it.

## Testing without the game's files

| Where | What |
|---|---|
| Everywhere | Scenes and rooms the tests build: every command that is read, further headers, no model, no light. Damaged ones: offsets outside the file, lists without an end, counts that are too large |
| the same | Light: the spans of the day, their ends, blending, midnight, where the sun is and how bright, fixed settings, upside down |
| the same | The colours that a sky's number, a day and a time choose, and how bright the stars are |
| the same | Where each kind of moon is and how large, by the day and the time, and how actors' angles are read |
| the same | The registers and constants for each new model setting |
| the same | Animations the tests build: every kind of change and curve, values between keys, damaged files, which files belong to a room, the frame at a time of day |
| macOS, with a graphics card | Known pixels: a bone turned around all three axes, two surfaces at the same depth with an offset, a kept colour, coordinates from the position, a light at the vertices, two rooms with one blending in front of the other |
| the same | A sky the tests build, with another colour in each file: several times of the day, twinkling, drifting, from far away, upside down, foggy, hidden by a room, in front of a shape that is too far away, and damaged. Its sun: rising, behind the clouds, behind rooms, from a camera that turns, hidden by a room, and upside down |
| the same | A moon the tests build: its size on each day, coming down, turned, with its own even light and its eyes, only in the rooms that have it, and damaged |
| the same | The program with simulated keys: rooms, light settings, the time, fog, what flows and changes its colour, the camera and what the lower screen says |
| Local only | All 424 files and all 629 animations of materials are read, and all 110 scenes drawn from where they start, without comparing the pictures. Prints counts only |

On Linux the drawing tests are reported as skipped.

## What depends on the decomp

- **Nothing here waits for it.** The port writes the command lists, so no unmatched code has to run.
- Nine of the functions named here are matched, all of them small: `0x11125C`, `0x171C44`, `0x18DA5C`, `0x21C2C0`,
  `0x220B3C`, `0x4192F4`, `0x419310`, `0x4E65A8` and `0x5E7D24`. The others were read from their instructions, so
  matching them could still show mistakes made here.
- The files converted for the game's own code do wait: several scene commands still keep addresses in 32-bit fields.

## Sources

The game's code and files, mm3d-decomp and zeldaret's Majora's Mask decomp, which has the same light settings and
commands. No other source is needed.

## Not certain

- What makes the fog in front of a clear sky. The game has a switch for it, but no code that turns it on was found, so
  a clear sky has none here.
- The game still works out how many stars the Nintendo 64 game would draw, and how bright they are. Nothing that uses
  these numbers was found, so the stars here are those of the model.
- What number the game orders lights by when there are more than four. With the scene's two it makes no difference.
- With more rooms than the game has loaded at once, their see-through shapes can cover each other in an order that the
  game never shows.
- Everything was read from code and files. No picture has been compared with the running game.
