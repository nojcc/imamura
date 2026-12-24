// Reads the files of a 3DS game from an image of its cartridge (.3ds, .cci) or of the game's part of one (.cxi). The
// image has to be decrypted. It is only read, never changed.
#ifndef IMAMURA_IMAGE_H
#define IMAMURA_IMAGE_H

#include "imamura/sha256.h"

namespace Imamura {

struct Image;

struct ImageInfo {
    unsigned long long titleId;
    char productCode[17];
    // Of the executable as it is stored. OpenImage compares it with the one the image gives.
    unsigned char codeHash[kSha256Size];
};

// Null, with the reason in error, when the file is not such an image or its tables make no sense.
Image* OpenImage(const char* path, const char** error);
void CloseImage(Image* image);

void GetImageInfo(const Image* image, ImageInfo* info);

// The files, sorted by path. A path is UTF-8, starts with a slash and is safe to use below a folder: it has no part that
// leads out of it, and no two differ only in the case of A to Z.
int GetImageFileCount(const Image* image);
const char* GetImageFilePath(const Image* image, int index);
unsigned long long GetImageFileSize(const Image* image, int index);

// False when the range is not inside the file or cannot be read. One thread at a time may read from an image.
bool ReadImageFile(Image* image, int index, unsigned long long offset, void* buffer, unsigned long long size);

} // namespace Imamura

#endif
