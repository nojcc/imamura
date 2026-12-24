// Draws on the graphics card what the command lists ask for.
#pragma once

namespace Imamura::Graphics {

// Frees everything that was made for the graphics card. Before the device goes, this has to be called.
void ForgetDrawings();

} // namespace Imamura::Graphics
