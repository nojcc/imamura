# The 3DS functions the game calls

*Majora's Mask 3D* reaches the 3DS through Nintendo's SDK, which is linked into the game's executable, and through
system calls. This page lists the SDK functions that game code calls, with the number of places that call each one.
[3ds_functions.csv](3ds_functions.csv) has every SDK function found, including the ones only the SDK itself calls.

Addresses are for the USA 1.1 version, as in [mm3d-decomp](https://github.com/nojcc/mm3d-decomp).

## Totals

| | Functions | Places that call them |
|---|---:|---:|
| **SDK functions called from game code** | **269** | **880** |
| named | 51 | 76 |
| named as candidates, marked `?` | 30 | 285 |
| not named, purpose known | 98 | 338 |
| not identified | 90 | 181 |
| System calls made directly by game code | 6 | 119 |
| Calls inside the SDK | 507 | 1379 |

| Area | SDK functions called from game code | Places |
|---|---:|---:|
| Graphics | 78 | 211 |
| Video | 19 | 24 |
| Sound | 26 | 53 |
| Input | 22 | 35 |
| Files | 14 | 24 |
| System services | 56 | 150 |
| Threads, memory and synchronisation | 51 | 375 |
| Unknown | 3 | 8 |

## How the list was made

The executable has no symbols, so what is SDK code has to be worked out. A function counts as the SDK's when:

- **confirmed** (126 of the 269): mm3d-decomp shows it is, in its
  [notes on the SDK](https://github.com/nojcc/mm3d-decomp/blob/main/docs/sdk.md), its progress categories or
  `src/sdk/`;
- **inferred** (143): it uses private data that otherwise only such functions use, or only such functions reach it.

Functions that lead to known game code are never counted, nor are those mm3d-decomp shows to be the game's, and ARM's C
and C++ library is left out. Everything else is game code. The places are counted from the disassembly: every direct
call or branch to the function's first instruction.

Every name comes from one of these projects, and the *Name from* column says which:

- **libctru**: its function for the same service command or system call, as mm3d-decomp or the system call's number
  identifies it;
- **Azahar**: its name for a service command libctru has no function for;
- **mm3d-decomp**: its own name.

mm3d-decomp adds its own endings to some libctru and Azahar names, such as `_Locked` and `_CheckResult`; its notes on the
SDK explain them. A `?` marks a candidate: the function does what that name says, but nothing proves it is the same. A
function with no name in any of these projects has none here.

The last column says what an unnamed function does, where mm3d-decomp has worked it out or the function's code and
callers show it, and otherwise lists the service commands and system calls below it, by Azahar's names. The
`purpose_source` column of the CSV says which of the two a description comes from.

### What this does not see

- Calls through pointers and virtual functions. They are not counted, so a function reached only that way is missing.
- SDK functions with no sign of being one, such as math, container or memory heap code. They count as game code, and so
  do the calls they make, so some of the places counted here may be inside the SDK. The game's button reader at
  `0x121DE0` and the functions that set it up are of this kind. They are in `src/bindings/functions.csv`, whose
  `unlisted` column says what they do.
- A function that does nothing but call the SDK counts as game code, because it can be either. The functions it calls
  are listed instead.
- SDK functions the compiler inlined into game code, apart from their system calls, which are listed below.

## SDK functions called from game code

### Graphics

| Address | Function | Places | Name from | SDK | What it does or reaches |
|---|---|---:|---|---|---|
| `0x001369f4` | unnamed | 23 |  | confirmed | Selects the GPU command list that drawing calls add to |
| `0x00136c28` | unnamed | 17 |  | inferred | Reads a property of the bound GPU command list |
| `0x0012961c` | not identified | 7 |  | inferred | gsp::Gpu TriggerCmdReqQueue |
| `0x0011ae00` | unnamed | 6 |  | inferred | Gives the bound GPU command list its memory: a command buffer and a request queue |
| `0x00117a04` | unnamed | 5 |  | inferred | Attaches a shader to a shader program |
| `0x00129cc8` | unnamed | 5 |  | inferred | Writes the changed drawing state to the bound GPU command list |
| `0x00136b5c` | unnamed | 5 |  | confirmed | Empties the bound GPU command list |
| `0x0016af44` | unnamed | 5 |  | inferred | Selects the vertex or index buffer the next calls act on |
| `0x0011add0` | unnamed | 4 |  | inferred | Selects the screen the next display calls act on |
| `0x0011b050` | unnamed | 4 |  | inferred | Creates GPU command lists and returns their numbers |
| `0x001285a4` | unnamed | 4 |  | inferred | Gives one of a shader program's vertex inputs a number, by name |
| `0x001286f0` | unnamed | 4 |  | inferred | Selects the frame buffer to draw to |
| `0x00129288` | unnamed | 4 |  | inferred | Selects a display buffer for the active screen |
| `0x00129a44` | not identified | 4 |  | inferred |  |
| `0x00129ad0` | not identified | 4 |  | inferred |  |
| `0x00129b78` | unnamed | 4 |  | inferred | Marks groups of drawing state as changed |
| `0x0013735c` | not identified | 4 |  | inferred | gsp::Gpu TriggerCmdReqQueue, gsp::Gpu FlushDataCache |
| `0x00147750` | unnamed | 4 |  | inferred | Gives the current vertex or index buffer its memory and contents |
| `0x00148234` | unnamed | 4 |  | inferred | Reads a property of the current vertex or index buffer |
| `0x0014867c` | unnamed | 4 |  | confirmed | The start and size of a video memory bank |
| `0x001486e4` | unnamed | 4 |  | confirmed | Add a DMA (0), command list (1), display transfer (3) or texture copy (4) request to the bound list; 0x148FAC sends the next request through GX_* |
| `0x00117bd8` | unnamed | 3 |  | inferred | Creates a shader and returns its number |
| `0x0011b02c` | not identified | 3 |  | inferred |  |
| `0x00136bec` | not identified | 3 |  | inferred | gsp::Gpu TriggerCmdReqQueue |
| `0x00137634` | unnamed | 3 |  | confirmed | Waits until a frame counter changes: the one at 0x7B2854 for 0x400, 0x7B2858 for 0x401, both for 0x402 |
| `0x001175e8` | unnamed | 2 |  | inferred | Turns a drawing feature on |
| `0x00117ac0` | unnamed | 2 |  | inferred | Creates a shader program and returns its number |
| `0x00117cf8` | unnamed | 2 |  | inferred | Finds a shader program's input by name |
| `0x00117e70` | unnamed | 2 |  | inferred | Links a shader program |
| `0x0011990c` | unnamed | 2 |  | inferred | Loads compiled shaders |
| `0x001287ec` | unnamed | 2 |  | inferred | Selects the render buffer the next calls act on |
| `0x00128ad0` | unnamed | 2 |  | inferred | Attaches a render buffer to the current frame buffer |
| `0x00128b94` | unnamed | 2 |  | inferred | Creates frame buffers and returns their numbers |
| `0x00129004` | unnamed | 2 |  | inferred | Reads a property of the current render buffer |
| `0x00129154` | unnamed | 2 |  | inferred | Gives the current render buffer its format, size and memory |
| `0x00129390` | unnamed | 2 |  | inferred | Gives the current display buffer its format, size and memory |
| `0x0012947c` | not identified | 2 |  | inferred |  |
| `0x001294b8` | unnamed | 2 |  | inferred | Shuts the graphics library down and frees what it holds |
| `0x00129910` | unnamed | 2 |  | inferred | Reads a property of the current display buffer |
| `0x001299a4` | unnamed | 2 |  | confirmed | The start and size of a video memory bank |
| `0x001299ec` | not identified | 2 |  | inferred |  |
| `0x001368b4` | unnamed | 2 |  | confirmed | Add a DMA (0), command list (1), display transfer (3) or texture copy (4) request to the bound list; 0x148FAC sends the next request through GX_* |
| `0x00136e00` | not identified | 2 |  | inferred |  |
| `0x00147fc8` | unnamed | 2 |  | inferred | Creates vertex or index buffers and returns their numbers |
| `0x0015b4c4` | unnamed | 2 |  | inferred | Deletes vertex or index buffers |
| `0x0061bee8` | unnamed | 2 |  | inferred | Attaches a texture to the current frame buffer |
| `0x0010edd8` | unnamed | 1 |  | inferred | Sets which side of a triangle is skipped when drawing |
| `0x0010eea0` | unnamed | 1 |  | inferred | Sets how the depth test compares |
| `0x0010f000` | unnamed | 1 |  | inferred | Sets which winding order counts as the front of a triangle |
| `0x0010f0c8` | unnamed | 1 |  | inferred | Selects the shader program to draw with |
| `0x00114ff0` | `GSPGPU_SetInternalPriorities` | 1 | Azahar | confirmed | gsp::Gpu SetInternalPriorities |
| `0x0011b184` | unnamed | 1 |  | inferred | Starts the graphics library with the allocator it is given |
| `0x0011be28` | not identified | 1 |  | inferred |  |
| `0x0011be70` | not identified | 1 |  | inferred |  |
| `0x00128dcc` | unnamed | 1 |  | inferred | Creates render buffers and returns their numbers |
| `0x001297d8` | unnamed | 1 |  | inferred | Creates display buffers and returns their numbers |
| `0x00129a04` | unnamed | 1 |  | inferred | Sets a property of the bound GPU command list |
| `0x001366cc` | not identified | 1 |  | inferred | gsp::Gpu TriggerCmdReqQueue, gsp::Gpu FlushDataCache |
| `0x001367ac` | not identified | 1 |  | inferred | gsp::Gpu TriggerCmdReqQueue, gsp::Gpu FlushDataCache |
| `0x00136868` | not identified | 1 |  | inferred | gsp::Gpu TriggerCmdReqQueue |
| `0x00136954` | not identified | 1 |  | inferred | gsp::Gpu TriggerCmdReqQueue |
| `0x00136e30` | not identified | 1 |  | inferred | gsp::Gpu FlushDataCache, gsp::Gpu TriggerCmdReqQueue |
| `0x0013ecec` | `GX_RequestDma` | 1 | libctru | confirmed | gsp::Gpu TriggerCmdReqQueue |
| `0x00146f14` | unnamed | 1 |  | inferred | Selects the texture the next calls act on |
| `0x001478b0` | unnamed | 1 |  | inferred | Gives the current texture a compressed image |
| `0x00147a70` | unnamed | 1 |  | inferred | Deletes textures |
| `0x001480f8` | unnamed | 1 |  | inferred | Creates textures and returns their numbers |
| `0x00148298` | unnamed | 1 |  | inferred | Reads a property of the current texture |
| `0x001484b8` | unnamed | 1 |  | inferred | Gives the current texture an uncompressed image |
| `0x0014887c` | not identified | 1 |  | inferred |  |
| `0x00148a14` | unnamed | 1 |  | confirmed | Waits while the byte at 0x7B2711 is set, and calls a function if that takes longer than a limit in system ticks |
| `0x00154020` | `GSPGPU_SetLcdForceBlack_WithSession` | 1 | libctru | confirmed | gsp::Gpu SetLcdForceBlack |
| `0x00154264` | not identified | 1 |  | inferred |  |
| `0x0015bab8` | unnamed | 1 |  | confirmed | Sends the bound GPU command list to the GPU to run |
| `0x0016b8bc` | not identified | 1 |  | inferred |  |
| `0x001bde88` | unnamed | 1 |  | inferred | Replaces part of the current vertex or index buffer |
| `0x0061bb88` | unnamed | 1 |  | inferred | Deletes frame buffers |
| `0x0061bd64` | unnamed | 1 |  | inferred | Deletes render buffers |

### Video

| Address | Function | Places | Name from | SDK | What it does or reaches |
|---|---|---:|---|---|---|
| `0x0013d418` | `y2rExit` | 3 | libctru | confirmed | svcCloseHandle, y2r:u DriverFinalize |
| `0x0013d454` | `y2rInit` | 3 | libctru | confirmed | svcCloseHandle, y2r:u DriverInitialize, srv: RegisterClient, svcConnectToPort, and 1 more |
| `0x001637f4` | `Y2RU_SetTransferEndInterrupt_CheckResult?` | 2 | libctru | confirmed | y2r:u SetTransferEndInterrupt |
| `0x001635a0` | `Y2RU_SetRotation_CheckResult?` | 1 | libctru | confirmed | y2r:u SetRotation |
| `0x001635bc` | `Y2RU_SetSendingU_CheckResult?` | 1 | libctru | confirmed | y2r:u SetSendingU |
| `0x001635f8` | `Y2RU_SetSendingV_CheckResult?` | 1 | libctru | confirmed | y2r:u SetSendingV |
| `0x00163634` | `Y2RU_SetSendingY_CheckResult?` | 1 | libctru | confirmed | y2r:u SetSendingY |
| `0x00163670` | `Y2RU_SetReceiving_CheckResult?` | 1 | libctru | confirmed | y2r:u SetReceiving |
| `0x001636ac` | `Y2RU_SetInputLines_CheckResult?` | 1 | libctru | confirmed | y2r:u SetInputLines |
| `0x001636c8` | `Y2RU_SetInputFormat_CheckResult?` | 1 | libctru | confirmed | y2r:u SetInputFormat |
| `0x001636e4` | `Y2RU_StopConversion_CheckResult?` | 1 | libctru | confirmed | y2r:u StopConversion |
| `0x00163700` | `Y2RU_SetOutputFormat_CheckResult?` | 1 | libctru | confirmed | y2r:u SetOutputFormat |
| `0x0016371c` | `Y2RU_StartConversion_CheckResult` | 1 | libctru | confirmed | y2r:u StartConversion |
| `0x00163744` | `Y2RU_IsBusyConversion_ByValue` | 1 | libctru | confirmed | y2r:u IsBusyConversion |
| `0x00163760` | `Y2RU_SetBlockAlignment_CheckResult?` | 1 | libctru | confirmed | y2r:u SetBlockAlignment |
| `0x0016377c` | `Y2RU_SetInputLineWidth_CheckResult?` | 1 | libctru | confirmed | y2r:u SetInputLineWidth |
| `0x00163798` | `Y2RU_GetTransferEndEvent_ToEvent` | 1 | libctru | confirmed | svcCloseHandle, y2r:u GetTransferEndEvent |
| `0x001637d8` | `Y2RU_SetStandardCoefficient_CheckResult?` | 1 | libctru | confirmed | y2r:u SetStandardCoefficient |
| `0x00163810` | `Y2RU_SetAlpha_CheckResult?` | 1 | libctru | confirmed | y2r:u SetAlpha |

### Sound

| Address | Function | Places | Name from | SDK | What it does or reaches |
|---|---|---:|---|---|---|
| `0x001cbafc` | not identified | 6 |  | inferred |  |
| `0x001d688c` | unnamed | 5 |  | confirmed | Set a sound voice's state, clearing its buffers for state 1; queue a buffer on one of a group's voices |
| `0x001d0554` | not identified | 4 |  | inferred |  |
| `0x001938f0` | not identified | 3 |  | inferred |  |
| `0x001c12b0` | not identified | 3 |  | inferred |  |
| `0x001c17f8` | not identified | 3 |  | inferred |  |
| `0x001d67c0` | unnamed | 3 |  | confirmed | Free a sound voice: stop it and unlink it from the list in priority order; the same on the list at 0x7C2D58 |
| `0x001d698c` | unnamed | 3 |  | confirmed | Set a sound voice's state, clearing its buffers for state 1; queue a buffer on one of a group's voices |
| `0x00151f5c` | not identified | 2 |  | inferred |  |
| `0x001b4448` | `DSP_FlushDataCache_WithSession` | 2 | libctru | confirmed | dsp::DSP FlushDataCache |
| `0x001c1608` | not identified | 2 |  | inferred |  |
| `0x001d60d0` | not identified | 2 |  | inferred |  |
| `0x001de188` | unnamed | 2 |  | confirmed | Sets a sound voice's priority (0 to 0x7FFF) and moves it in that list |
| `0x0013c92c` | `DSP_LoadComponent_BuiltIn` | 1 | libctru | confirmed | dsp::DSP LoadComponent |
| `0x0013d340` | not identified | 1 |  | inferred | svcCloseHandle, srv: RegisterClient, svcConnectToPort, cfg:u GetConfig, and 12 more |
| `0x0013d3f8` | not identified | 1 |  | inferred |  |
| `0x0013d408` | not identified | 1 |  | inferred |  |
| `0x0016296c` | not identified | 1 |  | inferred |  |
| `0x00162984` | not identified | 1 |  | inferred |  |
| `0x00162ef0` | not identified | 1 |  | inferred |  |
| `0x001c1520` | not identified | 1 |  | inferred |  |
| `0x001c17e8` | not identified | 1 |  | inferred |  |
| `0x001cbb0c` | not identified | 1 |  | inferred |  |
| `0x001cbb20` | not identified | 1 |  | inferred |  |
| `0x001d67d0` | not identified | 1 |  | inferred |  |
| `0x001d9918` | not identified | 1 |  | inferred |  |

### Input

| Address | Function | Places | Name from | SDK | What it does or reaches |
|---|---|---:|---|---|---|
| `0x001cabe4` | `IRUSER_Disconnect_CheckResult` | 4 | Azahar | confirmed | ir:USER Disconnect |
| `0x001cb5f4` | not identified | 4 |  | inferred | svcCloseHandle, ir:USER FinalizeIrNop, svcUnmapMemoryBlock |
| `0x001d5d44` | unnamed | 3 |  | confirmed | Sends through IRUSER_SendIrNop, or 0x1D9588 for more than 252 bytes, and reports a failure |
| `0x001d5e64` | not identified | 3 |  | inferred | ir:USER ReleaseReceivedData |
| `0x001d016c` | unnamed | 2 |  | confirmed | Releases the infrared packets that have been read, when connected |
| `0x001d536c` | not identified | 2 |  | inferred | svcCloseHandle, svcUnmapMemoryBlock, ir:USER InitializeIrNopShared, srv: RegisterClient, and 2 more |
| `0x001d55ac` | `IRUSER_GetReceiveEvent_ToEvent` | 2 | Azahar | confirmed | svcCloseHandle, ir:USER GetReceiveEvent |
| `0x00108328` | `hidInit?` | 1 | libctru | confirmed | hid:USER GetIPCHandles, svcMapMemoryBlock, srv: RegisterClient, svcConnectToPort, and 1 more |
| `0x00108500` | `GyroscopeReader_EnableZeroPlay` | 1 | mm3d-decomp | confirmed |  |
| `0x0010850c` | `GyroscopeReader_EnableZeroDrift` | 1 | mm3d-decomp | confirmed |  |
| `0x00108518` | not identified | 1 |  | inferred | svcGetSystemTick, hid:USER EnableGyroscopeLow, hid:USER GetGyroscopeLowCalibrateParam, hid:USER GetGyroscopeLowRawToDpsCoefficient |
| `0x001144ec` | `GyroscopeReader_Read` | 1 | mm3d-decomp | confirmed | svcGetSystemTick |
| `0x00114618` | `GyroscopeReader_SetZeroDriftMode` | 1 | mm3d-decomp | confirmed |  |
| `0x00114870` | `GyroscopeReader_Reset` | 1 | mm3d-decomp | confirmed | hid:USER GetGyroscopeLowCalibrateParam, hid:USER GetGyroscopeLowRawToDpsCoefficient |
| `0x00122650` | `TouchPanelReader_ReadLatest` | 1 | mm3d-decomp | confirmed |  |
| `0x00122a84` | `HIDUSER_EnableAccelerometer` | 1 | libctru | confirmed | hid:USER EnableAccelerometer |
| `0x0013c47c` | `IRUSER_ClearSendBuffer_CheckResult?` | 1 | Azahar | confirmed | ir:USER ClearSendBuffer |
| `0x0013c4bc` | not identified | 1 |  | inferred | ir:USER ClearReceiveBuffer |
| `0x001cfd04` | `IRUSER_GetSendEvent_ToEvent` | 1 | Azahar | confirmed | svcCloseHandle, ir:USER GetSendEvent |
| `0x001d5a00` | not identified | 1 |  | inferred | ir:USER RequireConnection |
| `0x001d5ca8` | not identified | 1 |  | inferred |  |
| `0x001d5d00` | `IRUSER_GetConnectionStatusEvent_ToEvent` | 1 | Azahar | confirmed | svcCloseHandle, ir:USER GetConnectionStatusEvent |

### Files

| Address | Function | Places | Name from | SDK | What it does or reaches |
|---|---|---:|---|---|---|
| `0x0013c20c` | unnamed | 6 |  | inferred | Takes back an archive's name and closes the archive |
| `0x0013c120` | unnamed | 3 |  | inferred | Makes the changes to the save data last |
| `0x00129fd4` | unnamed | 2 |  | inferred | Finds the archive whose name a path starts with |
| `0x0012d1f0` | unnamed | 2 |  | inferred | Makes the archive of the save data and gives it a name |
| `0x001514d0` | unnamed | 2 |  | inferred | Formats the save data |
| `0x00112ff0` | unnamed | 1 |  | inferred | Returns how much memory the archive of the game's own files needs for so many open files and folders |
| `0x00113174` | `FSUSER_InitializeWithSdkVersion_WithSession` | 1 | libctru | confirmed | fs:USER InitializeWithSdkVersion |
| `0x001131a0` | `FSUSER_SetPriority` | 1 | libctru | confirmed | fs:USER SetPriority |
| `0x00120e74` | unnamed | 1 |  | inferred | Gives an archive the name its files are found by, such as rom: |
| `0x00120fd0` | unnamed | 1 |  | inferred | Makes the archive of the game's own files |
| `0x0012d908` | `FSUSER_CloseArchive` | 1 | libctru | confirmed | fs:USER CloseArchive |
| `0x005c6c08` | `FSUSER_DeleteFile` | 1 | libctru | confirmed | fs:USER DeleteFile |
| `0x005c6db8` | `FSFILE_Write` | 1 | libctru | confirmed | fs file Write |
| `0x0060af8c` | unnamed | 1 |  | confirmed | Returns a file's handle, and stops the game when it has none |

### System services

| Address | Function | Places | Name from | SDK | What it does or reaches |
|---|---|---:|---|---|---|
| `0x00192e1c` | unnamed | 45 |  | confirmed | Report a failed result to err:f; the first ignores results of levels 1 and 7 |
| `0x0013caf0` | unnamed | 7 |  | confirmed | Report a failed result to err:f; the first ignores results of levels 1 and 7 |
| `0x00151bac` | `CFGU_SecureInfoGetRegion_ByValue` | 7 | libctru | confirmed | cfg:u GetRegion |
| `0x00124090` | not identified | 6 |  | inferred | svcGetSystemTick, svcCloseHandle, svcWaitSynchronization1, svcReleaseMutex, and 13 more |
| `0x0012384c` | not identified | 5 |  | inferred |  |
| `0x001246b8` | not identified | 5 |  | inferred |  |
| `0x0013f6f4` | unnamed | 4 |  | confirmed | Take the APT lock (the mutex at 0x6A453C) and open its session; close the session and release the lock |
| `0x0013f74c` | unnamed | 4 |  | confirmed | Take the APT lock (the mutex at 0x6A453C) and open its session; close the session and release the lock |
| `0x00193954` | `srvPublishToSubscriber` | 4 | libctru | confirmed | srv: PublishToSubscriber |
| `0x0012f804` | not identified | 3 |  | inferred |  |
| `0x001303c0` | not identified | 3 |  | inferred |  |
| `0x00114420` | not identified | 2 |  | inferred |  |
| `0x001219b4` | `cfguInit_CheckResult` | 2 | libctru | confirmed | srv: RegisterClient, svcConnectToPort, srv: GetServiceHandle |
| `0x00123750` | not identified | 2 |  | inferred |  |
| `0x00124488` | unnamed | 2 |  | confirmed | Shuts the application down: prepares to close through APT, retrying while it is busy, closes, then exits the process (svc 0x03) |
| `0x001246d8` | unnamed | 2 |  | confirmed | Prepares to close the application the same way, and reports a failure |
| `0x0012f858` | not identified | 2 |  | inferred |  |
| `0x0013c784` | `CFGU_GetSystemLanguage` | 2 | libctru | confirmed | cfg:u GetConfig |
| `0x0013f3fc` | not identified | 2 |  | inferred |  |
| `0x00154270` | not identified | 2 |  | inferred |  |
| `0x001549d4` | `APT_IsRegistered` | 2 | libctru | confirmed | APT:U IsRegistered |
| `0x005d0698` | not identified | 2 |  | inferred | svcWaitSynchronization1, svcCloseHandle, svcReleaseMutex, APT:U StartLibraryApplet, and 16 more |
| `0x005d0b24` | unnamed | 2 |  | confirmed | Prepare to jump to the HOME Menu, prepare to start a system applet, preload a library applet, prepare to start one: each sends its APT_* request under the APT lock, every 10 ms while the service is busy |
| `0x001043d4` | not identified | 1 |  | inferred | APT:U SetScreenCapturePostPermission, svcWaitSynchronization1, svcCloseHandle, svcReleaseMutex, and 5 more |
| `0x00107e78` | not identified | 1 |  | inferred | svcCloseHandle, cfg:u GetConfig, srv: RegisterClient, svcConnectToPort, and 1 more |
| `0x001087b8` | not identified | 1 |  | inferred | srv: EnableNotification, svcCreateThread |
| `0x00114b88` | `ndmuInit` | 1 | libctru | confirmed | srv: RegisterClient, svcConnectToPort, srv: GetServiceHandle |
| `0x00115420` | `APT_CancelLibraryApplet` | 1 | Azahar | confirmed | APT:U CancelLibraryApplet |
| `0x00121b8c` | `cfguExit` | 1 | libctru | confirmed | svcCloseHandle |
| `0x00122b88` | `NDMU_OverrideDefaultDaemons` | 1 | Azahar | confirmed | ndm:u OverrideDefaultDaemons |
| `0x00123770` | not identified | 1 |  | inferred |  |
| `0x00123794` | not identified | 1 |  | inferred | svcExitProcess, svcWaitSynchronization1, svcCloseHandle, svcReleaseMutex, and 24 more |
| `0x00123838` | not identified | 1 |  | inferred |  |
| `0x001245e8` | not identified | 1 |  | inferred | svcWaitSynchronization1, svcCloseHandle, svcReleaseMutex, APT:U JumpToHomeMenu, and 19 more |
| `0x00124698` | not identified | 1 |  | inferred |  |
| `0x0012dc84` | `CFGU_GetConfigInfoBlk2` | 1 | libctru | confirmed | cfg:u GetConfig |
| `0x0012f7f0` | not identified | 1 |  | inferred |  |
| `0x0012f814` | unnamed | 1 |  | confirmed | Answer a sleep query; clear the flag at 0x6A3E14, and answer with 0 when asked to |
| `0x0012f868` | not identified | 1 |  | inferred |  |
| `0x0012f878` | not identified | 1 |  | inferred |  |
| `0x0012f8c0` | not identified | 1 |  | inferred |  |
| `0x0012f940` | not identified | 1 |  | inferred |  |
| `0x001302ec` | `APT_Enable` | 1 | libctru | confirmed | APT:U Enable |
| `0x0013c860` | `dspInit?` | 1 | libctru | confirmed | srv: RegisterClient, svcConnectToPort, srv: GetServiceHandle |
| `0x0013f39c` | not identified | 1 |  | inferred | svcWaitSynchronization1, svcCloseHandle, svcReleaseMutex, APT:U AppletUtility, and 1 more |
| `0x0013f438` | not identified | 1 |  | inferred |  |
| `0x0013f59c` | `APT_AppletUtility_Locked` | 1 | libctru | confirmed | svcWaitSynchronization1, svcCloseHandle, svcReleaseMutex, APT:U AppletUtility, and 1 more |
| `0x0015209c` | `srvInit` | 1 | libctru | confirmed | srv: RegisterClient, svcConnectToPort |
| `0x001547e0` | not identified | 1 |  | inferred | svcGetSystemTick, svcWaitSynchronization1, svcCloseHandle, svcReleaseMutex, and 3 more |
| `0x00162294` | `PTMU_GetStepHistory_CheckResult?` | 1 | libctru | confirmed | ptm:u GetStepHistory |
| `0x00162568` | `ptmuInit` | 1 | libctru | confirmed | srv: GetServiceHandle |
| `0x00162874` | `ptmuExit` | 1 | libctru | confirmed | svcCloseHandle |
| `0x0016356c` | `srvGetServiceHandle` | 1 | libctru | confirmed | srv: GetServiceHandle |
| `0x005d0398` | not identified | 1 |  | inferred |  |
| `0x005d03e4` | `APT_IsRegistered_Locked` | 1 | libctru | confirmed | svcWaitSynchronization1, svcCloseHandle, svcReleaseMutex, APT:U IsRegistered, and 1 more |
| `0x005d07fc` | unnamed | 1 |  | confirmed | Prepare to jump to the HOME Menu, prepare to start a system applet, preload a library applet, prepare to start one: each sends its APT_* request under the APT lock, every 10 ms while the service is busy |

### Threads, memory and synchronisation

| Address | Function | Places | Name from | SDK | What it does or reaches |
|---|---|---:|---|---|---|
| `0x00192c40` | `RecursiveLock_Unlock?` | 110 | libctru | confirmed | svcArbitrateAddress |
| `0x00192be0` | `RecursiveLock_Lock?` | 99 | libctru | confirmed | svcArbitrateAddress |
| `0x00151b7c` | unnamed | 18 |  | confirmed | Puts the calling thread to sleep for a number of nanoseconds |
| `0x00151b44` | unnamed | 14 |  | confirmed | Waits once for a thread to end |
| `0x0017a900` | `LightEvent_Signal?` | 12 | libctru | confirmed | svcArbitrateAddress |
| `0x00162168` | `threadCreate?` | 10 | libctru | confirmed | svcCreateThread |
| `0x0017a7f8` | `LightEvent_Init?` | 8 | libctru | confirmed |  |
| `0x0017a82c` | `LightEvent_Wait?` | 8 | libctru | confirmed | svcArbitrateAddress |
| `0x0017a9b8` | not identified | 6 |  | inferred |  |
| `0x0019410c` | unnamed | 6 |  | confirmed | Take or look at the first entry of one of three queues; call 0x1561F0 under a lock |
| `0x00140804` | `RecursiveLock_Unlock_Thunk?` | 5 | libctru | confirmed |  |
| `0x001517c0` | `LightEvent_TryWait?` | 5 | libctru | confirmed |  |
| `0x0015ccb4` | unnamed | 5 |  | confirmed | Take the oldest entry of a message queue, waiting for one or not |
| `0x00192c60` | not identified | 5 |  | inferred |  |
| `0x002ff594` | not identified | 5 |  | confirmed |  |
| `0x0016bc0c` | unnamed | 4 |  | confirmed | Add an entry to a message queue, waiting for room or not |
| `0x001cc85c` | `LightEvent_Signal_Member?` | 4 | libctru | confirmed | svcArbitrateAddress |
| `0x0015cc28` | unnamed | 3 |  | confirmed | Take the oldest entry of a message queue, waiting for one or not |
| `0x0016209c` | `LightEvent_Clear?` | 3 | libctru | confirmed | svcArbitrateAddress |
| `0x001bed60` | `svcCreateEvent` | 3 | libctru | confirmed | svcCreateEvent |
| `0x00300238` | not identified | 3 |  | inferred |  |
| `0x0010f5d0` | not identified | 2 |  | inferred |  |
| `0x00114328` | not identified | 2 |  | inferred |  |
| `0x0011d8a4` | `svcDuplicateHandle` | 2 | libctru | confirmed | svcDuplicateHandle |
| `0x001218f0` | unnamed | 2 |  | confirmed | Reserve an address range, first fit in a list of blocks; the same in the pool at 0x7B2E14; release a range of that pool |
| `0x0012d64c` | not identified | 2 |  | inferred | svcGetSystemTick |
| `0x00140600` | unnamed | 2 |  | confirmed | Take or look at the first entry of one of three queues; call 0x1561F0 under a lock |
| `0x00182468` | unnamed | 2 |  | confirmed | Add an entry to a message queue, waiting for room or not |
| `0x00182534` | `svcWaitSynchronizationN` | 2 | libctru | confirmed | svcWaitSynchronizationN |
| `0x001c1254` | unnamed | 2 |  | confirmed | Unmap shared memory (svc 0x20), release its range and close its handle |
| `0x00103ecc` | `svcExitProcess` | 1 | libctru | confirmed | svcExitProcess |
| `0x0010590c` | unnamed | 1 |  | confirmed | Returns how much memory the process has committed (svc 0x3A on its resource limit) |
| `0x00105960` | unnamed | 1 |  | confirmed | Grows or shrinks the linear heap to a size (svcControlMemory; base and size at 0x6A403C) |
| `0x00105a40` | not identified | 1 |  | inferred | svcControlMemory |
| `0x001081d4` | `__sync_init?` | 1 | libctru | confirmed | svcCreateAddressArbiter |
| `0x001082d0` | not identified | 1 |  | inferred |  |
| `0x00108314` | unnamed | 1 |  | confirmed | Stores the main thread's thread-storage address at 0x6A4050 |
| `0x0010894c` | not identified | 1 |  | inferred |  |
| `0x0010fde0` | `svcGetThreadId` | 1 | libctru | confirmed | svcGetThreadId |
| `0x0010fdf8` | `svcQueryMemory` | 1 | libctru | confirmed | svcQueryMemory, svcSleepThread |
| `0x00121904` | unnamed | 1 |  | confirmed | Clears a new thread's 16 storage slots |
| `0x00121950` | unnamed | 1 |  | confirmed | Fills a new thread's C++ exception globals (thread storage +0x60, pointer at +0x5C) as __cxa_get_globals (0x1002AA) does |
| `0x0012da10` | `RecursiveLock_TryLock?` | 1 | libctru | confirmed |  |
| `0x0012da54` | unnamed | 1 |  | confirmed | Unmap shared memory (svc 0x20), release its range and close its handle |
| `0x0014c210` | `svcBreak` | 1 | libctru | confirmed | svcBreak |
| `0x0015af6c` | unnamed | 1 |  | confirmed | Returns the address of that pointer; __cxa_get_globals calls it |
| `0x00162258` | not identified | 1 |  | inferred |  |
| `0x00162278` | unnamed | 1 |  | confirmed | Reserve an address range, first fit in a list of blocks; the same in the pool at 0x7B2E14; release a range of that pool |
| `0x001cdc6c` | not identified | 1 |  | confirmed |  |
| `0x001d8804` | `svcCreateMemoryBlock` | 1 | libctru | confirmed | svcCreateMemoryBlock |
| `0x001dccc4` | not identified | 1 |  | inferred |  |

### Unknown

| Address | Function | Places | Name from | SDK | What it does or reaches |
|---|---|---:|---|---|---|
| `0x0017bc34` | not identified | 4 |  | inferred |  |
| `0x0017bc60` | not identified | 3 |  | inferred |  |
| `0x00165028` | not identified | 1 |  | inferred |  |

## System calls

In game code these come from SDK functions the compiler inlined.

| Number | System call | Places in game code | Places in the SDK |
|---|---|---:|---:|
| `0x01` | `ControlMemory` | 0 | 1 |
| `0x02` | `QueryMemory` | 0 | 1 |
| `0x03` | `ExitProcess` | 0 | 3 |
| `0x08` | `CreateThread` | 0 | 1 |
| `0x09` | `ExitThread` | 0 | 1 |
| `0x0A` | `SleepThread` | 20 | 1 |
| `0x14` | `ReleaseMutex` | 0 | 1 |
| `0x17` | `CreateEvent` | 0 | 1 |
| `0x18` | `SignalEvent` | 4 | 5 |
| `0x19` | `ClearEvent` | 2 | 5 |
| `0x1E` | `CreateMemoryBlock` | 0 | 1 |
| `0x1F` | `MapMemoryBlock` | 0 | 2 |
| `0x20` | `UnmapMemoryBlock` | 0 | 2 |
| `0x21` | `CreateAddressArbiter` | 0 | 1 |
| `0x22` | `ArbitrateAddress` | 0 | 1 |
| `0x23` | `CloseHandle` | 41 | 40 |
| `0x24` | `WaitSynchronization1` | 18 | 9 |
| `0x25` | `WaitSynchronizationN` | 0 | 1 |
| `0x27` | `DuplicateHandle` | 0 | 1 |
| `0x28` | `GetSystemTick` | 34 | 16 |
| `0x2D` | `ConnectToPort` | 0 | 1 |
| `0x32` | `SendSyncRequest` | 0 | 122 |
| `0x35` | `GetProcessId` | 0 | 1 |
| `0x37` | `GetThreadId` | 0 | 1 |
| `0x38` | `GetResourceLimit` | 0 | 1 |
| `0x3A` | `GetResourceLimitCurrentValues` | 0 | 1 |
| `0x3C` | `Break` | 0 | 1 |

## Service commands

Each command the executable can send, by Azahar's name, the function that sends it, and the places that call that function.

| Service | Header | Command | Sent by | Places in game code | Places in the SDK |
|---|---|---|---|---:|---:|
| APT:U | `0x00010040` | GetLockHandle | `0x001153c4` | 0 | 1 |
| APT:U | `0x00020080` | Initialize | `0x00115374` | 0 | 1 |
| APT:U | `0x00030040` | Enable | `0x001302ec` | 1 | 0 |
| APT:U | `0x00050040` | GetAppletManInfo | `0x0013fb64` | 0 | 2 |
| APT:U | `0x00090040` | IsRegistered | `0x001549d4` | 2 | 3 |
| APT:U | `0x000B0040` | InquireNotification | `0x001302a8` | 0 | 1 |
| APT:U | `0x000C0104` | SendParameter | `0x0013f98c` | 0 | 1 |
| APT:U | `0x000D0080` | ReceiveParameter | `0x00154a94` | 0 | 2 |
| APT:U | `0x000E0080` | GlanceParameter | `0x0013fa94` | 0 | 1 |
| APT:U | `0x000F0100` | CancelParameter | `0x0013fa38` | 0 | 1 |
| APT:U | `0x00160040` | PreloadLibraryApplet | `0x005d0c60` | 0 | 1 |
| APT:U | `0x00180040` | PrepareToStartLibraryApplet | `0x005d0c98` | 0 | 1 |
| APT:U | `0x00190040` | PrepareToStartSystemApplet | `0x0013fc54` | 0 | 1 |
| APT:U | `0x001E0084` | StartLibraryApplet | `0x005d0c10` | 0 | 1 |
| APT:U | `0x001F0084` | StartSystemApplet | `0x0013fbd4` | 0 | 1 |
| APT:U | `0x00220040` | PrepareToCloseApplication | `0x00108c54` | 0 | 2 |
| APT:U | `0x00270044` | CloseApplication | `0x00108c00` | 0 | 1 |
| APT:U | `0x002B0000` | PrepareToJumpToHomeMenu | `0x0013fc24` | 0 | 1 |
| APT:U | `0x002C0044` | JumpToHomeMenu | `0x0013f9e4` | 0 | 1 |
| APT:U | `0x003B0040` | CancelLibraryApplet | `0x00115420` | 1 | 0 |
| APT:U | `0x003E0080` | ReplySleepQuery | `0x0013fb20` | 0 | 1 |
| APT:U | `0x003F0040` | ReplySleepNotificationComplete | `0x0013fc8c` | 0 | 1 |
| APT:U | `0x00400042` | SendCaptureBufferInfo | `0x00164f4c` | 0 | 1 |
| APT:U | `0x00420080` | SleepSystem | `0x00130270` | 0 | 1 |
| APT:U | `0x00430040` | NotifyToWait | `0x0013f954` | 0 | 1 |
| APT:U | `0x004B00C2` | AppletUtility | `0x00154a18` | 0 | 1 |
| APT:U | `0x00550040` | SetScreenCapturePostPermission | `0x00108c90` | 0 | 1 |
| cam:u | `0x00130040` | Activate | `0x00154e98` | 0 | 2 |
| cam:u | `0x003B0000` | GetActivatedCamera | `0x00154e5c` | 0 | 1 |
| cam:u | `0x003C0000` | GetSleepCamera | `0x00154de4` | 0 | 1 |
| cam:u | `0x003D0040` | SetSleepCamera | `0x00154e20` | 0 | 2 |
| cfg:u | `0x00010082` | GetConfig | `0x0012dc84` | 1 | 4 |
| cfg:u | `0x00020000` | GetRegion | `0x001622b0` | 0 | 1 |
| dsp::DSP | `0x00010040` | RecvData | `0x00192dd8` | 0 | 1 |
| dsp::DSP | `0x00020040` | RecvDataIsReady | `0x00192ca8` | 0 | 1 |
| dsp::DSP | `0x00070040` | SetSemaphore | `0x00192c70` | 0 | 1 |
| dsp::DSP | `0x000C0040` | ConvertProcessAddressFromDspDram | `0x00192d9c` | 0 | 1 |
| dsp::DSP | `0x000D0082` | WriteProcessPipe | `0x00192cec` | 0 | 1 |
| dsp::DSP | `0x001000C0` | ReadPipeIfPossible | `0x00192d34` | 0 | 1 |
| dsp::DSP | `0x001100C2` | LoadComponent | `0x00151c24` | 0 | 2 |
| dsp::DSP | `0x00120000` | UnloadComponent | `0x00151c84` | 0 | 2 |
| dsp::DSP | `0x00130082` | FlushDataCache | `0x001b4484` | 0 | 1 |
| dsp::DSP | `0x00150082` | RegisterInterruptEvents | `0x0017ac78` | 0 | 2 |
| dsp::DSP | `0x00160000` | GetSemaphoreEventHandle | `0x0017ac44` | 0 | 1 |
| dsp::DSP | `0x00170040` | SetSemaphoreMask | `0x0017ac0c` | 0 | 1 |
| dsp::DSP | `0x00200040` | ForceHeadphoneOut | `0x00151cac` | 0 | 1 |
| err:f | `0x00010800` | ThrowFatalError | `0x0012dd38` | 0 | 1 |
| fs:USER (open file) | `0x080200C2` | Read | `0x005c6d34` | 0 | 1 |
| fs:USER (open file) | `0x08030102` | Write | `0x005c6db8` | 1 | 0 |
| fs:USER (open file) | `0x08040000` | GetSize | `0x005c6e18` | 0 | 1 |
| fs:USER (open file) | `0x08050080` | SetSize | `0x005c6e50` | 0 | 1 |
| fs:USER (open file) | `0x08080000` | Close | `0x005c6d8c` | 0 | 1 |
| fs:USER (open file) | `0x080A0040` | SetPriority | `0x005c6ccc` | 0 | 1 |
| fs:USER (open file) | `0x080C0000` | OpenLinkFile | `0x005c6cfc` | 0 | 1 |
| fs:USER | `0x080201C2` | OpenFile | `0x005c6c58` | 0 | 1 |
| fs:USER | `0x08030204` | OpenFileDirectly | `0x0012d938` | 0 | 2 |
| fs:USER | `0x08040142` | DeleteFile | `0x005c6c08` | 1 | 0 |
| fs:USER | `0x080C00C2` | OpenArchive | `0x0012d8a8` | 0 | 1 |
| fs:USER | `0x080D0144` | ControlArchive | `0x0015162c` | 0 | 1 |
| fs:USER | `0x080E0080` | CloseArchive | `0x0012d908` | 1 | 1 |
| fs:USER | `0x084C0242` | FormatSaveData | `0x001211f0` | 0 | 1 |
| fs:USER | `0x08610042` | InitializeWithSdkVersion | `0x00121248` | 0 | 1 |
| fs:USER | `0x08620040` | SetPriority | `0x001131a0` | 1 | 0 |
| fs:USER | `0x08630000` | GetPriority | `0x001515f4` | 0 | 1 |
| gsp::Gpu | `0x00010082` | WriteHWRegs | `0x0013f234` | 0 | 1 |
| gsp::Gpu | `0x00020084` | WriteHWRegsWithMask | `0x0013f324` | 0 | 1 |
| gsp::Gpu | `0x00040080` | ReadHWRegs | `0x00164e98` | 0 | 1 |
| gsp::Gpu | `0x00080082` | FlushDataCache | `0x0013f2e8` | 0 | 1 |
| gsp::Gpu | `0x000B0040` | SetLcdForceBlack | `0x00164eec` | 0 | 1 |
| gsp::Gpu | `0x000C0000` | TriggerCmdReqQueue | `0x00164f24` | 0 | 1 |
| gsp::Gpu | `0x00130042` | RegisterInterruptRelayQueue | `0x001541f4` | 0 | 1 |
| gsp::Gpu | `0x00140000` | UnregisterInterruptRelayQueue | `0x0012f7a8` | 0 | 1 |
| gsp::Gpu | `0x00160042` | AcquireRight | `0x0013f27c` | 0 | 2 |
| gsp::Gpu | `0x00170000` | ReleaseRight | `0x0013f2c0` | 0 | 1 |
| gsp::Gpu | `0x00180000` | ImportDisplayCaptureInfo | `0x0017bb6c` | 0 | 1 |
| gsp::Gpu | `0x00190000` | SaveVramSysArea | `0x001541a4` | 0 | 1 |
| gsp::Gpu | `0x001A0000` | RestoreVramSysArea | `0x001541cc` | 0 | 1 |
| gsp::Gpu | `0x001E0080` | SetInternalPriorities | `0x00114ff0` | 1 | 0 |
| hid:USER | `0x000A0000` | GetIPCHandles | `0x00114a78` | 0 | 1 |
| hid:USER | `0x00110000` | EnableAccelerometer | `0x00122a84` | 1 | 0 |
| hid:USER | `0x00130000` | EnableGyroscopeLow | `0x00114af0` | 0 | 1 |
| hid:USER | `0x00150000` | GetGyroscopeLowRawToDpsCoefficient | `0x00122b10` | 0 | 1 |
| hid:USER | `0x00160000` | GetGyroscopeLowCalibrateParam | `0x00122ab4` | 0 | 1 |
| ir:USER | `0x00020000` | FinalizeIrNop | `0x00151730` | 0 | 1 |
| ir:USER | `0x00030000` | ClearReceiveBuffer | `0x00151790` | 0 | 1 |
| ir:USER | `0x00040000` | ClearSendBuffer | `0x00151760` | 0 | 1 |
| ir:USER | `0x00060040` | RequireConnection | `0x001d960c` | 0 | 1 |
| ir:USER | `0x00090000` | Disconnect | `0x00151700` | 0 | 1 |
| ir:USER | `0x000A0000` | GetReceiveEvent | `0x001d95d0` | 0 | 1 |
| ir:USER | `0x000B0000` | GetSendEvent | `0x001d5d98` | 0 | 1 |
| ir:USER | `0x000C0000` | GetConnectionStatusEvent | `0x001d9648` | 0 | 1 |
| ir:USER | `0x000D0042` | SendIrNop | `0x001d9684` | 0 | 1 |
| ir:USER | `0x000E0042` | SendIrNopLarge | `0x001d9588` | 0 | 1 |
| ir:USER | `0x00180182` | InitializeIrNopShared | `0x001d5e0c` | 0 | 1 |
| ir:USER | `0x00190040` | ReleaseReceivedData | `0x001d5dd4` | 0 | 2 |
| ndm:u | `0x00060040` | SuspendDaemons | `0x00122b50` | 0 | 0 |
| ndm:u | `0x00140040` | OverrideDefaultDaemons | `0x00122b88` | 1 | 0 |
| ptm:u | `0x000B00C2` | GetStepHistory | `0x0017ad80` | 0 | 1 |
| srv: | `0x00010002` | RegisterClient | `0x00108910` | 0 | 1 |
| srv: | `0x00020000` | EnableNotification | `0x00114d10` | 0 | 1 |
| srv: | `0x00050100` | GetServiceHandle | `0x0012ec2c` | 0 | 1 |
| srv: | `0x000B0000` | ReceiveNotification | `0x00122bc4` | 0 | 1 |
| srv: | `0x000C0080` | PublishToSubscriber | `0x00193954` | 4 | 0 |
| y2r:u | `0x00010040` | SetInputFormat | `0x0017b4c0` | 0 | 1 |
| y2r:u | `0x00030040` | SetOutputFormat | `0x0017b52c` | 0 | 1 |
| y2r:u | `0x00050040` | SetRotation | `0x0017b2d8` | 0 | 1 |
| y2r:u | `0x00070040` | SetBlockAlignment | `0x0017b5d4` | 0 | 1 |
| y2r:u | `0x000D0040` | SetTransferEndInterrupt | `0x0017b6c4` | 0 | 1 |
| y2r:u | `0x000F0000` | GetTransferEndEvent | `0x0017b64c` | 0 | 1 |
| y2r:u | `0x00100102` | SetSendingY | `0x0017b3cc` | 0 | 1 |
| y2r:u | `0x00110102` | SetSendingU | `0x0017b314` | 0 | 1 |
| y2r:u | `0x00120102` | SetSendingV | `0x0017b370` | 0 | 1 |
| y2r:u | `0x00180102` | SetReceiving | `0x0017b428` | 0 | 1 |
| y2r:u | `0x001A0040` | SetInputLineWidth | `0x0017b610` | 0 | 1 |
| y2r:u | `0x001C0040` | SetInputLines | `0x0017b484` | 0 | 1 |
| y2r:u | `0x00200040` | SetStandardCoefficient | `0x0017b688` | 0 | 1 |
| y2r:u | `0x00220040` | SetAlpha | `0x0017b700` | 0 | 1 |
| y2r:u | `0x00260000` | StartConversion | `0x0017b568` | 0 | 1 |
| y2r:u | `0x00270000` | StopConversion | `0x0017b4fc` | 0 | 1 |
| y2r:u | `0x00280000` | IsBusyConversion | `0x0017b598` | 0 | 1 |
| y2r:u | `0x002B0000` | DriverInitialize | `0x0012ecb8` | 0 | 1 |
| y2r:u | `0x002C0000` | DriverFinalize | `0x0012ec88` | 0 | 1 |
