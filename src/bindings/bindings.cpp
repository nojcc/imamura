#include "bindings/bindings.h"

#include <iterator>

#include "imamura/commands.h"
#include "imamura/file.h"
#include "imamura/file_requests.h"
#include "imamura/input.h"
#include "imamura/os.h"
#include "imamura/record.h"
#include "imamura/sound_requests.h"
#include "imamura/system.h"
#include "imamura/video.h"

// The table and a check that the library has every provider it names.
#include "function_table.inc"

namespace Bindings {

void Install() {
    Imamura::SetFunctions(kFunctions, static_cast<int>(std::size(kFunctions)));
}

} // namespace Bindings
