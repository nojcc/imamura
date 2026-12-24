// The 3DS's graphics chip.
#ifndef IMAMURA_GRAPHICS_H
#define IMAMURA_GRAPHICS_H

namespace Imamura {

// Gets the graphics card ready. It needs no window. False, with the reason on the error output, when there is none that
// the library can use, which is so everywhere but on macOS. This belongs to the thread main runs on.
bool OpenGraphics();
void CloseGraphics();

} // namespace Imamura

#endif
