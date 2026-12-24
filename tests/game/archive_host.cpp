#include "archive_host.h"

#include <string>

#include "assets/archive.h"

const unsigned char* MakeArchive() {
    Assets::Archive archive;
    archive.types = {{"anb", {}}, {"csab", {2, 0}}, {"zsi", {1}}};
    archive.files = {{"run", "run.csab", "run"}, {"floor", "floor.zsi", "floor"}, {"walk", "walk.csab", "walk"}};
    static std::string data;
    data = Assets::WriteArchive(archive);
    return reinterpret_cast<const unsigned char*>(data.data());
}
