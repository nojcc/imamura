// A folder with files for the game's code to read. The game's types clash with the system's headers, so this names
// none.
#pragma once

const int kLongSize = 70000;

// Makes a folder of that name anew and gives it to the library as "rom". It has two files: scenes/short.zsi, with the
// text "short", and long.bin, of kLongSize bytes, where each is GetLongByte of its position.
void MakeFiles(const char* name);
char GetLongByte(int position);

// Cuts long.bin off after its first byte.
void CutLongFile();
