#include "graphics/copies.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <iterator>

#include "graphics/pictures.h"
#include "imamura/graphics.h"
#include "imamura/memory.h"
#include "imamura/video.h"
#include "video/texture.h"

namespace Imamura::Graphics {
namespace {

constexpr unsigned kTileSide = 8;
constexpr unsigned kRowStep = 16; // what the widths and gaps of rows are counted in

unsigned char* GetBytes(unsigned address, unsigned long long size) {
    return static_cast<unsigned char*>(
        size <= kMainMemorySize ? GetGraphicsMemory(address, static_cast<unsigned>(size)) : nullptr);
}

bool Refuse(const char* what, unsigned from, unsigned to, const char* reason) {
    std::fprintf(stderr, "%s from 0x%08X to 0x%08X could not be made: %s\n", what, from, to, reason);
    return false;
}

// Whether what was drawn at an address is newer than the memory, and at least as large
bool IsDrawn(unsigned address, unsigned rowWidth, unsigned width, unsigned height) {
    const Picture* picture = FindPicture(address);
    return picture && picture->isNewer && !picture->form.isDepth &&
           static_cast<unsigned>(picture->form.rowWidth) == rowWidth &&
           static_cast<unsigned>(picture->form.width) >= width && static_cast<unsigned>(picture->form.height) >= height;
}

bool CopyDrawn(unsigned from, unsigned fromRow, unsigned to, unsigned toRow, unsigned width, unsigned height,
               bool isHalved) {
    return CopyPicture(from, static_cast<int>(fromRow), to, static_cast<int>(toRow), static_cast<int>(width),
                       static_cast<int>(height), isHalved);
}

struct Side {
    unsigned char* memory;
    unsigned width;
    PixelForm form;
    bool isTiled;

