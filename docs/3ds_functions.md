# The 3DS functions the game calls

*Majora's Mask 3D* reaches the 3DS through Nintendo's SDK, which is linked into the game's executable, and through
system calls. This page lists the SDK functions that game code calls, with the number of places that call each one.
[3ds_functions.csv](3ds_functions.csv) has every SDK function found, including the ones only the SDK itself calls.

Addresses are for the USA 1.1 version, as in [mm3d-decomp](https://github.com/nojcc/mm3d-decomp).

## Totals

| | Functions | Places that call them |
|---|---:|---:|
| **SDK functions called from game code** | **276** | **959** |
| identified | 70 | 88 |
| not named, purpose known | 57 | 480 |
| not identified | 149 | 391 |
| System calls made directly by game code | 7 | 155 |
| Calls inside the SDK | 279 | 798 |

| Area | SDK functions called from game code | Places |
|---|---:|---:|
| Graphics | 79 | 211 |
| Video | 19 | 19 |
| Sound | 13 | 19 |
| Input | 20 | 33 |
| Files | 9 | 10 |
| System services | 54 | 137 |
| Camera | 2 | 3 |
| Threads, memory and synchronisation | 48 | 371 |
| Unknown | 32 | 156 |

## How the list was made

The executable has no symbols, so what is SDK code has to be worked out. A function counts as the SDK's when:

- **confirmed** (82 of the 276): the decompilation marks it as SDK code, by a system call, an access to the thread's
  command buffer or its name, or its documentation names it;
- **inferred** (194): it uses private data that only such functions use, only such functions reach it, or it only calls
  such functions.

Functions that lead to known game code are never counted, and ARM's C and C++ library is left out. Everything else is
game code. The places are counted from the disassembly: every direct call or branch to the function's first instruction.

Names come from:

- **service command**: the command number the function sends and the service it sends it to, with the names Azahar's
  service tables use. Where the caller passes the session, the service is the one its callers use; `cam:u` is
  recognised by its four commands alone;
- **system call**: the system call number;
- **decompilation**: mm3d-decomp's name.

The last column says what a function without a name does, where its code and callers show it, and otherwise lists the
service commands and system calls below it, which show what it is for.

### What this does not see

- Calls through pointers and virtual functions. They are not counted, so a function reached only that way is missing.
- SDK functions with no sign of being one, such as math, container or memory heap code. They count as game code, and so
  do the calls they make, so some of the places counted here may be inside the SDK.
- SDK functions the compiler inlined into game code, apart from their system calls, which are listed below.
- An inferred function can be a small wrapper the game's developers wrote.

## SDK functions called from game code

### Graphics

| Address | Function | Places | Named by | SDK | What it does or reaches |
|---|---|---:|---|---|---|
| `0x001369f4` | unnamed | 23 |  | confirmed | Selects the GPU command list that drawing calls add to |
| `0x00136c28` | unnamed | 17 |  | inferred | Reads a property of the bound GPU command list |
| `0x0012961c` | not identified | 7 |  | inferred | gsp::Gpu TriggerCmdReqQueue |
| `0x0011ae00` | unnamed | 6 |  | inferred | Gives the bound GPU command list its memory: a command buffer and a request queue |
| `0x00117a04` | unnamed | 5 |  | inferred | Attaches a shader to a shader program |
| `0x00129cc8` | unnamed | 5 |  | inferred | Writes the changed drawing state to the bound GPU command list |
| `0x00136b5c` | not identified | 5 |  | inferred |  |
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
| `0x001486e4` | not identified | 4 |  | inferred | gsp::Gpu FlushDataCache, gsp::Gpu TriggerCmdReqQueue |
| `0x00117bd8` | unnamed | 3 |  | inferred | Creates a shader and returns its number |
| `0x0011b02c` | not identified | 3 |  | inferred |  |
| `0x00136bec` | not identified | 3 |  | inferred | gsp::Gpu TriggerCmdReqQueue |
| `0x00137634` | unnamed | 3 |  | inferred | Waits until a frame counter changes: the one at 0x7B2854 for 0x400, 0x7B2858 for 0x401, both for 0x402 |
| `0x0013ef4c` | not identified | 3 |  | inferred | gsp::Gpu SaveVramSysArea |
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
| `0x001299ec` | not identified | 2 |  | inferred |  |
| `0x001368b4` | not identified | 2 |  | inferred | gsp::Gpu TriggerCmdReqQueue |
| `0x00136e00` | not identified | 2 |  | inferred |  |
| `0x00147fc8` | unnamed | 2 |  | inferred | Creates vertex or index buffers and returns their numbers |
| `0x00154378` | not identified | 2 |  | inferred | gsp::Gpu ImportDisplayCaptureInfo |
| `0x0015b4c4` | unnamed | 2 |  | inferred | Deletes vertex or index buffers |
| `0x0061bee8` | unnamed | 2 |  | inferred | Attaches a texture to the current frame buffer |
| `0x00108a10` | not identified | 1 |  | inferred | gsp::Gpu SetInternalPriorities |
| `0x0010edd8` | unnamed | 1 |  | inferred | Sets which side of a triangle is skipped when drawing |
| `0x0010eea0` | unnamed | 1 |  | inferred | Sets how the depth test compares |
| `0x0010f000` | unnamed | 1 |  | inferred | Sets which winding order counts as the front of a triangle |
| `0x0010f0c8` | unnamed | 1 |  | inferred | Selects the shader program to draw with |
| `0x0011b184` | unnamed | 1 |  | inferred | Starts the graphics library with the allocator it is given |
| `0x0011be28` | not identified | 1 |  | inferred |  |
| `0x0011be70` | not identified | 1 |  | inferred |  |
| `0x00128dcc` | unnamed | 1 |  | inferred | Creates render buffers and returns their numbers |
| `0x001297d8` | unnamed | 1 |  | inferred | Creates display buffers and returns their numbers |
| `0x00129a04` | unnamed | 1 |  | inferred | Sets a property of the bound GPU command list |
| `0x0012fe4c` | not identified | 1 |  | inferred | gsp::Gpu RestoreVramSysArea |
| `0x001366cc` | not identified | 1 |  | inferred | gsp::Gpu TriggerCmdReqQueue, gsp::Gpu FlushDataCache |
| `0x001367ac` | not identified | 1 |  | inferred | gsp::Gpu TriggerCmdReqQueue, gsp::Gpu FlushDataCache |
| `0x00136868` | not identified | 1 |  | inferred | gsp::Gpu TriggerCmdReqQueue |
| `0x00136954` | not identified | 1 |  | inferred | gsp::Gpu TriggerCmdReqQueue |
| `0x00136e30` | not identified | 1 |  | inferred | gsp::Gpu FlushDataCache, gsp::Gpu TriggerCmdReqQueue |
| `0x0013f27c` | `gsp::Gpu AcquireRight` | 1 | service command | confirmed |  |
| `0x0013f2c0` | `gsp::Gpu ReleaseRight` | 1 | service command | confirmed |  |
| `0x00146f14` | unnamed | 1 |  | inferred | Selects the texture the next calls act on |
| `0x001478b0` | unnamed | 1 |  | inferred | Gives the current texture a compressed image |
| `0x00147a70` | unnamed | 1 |  | inferred | Deletes textures |
| `0x001480f8` | unnamed | 1 |  | inferred | Creates textures and returns their numbers |
| `0x00148298` | unnamed | 1 |  | inferred | Reads a property of the current texture |
| `0x001484b8` | unnamed | 1 |  | inferred | Gives the current texture an uncompressed image |
| `0x0014887c` | not identified | 1 |  | inferred |  |
| `0x00148a14` | not identified | 1 |  | inferred | svcGetSystemTick, svcArbitrateAddress |
| `0x00154020` | not identified | 1 |  | inferred | gsp::Gpu SetLcdForceBlack |
| `0x0015bab8` | unnamed | 1 |  | confirmed | Sends the bound GPU command list to the GPU to run |
| `0x0016b8bc` | not identified | 1 |  | inferred |  |
| `0x001bde88` | unnamed | 1 |  | inferred | Replaces part of the current vertex or index buffer |
| `0x0061bb88` | unnamed | 1 |  | inferred | Deletes frame buffers |
| `0x0061bd64` | unnamed | 1 |  | inferred | Deletes render buffers |

### Video

| Address | Function | Places | Named by | SDK | What it does or reaches |
|---|---|---:|---|---|---|
| `0x0012ec88` | `y2r:u DriverFinalize` | 1 | service command | confirmed |  |
| `0x0012ecb8` | `y2r:u DriverInitialize` | 1 | service command | confirmed |  |
| `0x0017b2d8` | `y2r:u SetRotation` | 1 | service command | confirmed |  |
| `0x0017b314` | `y2r:u SetSendingU` | 1 | service command | confirmed |  |
| `0x0017b370` | `y2r:u SetSendingV` | 1 | service command | confirmed |  |
| `0x0017b3cc` | `y2r:u SetSendingY` | 1 | service command | confirmed |  |
| `0x0017b428` | `y2r:u SetReceiving` | 1 | service command | confirmed |  |
| `0x0017b484` | `y2r:u SetInputLines` | 1 | service command | confirmed |  |
| `0x0017b4c0` | `y2r:u SetInputFormat` | 1 | service command | confirmed |  |
| `0x0017b4fc` | `y2r:u StopConversion` | 1 | service command | confirmed |  |
| `0x0017b52c` | `y2r:u SetOutputFormat` | 1 | service command | confirmed |  |
| `0x0017b568` | `y2r:u StartConversion` | 1 | service command | confirmed |  |
| `0x0017b598` | `y2r:u IsBusyConversion` | 1 | service command | confirmed |  |
| `0x0017b5d4` | `y2r:u SetBlockAlignment` | 1 | service command | confirmed |  |
| `0x0017b610` | `y2r:u SetInputLineWidth` | 1 | service command | confirmed |  |
| `0x0017b64c` | `y2r:u GetTransferEndEvent` | 1 | service command | confirmed |  |
| `0x0017b688` | `y2r:u SetStandardCoefficient` | 1 | service command | confirmed |  |
| `0x0017b6c4` | `y2r:u SetTransferEndInterrupt` | 1 | service command | confirmed |  |
| `0x0017b700` | `y2r:u SetAlpha` | 1 | service command | confirmed |  |

### Sound

| Address | Function | Places | Named by | SDK | What it does or reaches |
|---|---|---:|---|---|---|
| `0x0013c9bc` | not identified | 3 |  | inferred | dsp::DSP UnloadComponent |
| `0x0017aa38` | not identified | 2 |  | inferred | dsp::DSP SetSemaphore |
| `0x0017aae0` | not identified | 2 |  | inferred | dsp::DSP ReadPipeIfPossible |
| `0x0017abcc` | not identified | 2 |  | inferred | dsp::DSP ConvertProcessAddressFromDspDram |
| `0x001b4448` | not identified | 2 |  | inferred | dsp::DSP FlushDataCache |
| `0x0012dd1c` | not identified | 1 |  | inferred | dsp::DSP LoadComponent, dsp::DSP ForceHeadphoneOut |
| `0x0013c92c` | not identified | 1 |  | inferred | dsp::DSP LoadComponent |
| `0x0013ca24` | not identified | 1 |  | inferred | dsp::DSP LoadComponent, dsp::DSP ForceHeadphoneOut |
| `0x00162344` | not identified | 1 |  | inferred | dsp::DSP SetSemaphoreMask |
| `0x00162370` | not identified | 1 |  | inferred | dsp::DSP GetSemaphoreEventHandle |
| `0x0016332c` | not identified | 1 |  | inferred | svcCloseHandle, dsp::DSP RegisterInterruptEvents, dsp::DSP RecvDataIsReady, dsp::DSP WriteProcessPipe, and 1 more |
| `0x0017aa98` | not identified | 1 |  | inferred | dsp::DSP WriteProcessPipe |
| `0x0017ab34` | not identified | 1 |  | inferred | dsp::DSP RegisterInterruptEvents |

### Input

| Address | Function | Places | Named by | SDK | What it does or reaches |
|---|---|---:|---|---|---|
| `0x001cabe4` | not identified | 4 |  | inferred | ir:USER Disconnect |
| `0x001cb5f4` | not identified | 4 |  | inferred | svcCloseHandle, ir:USER FinalizeIrNop, svcUnmapMemoryBlock |
| `0x001d5d44` | not identified | 3 |  | inferred | ir:USER SendIrNopLarge, ir:USER SendIrNop |
| `0x001d5e64` | not identified | 3 |  | inferred | ir:USER ReleaseReceivedData |
| `0x001d016c` | not identified | 2 |  | inferred | ir:USER ReleaseReceivedData |
| `0x001d536c` | not identified | 2 |  | inferred | svcCloseHandle, svcUnmapMemoryBlock, ir:USER InitializeIrNopShared, srv: RegisterClient, and 2 more |
| `0x001d55ac` | not identified | 2 |  | inferred | svcCloseHandle, ir:USER GetReceiveEvent |
| `0x00105afc` | not identified | 1 |  | inferred | hid:USER GetIPCHandles, svcMapMemoryBlock, srv: RegisterClient, svcConnectToPort, and 1 more |
| `0x00108500` | `GyroscopeReader_EnableZeroPlay` | 1 | decompilation | confirmed |  |
| `0x0010850c` | `GyroscopeReader_EnableZeroDrift` | 1 | decompilation | confirmed |  |
| `0x00108518` | not identified | 1 |  | inferred | svcGetSystemTick, hid:USER EnableGyroscopeLow, hid:USER EnableAccelerometer, hid:USER GetGyroscopeLowCalibrateParam, and 1 more |
| `0x001144ec` | `GyroscopeReader_Read` | 1 | decompilation | confirmed | svcGetSystemTick |
| `0x00114618` | `GyroscopeReader_SetZeroDriftMode` | 1 | decompilation | confirmed |  |
| `0x00114870` | `GyroscopeReader_Reset` | 1 | decompilation | confirmed | hid:USER GetGyroscopeLowCalibrateParam, hid:USER GetGyroscopeLowRawToDpsCoefficient |
| `0x00122650` | `TouchPanelReader_ReadLatest` | 1 | decompilation | confirmed |  |
| `0x0013c47c` | not identified | 1 |  | inferred | ir:USER ClearSendBuffer |
| `0x0013c4bc` | not identified | 1 |  | inferred | ir:USER ClearReceiveBuffer |
| `0x001cfd04` | not identified | 1 |  | inferred | svcCloseHandle, ir:USER GetSendEvent |
| `0x001d5a00` | not identified | 1 |  | inferred | ir:USER RequireConnection |
| `0x001d5d00` | not identified | 1 |  | inferred | svcCloseHandle, ir:USER GetConnectionStatusEvent |

### Files

| Address | Function | Places | Named by | SDK | What it does or reaches |
|---|---|---:|---|---|---|
| `0x0012d938` | `fs:USER OpenFileDirectly` | 2 | service command | confirmed |  |
| `0x00113174` | not identified | 1 |  | inferred | fs:USER InitializeWithSdkVersion |
| `0x001131a0` | `fs:USER SetPriority` | 1 | service command | confirmed |  |
| `0x001211f0` | `fs:USER FormatSaveData` | 1 | service command | confirmed |  |
| `0x0012d8a8` | `fs:USER OpenArchive` | 1 | service command | confirmed |  |
| `0x0012d908` | `fs:USER CloseArchive` | 1 | service command | confirmed |  |
| `0x0013c100` | not identified | 1 |  | inferred | fs:USER GetPriority |
| `0x0015162c` | `fs:USER ControlArchive` | 1 | service command | confirmed |  |
| `0x005c6c58` | `fs:USER OpenFile` | 1 | service command | confirmed |  |

### System services

| Address | Function | Places | Named by | SDK | What it does or reaches |
|---|---|---:|---|---|---|
| `0x0013f6f4` | not identified | 27 |  | inferred | svcWaitSynchronization1, srv: GetServiceHandle |
| `0x0013f74c` | not identified | 26 |  | inferred | svcCloseHandle, svcReleaseMutex |
| `0x0013f39c` | not identified | 6 |  | inferred | svcWaitSynchronization1, svcCloseHandle, svcReleaseMutex, APT:U AppletUtility, and 1 more |
| `0x00151bac` | not identified | 6 |  | inferred | cfg:u GetRegion |
| `0x00193954` | `srv: PublishToSubscriber` | 4 | service command | confirmed |  |
| `0x001219b4` | not identified | 3 |  | inferred | srv: RegisterClient, svcConnectToPort, srv: GetServiceHandle |
| `0x0012fc2c` | not identified | 3 |  | inferred | svcWaitSynchronization1, svcCloseHandle, svcReleaseMutex, APT:U AppletUtility, and 1 more |
| `0x0012fe90` | not identified | 3 |  | inferred | svcWaitSynchronization1, svcCloseHandle, svcReleaseMutex, APT:U AppletUtility, and 1 more |
| `0x0015209c` | unnamed | 3 |  | inferred | Connects to the service manager |
| `0x001549d4` | `APT:U IsRegistered` | 3 | service command | confirmed |  |
| `0x00108c54` | `APT:U PrepareToCloseApplication` | 2 | service command | confirmed |  |
| `0x00115160` | not identified | 2 |  | inferred | svcCloseHandle |
| `0x00121b8c` | not identified | 2 |  | inferred | svcCloseHandle |
| `0x0012dc84` | `cfg:u GetConfig` | 2 | service command | confirmed |  |
| `0x0012fb24` | not identified | 2 |  | inferred | svcWaitSynchronization1, svcCloseHandle, svcReleaseMutex, APT:U CancelParameter, and 1 more |
| `0x001543dc` | not identified | 2 |  | inferred | svcGetSystemTick, svcWaitSynchronization1, svcCloseHandle, svcReleaseMutex, and 2 more |
| `0x001547a8` | not identified | 2 |  | inferred | svcWaitSynchronization1, svcCloseHandle, svcReleaseMutex, APT:U SendCaptureBufferInfo, and 1 more |
| `0x00154a94` | `APT:U ReceiveParameter` | 2 | service command | confirmed |  |
| `0x0016356c` | unnamed | 2 |  | inferred | Gets a handle to a service, by its name |
| `0x00107e78` | not identified | 1 |  | inferred | svcCloseHandle, cfg:u GetConfig, srv: RegisterClient, svcConnectToPort, and 1 more |
| `0x001087b8` | not identified | 1 |  | inferred | srv: EnableNotification, svcCreateThread |
| `0x00108c00` | `APT:U CloseApplication` | 1 | service command | confirmed |  |
| `0x00108c90` | `APT:U SetScreenCapturePostPermission` | 1 | service command | confirmed |  |
| `0x00114b88` | not identified | 1 |  | inferred | srv: RegisterClient, svcConnectToPort, srv: GetServiceHandle |
| `0x00115374` | `APT:U Initialize` | 1 | service command | confirmed |  |
| `0x001153c4` | `APT:U GetLockHandle` | 1 | service command | confirmed |  |
| `0x00115420` | `APT:U CancelLibraryApplet` | 1 | service command | confirmed |  |
| `0x0011545c` | not identified | 1 |  | inferred | srv: GetServiceHandle |
| `0x00122b88` | `ndm:u OverrideDefaultDaemons` | 1 | service command | confirmed |  |
| `0x0012faf0` | not identified | 1 |  | inferred | svcWaitSynchronization1, svcCloseHandle, svcReleaseMutex, APT:U AppletUtility, and 1 more |
| `0x0012fb78` | not identified | 1 |  | inferred | svcWaitSynchronization1, svcCloseHandle, svcReleaseMutex, APT:U GetAppletManInfo, and 1 more |
| `0x00130270` | `APT:U SleepSystem` | 1 | service command | confirmed |  |
| `0x001302a8` | `APT:U InquireNotification` | 1 | service command | confirmed |  |
| `0x001302ec` | `APT:U Enable` | 1 | service command | confirmed |  |
| `0x001356bc` | not identified | 1 |  | inferred | cfg:u GetConfig, cfg:u GetRegion |
| `0x0013c784` | not identified | 1 |  | inferred | cfg:u GetConfig |
| `0x0013c860` | not identified | 1 |  | inferred | srv: RegisterClient, svcConnectToPort, srv: GetServiceHandle |
| `0x0013f954` | `APT:U NotifyToWait` | 1 | service command | confirmed |  |
| `0x0013f98c` | `APT:U SendParameter` | 1 | service command | confirmed |  |
| `0x0013f9e4` | `APT:U JumpToHomeMenu` | 1 | service command | confirmed |  |
| `0x0013fa94` | `APT:U GlanceParameter` | 1 | service command | confirmed |  |
| `0x0013fb20` | `APT:U ReplySleepQuery` | 1 | service command | confirmed |  |
| `0x0013fb64` | `APT:U GetAppletManInfo` | 1 | service command | confirmed |  |
| `0x0013fbd4` | `APT:U StartSystemApplet` | 1 | service command | confirmed |  |
| `0x0013fc24` | `APT:U PrepareToJumpToHomeMenu` | 1 | service command | confirmed |  |
| `0x0013fc54` | `APT:U PrepareToStartSystemApplet` | 1 | service command | confirmed |  |
| `0x0013fc8c` | `APT:U ReplySleepNotificationComplete` | 1 | service command | confirmed |  |
| `0x00162568` | not identified | 1 |  | inferred | srv: GetServiceHandle |
| `0x00162874` | not identified | 1 |  | inferred | svcCloseHandle |
| `0x0017ad80` | `ndm:u GetTargetState` | 1 | service command | confirmed |  |
| `0x005d0c10` | `APT:U StartLibraryApplet` | 1 | service command | confirmed |  |
| `0x005d0c60` | `APT:U PreloadLibraryApplet` | 1 | service command | confirmed |  |
| `0x005d0c98` | `APT:U PrepareToStartLibraryApplet` | 1 | service command | confirmed |  |
| `0x005d0e28` | not identified | 1 |  | inferred | svcWaitSynchronization1, svcCloseHandle, svcReleaseMutex, APT:U IsRegistered, and 1 more |

### Camera

| Address | Function | Places | Named by | SDK | What it does or reaches |
|---|---|---:|---|---|---|
| `0x0013fcd8` | not identified | 2 |  | inferred | cam:u GetSleepCamera, cam:u SetSleepCamera, cam:u GetActivatedCamera, cam:u Activate |
| `0x0013fcc4` | not identified | 1 |  | inferred | cam:u SetSleepCamera, cam:u Activate |

### Threads, memory and synchronisation

| Address | Function | Places | Named by | SDK | What it does or reaches |
|---|---|---:|---|---|---|
| `0x00192c40` | unnamed | 123 |  | confirmed | Leaves a lock, which the thread that holds it may enter again |
| `0x00192be0` | unnamed | 110 |  | confirmed | Enters a lock, which the thread that holds it may enter again |
| `0x0017a900` | not identified | 15 |  | inferred | svcArbitrateAddress |
| `0x0017a82c` | not identified | 12 |  | inferred | svcArbitrateAddress |
| `0x00162168` | unnamed | 11 |  | inferred | Starts a thread |
| `0x0013c184` | not identified | 7 |  | inferred | svcGetSystemTick |
| `0x001bed60` | `svcCreateEvent` | 7 | system call | confirmed |  |
| `0x00146360` | not identified | 6 |  | inferred |  |
| `0x00140804` | not identified | 5 |  | inferred |  |
| `0x0016209c` | not identified | 5 |  | inferred | svcArbitrateAddress |
| `0x00154560` | not identified | 4 |  | inferred | svcArbitrateAddress |
| `0x0015ccb4` | not identified | 4 |  | inferred | svcArbitrateAddress |
| `0x0016bc0c` | not identified | 4 |  | inferred | svcArbitrateAddress |
| `0x001cc85c` | not identified | 4 |  | inferred | svcArbitrateAddress |
| `0x00159408` | not identified | 3 |  | inferred |  |
| `0x00165890` | not identified | 3 |  | inferred | svcGetSystemTick |
| `0x0016b574` | not identified | 3 |  | inferred |  |
| `0x00192c18` | not identified | 3 |  | inferred |  |
| `0x001c1254` | not identified | 3 |  | inferred | svcUnmapMemoryBlock, svcCloseHandle |
| `0x001066c0` | `svcControlMemory` | 2 | system call | confirmed |  |
| `0x00116db8` | not identified | 2 |  | inferred |  |
| `0x0011d8a4` | `svcDuplicateHandle` | 2 | system call | confirmed |  |
| `0x00155c90` | not identified | 2 |  | inferred | svcArbitrateAddress |
| `0x0015cc28` | not identified | 2 |  | inferred | svcArbitrateAddress |
| `0x00166718` | not identified | 2 |  | inferred | svcArbitrateAddress |
| `0x0016b5ac` | not identified | 2 |  | inferred |  |
| `0x00182468` | not identified | 2 |  | inferred | svcArbitrateAddress |
| `0x00182534` | `svcWaitSynchronizationN` | 2 | system call | confirmed |  |
| `0x0060a020` | not identified | 2 |  | inferred |  |
| `0x00103ecc` | `svcExitProcess` | 1 | system call | confirmed |  |
| `0x0010590c` | not identified | 1 |  | confirmed | svcGetResourceLimitCurrentValues, svcCloseHandle, svcGetResourceLimit |
| `0x00105960` | not identified | 1 |  | inferred | svcControlMemory |
| `0x001081d4` | not identified | 1 |  | inferred | svcCreateAddressArbiter |
| `0x00108880` | not identified | 1 |  | inferred |  |
| `0x0010fde0` | `svcGetThreadId` | 1 | system call | confirmed |  |
| `0x0010fdf8` | not identified | 1 |  | confirmed | svcQueryMemory, svcSleepThread |
| `0x001345cc` | not identified | 1 |  | inferred |  |
| `0x00136240` | not identified | 1 |  | inferred |  |
| `0x0014c210` | `svcBreak` | 1 | system call | confirmed |  |
| `0x00151994` | not identified | 1 |  | inferred |  |
| `0x0015456c` | not identified | 1 |  | inferred | svcArbitrateAddress |
| `0x00155d84` | not identified | 1 |  | inferred |  |
| `0x001d8804` | `svcCreateMemoryBlock` | 1 | system call | confirmed |  |
| `0x001d9860` | not identified | 1 |  | inferred |  |
| `0x001d9fd0` | not identified | 1 |  | inferred |  |
| `0x005c6ee8` | not identified | 1 |  | inferred | svcGetSystemTick |
| `0x005d0b10` | not identified | 1 |  | inferred | svcMapMemoryBlock |
| `0x0060a15c` | not identified | 1 |  | inferred |  |

### Unknown

| Address | Function | Places | Named by | SDK | What it does or reaches |
|---|---|---:|---|---|---|
| `0x00192e1c` | unnamed | 49 |  | confirmed | Reports a failed result to `err:f` |
| `0x00151b7c` | unnamed | 33 |  | confirmed | Puts the calling thread to sleep for a number of nanoseconds |
| `0x0013caf0` | not identified | 19 |  | inferred |  |
| `0x001d0d28` | not identified | 6 |  | inferred |  |
| `0x001d688c` | not identified | 5 |  | inferred |  |
| `0x0014867c` | not identified | 4 |  | inferred |  |
| `0x001d0344` | not identified | 4 |  | inferred |  |
| `0x001d67c0` | not identified | 3 |  | inferred |  |
| `0x00114328` | not identified | 2 |  | inferred |  |
| `0x00114420` | not identified | 2 |  | inferred |  |
| `0x001218f0` | not identified | 2 |  | inferred |  |
| `0x001299a4` | not identified | 2 |  | inferred |  |
| `0x0013f384` | not identified | 2 |  | inferred |  |
| `0x00154010` | not identified | 2 |  | inferred |  |
| `0x00154254` | not identified | 2 |  | inferred |  |
| `0x00154264` | not identified | 2 |  | inferred |  |
| `0x001d698c` | not identified | 2 |  | inferred |  |
| `0x001082d0` | not identified | 1 |  | inferred |  |
| `0x00108314` | not identified | 1 |  | confirmed |  |
| `0x001142d0` | not identified | 1 |  | inferred |  |
| `0x00114fdc` | not identified | 1 |  | inferred |  |
| `0x001151ac` | not identified | 1 |  | inferred |  |
| `0x00121904` | not identified | 1 |  | confirmed |  |
| `0x0012d9d8` | not identified | 1 |  | inferred |  |
| `0x0012da10` | not identified | 1 |  | confirmed |  |
| `0x0015af6c` | not identified | 1 |  | confirmed |  |
| `0x00162278` | not identified | 1 |  | inferred |  |
| `0x001d0f8c` | not identified | 1 |  | inferred |  |
| `0x001d5ca8` | not identified | 1 |  | inferred |  |
| `0x001de188` | not identified | 1 |  | inferred |  |
| `0x001de6e0` | not identified | 1 |  | inferred |  |
| `0x0060af44` | not identified | 1 |  | inferred |  |

## System calls

In game code these come from SDK functions the compiler inlined.

| Number | System call | Places in game code | Places in the SDK |
|---|---|---:|---:|
| `0x01` | `ControlMemory` | 0 | 1 |
| `0x02` | `QueryMemory` | 0 | 1 |
| `0x03` | `ExitProcess` | 2 | 1 |
| `0x08` | `CreateThread` | 0 | 1 |
| `0x09` | `ExitThread` | 0 | 1 |
| `0x0A` | `SleepThread` | 20 | 1 |
| `0x14` | `ReleaseMutex` | 0 | 1 |
| `0x17` | `CreateEvent` | 0 | 1 |
| `0x18` | `SignalEvent` | 8 | 1 |
| `0x19` | `ClearEvent` | 6 | 1 |
| `0x1E` | `CreateMemoryBlock` | 0 | 1 |
| `0x1F` | `MapMemoryBlock` | 0 | 2 |
| `0x20` | `UnmapMemoryBlock` | 0 | 2 |
| `0x21` | `CreateAddressArbiter` | 0 | 1 |
| `0x22` | `ArbitrateAddress` | 0 | 1 |
| `0x23` | `CloseHandle` | 53 | 28 |
| `0x24` | `WaitSynchronization1` | 22 | 5 |
| `0x25` | `WaitSynchronizationN` | 0 | 1 |
| `0x27` | `DuplicateHandle` | 0 | 1 |
| `0x28` | `GetSystemTick` | 44 | 6 |
| `0x2D` | `ConnectToPort` | 0 | 1 |
| `0x32` | `SendSyncRequest` | 0 | 122 |
| `0x35` | `GetProcessId` | 0 | 1 |
| `0x37` | `GetThreadId` | 0 | 1 |
| `0x38` | `GetResourceLimit` | 0 | 1 |
| `0x3A` | `GetResourceLimitCurrentValues` | 0 | 1 |
| `0x3C` | `Break` | 0 | 1 |

## Service commands

Each command the executable can send, the function that sends it, and the places that call that function.

| Service | Header | Command | Sent by | Places in game code | Places in the SDK |
|---|---|---|---|---:|---:|
| APT:U | `0x00010040` | GetLockHandle | `0x001153c4` | 1 | 0 |
| APT:U | `0x00020080` | Initialize | `0x00115374` | 1 | 0 |
| APT:U | `0x00030040` | Enable | `0x001302ec` | 1 | 0 |
| APT:U | `0x00050040` | GetAppletManInfo | `0x0013fb64` | 1 | 1 |
| APT:U | `0x00090040` | IsRegistered | `0x001549d4` | 3 | 2 |
| APT:U | `0x000B0040` | InquireNotification | `0x001302a8` | 1 | 0 |
| APT:U | `0x000C0104` | SendParameter | `0x0013f98c` | 1 | 0 |
| APT:U | `0x000D0080` | ReceiveParameter | `0x00154a94` | 2 | 0 |
| APT:U | `0x000E0080` | GlanceParameter | `0x0013fa94` | 1 | 0 |
| APT:U | `0x000F0100` | CancelParameter | `0x0013fa38` | 0 | 1 |
| APT:U | `0x00160040` | PreloadLibraryApplet | `0x005d0c60` | 1 | 0 |
| APT:U | `0x00180040` | PrepareToStartLibraryApplet | `0x005d0c98` | 1 | 0 |
| APT:U | `0x00190040` | PrepareToStartSystemApplet | `0x0013fc54` | 1 | 0 |
| APT:U | `0x001E0084` | StartLibraryApplet | `0x005d0c10` | 1 | 0 |
| APT:U | `0x001F0084` | StartSystemApplet | `0x0013fbd4` | 1 | 0 |
| APT:U | `0x00220040` | PrepareToCloseApplication | `0x00108c54` | 2 | 0 |
| APT:U | `0x00270044` | CloseApplication | `0x00108c00` | 1 | 0 |
| APT:U | `0x002B0000` | PrepareToJumpToHomeMenu | `0x0013fc24` | 1 | 0 |
| APT:U | `0x002C0044` | JumpToHomeMenu | `0x0013f9e4` | 1 | 0 |
| APT:U | `0x003B0040` | CancelLibraryApplet | `0x00115420` | 1 | 0 |
| APT:U | `0x003E0080` | ReplySleepQuery | `0x0013fb20` | 1 | 0 |
| APT:U | `0x003F0040` | ReplySleepNotificationComplete | `0x0013fc8c` | 1 | 0 |
| APT:U | `0x00400042` | SendCaptureBufferInfo | `0x00164f4c` | 0 | 1 |
| APT:U | `0x00420080` | SleepSystem | `0x00130270` | 1 | 0 |
| APT:U | `0x00430040` | NotifyToWait | `0x0013f954` | 1 | 0 |
| APT:U | `0x004B00C2` | AppletUtility | `0x00154a18` | 0 | 1 |
| APT:U | `0x00550040` | SetScreenCapturePostPermission | `0x00108c90` | 1 | 0 |
| cam:u | `0x00130040` | Activate | `0x00154e98` | 0 | 2 |
| cam:u | `0x003B0000` | GetActivatedCamera | `0x00154e5c` | 0 | 1 |
| cam:u | `0x003C0000` | GetSleepCamera | `0x00154de4` | 0 | 1 |
| cam:u | `0x003D0040` | SetSleepCamera | `0x00154e20` | 0 | 2 |
| cfg:u | `0x00010082` | GetConfig | `0x0012dc84` | 2 | 3 |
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
| fs:USER (open file) | `0x08030102` | Write | `0x005c6db8` | 0 | 1 |
| fs:USER (open file) | `0x08040000` | GetSize | `0x005c6e18` | 0 | 1 |
| fs:USER (open file) | `0x08050080` | SetSize | `0x005c6e50` | 0 | 1 |
| fs:USER (open file) | `0x08080000` | Close | `0x005c6d8c` | 0 | 1 |
| fs:USER (open file) | `0x080A0040` | SetPriority | `0x005c6ccc` | 0 | 1 |
| fs:USER (open file) | `0x080C0000` | OpenLinkFile | `0x005c6cfc` | 0 | 1 |
| fs:USER | `0x080201C2` | OpenFile | `0x005c6c58` | 1 | 0 |
| fs:USER | `0x08030204` | OpenFileDirectly | `0x0012d938` | 2 | 0 |
| fs:USER | `0x08040142` | DeleteFile | `0x005c6c08` | 0 | 1 |
| fs:USER | `0x080C00C2` | OpenArchive | `0x0012d8a8` | 1 | 0 |
| fs:USER | `0x080D0144` | ControlArchive | `0x0015162c` | 1 | 0 |
| fs:USER | `0x080E0080` | CloseArchive | `0x0012d908` | 1 | 1 |
| fs:USER | `0x084C0242` | FormatSaveData | `0x001211f0` | 1 | 0 |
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
| gsp::Gpu | `0x00160042` | AcquireRight | `0x0013f27c` | 1 | 1 |
| gsp::Gpu | `0x00170000` | ReleaseRight | `0x0013f2c0` | 1 | 0 |
| gsp::Gpu | `0x00180000` | ImportDisplayCaptureInfo | `0x0017bb6c` | 0 | 1 |
| gsp::Gpu | `0x00190000` | SaveVramSysArea | `0x001541a4` | 0 | 1 |
| gsp::Gpu | `0x001A0000` | RestoreVramSysArea | `0x001541cc` | 0 | 1 |
| gsp::Gpu | `0x001E0080` | SetInternalPriorities | `0x00114ff0` | 0 | 1 |
| hid:USER | `0x000A0000` | GetIPCHandles | `0x00114a78` | 0 | 1 |
| hid:USER | `0x00110000` | EnableAccelerometer | `0x00122a84` | 0 | 1 |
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
| ndm:u | `0x000B00C2` | GetTargetState | `0x0017ad80` | 1 | 0 |
| ndm:u | `0x00140040` | OverrideDefaultDaemons | `0x00122b88` | 1 | 0 |
| srv: | `0x00010002` | RegisterClient | `0x00108910` | 0 | 1 |
| srv: | `0x00020000` | EnableNotification | `0x00114d10` | 0 | 1 |
| srv: | `0x00050100` | GetServiceHandle | `0x0012ec2c` | 0 | 1 |
| srv: | `0x000B0000` | ReceiveNotification | `0x00122bc4` | 0 | 1 |
| srv: | `0x000C0080` | PublishToSubscriber | `0x00193954` | 4 | 0 |
| y2r:u | `0x00010040` | SetInputFormat | `0x0017b4c0` | 1 | 0 |
| y2r:u | `0x00030040` | SetOutputFormat | `0x0017b52c` | 1 | 0 |
| y2r:u | `0x00050040` | SetRotation | `0x0017b2d8` | 1 | 0 |
| y2r:u | `0x00070040` | SetBlockAlignment | `0x0017b5d4` | 1 | 0 |
| y2r:u | `0x000D0040` | SetTransferEndInterrupt | `0x0017b6c4` | 1 | 0 |
| y2r:u | `0x000F0000` | GetTransferEndEvent | `0x0017b64c` | 1 | 0 |
| y2r:u | `0x00100102` | SetSendingY | `0x0017b3cc` | 1 | 0 |
| y2r:u | `0x00110102` | SetSendingU | `0x0017b314` | 1 | 0 |
| y2r:u | `0x00120102` | SetSendingV | `0x0017b370` | 1 | 0 |
| y2r:u | `0x00180102` | SetReceiving | `0x0017b428` | 1 | 0 |
| y2r:u | `0x001A0040` | SetInputLineWidth | `0x0017b610` | 1 | 0 |
| y2r:u | `0x001C0040` | SetInputLines | `0x0017b484` | 1 | 0 |
| y2r:u | `0x00200040` | SetStandardCoefficient | `0x0017b688` | 1 | 0 |
| y2r:u | `0x00220040` | SetAlpha | `0x0017b700` | 1 | 0 |
| y2r:u | `0x00260000` | StartConversion | `0x0017b568` | 1 | 0 |
| y2r:u | `0x00270000` | StopConversion | `0x0017b4fc` | 1 | 0 |
| y2r:u | `0x00280000` | IsBusyConversion | `0x0017b598` | 1 | 0 |
| y2r:u | `0x002B0000` | DriverInitialize | `0x0012ecb8` | 1 | 0 |
| y2r:u | `0x002C0000` | DriverFinalize | `0x0012ec88` | 1 | 0 |
