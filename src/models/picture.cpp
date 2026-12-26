#include "models/picture.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

#include "imamura/graphics.h"
#include "imamura/video.h"

namespace Models {
namespace {

using namespace Imamura;

constexpr const char* kShaderPath = "shaders/GzwShader.shbin";

// Where things are in the graphics memory
constexpr unsigned kList = kMainMemory;
constexpr unsigned kListSize = 0x800000;
constexpr unsigned kFiles = kMainMemory + kListSize;
constexpr unsigned kFileAlignment = 0x80;

constexpr unsigned kFarthestDepth = 0x00FFFFFF;

} // namespace

bool ReadFile(const std::filesystem::path& path, std::string& data) {
    std::ifstream file(path, std::ios::binary);
    data.assign(std::istreambuf_iterator<char>(file), {});
    return !data.empty();
}

Picture::Picture() : next(kFiles), pixels(kTopWidth * kTopHeight * 4) {}

std::string Picture::Load(const std::filesystem::path& files) {
    next = kFiles;
    return ReadFile(files / kShaderPath, shaders) ? "" : std::string(kShaderPath) + " can't be read";
}

unsigned Picture::AddFile(std::string_view data) {
    const unsigned size = static_cast<unsigned>(data.size());
    if (!GetGraphicsMemory(next, size)) {
        return 0;
    }
    const unsigned address = next;
    Change(address, data);
    next += (size + kFileAlignment - 1) / kFileAlignment * kFileAlignment;
    return address;
}

void Picture::Change(unsigned address, std::string_view data) {
    const unsigned size = static_cast<unsigned>(data.size());
    std::memcpy(GetGraphicsMemory(address, size), data.data(), size);
    FlushGraphicsMemory(address, size);
}

bool Picture::Draw(std::span<const PlacedModel> models, const Camera& camera, const Surroundings& surroundings,
                   unsigned background, const Backdrop& backdrop) {
    CommandWriter writer(kList, kListSize);
    if (!WriteModels(writer, models, shaders, camera, surroundings, backdrop)) {
        std::fprintf(stderr, "%s has no vertex program.\n", kShaderPath);
        return false;
    }
    const unsigned size = writer.Finish();
    if (size == 0) {
        std::fprintf(stderr, "The command list is too long.\n");
        return false;
    }
    areOld = true;
    return FillGraphicsMemory(kColorAddress, kColorAddress + kPictureSize, background, 4) &&
           FillGraphicsMemory(kDepthAddress, kDepthAddress + kPictureSize, kFarthestDepth, 4) &&
           RunCommandList(kList, size);
}

bool Picture::Show() const {
    return ShowDrawnPicture(kColorAddress, kPictureWidth, kPictureHeight, true, false);
}

const std::vector<unsigned char>& Picture::GetPixels() const {
    if (areOld) {
        areOld = !TransferPicture(kColorAddress, kPictureWidth, kPictureHeight, true, pixels.data());
    }
    return pixels;
}

} // namespace Models
