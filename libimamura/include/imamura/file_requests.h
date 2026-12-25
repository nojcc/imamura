// The requests a 3DS program sends to the file service for its save data. The names and the arguments are libctru's,
// except that a path is passed as its kind, its address and its size. imamura/save.h does the work, and needs a folder
// first.
//
// Each returns the 3DS's result: 0 for success, or a number with the highest bit set. Only the save data archive is
// here. A program that asks for another one is told that there is none.
#ifndef IMAMURA_FILE_REQUESTS_H
#define IMAMURA_FILE_REQUESTS_H

#include "imamura/os.h"

namespace Imamura {

enum ArchiveId { kSaveDataArchive = 4 };

enum PathKind { kEmptyPath = 1, kBinaryPath = 2, kAsciiPath = 3, kUtf16Path = 4 };

enum OpenFlags { kOpenToRead = 1, kOpenToWrite = 2, kOpenToCreate = 4 };

enum ArchiveAction { kCommitSaveData = 0 };

// An archive that was never formatted gives 0xC8A04554, which tells the program to format it.
int FSUSER_OpenArchive(unsigned long long* archive, unsigned int id, int pathKind, const void* path,
                       unsigned int pathSize);

// Drops the changes that were not committed, once every archive is closed.
int FSUSER_CloseArchive(unsigned long long archive);

// The sizes the program asks for are not needed: the folder takes any number of files.
int FSUSER_FormatSaveData(unsigned int id, int pathKind, const void* path, unsigned int pathSize, unsigned int blocks,
                          unsigned int directories, unsigned int files, unsigned int directoryBuckets,
                          unsigned int fileBuckets, bool duplicateData);

// A path is a slash and a name. FSFILE_Close closes the file, and CloseHandle its handle.
int FSUSER_OpenFile(Handle* file, unsigned long long archive, int pathKind, const void* path, unsigned int pathSize,
                    unsigned int flags, unsigned int attributes);
int FSUSER_DeleteFile(unsigned long long archive, int pathKind, const void* path, unsigned int pathSize);

// kCommitSaveData is the only action there is.
int FSUSER_ControlArchive(unsigned long long archive, int action, const void* input, unsigned int inputSize,
                          void* output, unsigned int outputSize);

int FSFILE_Read(Handle file, unsigned int* bytesRead, unsigned long long offset, void* buffer, unsigned int size);

// The flags ask for the bytes to be on the disk when it returns. They are not until the program commits.
int FSFILE_Write(Handle file, unsigned int* bytesWritten, unsigned long long offset, const void* buffer,
                 unsigned int size, unsigned int flags);
int FSFILE_GetSize(Handle file, unsigned long long* size);
int FSFILE_SetSize(Handle file, unsigned long long size);
int FSFILE_Close(Handle file);

} // namespace Imamura

#endif
