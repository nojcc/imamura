#include "scenes/animation.h"

#include <algorithm>
#include <array>
#include <iterator>

#include "scenes/light.h"

namespace Scenes {
namespace {

// The animations whose frame the game sets, by their number in a room. The table at 0x69B098 has a function for each of
// these scenes.
struct Exception {
    std::string_view scene;
    std::size_t number;
    Pace pace;
};
constexpr Exception kExceptions[] = {
    {"z2_16goron_house", 0, Pace::kTimeOfDay}, // 0x4192F4
    {"z2_doujou", 1, Pace::kTimeOfDay},        // 0x419310
    {"z2_sonchonoie", 1, Pace::kTimeOfDay},    // the same
    {"z2_secom", 0, Pace::kGame},              // 0x388A4C
};

Pace GetPace(std::string_view scene, std::size_t number) {
    const auto found = std::ranges::find_if(
        kExceptions, [&](const Exception& one) { return one.scene == scene && one.number == number; });
    return found == std::end(kExceptions) ? Pace::kSteady : found->pace;
}

constexpr std::size_t kNumberStart = 4; // of a room's number in a name such as ROOM12/made_12.cmab

// The number of the room whose name a path starts with, as the game's function at 0x15D2AC takes it, or -1
int GetRoom(std::string_view path) {
    int room = 0;
    std::size_t end = kNumberStart;
    while (end < path.size() && end < kNumberStart + 2 && path[end] >= '0' && path[end] <= '9') {
        room = room * 10 + (path[end++] - '0');
    }
    return path.starts_with("ROOM") && end > kNumberStart ? room : -1;
}

// The game does not play the animations with these endings on the room. The only ones that rooms have are those with a
// w, for their water, which is a model of its own.
bool IsForOthers(std::string_view path) {
    const std::string_view name = path.substr(0, path.rfind('.'));
    return std::ranges::any_of(std::to_array({"_c", "_d", "_n", "_t", "_w"}),
                               [&](const char* ending) { return name.ends_with(ending); });
}

} // namespace

std::string ReadRoomAnimations(const Assets::Archive& archive, std::string_view scene, int room,
                               std::vector<RoomAnimation>& animations) {
    std::size_t number = 0;
    for (const Assets::Archive::Type& type : archive.types) {
        if (type.name != "cmab") {
            continue;
        }
        for (const unsigned index : type.files) {
            const Assets::Archive::File& file = archive.files[index];
            if (GetRoom(file.path) != room || IsForOthers(file.path)) {
                continue;
            }
            RoomAnimation& added = animations.emplace_back();
            added.pace = GetPace(scene, number++);
            if (const std::string error = Assets::ReadMaterialAnimation(file.data, added.animation); !error.empty()) {
                return file.path + ": " + error;
            }
        }
    }
    return "";
}

float GetSteadyFrame(const Assets::MaterialAnimation& animation, unsigned long long frames) {
    return static_cast<float>(frames % static_cast<unsigned long long>(animation.frameCount));
}

// As the game's function at 0x3C1E7C works it out
float GetTimeFrame(int day, int time) {
    constexpr float kFramesPerDay = 24 * 100;
    const int sinceMorning = (time - kMorning + kWholeDay) % kWholeDay;
    return static_cast<float>(day - 1) * kFramesPerDay +
           static_cast<float>(sinceMorning) / (kWholeDay - 1) * kFramesPerDay;
}

} // namespace Scenes
