// An archive for the game's code to read. The game's types clash with the system's headers, so this names none.
#pragma once

// Writes an archive that has, in this order, the types anb with no file, csab with two and zsi with one.
const unsigned char* MakeArchive();
