#include "scenes/moon.h"

#include <algorithm>
#include <cmath>

#include "assets/archive.h"
#include "scenes/light.h"

namespace Scenes {
namespace {

using Actor = Assets::Scene::Actor;

constexpr float kPi = 3.14159265f;

constexpr int kNumber = 276; // of the actor

// What the parameters say. The other kinds are the moon on the title screen, when it crashes and once it has been
// stopped, and what falls from it.
enum Kind { kAboveField = 0, kFar = 6, kAboveRoof = 9, kFarBelow = 12 };

constexpr float kSize = 0.16f; // that all of these ask for. It is multiplied with one of the next two
constexpr float kDaySizes[kDayCount] = {2.4f, 3.6f, 3.6f};
constexpr float kRoofSize = 3;
constexpr float kFall = 6700; // how much further down it is at the end of the third day
constexpr float kFurthest = 9000;

// The files' numbers in their archives
constexpr std::size_t kModel = 3;
constexpr std::size_t kFarModel = 1;

// The constant of the materials that the eyes are multiplied with. They only get brighter in cutscenes.
constexpr std::size_t kEyesConstant = 0;
constexpr unsigned kEyes = 0xFF373737;

Kind GetKind(const Actor& moon) {
    return static_cast<Kind>(moon.parameters >> 7 & 31);
}

bool IsFar(const Actor& moon) {
    return GetKind(moon) == kFar || GetKind(moon) == kFarBelow;
}

bool IsMoon(const Actor& actor) {
    return actor.number == kNumber && (IsFar(actor) || GetKind(actor) == kAboveField || GetKind(actor) == kAboveRoof);
}

} // namespace

// As the game's functions EnFall_Moon_AdjustScaleAndPosition, at 0x316DDC, and at 0x25EB6C and 0x47CAD4 have it
MoonPlace GetMoonPlace(const Actor& moon, int day, int time, const float (&eye)[3]) {
    MoonPlace place{{}, kSize * (GetKind(moon) == kAboveRoof ? kRoofSize : kDaySizes[day - 1])};
    std::ranges::copy(moon.position, place.position);
    if (day == kDayCount && GetKind(moon) != kAboveRoof) {
        const int passed = (time - kMorning + kWholeDay) % kWholeDay;
        const float fall = kFall * static_cast<float>(passed) / kWholeDay;
        place.position[1] += GetKind(moon) == kFarBelow ? fall : -fall;
    }
    if (IsFar(moon)) {
        const auto& [x, y, z] = place.position;
        const float distance = std::hypot(x - eye[0], y - eye[1], z - eye[2]);
        for (int i = 0; distance > kFurthest && i < 3; i++) {
            place.position[i] = eye[i] + (place.position[i] - eye[i]) * kFurthest / distance;
        }
    }
    return place;
}

std::string Moon::Load(const std::filesystem::path& files, const std::vector<Actor>& actors, Models::Picture& picture) {
    address = 0;
    const auto found = std::ranges::find_if(actors, IsMoon);
    if (found == actors.end()) {
        return "";
    }
    actor = *found;

    const std::string path = IsFar(actor) ? "actors/zelda2_lodmoon.gar.lzs" : "actors/zelda2_fall.gar.lzs";
    std::string data;
    if (!Models::ReadFile(files / path, data)) {
        return path + " can't be read";
    }
    Assets::Archive archive;
    if (const std::string error = Assets::ReadArchive(data, archive); !error.empty()) {
        return path + ": " + error;
    }
    const Assets::Archive::File* file = Assets::FindFile(archive, "cmb", IsFar(actor) ? kFarModel : kModel);
    if (!file) {
        return path + ": the moon is missing in it";
    }
    if (const std::string error = Assets::ReadModel(file->data, model); !error.empty()) {
        return path + ": " + error;
    }
    address = picture.AddFile(file->data);
    if (address == 0) {
        return "there is no more space in the graphics memory";
    }
    for (Assets::Model::Material& material : model.materials) {
        material.constants[kEyesConstant] = kEyes;
    }
    return "";
}

// The game turns its actors around z first, then around x, then around y (0x1F0738).
Models::PlacedModel Moon::Show(int day, int time, const float (&eye)[3]) {
    const auto [position, size] = GetMoonPlace(actor, day, time, eye);
    constexpr float kUnit = 2 * kPi / 0x10000;
    const float last[3] = {kUnit * static_cast<float>(actor.angles[0]), kUnit * static_cast<float>(actor.angles[1]), 0};
    const float first[3] = {0, 0, kUnit * static_cast<float>(actor.angles[2])};
    bones = Models::GetBones(model, Models::Move(position[0], position[1], position[2]) * Models::Turn(last) *
                                        Models::Turn(first) * Models::Scale(size, size, size));
    return {&model, &bones, address, {}};
}

} // namespace Scenes
