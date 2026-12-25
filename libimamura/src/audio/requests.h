// For the library's tests.
#pragma once

namespace Imamura::Sound {

// Makes the next block at once. With the manual clock there is no thread that does it.
void MakeNextBlock(short* samples);

} // namespace Imamura::Sound
