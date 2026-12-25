// Chooses the light of scenes made here, and draws them. Only drawing needs a graphics card.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "../models/model_builder.h"
#include "assets/model.h"
#include "device.h"
#include "imamura/video.h"
#include "models/picture.h"
#include "scenes/light.h"

using namespace Imamura;
using Assets::Scene;
using Models::Matrix;
using Scenes::GetTime;
using Scenes::LightSetting;
namespace fs = std::filesystem;

static bool IsNear(float number, float expected, float tolerance = 1e-3f) {
    if (std::abs(number - expected) <= tolerance) {
        return true;
    }
    std::fprintf(stderr, "%g and not %g\n", number, expected);
    return false;
}

static bool Is(const int (&numbers)[3], int first, int second, int third) {
    const bool isSame = numbers[0] == first && numbers[1] == second && numbers[2] == third;
    if (!isSame) {
        std::fprintf(stderr, "%d %d %d and not %d %d %d\n", numbers[0], numbers[1], numbers[2], first, second, third);
    }
    return isSame;
}

// The four settings of each day, and how the time goes from one to the next
static void Spans() {
    const auto check = [](int day, int hour, int minute, int first, int second, float share) {
        const Scenes::Choice choice = Scenes::ChooseSettings(day, GetTime(hour, minute), 20);
        const bool isRight = choice.first == first && choice.second == second && IsNear(choice.share, share);
        if (!isRight) {
            std::fprintf(stderr, "day %d, %02d:%02d: %d, %d, %g\n", day, hour, minute, choice.first, choice.second,
                         choice.share);
        }
        CHECK(isRight);
    };
    const int mornings[] = {0, 12, 16};
    for (int day = 1; day <= 3; day++) {
        const int morning = mornings[day - 1];
        check(day, 0, 0, morning + 3, morning + 3, 0);
        check(day, 3, 59, morning + 3, morning + 3, 0);
        check(day, 6, 0, morning, morning, 0);
        check(day, 6, 59, morning, morning, 0);
        check(day, 9, 0, morning + 1, morning + 1, 0);
        check(day, 14, 59, morning + 1, morning + 1, 0);
        check(day, 15, 0, morning + 1, morning + 2, 0);
        check(day, 15, 30, morning + 1, morning + 2, 0.25f);
        check(day, 17, 0, morning + 2, morning + 2, 0);
        check(day, 17, 59, morning + 2, morning + 2, 0);
        check(day, 19, 30, morning + 2, morning + 3, 0.75f);
        check(day, 20, 0, morning + 3, morning + 3, 0);
        check(day, 23, 59, morning + 3, morning + 3, 0);
    }
    // On the second day it stays morning for an hour longer.
    check(1, 7, 30, 0, 1, 0.25f);
    check(2, 7, 30, 12, 12, 0);
    check(2, 8, 0, 12, 13, 0);
    check(2, 8, 30, 12, 13, 0.5f);
    check(3, 7, 30, 16, 17, 0.25f);
    // The night turns into the next day's morning, and the last one stays.
    check(1, 4, 0, 3, 12, 0);
    check(1, 5, 30, 3, 12, 0.75f);
    check(2, 5, 0, 15, 16, 0.5f);
    check(3, 5, 0, 19, 19, 0);

    CHECK(GetTime(0) == 0 && GetTime(6) == 0x4000 && GetTime(12) == 0x8000 && GetTime(18) == 0xC000);
}

// A scene that does not have the settings of a day keeps its first one.
static void Short() {
    const auto choose = [](int day, int hour, int count) {
        const Scenes::Choice choice = Scenes::ChooseSettings(day, GetTime(hour), count);
        return choice.first * 100 + choice.second;
    };
    CHECK(choose(1, 12, 4) == 101 && choose(1, 22, 4) == 303 && choose(1, 22, 3) == 0 && choose(1, 19, 3) == 0);
    CHECK(choose(2, 12, 4) == 0 && choose(2, 12, 14) == 1313 && choose(2, 12, 13) == 0);
    CHECK(choose(1, 5, 12) == 0 && choose(1, 5, 13) == 312);
}

static LightSetting MakeSetting(int number) {
    LightSetting setting{};
    for (int i = 0; i < 3; i++) {
        setting.actorsLight[i] = number + i;
        setting.roomsLight[i] = 2 * number + i;
        setting.lights[0].color[i] = 200 - number - i;
        setting.lights[1].color[i] = 100 + number;
        setting.fogColor[i] = 250 - 2 * number;
    }
    setting.lights[0].direction[0] = 10;
    setting.lights[1].direction[2] = -127;
    setting.fogNearest = static_cast<float>(900 - 10 * number);
    setting.fogFarthest = static_cast<float>(1000 * number + 700);
    setting.farthest = static_cast<float>(10000 + number);
    return setting;
}

