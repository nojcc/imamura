// Compiles libimamura's headers after the decompilation's own types, as the code that joins the two has to.
#include "types.h"

#include "imamura/audio.h"
#include "imamura/graphics_queues.h"
#include "imamura/graphics_requests.h"
#include "imamura/image.h"
#include "imamura/input.h"
#include "imamura/keyboard.h"
#include "imamura/memory.h"
#include "imamura/os.h"
#include "imamura/record.h"
#include "imamura/sound_memory.h"
#include "imamura/storage.h"
#include "imamura/texture.h"
#include "imamura/time.h"
#include "imamura/video.h"

int main() {
    return sizeof(u32) == 4 && sizeof(Imamura::Ticks) == 8 ? 0 : 1;
}
