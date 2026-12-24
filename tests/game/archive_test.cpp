// The game's functions that return a file of an archive, on an archive src/assets wrote. The function that fills in the
// ZARInfo is not matched, so the test does what it does for the types used here.
#include "global.h"

#include "archive_host.h"
#include "host.h"

extern "C" {
void* FUN_0022dd3c(ZARInfo* zarInfo, s32 index);
CollisionHeader* FUN_0060a6f8(void* object, s32 index);
struct CmabResource* FUN_001f269c(ZARInfo* zarInfo, s32 index);
}

static u32 ReadWord(const u8* at) {
    return *reinterpret_cast<const u32*>(at);
}

static bool IsText(const void* data, const char* text) {
    const char* bytes = static_cast<const char*>(data);
    while (*text != '\0') {
        if (*bytes++ != *text++) {
            return false;
        }
    }
    return true;
}

int main() {
    u8* archive = const_cast<u8*>(MakeArchive());
    ZARInfo info = {};
    info.buf = archive;
    info.fileTypes = reinterpret_cast<ZARFileTypeEntry*>(archive + ReadWord(archive + 0x0C));
    info.fileOffsets = reinterpret_cast<u32*>(archive + ReadWord(archive + 0x14));
    for (s32& type : info.filetypeMap) {
        type = -1;
    }
    void* animations[2];
    CollisionHeader* collision[1];
    info.unk_64 = animations;
    info.colHeaders = collision;
    const int typeCount = ReadWord(archive + 0x08) & 0xFFFF;
    CHECK(typeCount == 3);
    for (int i = 0; i < typeCount; i++) {
        const ZARFileTypeEntry& type = info.fileTypes[i];
        const char* name = reinterpret_cast<char*>(archive + type.typeNameOffset);
        const u32* files = reinterpret_cast<u32*>(archive + type.filesListOffset);
        if (IsText(name, "csab")) {
            info.filetypeMap[1] = i;
            for (u32 j = 0; j < type.numFiles; j++) {
                animations[j] = archive + info.fileOffsets[files[j]];
            }
        } else if (IsText(name, "zsi")) {
            info.filetypeMap[5] = i;
            collision[0] = reinterpret_cast<CollisionHeader*>(archive + info.fileOffsets[files[0]]);
        }
    }

    CHECK(IsText(FUN_0022dd3c(&info, 0), "walk") && IsText(FUN_0022dd3c(&info, 1), "run"));
    CHECK(FUN_0022dd3c(&info, 2) == NULL);
    CHECK(IsText(FUN_0060a6f8(&info, 0), "floor") && FUN_0060a6f8(&info, 1) == NULL);
    CHECK(FUN_001f269c(&info, 0) == NULL); // a type the archive does not have
    return 0;
}
