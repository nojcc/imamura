// Changes files so that each is always whole: the old one or the new one. Paths are UTF-8.
#pragma once

#include <string>
#include <vector>

namespace Imamura::Save {

typedef std::vector<char> Bytes;

// Called before everything that touches the disk, with a word for it. When it returns false, that fails without being
// done. For the tests, which also end the program in it.
extern bool (*beforeOperation)(const char* operation);

bool ReadBytes(const std::string& path, Bytes& bytes);

// Writes a new file next to the one it is for, waits until it is on the disk and reads it back.
bool WriteTemporary(const std::string& path, const Bytes& bytes);

// Gives a file another name, in place of any file that has it. The system does this in one go.
bool Rename(const std::string& path, const std::string& newPath);

// Writes a file by way of a temporary one.
bool Replace(const std::string& path, const Bytes& bytes);

std::string GetTemporaryName(const std::string& path);

} // namespace Imamura::Save
