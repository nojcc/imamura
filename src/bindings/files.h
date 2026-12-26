// The objects the game reaches its files through: the archive it finds by the start of a name, such as "rom:", and the
// files it opens there. mm3d-decomp declares neither yet. The game calls their functions by position, so these classes
// have the ones it calls at the positions it uses.
#pragma once

#include <string>

namespace Bindings {

// What the game's file functions return, read from the game's code
const int kNotSupported = static_cast<int>(0xE0C046F8);
const int kNoSuchPlace = static_cast<int>(0xC8804465);
const int kNoSuchFile = static_cast<int>(0xC8804470);
const int kNoFile = static_cast<int>(0xE0E046BC); // the file is not open
const int kNotAFile = static_cast<int>(0xE0C04702);
const int kAlreadyMounted = static_cast<int>(0xC92044E7);
// The number at 0x12D644, which the game returns at 0x12D2C4 for an archive that is too short. It formats after it.
const int kNotFormatted = static_cast<int>(0xC8A04554);

// Chosen here. It stands for every failure the game stops after, and is not one of the 3DS's.
const int kFailed = -1;

// The part of a name after the colon. The game only makes them of kind 4, which is UTF-16.
struct GamePath {
    int kind;
    const char16_t* text;
    unsigned int size; // in bytes, with the character that ends the text
};

// Stops the program. The game calls none of the functions at the positions without a name.
int StopAtUnknownFunction();

class GameFile {
  public:
    // Reads less than it is asked for at the end of the file.
    virtual int Read(int* count, long long offset, void* buffer, unsigned int size) = 0;
    virtual int Write(int* count, long long offset, const void* buffer, unsigned int size, bool flush) = 0;
    virtual int Unknown2() { return StopAtUnknownFunction(); }
    virtual int GetSize(long long* size) = 0;
    virtual int SetSize(long long size) = 0;
    virtual int Unknown5() { return StopAtUnknownFunction(); }
    virtual int Unknown6() { return StopAtUnknownFunction(); }
    virtual int Unknown7() { return StopAtUnknownFunction(); }
    virtual int Unknown8() { return StopAtUnknownFunction(); }
    virtual int Unknown9() { return StopAtUnknownFunction(); }
    virtual int Unknown10() { return StopAtUnknownFunction(); }
    virtual int Unknown11() { return StopAtUnknownFunction(); }
    // Closes the file and frees the object.
    virtual void Close() = 0;

  protected:
    ~GameFile() = default;
};

// How the game opens a file: any of these together
enum FileMode { kRead = 1, kWrite = 2, kCreate = 4 };

class GameArchive {
  public:
    virtual int OpenFile(GameFile** file, const GamePath* path, unsigned int mode) = 0;
    virtual int Unknown1() { return StopAtUnknownFunction(); }
    virtual int DeleteFile(const GamePath* path) = 0;

  protected:
    ~GameArchive() = default;
};

// The archive of a place, or null: the save data's, or one of a place libimamura has a folder for, whose files can only
// be read. It exists until the program ends.
GameArchive* GetArchive(const std::string& place);

// The save data. The game formats it when mounting it fails with one of the descriptions 340 to 399, treats a missing
// file as ordinary, and stops after most other failures.
int FormatSave();
int MountSave(const std::string& place); // gives it a place, such as "data"
int Commit(const std::string& place);    // makes the changes last

int Unmount(const std::string& place);

// The place in a name such as "rom:" or at the start of a path. Empty when there is none.
std::string GetPlace(const char* name);
std::string GetPlace(const char16_t* path);

} // namespace Bindings
