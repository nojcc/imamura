// Joins the game to libimamura: which library function provides each 3DS function the game calls. The library itself
// knows nothing of the game.
#pragma once

namespace Bindings {

// Gives libimamura the functions the game calls, so that stand-ins are recorded by name.
void Install();

} // namespace Bindings
