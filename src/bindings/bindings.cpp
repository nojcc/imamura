#include "bindings/bindings.h"

#include <iterator>

#include "imamura/file.h"
#include "imamura/graphics.h"
#include "imamura/input.h"
#include "imamura/keyboard.h"
#include "imamura/memory.h"
#include "imamura/os.h"
#include "imamura/record.h"
#include "imamura/save.h"
#include "imamura/system.h"
#include "imamura/video.h"
#include "imamura/voices.h"

// The table and a check that the library has every provider it names.
#include "function_table.inc"

namespace Bindings {

void Install() {
    Imamura::SetFunctions(kFunctions, static_cast<int>(std::size(kFunctions)));
}

} // namespace Bindings
