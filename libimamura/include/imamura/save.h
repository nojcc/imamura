// The save data of a program, in a folder of this system. It holds a few small files.
//
// As on the 3DS, changes count only once they are committed. Until then they are in memory alone, and closing the save
// data drops them. A commit replaces a file in one go: whenever the program or the computer stops, the folder has the
// whole old file or the whole new one. The file it replaces, or deletes, stays beside it with .bak after its name.
//
// The names of the files are made of a to z, 0 to 9, "_", "-" and ".", with at most 64 characters. They do not start or
// end with a dot, or end in .bak or .tmp.
//
// The program's threads may use this. No other thread of the program runs until a function is done.
#ifndef IMAMURA_SAVE_H
#define IMAMURA_SAVE_H

namespace Imamura {

struct SaveFile;

enum SaveResult {
    kSaveDone,
    kSaveNotFormatted, // nothing has been saved in the folder yet
    kSaveNotFound,
    kSaveBadName,
    kSaveInUse,  // by another program, or it is still open
    kSaveNoRoom, // on the disk, or the file would be larger than 32 MB
    kSaveFailed, // the reason is on the error output
};

// Chooses the folder, which is made when it is missing, and keeps other programs from using it until this one ends or
// chooses another. Null for none. Files that an interrupted commit left behind are removed.
SaveResult SetSaveFolder(const char* folder);

// Gets the folder ready for save data. Files that are in it already are set aside as if they were deleted.
SaveResult FormatSaveData();

// Every OpenSaveData that succeeds needs a CloseSaveData. The last one drops the changes that were not committed.
// Files that are still open then can only be read.
SaveResult OpenSaveData();
void CloseSaveData();

// Makes the changes to all files last. After a failure, each file on the disk is either as it was or as it should be,
// and the changes that are missing can be committed again.
SaveResult CommitSaveData();

// The functions below need the save data to be open.

// With canCreate, a file that does not exist is made, and is empty.
SaveResult OpenSaveFile(const char* name, bool canCreate, SaveFile** file);
void CloseSaveFile(SaveFile* file);
SaveResult DeleteSaveFile(const char* name);

long long GetSaveFileSize(const SaveFile* file);
SaveResult SetSaveFileSize(SaveFile* file, long long size); // what is added is zeros

// Returns how many bytes it read, which is less than size only at the end of the file.
long long ReadSaveFile(const SaveFile* file, long long offset, void* buffer, long long size);

// The file grows when the bytes end after it does.
SaveResult WriteSaveFile(SaveFile* file, long long offset, const void* buffer, long long size);

} // namespace Imamura

#endif