static Scene::Header MakeScene(int count) {
    Scene::Header scene{};
    for (int i = 0; i < count; i++) {
        scene.lights.push_back(MakeSetting(10 * i));
    }
    scene.goesByTime = true;
    return scene;
}

// Every part of the light is on the way from one setting to the next, without what is behind the point.
static void Mixes() {
    Scene::Header scene = MakeScene(20);
    scene.lights[1].fogNearest = 795;
    const LightSetting light = Scenes::GetLight(scene, 1, GetTime(8)); // half the way from 0 to 1
    CHECK(Is(light.actorsLight, 5, 6, 7) && Is(light.roomsLight, 10, 11, 12));
    CHECK(Is(light.lights[0].color, 195, 194, 193) && Is(light.lights[1].color, 105, 105, 105));
    CHECK(Is(light.fogColor, 240, 240, 240));
    CHECK(light.fogNearest == 847 && light.fogFarthest == 5700 && light.farthest == 10005);
    scene.lights[1].roomsLight[0] = 21;
    scene.lights[1].lights[0].color[0] = 189;
    const LightSetting odd = Scenes::GetLight(scene, 1, GetTime(8));
    CHECK(Is(odd.roomsLight, 10, 11, 12) && Is(odd.lights[0].color, 194, 194, 193));

    const LightSetting noon = Scenes::GetLight(scene, 1, GetTime(12));
    CHECK(Is(noon.actorsLight, 10, 11, 12) && Is(noon.fogColor, 230, 230, 230) && noon.fogFarthest == 10700);
    const LightSetting last = Scenes::GetLight(scene, 3, GetTime(22));
    CHECK(Is(last.actorsLight, 190, 191, 192) && last.farthest == 10190);
    // By the time, fog is never thickest nearer than 800.
    CHECK(Scenes::GetLight(scene, 1, GetTime(6, 30)).fogFarthest == 800);
}

// One light rises in the east, which is x, and the other one is where it is not.
static void Sun() {
    const Scene::Header scene = MakeScene(20);
    const auto check = [&](int hour, int x, int y, int z) {
        const LightSetting light = Scenes::GetLight(scene, 1, GetTime(hour));
        CHECK(Is(light.lights[0].direction, x, y, z) && Is(light.lights[1].direction, -x, -y, -z));
    };
    check(12, 0, 120, 20);
    check(0, 0, -120, -20);
    check(9, 84, 84, 14);
    check(15, -84, 84, 14);
    check(18, -120, 0, 0);
    check(6, 120, 0, 0);
}

// A setting that is chosen by its number stays as it is. Only a light without a direction gets one.
static void Fixed() {
    Scene::Header scene = MakeScene(3);
    scene.goesByTime = false;
    const LightSetting light = Scenes::GetLight(scene, 2);
    CHECK(Is(light.lights[0].direction, 10, 0, 0) && Is(light.lights[1].direction, 0, 0, -127));
    CHECK(Is(light.actorsLight, 20, 21, 22) && light.fogNearest == 700 && light.fogFarthest == 20700);
    CHECK(Scenes::GetLight(scene, 0).fogFarthest == 700);

    std::ranges::fill(scene.lights[1].lights[0].direction, 0);
    std::ranges::fill(scene.lights[1].lights[1].direction, 0);
    const LightSetting none = Scenes::GetLight(scene, 1);
    CHECK(Is(none.lights[0].direction, 1, 0, 0) && Is(none.lights[1].direction, 1, 0, 0));
}

// What a room gets from a setting
static void Around() {
    LightSetting setting = MakeSetting(10);
    // Looking along x, what is there is ahead, which is -z for the camera, and z is to the right.
    const Matrix view = Models::TurnRight(3.14159265f / 2) * Models::Move(-5, -6, -7);
    const Models::Surroundings around = Scenes::GetSurroundings(setting, view);
    CHECK(around.lights.size() == 2 && Is(around.ambient, 20, 21, 22) && Is(around.fogColor, 230, 230, 230));
    CHECK(Is(around.lights[0].diffuse, 190, 189, 188) && Is(around.lights[0].highlights, 190, 189, 188));
    CHECK(Is(around.lights[0].ambient, 0, 0, 0) && Is(around.lights[1].diffuse, 110, 110, 110));
    const float(&first)[3] = around.lights[0].direction;
    const float(&second)[3] = around.lights[1].direction;
    CHECK(IsNear(first[0], 0) && IsNear(first[1], 0) && IsNear(first[2], -10 / 127.f));
    CHECK(IsNear(second[0], -1) && IsNear(second[1], 0) && IsNear(second[2], 0));
    CHECK(around.hasFog && around.fogNearest == 800 && around.fogFarthest == 10700);

    const Models::Camera camera = Scenes::GetCamera(setting, view);
    CHECK(IsNear(camera.height, 2 * std::tan(3.14159265f / 6)) && camera.nearest == 5 && camera.farthest == 10010);
    CHECK(camera.view.rows[0][3] == view.rows[0][3]);
    setting.farthest = 0; // an empty one
    CHECK(Scenes::GetCamera(setting, view).farthest == 12800);
    setting.fogNearest = setting.fogFarthest = 0;
    CHECK(!Scenes::GetSurroundings(setting, view).hasFog);
}