    unsigned char* Find(unsigned x, unsigned y) const {
        const unsigned tile = y / kTileSide * kTileSide * width + x / kTileSide * kTileSide * kTileSide;
        const unsigned index = isTiled ? tile + Video::FindTilePixel(x % kTileSide, y % kTileSide) : y * width + x;
        return memory + static_cast<std::size_t>(index) * form.size;
    }
};

} // namespace

PixelForm GetPixelForm(unsigned number) {
    constexpr PixelForm kForms[] = {{kRgba8, 4}, {kRgb8, 3}, {kRgb565, 2}, {kRgba5551, 2}, {kRgba4, 2}};
    return number < std::size(kForms) ? kForms[number] : PixelForm{};
}

// Where a copy goes, there can be a picture that it covers only in part. So that is written to the memory too, because
// the memory is what counts afterwards.
bool CopyMemory(unsigned from, unsigned to, unsigned size) {
    const unsigned char* source = GetBytes(from, size);
    unsigned char* target = GetBytes(to, size);
    if (!source || !target) {
        return Refuse("A copy", from, to, "it is not in the graphics memory");
    }
    StorePictures({from, size});
    StorePictures({to, size});
    std::memmove(target, source, size);
    FlushGraphicsMemory(to, size);
    return true;
}

bool CopyRows(const RowCopy& copy) {
    const auto refuse = [&](const char* reason) {
        return Refuse("A copy of rows", copy.from, copy.to, reason);
    };
    for (const unsigned number : {copy.width, copy.gap, copy.size}) {
        if (number == 0 || number % kRowStep != 0) {
            return refuse("a width, a gap or the size is not a number of steps");
        }
    }
    if (copy.size % copy.width != 0) {
        return refuse("the last row is not whole");
    }
    const unsigned rowCount = copy.size / copy.width;
    const std::uint64_t rowSize = std::uint64_t{copy.width} + copy.gap;
    const std::uint64_t reach = rowCount * rowSize - copy.gap; // the last gap does not count
    const unsigned char* source = GetBytes(copy.from, reach);
    unsigned char* target = GetBytes(copy.to, reach);
    if (!source || !target) {
        return refuse("it is not in the graphics memory");
    }
    if (std::max(copy.from, copy.to) - std::min(copy.from, copy.to) < reach) {
        return refuse("it would change what it reads");
    }

    // Rows of tiles of a drawn picture can stay on the graphics card.
    if (const Picture* picture = FindPicture(copy.from)) {
        const unsigned tileSize = kTileSide * kTileSide * picture->form.bytesPerPixel;
        if (copy.width % tileSize == 0 && copy.gap % tileSize == 0) {
            const unsigned width = copy.width / tileSize * kTileSide;
            const unsigned rowWidth = static_cast<unsigned>(rowSize / tileSize) * kTileSide;
            const unsigned height = rowCount * kTileSide;
            if (IsDrawn(copy.from, rowWidth, width, height)) {
                return CopyDrawn(copy.from, rowWidth, copy.to, rowWidth, width, height, false);
            }
        }
    }

    const auto size = static_cast<unsigned>(reach);
    StorePictures({copy.from, size});
    StorePictures({copy.to, size});
    for (unsigned row = 0; row < rowCount; row++) {
        std::memcpy(target + row * rowSize, source + row * rowSize, copy.width);
    }
    FlushGraphicsMemory(copy.to, size);
    return true;
}

bool TransferMemory(const Transfer& transfer) {
    const PixelForm fromForm = GetPixelForm(transfer.fromForm);
    const PixelForm toForm = GetPixelForm(transfer.toForm);
    const unsigned across = transfer.scaling == kNotScaled ? 1 : 2;
    const unsigned down = transfer.scaling == kHalfSize ? 2 : 1;
    const unsigned width = transfer.toWidth / across;
    const unsigned height = transfer.toHeight / down;
    const auto refuse = [&](const char* reason) {
        return Refuse("A transfer", transfer.from, transfer.to, reason);
    };
    if (fromForm.size == 0 || toForm.size == 0 || transfer.scaling > kHalfSize) {
        return refuse("there is no such format");
    }
    if (width == 0 || height == 0 || transfer.toWidth > transfer.fromWidth ||
        transfer.toHeight > transfer.fromHeight) {
        return refuse("the sizes do not fit");
    }
    if ((transfer.isFromTiled && (transfer.fromWidth % kTileSide != 0 || transfer.fromHeight % kTileSide != 0)) ||
        (transfer.isToTiled && (width % kTileSide != 0 || height % kTileSide != 0))) {
        return refuse("a tile is cut");
    }
    if (transfer.scaling != kNotScaled && !transfer.isFromTiled) {
        return refuse("only tiles can be scaled");
    }
    const unsigned long long fromSize =
        static_cast<unsigned long long>(transfer.fromWidth) * transfer.fromHeight * fromForm.size;
    const unsigned long long toSize = static_cast<unsigned long long>(width) * height * toForm.size;
    const Side from{GetBytes(transfer.from, fromSize), transfer.fromWidth, fromForm, transfer.isFromTiled};
    const Side to{GetBytes(transfer.to, toSize), width, toForm, transfer.isToTiled};
    if (!from.memory || !to.memory) {
        return refuse("it is not in the graphics memory");
    }
    if (transfer.isFromTiled && transfer.isToTiled && !transfer.isFlipped && fromForm.format == kRgba8 &&
        toForm.format == kRgba8 && transfer.scaling != kHalfWidth &&
        IsDrawn(transfer.from, transfer.fromWidth, transfer.toWidth, transfer.toHeight)) {
        return CopyDrawn(transfer.from, transfer.fromWidth, transfer.to, width, transfer.toWidth, transfer.toHeight,
                         transfer.scaling == kHalfSize);
    }
    // A whole picture for a screen, which is what most transfers are for
    const bool isForScreen = height == kTopWidth || height == kTouchWidth;
    if (transfer.isFromTiled && !transfer.isToTiled && !transfer.isFlipped && fromForm.format == kRgba8 &&
        (toForm.format == kRgba8 || toForm.format == kRgb8) && transfer.scaling != kHalfSize && isForScreen &&
        width == kTopHeight && IsDrawn(transfer.from, transfer.fromWidth, transfer.toWidth, transfer.toHeight) &&
        FinishPicture(transfer.from, transfer.to,
                      {static_cast<int>(height), static_cast<int>(width), transfer.toForm}, across == 2)) {
        return true;
    }
    StorePictures({transfer.from, static_cast<unsigned>(fromSize)});
    StorePictures({transfer.to, static_cast<unsigned>(toSize)});
    for (unsigned y = 0; y < height; y++) {
        for (unsigned x = 0; x < width; x++) {
            unsigned sums[4] = {};
            for (unsigned i = 0; i < across * down; i++) {
                unsigned char pixel[4];
                Video::DecodePixel(fromForm.format, from.Find(x * across + i % 2, y * down + i / 2), pixel);
                std::transform(sums, sums + 4, pixel, sums, std::plus<>());
            }
            unsigned char pixel[4];
            // Rounded down, as on the graphics card. That, and that the picture gets smaller before it is turned
            // over, was chosen.
            std::transform(sums, sums + 4, pixel,
                           [&](unsigned sum) { return static_cast<unsigned char>(sum / (across * down)); });
            Video::EncodePixel(toForm.format, pixel, to.Find(x, transfer.isFlipped ? height - 1 - y : y));
        }
    }
    FlushGraphicsMemory(transfer.to, static_cast<unsigned>(toSize));
    return true;
}

} // namespace Imamura::Graphics

namespace Imamura {

bool CopyGraphicsMemory(unsigned from, unsigned to, unsigned size) {
    return Graphics::CopyMemory(from, to, size);
}

bool CopyPictureRows(unsigned from, unsigned to, unsigned width, unsigned gap, unsigned size) {
    return Graphics::CopyRows({from, to, width, gap, size});
}

} // namespace Imamura
