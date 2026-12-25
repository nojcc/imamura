#include "models/viewer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>

#include "assets/archive.h"
#include "assets/bytes.h"
#include "imamura/graphics.h"
#include "imamura/input.h"
#include "imamura/video.h"

namespace Models {
namespace {

using namespace Imamura;

constexpr const char* kShaderPath = "shaders/GzwShader.shbin";

// Where things are in the graphics memory
constexpr unsigned kList = kMainMemory;
constexpr unsigned kListSize = 0x100000;
constexpr unsigned kModel = kMainMemory + kListSize;

constexpr unsigned kBackground = 0x3A4256FF; // red in the highest byte
constexpr unsigned kFarthestDepth = 0x00FFFFFF;

constexpr float kSpeed = 0.03f; // how far a frame turns the model with the Circle Pad pushed all the way
constexpr float kZoomSpeed = 1.02f;
constexpr float kDistance = 4; // of the camera, in radii of the model
constexpr float kMargin = 1.1f;

bool ReadFile(const std::filesystem::path& path, std::string& data) {
    std::ifstream file(path, std::ios::binary);
    data.assign(std::istreambuf_iterator<char>(file), {});
    return file.good() || (file.eof() && !data.empty());
}

} // namespace

std::string Viewer::Load(const std::filesystem::path& files, const std::string& file, const std::string& name) {
    names.clear();
    std::string data;
    if (!ReadFile(files / kShaderPath, shaders)) {
        return std::string(kShaderPath) + " can't be read";
    }
    if (!ReadFile(files / file, data)) {
        return file + " can't be read";
    }
    Assets::Archive archive;
    if (data.starts_with("cmb ")) {
        archive.files.push_back({"", file, data});
    } else if (const std::string error = Assets::ReadArchive(data, archive); !error.empty()) {
        return file + ": " + error;
    }
    const Assets::Archive::File* found = nullptr;
    for (const Assets::Archive::File& member : archive.files) {
        if (!member.data.starts_with("cmb ")) {
            continue;
        }
        Assets::Model next;
        if (const std::string error = Assets::ReadModel(member.data, next); !error.empty()) {
            return member.path + ": " + error;
        }
        names.push_back(next.name);
        if (!found && (name.empty() || next.name == name)) {
            found = &member;
            model = std::move(next);
        }
    }
    if (!found) {
        return file + (name.empty() ? " has no models" : " has no model with the name " + name);
    }
    if (const std::string missing = GetMissing(model); !missing.empty()) {
        return "the model needs " + missing + ", which this program does not have";
    }

    const unsigned size = static_cast<unsigned>(found->data.size());
    void* memory = GetGraphicsMemory(kModel, size);
    if (!memory) {
        return "the model is too large";
    }
    std::memcpy(memory, found->data.data(), size);
    FlushGraphicsMemory(kModel, size);
    FindSize(found->data);
    pixels.resize(kTopWidth * kTopHeight * 4);
    if (!Draw()) {
        return "the model can't be drawn";
    }
    return "";
}

void Viewer::FindSize(std::string_view data) {
    const std::vector<Matrix> bones = GetBones(model);
    float lowest[3] = {INFINITY, INFINITY, INFINITY};
    float highest[3] = {-INFINITY, -INFINITY, -INFINITY};
    for (const Assets::Model::Mesh& mesh : model.meshes) {
        const Assets::Model::Shape& shape = model.shapes[mesh.shape];
        const Assets::Model::Attribute& positions = shape.attributes[Assets::Model::kPosition];
        for (const Assets::Model::Part& part : shape.parts) {
            // Positions are floats in all of the game's models. Others do not count.
            const unsigned count = positions.isConstant || positions.type != 3 ? 0 : part.vertexCount;
            for (unsigned i = 0; i < count; i++) {
                float position[3];
                std::memcpy(position, &data[positions.offset + i * sizeof(position)], sizeof(position));
                const auto& rows = bones[part.bones[0]].rows;
                for (int j = 0; j < 3; j++) {
                    const float moved = (rows[j][0] * position[0] + rows[j][1] * position[1] +
                                         rows[j][2] * position[2]) * positions.scale + rows[j][3];
                    lowest[j] = std::min(lowest[j], moved);
                    highest[j] = std::max(highest[j], moved);
                }
            }
        }
    }
    float sizes[3];
    for (int i = 0; i < 3; i++) {
        sizes[i] = highest[i] - lowest[i];
        center[i] = (lowest[i] + highest[i]) / 2;
    }
    radius = std::hypot(sizes[0], sizes[1], sizes[2]) / 2;
    if (!std::isfinite(radius) || radius <= 0) { // there is nothing to see
        std::ranges::fill(center, 0.f);
        radius = height = 1;
        return;
    }
    // The front is nearer than the center, so it looks larger.
    const float front = 1 - sizes[2] / 2 / (radius * kDistance);
    height = std::max(sizes[1], sizes[0] * kTopHeight / kTopWidth) * kMargin / front;
    height = std::max(height, radius / 100);
}

void Viewer::ReadInput() {
    PadState pad;
    ReadPad(&pad);
    if (pad.pressed & kPadStart) {
        turnRight = turnUp = 0;
        zoom = 1;
    }
    if (pad.pressed & kPadA) {
        hasFog = !hasFog;
    }
    turnRight = std::remainder(turnRight + kSpeed * static_cast<float>(pad.x) / kCirclePadRange, 2 * 3.14159265f);
    turnUp = std::clamp(turnUp + kSpeed * static_cast<float>(pad.y) / kCirclePadRange, -1.5f, 1.5f);
    if (pad.held & kPadX) {
        zoom *= kZoomSpeed;
    }
    if (pad.held & kPadY) {
        zoom /= kZoomSpeed;
    }
    zoom = std::clamp(zoom, 0.5f, 3.f);
}

Camera Viewer::GetCamera() const {
    // Zooming narrows the view instead of going nearer, so the camera never gets into the model.
    const float distance = radius * kDistance;
    Camera camera;
    camera.view = Move(0, 0, -distance) * TurnUp(turnUp) * TurnRight(turnRight) *
                  Move(-center[0], -center[1], -center[2]);
    camera.height = height / distance / zoom;
    camera.nearest = distance - radius * kMargin;
    camera.farthest = distance + radius * kMargin;
    return camera;
}

// The game's models are lit by the scene they are in. Here there is a white light from the upper left, half as bright on
// the sides it does not reach, and a fog that starts where the model does.
Surroundings Viewer::GetSurroundings() const {
    const float distance = radius * kDistance;
    Surroundings surroundings{};
    surroundings.lights = {{{-0.4f, 0.6f, 0.7f}, {0, 0, 0}, {160, 160, 160}, {255, 255, 255}}};
    std::ranges::fill(surroundings.ambient, 128);
    surroundings.hasFog = hasFog;
    for (int i = 0; i < 3; i++) {
        surroundings.fogColor[i] = kBackground >> (24 - 8 * i) & 0xFF;
    }
    surroundings.fogNearest = distance - radius;
    surroundings.fogFarthest = distance + radius;
    return surroundings;
}

bool Viewer::Draw() {
    CommandWriter writer(kList, kListSize);
    const PlacedModel placed{&model, kModel, {}};
    if (!WriteModels(writer, {&placed, 1}, shaders, GetCamera(), GetSurroundings())) {
        return false;
    }
    const unsigned size = writer.Finish();
    if (size == 0) {
        std::fprintf(stderr, "The command list is too long.\n");
        return false;
    }
    if (!FillGraphicsMemory(kColorAddress, kColorAddress + kPictureSize, kBackground, 4) ||
        !FillGraphicsMemory(kDepthAddress, kDepthAddress + kPictureSize, kFarthestDepth, 4) ||
        !RunCommandList(kList, size)) {
        return false;
    }
    if (const char* missing = GetMissingFeature(0)) {
        std::fprintf(stderr, "A part of the model needs %s, which the library does not have.\n", missing);
        return false;
    }
    return TransferPicture(kColorAddress, kPictureWidth, kPictureHeight, true, pixels.data());
}

bool Viewer::RunFrame() {
    ReadInput();
    if (!Draw()) {
        return false;
    }
    ShowImages(pixels.data(), nullptr);
    return true;
}

} // namespace Models
