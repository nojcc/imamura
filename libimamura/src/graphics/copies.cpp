#include "graphics/copies.h"

#include <algorithm>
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
constexpr unsigned kPixelSize = 4; // of a drawn picture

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

// How many bytes there are from the first to the last one, with the gaps between them
unsigned long long GetSpan(unsigned size, unsigned width, unsigned gap) {
    return static_cast<unsigned long long>(size - 1) / width * gap + size;
}

// A picture that is copied row of tiles by row of tiles
struct TileCopy {
    unsigned fromRow; // in pixels, as the others. 0 when the rows are no such picture
    unsigned toRow;
    unsigned width;
    unsigned height;
};

TileCopy FindTileCopy(const RowCopy& copy) {
    constexpr unsigned kColumnSize = kTileSide * kPixelSize; // of one pixel's column in a row of tiles
    const Picture* picture = FindPicture(copy.from);
    if (!picture) {
        return {};
    }
    const unsigned rowSize = static_cast<unsigned>(picture->form.rowWidth) * kColumnSize;
    const unsigned width = copy.fromGap == 0 ? rowSize : copy.fromWidth;
    const unsigned toWidth = copy.toGap == 0 ? width : copy.toWidth;
    if (width + copy.fromGap != rowSize || toWidth != width || width % (kTileSide * kColumnSize) != 0 ||
        copy.toGap % (kTileSide * kColumnSize) != 0 || copy.size % width != 0) {
        return {};
    }
    return {rowSize / kColumnSize, (width + copy.toGap) / kColumnSize, width / kColumnSize,
            copy.size / width * kTileSide};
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
    const unsigned fromWidth = copy.fromGap == 0 ? copy.size : copy.fromWidth;
    const unsigned toWidth = copy.toGap == 0 ? copy.size : copy.toWidth;
    if (copy.size == 0 || fromWidth == 0 || toWidth == 0) {
        return Refuse("A copy of rows", copy.from, copy.to, "it is empty");
    }
    const unsigned long long fromSpan = GetSpan(copy.size, fromWidth, copy.fromGap);
    const unsigned long long toSpan = GetSpan(copy.size, toWidth, copy.toGap);
    const unsigned char* source = GetBytes(copy.from, fromSpan);
    unsigned char* target = GetBytes(copy.to, toSpan);
    if (!source || !target) {
        return Refuse("A copy of rows", copy.from, copy.to, "it is not in the graphics memory");
    }
    const TileCopy tiles = FindTileCopy(copy);
    if (tiles.width && IsDrawn(copy.from, tiles.fromRow, tiles.width, tiles.height)) {
        return CopyDrawn(copy.from, tiles.fromRow, copy.to, tiles.toRow, tiles.width, tiles.height, false);
    }
    StorePictures({copy.from, static_cast<unsigned>(fromSpan)});
    StorePictures({copy.to, static_cast<unsigned>(toSpan)});
    unsigned done = 0;
    while (done < copy.size) {
        const unsigned part = std::min({fromWidth - done % fromWidth, toWidth - done % toWidth, copy.size - done});
        std::memmove(target + static_cast<std::size_t>(done / toWidth) * copy.toGap + done,
                     source + static_cast<std::size_t>(done / fromWidth) * copy.fromGap + done, part);
        done += part;
    }
    FlushGraphicsMemory(copy.to, static_cast<unsigned>(toSpan));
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
            std::transform(sums, sums + 4, pixel,
                           [&](unsigned sum) { return static_cast<unsigned char>(sum / (across * down)); });
            Video::EncodePixel(toForm.format, pixel, to.Find(x, transfer.isFlipped ? height - 1 - y : y));
        }
    }
    FlushGraphicsMemory(transfer.to, static_cast<unsigned>(toSize));
    return true;
}

} // namespace Imamura::Graphics
