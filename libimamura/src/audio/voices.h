// The way from the voices to the sound output, which the library's tests read directly.
#pragma once

namespace Imamura::Sound {

// The oldest block that was made. If there is none, makes one from what plays, without the program's effects.
void TakeBlock(short* samples);

} // namespace Imamura::Sound
