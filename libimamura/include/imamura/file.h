// Files a program finds by the 3DS's names. What comes before the colon is a place, which stands for a folder here:
// when the folder of "rom" is /games/romfs, "rom:/scenes/a.zsi" is /games/romfs/scenes/a.zsi.
//
// Upper and lower case differ in these names on every system, as they do on the 3DS. The files can only be read.
#ifndef IMAMURA_FILE_H
#define IMAMURA_FILE_H

namespace Imamura {

struct File;

// Gives a place a folder, instead of the one it had. What is in the folder is listed now, so a file added later is not
// found. False, with nothing changed, when the folder cannot be read or the place has no name, or one with a colon or
// slash in it.
bool MountFolder(const char* place, const char* folder);

// Files that are open stay open.
void UnmountFolder(const char* place);

bool IsMounted(const char* place);

enum OpenResult { kOpened, kNotMounted, kNotFound, kIsFolder };

// Opens a file. Its name has a slash after the colon and between its parts, where several in a row count as one. "."
// and ".." mean nothing, so no name leads out of the folder.
OpenResult OpenFile(const char* name, File** file);

void CloseFile(File* file);

long long GetFileSize(const File* file);

// Reads from an offset and returns how many bytes it read, which is less than size only at the end of the file. Returns
// -1 when the file cannot be read any more. No other thread of the program runs until it is done.
long long ReadFile(File* file, long long offset, void* buffer, long long size);

} // namespace Imamura

#endif