// Files

static void WriteFile(const fs::path& path, const std::string& data) {
    fs::create_directories(path.parent_path());
    CHECK(std::ofstream(path, std::ios::binary) << data);
}

struct Color {
    int red, green, blue;
};

static MadeMaterial MakePlain(const Color& color, int alpha = 255) {
    MadeMaterial material;
    material.diffuse = static_cast<unsigned>(color.red | color.green << 8 | color.blue << 16) |
                       static_cast<unsigned>(alpha) << 24;
    return material;
}

// Takes the light of each pixel, and no more of the material than its colour.
static MadeMaterial MakeLit(const Color& color) {
    MadeMaterial material = MakePlain(color);
    material.lighting.isOn = true;
    material.stages = {{0x1E01, {0x6210, 0x8577, 0x8577}, 0x1E01, {0x6210, 0x8577, 0x8577}}};
    return material;
}

// How far away a unit is as large as a pixel
constexpr float kAway = 207.846097f;

static bool IsPixel(const std::vector<unsigned char>& pixels, int width, int x, int y, const Color& expected,
                    int tolerance = 2) {
    const unsigned char* pixel = &pixels[(static_cast<std::size_t>(y) * width + x) * 4];
    const bool isSame = std::abs(pixel[0] - expected.red) <= tolerance &&
                        std::abs(pixel[1] - expected.green) <= tolerance &&
                        std::abs(pixel[2] - expected.blue) <= tolerance;
    if (!isSame) {
        std::fprintf(stderr, "%d, %d is %d %d %d and not %d %d %d\n", x, y, pixel[0], pixel[1], pixel[2], expected.red,
                     expected.green, expected.blue);
    }
    return isSame;
}

// A room in the light, the fog and as far away as its scene says
static void Lit() {
    OpenDevice();
    const fs::path files = "made_up_scenes_lit";
    fs::remove_all(files);
    WriteFile(files / "shaders/GzwShader.shbin", BuildModelShader());
    ModelBuilder builder;
    builder.materials = {MakeLit({255, 255, 255}), MakePlain({255, 0, 0}), MakePlain({0, 255, 0})};
    builder.materials[1].hasFog = true;
    builder.shapes = {MakeRectangle(-60, -50, -10, 50, -kAway), MakeRectangle(10, -50, 60, 50, -kAway),
                      MakeRectangle(-1000, 480, 1000, 720, -6 * kAway)};
    builder.meshes = {{0, 0}, {1, 1}, {2, 2}};
    const std::string data = builder.Build();
    Assets::Model model;
    CHECK(Assets::ReadModel(data, model) == "");
    Models::Picture picture;
    CHECK(picture.Load(files) == "");
    const Models::PlacedModel placed{&model, picture.AddFile(data), {}};
    CHECK(placed.address != 0);

    LightSetting setting{};
    std::ranges::copy(std::to_array({40, 30, 20}), setting.roomsLight);
    std::ranges::fill(setting.actorsLight, 200);
    setting.lights[0] = {{0, 0, 127}, {100, 50, 0}}; // from behind the camera
    setting.lights[1] = {{0, 0, -127}, {0, 0, 200}}; // from behind the room
    setting.fogColor[2] = 200;
    setting.fogNearest = kAway / 2;
    setting.fogFarthest = kAway * 3 / 2;
    setting.farthest = kAway * 7;
    const auto draw = [&] {
        CHECK(picture.Draw({&placed, 1}, Scenes::GetCamera(setting, {}), Scenes::GetSurroundings(setting, {}),
                           0x102030FF));
        CHECK(!GetMissingFeature(0));
    };
    draw();
    const auto has = [&](int x, int y, const Color& color, int tolerance = 2) {
        return IsPixel(picture.GetPixels(), kTopWidth, 200 + x, 119 - y, color, tolerance);
    };
    // The fog's table has 128 steps, which are 76 units long there, so not quite half of the red is left.
    CHECK(has(-35, 0, {140, 80, 20}) && has(35, 0, {121, 0, 105}));
    CHECK(has(-62, 0, {16, 32, 48}) && has(-58, 48, {140, 80, 20}) && has(-35, 52, {16, 32, 48}));
    CHECK(has(0, 100, {0, 255, 0}));
    setting.farthest = kAway * 5;
    draw();
    CHECK(has(0, 100, {16, 32, 48}) && has(-35, 0, {140, 80, 20}));
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"spans", Spans}, {"short", Short},   {"mixes", Mixes}, {"sun", Sun},
        {"fixed", Fixed}, {"around", Around}, {"lit", Lit},
    };
    return RunCase(cases, argc, argv);
}
