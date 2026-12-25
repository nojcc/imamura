// The light, the fog and the distance one can see in a scene. The game chooses them the same way.
#pragma once

#include <string_view>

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

// Two things with a number each, and how much there is of the second one
struct Choice {
    int first;
    int second;
    float share;
};

// Each day has four parts that look different, and one becomes the next. The night before 6:00 still belongs to the day
// before.
enum DayPart { kMorningPart, kDayPart, kEveningPart, kNightPart, kDayPartCount, kNextMorning = kDayPartCount };

// The parts of a day from 1 to 3 that a time is in or between
Choice ChooseDayParts(int day, int time);

// Which of its settings a scene has then, when there are so many
Choice ChooseSettings(int day, int time, int count);

// Between two whole numbers, without what is behind the point
int Mix(int first, int second, float share);

// Whether what should be above in a scene is below, for the light and the sky
bool IsUpsideDown(std::string_view scene);

// It goes around the scene once a day.
struct Sun {
    float place[3]; // seen from the camera
    float size;     // from 0.6 to 1, when it is high
    float strength; // from 0, when it is not seen, to 1
};
Sun GetSun(int time, bool isUpsideDown = false);

// The scene must have settings. By the time, or the one with the number
LightSetting GetLight(const Assets::Scene::Header& scene, int day, int time, bool isUpsideDown = false);
LightSetting GetLight(const Assets::Scene::Header& scene, int number);

// The camera for a view, 60 degrees high, that sees as far as the setting says
Models::Camera GetCamera(const LightSetting& setting, const Models::Matrix& view);

// What there is around a room
Models::Surroundings GetSurroundings(const LightSetting& setting, const Models::Matrix& view);

} // namespace Scenes
