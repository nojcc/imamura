// The light, the fog and the distance one can see in a scene. The game chooses them the same way.
#pragma once

#include "assets/scene.h"
#include "models/commands.h"

namespace Scenes {

using LightSetting = Assets::Scene::LightSetting;

// The time of day, from midnight on
constexpr int kWholeDay = 0x10000;
constexpr int GetTime(int hour, int minute = 0) {
    return (hour * 60 + minute) * kWholeDay / (24 * 60);
}
constexpr int kMorning = GetTime(6); // when one of the game's days ends and the next one starts
constexpr int kDayCount = 3;

// Two of a scene's settings, and how much there is of the second one
struct Choice {
    int first;
    int second;
    float share;
};

// What the time chooses on a day from 1 to 3, for a scene with so many settings. The night before 6:00 still belongs to
// the day before.
Choice ChooseSettings(int day, int time, int count);

// The scene must have settings. By the time, or the one with the number
LightSetting GetLight(const Assets::Scene::Header& scene, int day, int time);
LightSetting GetLight(const Assets::Scene::Header& scene, int number);

// The camera for a view, 60 degrees high, that sees as far as the setting says
Models::Camera GetCamera(const LightSetting& setting, const Models::Matrix& view);

// What there is around a room
Models::Surroundings GetSurroundings(const LightSetting& setting, const Models::Matrix& view);

} // namespace Scenes
