// What moves in a scene's rooms. The game chooses the animations and their frames the same way.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "assets/archive.h"
#include "assets/material_animation.h"

namespace Scenes {

// The game goes through the frames of an animation at this rate.
constexpr int kAnimationRate = 30;

// What says which frame of an animation it is
enum class Pace {
    kSteady,    // time that goes by
    kTimeOfDay, // the day and the time of day
    kGame       // something the game keeps count of, such as a machine that runs
};

struct RoomAnimation {
    Assets::MaterialAnimation animation;
    Pace pace;
};

// Adds the animations of a room, which are in the archive of its scene. They are for the room's first model. Returns
// why it failed, or an empty string.
std::string ReadRoomAnimations(const Assets::Archive& archive, std::string_view scene, int room,
                               std::vector<RoomAnimation>& animations);

// The frame of an animation after so many have gone by. At the end the game starts those of a room again.
float GetSteadyFrame(const Assets::MaterialAnimation& animation, unsigned long long frames);

// The frame on a day from 1 to 3, for an animation that goes by the time of day. It has 100 frames for an hour, the
// first of them at 6:00 on the first day.
float GetTimeFrame(int day, int time);

} // namespace Scenes
