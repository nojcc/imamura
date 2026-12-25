#include "scenes/light.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace Scenes {
namespace {

constexpr float kPi = 3.14159265f;

// The camera starts with these in the game's function at 0x1393E0. The last is only used when a setting has no
// distance.
constexpr float kHeight = 1.15470054f; // 60 degrees at a distance of 1
constexpr float kNearest = 5;
constexpr float kFarthest = 12800;

constexpr float kLeastFog = 800; // by the time of day, fog is never thickest nearer than this

float Mix(float first, float second, float share) {
    return first + (second - first) * share;
}

// Where the sun is by the time of day. It is highest at noon, or at midnight when the scene is upside down.
std::array<float, 3> GetSunDirection(int time, bool isUpsideDown) {
    const float angle = static_cast<float>(time - (isUpsideDown ? 0 : kWholeDay / 2)) * 2 * kPi / kWholeDay;
    return {-120 * std::sin(angle), 120 * std::cos(angle), 20 * std::cos(angle)};
}

// A light without a direction gets one, whichever way its setting was chosen. A third of those in the files have none.
void Complete(LightSetting& setting) {
    for (Assets::Scene::Light& light : setting.lights) {
        if (std::ranges::all_of(light.direction, [](int number) { return number == 0; })) {
            light.direction[0] = 1;
        }
    }
}

} // namespace

Choice ChooseDayParts(int day, int time) {
    const struct {
        int end;
        int first;
        int second;
    } spans[] = {
        {GetTime(4), kNightPart, kNightPart},
        {kMorning, kNightPart, kNextMorning},
        {GetTime(day == 2 ? 8 : 7), kMorningPart, kMorningPart},
        {GetTime(9), kMorningPart, kDayPart},
        {GetTime(15), kDayPart, kDayPart},
        {GetTime(17), kDayPart, kEveningPart},
        {GetTime(18), kEveningPart, kEveningPart},
        {GetTime(20), kEveningPart, kNightPart},
        {kWholeDay, kNightPart, kNightPart},
    };
    int start = 0;
    for (const auto& span : spans) {
        if (time < span.end) {
            const float share = 1 - static_cast<float>(span.end - time) / static_cast<float>(span.end - start);
            return {span.first, span.second, span.first == span.second ? 0 : share};
        }
        start = span.end;
    }
    return {kNightPart, kNightPart, 0};
}

Choice ChooseSettings(int day, int time, int count) {
    constexpr int kFirst[kDayCount] = {0, 12, 16};
    const auto getSetting = [&](int part) {
        if (part != kNextMorning) {
            return kFirst[day - 1] + part;
        }
        return day < kDayCount ? kFirst[day] : kFirst[day - 1] + kNightPart; // there is no fourth morning
    };
    const Choice parts = ChooseDayParts(day, time);
    const Choice choice = {getSetting(parts.first), getSetting(parts.second), parts.share};
    if (std::max(choice.first, choice.second) >= count) {
        return {0, 0, 0};
    }
    return choice.first == choice.second ? Choice{choice.first, choice.first, 0} : choice;
}

int Mix(int first, int second, float share) {
    return static_cast<int>(static_cast<float>(first) + static_cast<float>(second - first) * share);
}

// The game's function Environment_IsSceneUpsideDown, at 0x18DA5C, has their numbers, 24 and 89.
bool IsUpsideDown(std::string_view scene) {
    return scene == "z2_inisie_r" || scene == "z2_f41";
}

// As the game's functions at 0x1726C0 and 0x172D18 have it
Sun GetSun(int time, bool isUpsideDown) {
    constexpr float kDistance = 25;
    constexpr float kLowest = -1212;
    const std::array<float, 3> direction = GetSunDirection(time, isUpsideDown);
    Sun sun;
    std::ranges::transform(direction, sun.place, [](float part) { return part * kDistance; });
    const float height = isUpsideDown ? -direction[1] : direction[1];
    sun.strength = std::clamp((height + 50) / 75, 0.f, 1.f);
    sun.size = 0.6f + 0.4f * sun.strength;
    if (!isUpsideDown && sun.place[1] <= kLowest) {
        sun.strength = 0;
    }
    return sun;
}

// As the game's function at 0x189698 has it
LightSetting GetLight(const Assets::Scene::Header& scene, int day, int time, bool isUpsideDown) {
    const Choice choice = ChooseSettings(day, time, static_cast<int>(scene.lights.size()));
    const LightSetting& first = scene.lights[choice.first];
    const LightSetting& second = scene.lights[choice.second];
    LightSetting light;
    for (int i = 0; i < 3; i++) {
        light.actorsLight[i] = Mix(first.actorsLight[i], second.actorsLight[i], choice.share);
        light.roomsLight[i] = Mix(first.roomsLight[i], second.roomsLight[i], choice.share);
        light.fogColor[i] = Mix(first.fogColor[i], second.fogColor[i], choice.share);
        for (int j = 0; j < 2; j++) {
            light.lights[j].color[i] = Mix(first.lights[j].color[i], second.lights[j].color[i], choice.share);
        }
    }
    light.fogNearest = static_cast<float>(
        Mix(static_cast<int>(first.fogNearest), static_cast<int>(second.fogNearest), choice.share));
    light.fogFarthest = std::max(Mix(first.fogFarthest, second.fogFarthest, choice.share), kLeastFog);
    light.farthest = Mix(first.farthest, second.farthest, choice.share);

    // One light is the sun's, and the other one is on the opposite side.
    const std::array<float, 3> direction = GetSunDirection(time, isUpsideDown);
    for (int i = 0; i < 3; i++) {
        light.lights[0].direction[i] = static_cast<int>(direction[i]);
        light.lights[1].direction[i] = -light.lights[0].direction[i];
    }
    Complete(light);
    return light;
}

LightSetting GetLight(const Assets::Scene::Header& scene, int number) {
    LightSetting light = scene.lights[number];
    Complete(light);
    return light;
}

Models::Camera GetCamera(const LightSetting& setting, const Models::Matrix& view) {
    return {view, kHeight, kNearest, setting.farthest > kNearest ? setting.farthest : kFarthest};
}

Models::Surroundings GetSurroundings(const LightSetting& setting, const Models::Matrix& view) {
    Models::Surroundings surroundings{};
    for (const Assets::Scene::Light& light : setting.lights) {
        Models::Light& added = surroundings.lights.emplace_back();
        for (int row = 0; row < 3; row++) {
            for (int i = 0; i < 3; i++) {
                added.direction[row] += view.rows[row][i] * static_cast<float>(light.direction[i]) / 127;
            }
        }
        std::ranges::copy(light.color, added.diffuse);
        std::ranges::copy(light.color, added.highlights);
    }
    std::ranges::copy(setting.roomsLight, surroundings.ambient);
    std::ranges::copy(setting.fogColor, surroundings.fogColor);
    surroundings.fogNearest = setting.fogNearest;
    surroundings.fogFarthest = setting.fogFarthest;
    surroundings.hasFog = setting.fogNearest != setting.fogFarthest;
    return surroundings;
}

} // namespace Scenes
