// The objects the game reaches its files through: the archive it finds by the start of a name, such as "rom:", and the
// files it opens there. mm3d-decomp declares neither yet. The game calls their functions by position, so these classes
// have the ones it calls at the positions it uses.
#pragma once

#include <string>

#include "imamura/file.h"

namespace Bindings {

// What the game's file functions return, read from the game's code
const int kNotSupported = static_cast<int>(0xE0C046F8);
const int kNoSuchPlace = static_cast<int>(0xC8804465);
const int kNoSuchFile = static_cast<int>(0xC8804470);
const int kNotAFile = static_cast<int>(0xE0C04702);

// The part of a name after the colon. The game only makes them of kind 4, which is UTF-16.
struct GamePath {
    int kind;
    const char16_t* text;
    unsigned int size; // in bytes, with the character that ends the text
};

// Stops the program. The game calls none of the functions at the positions without a name.
int StopAtUnknownFunction();

class GameFile final {
  public:
    GameFile(Imamura::File* file, std::string name);

    // Reads less than it is asked for at the end of the file.
    virtual int Read(int* count, long long offset, void* buffer, unsigned int size);
    virtual int Write(int* count, long long offset, const void* buffer, unsigned int size, bool flush);
    virtual int Unknown2() { return StopAtUnknownFunction(); }
    virtual int GetSize(long long* size);
    virtual int SetSize(long long size);
    virtual int Unknown5() { return StopAtUnknownFunction(); }
    virtual int Unknown6() { return StopAtUnknownFunction(); }
    virtual int Unknown7() { return StopAtUnknownFunction(); }
    virtual int Unknown8() { return StopAtUnknownFunction(); }
    virtual int Unknown9() { return StopAtUnknownFunction(); }
    virtual int Unknown10() { return StopAtUnknownFunction(); }
    virtual int Unknown11() { return StopAtUnknownFunction(); }
    // Closes the file and frees the object.
    virtual void Close();

  private:
    ~GameFile();

    Imamura::File* file;
    std::string name;
};

class GameArchive final {
  public:
    explicit GameArchive(std::string place);

    // The game says in mode whether it wants to read or write, which makes no difference to its own files.
    virtual int OpenFile(GameFile** file, const GamePath* path, unsigned int mode);
    virtual int Unknown1() { return StopAtUnknownFunction(); }
    virtual int DeleteFile(const GamePath* path);

  private:
    std::string place;
};

// The archive of a place libimamura has a folder for, or null. It exists until the program ends.
GameArchive* GetArchive(const std::string& place);

// The place in a name such as "rom:" or at the start of a path. Empty when there is none.
std::string GetPlace(const char* name);
std::string GetPlace(const char16_t* path);

} // namespace Bindings
