// Draws the command lists that a 3DS program writes, on the graphics card.
#ifndef IMAMURA_GRAPHICS_H
#define IMAMURA_GRAPHICS_H

namespace Imamura {

// Gets the graphics card ready. It needs no window. False, with the reason on the error output, when there is none that
// the library can use, which is so everywhere but on macOS. This belongs to the thread main runs on.
bool OpenGraphics();

// Closes a window that the card draws, too.
void CloseGraphics();

// These need OpenGraphics, and only one thread may call them at a time. The addresses are those of memory.h.

// Runs a command list. False, with the reason on the error output, when a part of it can't be run or drawn. What comes
// before that part is drawn. A draw that needs something the library does not have, such as shadows, is left out.
bool RunCommandList(unsigned address, unsigned size);

// Names what the draws that were left out so far needed. Null from the number of names on.
const char* GetMissingFeature(int index);

// Fills memory with a value of 2, 3 or 4 bytes, up to the end address, which is not filled. This is how the chip clears
// the pictures it draws to; only a fill of a whole picture does that here. False when that is not in the graphics
// memory.
bool FillGraphicsMemory(unsigned address, unsigned end, unsigned value, int valueSize);

// Says that memory has changed. The library keeps textures and vertices as they were when it read them, until then. A
// texture has the pictures that were drawn or copied to its memory after that.
void FlushGraphicsMemory(unsigned address, unsigned size);

// Copies a drawn picture to another place in the graphics memory, for draws to use it as a texture. A row can have more
// pixels in memory than are copied, so that the picture becomes a part of a larger one. With isHalved, each square of
// four pixels becomes one. False when nothing of that size was drawn there or the copy does not fit.
bool CopyPicture(unsigned from, int fromRow, unsigned to, int toRow, int width, int height, bool isHalved);

// Copies memory within the graphics memory. A picture that was drawn on either side is written to the memory first.
// False, with the reason on the error output, when a part is not in the graphics memory.
bool CopyGraphicsMemory(unsigned from, unsigned to, unsigned size);

// Copies the start of every row of a picture to the same place in the rows of another one that is as wide. A row has
// width bytes that are copied and gap bytes that stay as they are, and size is all that is copied. All three have to be
// steps of 16, and none can be 0. False, with the reason on the error output, when they are not, when a part is not in
// the graphics memory or when the two overlap.
bool CopyPictureRows(unsigned from, unsigned to, unsigned width, unsigned gap, unsigned size);

// Copies a drawn picture the way it goes to a screen: turned, because the 3DS's screens lie on their side, so that its
// height becomes the width. With isHalved, each two pixels that end up above each other become one. Writes 4 bytes a
// pixel from the top left along the rows, as ShowImages takes them. False when nothing of that size was drawn there.
bool TransferPicture(unsigned address, int width, int height, bool isHalved, unsigned char* pixels);

// Shows a drawn picture of a screen's size on the top or the touch screen, the way TransferPicture and ShowImages would.
// Where the graphics card draws the window, it stays there, so the program does not wait for the drawing.
bool ShowDrawnPicture(unsigned address, int width, int height, bool isHalved, bool isTouch);

} // namespace Imamura

#endif
