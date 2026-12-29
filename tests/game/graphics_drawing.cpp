#include "graphics_drawing.h"

#include "drawing.h"

static const Pixel kColors[] = {{255, 0, 0, 255}, {0, 255, 0, 255}, {0, 0, 255, 255}};
// Behind everything the game's code gets in the test
static const unsigned kLists = kMainMemory + 0x4000000;
static const unsigned kListSize = 0x10000;

void OpenCard() {
    OpenDevice();
}

void CloseCard() {
    CloseGraphics();
}

ColorList MakeColorList(int color) {
    const unsigned address = kLists + static_cast<unsigned>(color) * 2 * kListSize;
    CommandWriter writer(address, kListSize);
    SetDefaults(writer);
    writer.Write(kDepthTest, 0xF << 8);
    LoadPlainProgram(writer);
    AddDraw(writer, Cover(kColors[color]), address + kListSize);
    return {address, writer.Finish()};
}

void ClearPicture() {
    Fill();
}

bool HasColor(int color) {
    const Pixel expected = kColors[color];
    unsigned char pixels[kSize * kSize * 4];
    if (!TransferPicture(kColor, kSize, kSize, false, pixels)) {
        return false;
    }
    for (int i = 0; i < kSize * kSize; i++) {
        const unsigned char* pixel = &pixels[i * 4];
        if (pixel[0] != expected.red || pixel[1] != expected.green || pixel[2] != expected.blue) {
            return false;
        }
    }
    return true;
}
