// Chooses the light of scenes made here, draws them, and drives the viewer with simulated keys. Only drawing needs a
// graphics card.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "../assets/animation_builder.h"
#include "../assets/scene_builder.h"
#include "../models/model_builder.h"
#include "assets/archive.h"
#include "assets/compression.h"
#include "assets/model.h"
#include "assets/version.h"
#include "device.h"
#include "drawing/canvas.h"
#include "drawing/font.h"
#include "imamura/image.h"
#include "imamura/input.h"
#include "imamura/video.h"
#include "models/picture.h"
#include "scenes/animation.h"
#include "scenes/light.h"
#include "scenes/viewer.h"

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

// The files of an archive, all of one type
static Assets::Archive MakeArchive(const std::vector<std::pair<std::string, std::string>>& files) {
    Assets::Archive archive;
    archive.types = {{"cmab", {}}};
    for (const auto& [path, data] : files) {
        archive.types[0].files.push_back(static_cast<unsigned>(archive.files.size()));
        const std::size_t name = path.find('/') + 1;
        archive.files.push_back({path.substr(name, path.rfind('.') - name), path, data});
    }
    return archive;
}

// Which animations of an archive are a room's, and what their frame goes by
static void Paces() {
    const auto last = [](int frames) { return AnimationBuilder{frames}.Build(); };
    Assets::Archive archive = MakeArchive({{"ROOM1/a.cmab", last(1)}, {"ROOM0/b.cmab", last(2)},
                                           {"ROOM0/c_w.cmab", last(3)}, {"ROOM12/d.cmab", last(4)},
                                           {"ROOM0/e_2.cmab", last(5)}, {"ROOM0/f_d.cmab", last(6)},
                                           {"misc0/g.cmab", last(7)}, {"ROOM/h.cmab", last(8)},
                                           {"ROOM3/i.cmab", "damaged"}});
    // In the order of the list of their type, which need not be that of the files
    archive.types = {{"cmb", {3}}, {"cmab", {4, 0, 1, 2, 3, 5, 6, 7, 8}}};
    const auto read = [&](const char* scene, int room) {
        std::vector<Scenes::RoomAnimation> animations;
        CHECK(Scenes::ReadRoomAnimations(archive, scene, room, animations) == "");
        std::vector<std::pair<int, Scenes::Pace>> found;
        for (const Scenes::RoomAnimation& one : animations) {
            found.emplace_back(one.animation.frameCount, one.pace);
        }
        return found;
    };
    using Found = std::vector<std::pair<int, Scenes::Pace>>;
    using enum Scenes::Pace;
    CHECK(read("made", 0) == Found({{5, kSteady}, {2, kSteady}}) && read("made", 1) == Found({{1, kSteady}}));
    CHECK(read("made", 12) == Found({{4, kSteady}}) && read("made", 2).empty() && read("made", 13).empty());
    CHECK(read("z2_doujou", 0) == Found({{5, kSteady}, {2, kTimeOfDay}}));
    CHECK(read("z2_sonchonoie", 0) == Found({{5, kSteady}, {2, kTimeOfDay}}));
    CHECK(read("z2_16goron_house", 0) == Found({{5, kTimeOfDay}, {2, kSteady}}));
    CHECK(read("z2_secom", 1) == Found({{1, kGame}}));
    std::vector<Scenes::RoomAnimation> none;
    CHECK(Scenes::ReadRoomAnimations(archive, "made", 3, none).starts_with("ROOM3/i.cmab: "));

    Assets::MaterialAnimation animation;
    CHECK(Assets::ReadMaterialAnimation(last(40), animation) == "");
    CHECK(Scenes::GetSteadyFrame(animation, 0) == 0 && Scenes::GetSteadyFrame(animation, 39) == 39);
    CHECK(Scenes::GetSteadyFrame(animation, 40) == 0 && Scenes::GetSteadyFrame(animation, 1ull << 40) == 16);

    // 100 frames an hour. The night before 6:00 is the end of a day.
    CHECK(Scenes::GetTimeFrame(1, GetTime(6)) == 0 && IsNear(Scenes::GetTimeFrame(1, GetTime(7)), 100, 0.05f));
    CHECK(IsNear(Scenes::GetTimeFrame(1, GetTime(18)), 1200, 0.05f));
    CHECK(IsNear(Scenes::GetTimeFrame(1, GetTime(0)), 1800, 0.05f));
    CHECK(IsNear(Scenes::GetTimeFrame(1, GetTime(5)), 2300, 0.05f) && Scenes::GetTimeFrame(2, GetTime(6)) == 2400);
    CHECK(IsNear(Scenes::GetTimeFrame(3, GetTime(12)), 5400, 0.05f) && Scenes::GetTimeFrame(3, GetTime(6) - 1) == 7200);
}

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
    const Models::Bones bones = Models::GetBones(model);
    const Models::PlacedModel placed{&model, &bones, picture.AddFile(data), {}};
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
    // The fog's table has 128 entries, which are 76 units apart there, so not quite half of the red is left.
    CHECK(has(-35, 0, {140, 80, 20}) && has(35, 0, {121, 0, 105}));
    CHECK(has(-62, 0, {16, 32, 48}) && has(-58, 48, {140, 80, 20}) && has(-35, 52, {16, 32, 48}));
    CHECK(has(0, 100, {0, 255, 0}));
    setting.farthest = kAway * 5;
    draw();
    CHECK(has(0, 100, {16, 32, 48}) && has(-35, 0, {140, 80, 20}));
}

// The scene that most tests show. One stands at 0, 0, 0 and looks along -z, so x is to the right.

constexpr Color kRed = {255, 0, 0}, kGreen = {0, 255, 0}, kBlue = {0, 0, 255}, kFog = {60, 70, 80};

struct MadeRoom {
    std::vector<ModelBuilder> models;
    bool isFurther = false; // its models are in the second list of commands
};

struct MadeScene {
    MadeHeader header;
    std::vector<MadeRoom> rooms;
    bool isFurther = false;
    std::string name = "made";
    std::vector<std::pair<std::string, std::string>> animations; // their paths in the scene's archive
};

static ModelBuilder MakeModel(const MadeMaterial& material, const MadeShape& shape, bool isSolid = true) {
    ModelBuilder builder;
    builder.materials = {material};
    builder.shapes = {shape};
    builder.meshes = {{0, 0}};
    builder.solidCount = isSolid ? 1 : 0;
    return builder;
}

static MadeLight MakeLight(int number) {
    MadeLight light;
    std::ranges::fill(light.roomsLight, 10 * number);
    light.fogColor[0] = kFog.red;
    light.fogColor[1] = kFog.green;
    light.fogColor[2] = kFog.blue + number;
    light.fogNearest = 1;
    light.fogFarthest = 2;
    light.farthest = 3000;
    return light;
}

// Three rooms next to each other
static MadeScene MakeThree() {
    MadeScene scene;
    // The first entrance has a place that is not there, as two of the game's do.
    scene.header.places = {{{1000, 0, 0}, 0}, {{0, -50, 0}, 180}};
    scene.header.entrances = {{2, 0}, {1, 0}};
    scene.header.lights = {MakeLight(1), MakeLight(2), MakeLight(3)};
    scene.rooms = {{{MakeModel(MakePlain(kRed), MakeRectangle(-90, -50, -40, 50, -kAway))}},
                   {{MakeModel(MakePlain(kGreen), MakeRectangle(-25, -50, 25, 50, -kAway))}},
                   {{MakeModel(MakePlain(kBlue), MakeRectangle(40, -50, 90, 50, -kAway))}}};
    return scene;
}

static fs::path MakeFolder(const std::string& name, const MadeScene& scene) {
    const fs::path folder = "made_up_scenes_" + name;
    fs::remove_all(folder);
    std::vector<std::pair<std::string, std::string>> files = {{"shaders/GzwShader.shbin", BuildModelShader()}};
    SceneBuilder builder;
    MadeHeader header = scene.header;
    for (std::size_t i = 0; i < scene.rooms.size(); i++) {
        header.rooms.push_back("scenes/" + scene.name + "_" + std::to_string(i) + "_info.zsi");
        MadeHeader models;
        for (const ModelBuilder& model : scene.rooms[i].models) {
            models.models.push_back({model.Build(), {0, 0, 0}});
        }
        if (models.models.size() > 1) {
            models.models.back().position[0] = 100;
        }
        SceneBuilder room;
        room.headers = scene.rooms[i].isFurther ? std::vector<MadeHeader>{{}, models} : std::vector{models};
        files.emplace_back(header.rooms.back(), room.Build());
    }
    builder.headers = scene.isFurther ? std::vector<MadeHeader>{{}, header} : std::vector{header};
    files.emplace_back("scenes/" + scene.name + "_info.zsi", builder.Build());
    if (!scene.animations.empty()) {
        files.emplace_back("scenes/" + scene.name + "_info.gar", Assets::WriteArchive(MakeArchive(scene.animations)));
    }
    std::string manifest = std::string("imamura-game 2\n") + Assets::kUsa11.id + "\n";
    for (const auto& [path, data] : files) {
        WriteFile(folder / "romfs" / path, data);
        manifest += std::to_string(data.size()) + " /" + path + "\n";
    }
    WriteFile(folder / "manifest.txt", manifest);
    return folder;
}

// The viewer with a scene in it. What is as far away as the rooms has pixels one unit large.
class Shown {
public:
    Shown(const char* name, const MadeScene& scene, const Scenes::Start& start = {}) {
        OpenDevice();
        const std::string error = viewer.Load(MakeFolder(name, scene) / "romfs", scene.name, start);
        if (!error.empty()) {
            std::fprintf(stderr, "%s\n", error.c_str());
        }
        CHECK(error.empty() && viewer.RunFrame());
    }

    // The place is in the rooms' units, with the middle of the screen as 0, 0 and y up.
    bool Has(int x, int y, const Color& expected, int tolerance = 2) const {
        return IsPixel(viewer.GetPixels(), kTopWidth, 200 + x, 119 - y, expected, tolerance);
    }

    // Whether the lower screen has a line that starts with the text
    bool Says(const std::string& text) const {
        // What the font lacks looks like a question mark on both sides.
        CHECK(std::ranges::all_of(text, [](char one) {
            return std::ranges::find(Drawing::kGlyphs, one, &Drawing::Glyph::character) != std::end(Drawing::kGlyphs);
        }));
        constexpr Drawing::Color kInk{1, 2, 3};
        constexpr int kLine = 9;
        std::vector<unsigned char> line(kTouchWidth * kLine * 4);
        Drawing::Canvas(line, kTouchWidth).Text(8, 0, text, kInk);
        const std::vector<unsigned char>& screen = viewer.GetTouchPixels();
        const auto isInk = [&](int x, int y) {
            const unsigned char* pixel = &screen[(static_cast<std::size_t>(y) * kTouchWidth + x) * 4];
            return pixel[0] > 100 || pixel[1] > 100;
        };
        const int width = 8 + Drawing::kCharacterWidth * static_cast<int>(text.size());
        for (int top = 0; top + kLine <= kTouchHeight; top++) {
            bool isHere = true;
            for (int i = 0; isHere && i < width * kLine; i++) {
                const int x = i % width;
                const int y = i / width;
                isHere = isInk(x, top + y) == (line[(static_cast<std::size_t>(y) * kTouchWidth + x) * 4] == 1);
            }
            if (isHere) {
                return true;
            }
        }
        return false;
    }

    void Run(int frames) {
        for (int i = 0; i < frames; i++) {
            CHECK(viewer.RunFrame());
        }
    }

    void Hold(SDL_Scancode key, int frames = 1) {
        for (const bool isDown : {true, false}) {
            SDL_Event event{};
            event.type = isDown ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
            event.key.scancode = key;
            event.key.down = isDown;
            CHECK(SDL_PushEvent(&event));
            for (int i = 0; i < (isDown ? frames : 1); i++) {
                CHECK(UpdateWindow() && viewer.RunFrame());
            }
        }
    }

    bool IsAt(float x, float y, float z) const {
        const float(&position)[3] = viewer.GetState().position;
        return IsNear(position[0], x, 0.01f) && IsNear(position[1], y, 0.01f) && IsNear(position[2], z, 0.01f);
    }

    Scenes::Viewer viewer;
};

// All rooms, and one after the other. Where there is nothing, there is the colour of the fog.
static void Rooms() {
    Shown shown("rooms", MakeThree());
    const Color behind{kFog.red, kFog.green, kFog.blue + 1};
    CHECK(shown.viewer.GetRooms().size() == 3 && shown.viewer.GetRooms()[1].name == "made_1");
    CHECK(shown.viewer.GetState().room == Scenes::Viewer::kAllRooms && shown.IsAt(0, 0, 0));
    CHECK(shown.Has(-88, 48, kRed) && shown.Has(-42, -48, kRed) && shown.Has(0, 0, kGreen) && shown.Has(65, 0, kBlue));
    CHECK(shown.Has(-92, 0, behind) && shown.Has(-65, 52, behind) && shown.Has(-65, -52, behind));
    CHECK(shown.Has(30, 0, behind) && shown.Says("made") && shown.Says("all 3 rooms"));
    for (int room = 0; room < 3; room++) {
        shown.Hold(SDL_SCANCODE_I);
        CHECK(shown.viewer.GetState().room == room && shown.Says("room " + std::to_string(room) + " of 0 to 2"));
        CHECK(shown.Has(-65, 0, room == 0 ? kRed : behind) && shown.Has(0, 0, room == 1 ? kGreen : behind));
        CHECK(shown.Has(65, 0, room == 2 ? kBlue : behind));
    }
    shown.Hold(SDL_SCANCODE_I);
    CHECK(shown.viewer.GetState().room == Scenes::Viewer::kAllRooms && shown.Has(-65, 0, kRed));
}

// What blends is drawn after the solid shapes of all rooms, and from the first room to the last.
static void Order() {
    MadeScene scene = MakeThree();
    MadeMaterial glass = MakePlain({255, 255, 255}, 102);
    glass.isBlended = true;
    MadeMaterial dark = MakePlain({0, 0, 0}, 102);
    dark.isBlended = true;
    scene.rooms = {{{MakeModel(glass, MakeRectangle(-50, -25, 25, 25, -kAway / 2), false)}},
                   {{MakeModel(MakePlain(kRed), MakeRectangle(-90, -50, -10, 50, -kAway))}},
                   {{MakeModel(dark, MakeRectangle(0, -25, 50, 25, -kAway / 2), false)}}};
    const Shown shown("order", scene);
    CHECK(shown.Has(-50, 0, {255, 102, 102}));
    // First the white one, then the dark one
    const auto mix = [](int behind) { return static_cast<int>((behind * 0.6f + 102) * 0.6f); };
    CHECK(shown.Has(25, 0, {mix(kFog.red), mix(kFog.green), mix(kFog.blue + 1)}));
}

// A scene and a room can have what they need in a further list of commands, and a room can have several models or none.
static void Further() {
    MadeScene scene = MakeThree();
    scene.isFurther = true;
    scene.rooms[1].isFurther = true;
    scene.rooms[1].models.push_back(scene.rooms[1].models[0]); // 100 further to the right
    scene.rooms[2].models.clear();
    const Shown shown("further", scene);
    CHECK(shown.Has(-65, 0, kRed) && shown.Has(0, 0, kGreen) && shown.Has(100, 0, kGreen));
    CHECK(shown.Has(65, 0, {kFog.red, kFog.green, kFog.blue + 1}) && shown.Has(-100, 0, {60, 70, 81}));
    CHECK(shown.Says("made_2 has no model"));
    // Each model takes only its own space.
    const std::vector<Models::PlacedModel>& placed = shown.viewer.GetRooms()[1].placed;
    CHECK(placed.size() == 2);
    CHECK(placed[1].address - placed[0].address == (scene.rooms[1].models[0].Build().size() + 127) / 128 * 128);
}

static void Flies() {
    Shown shown("flies", MakeThree());
    shown.Hold(SDL_SCANCODE_W, 5);
    CHECK(shown.IsAt(0, 0, -60) && shown.Has(-91, 0, kRed));
    shown.Hold(SDL_SCANCODE_S, 10);
    CHECK(shown.IsAt(0, 0, 60) && shown.Has(0, 0, kGreen) && shown.Has(-75, 0, {60, 70, 81}));
    shown.Hold(SDL_SCANCODE_D, 5);
    CHECK(shown.IsAt(60, 0, 60));
    shown.Hold(SDL_SCANCODE_A, 10);
    CHECK(shown.IsAt(-60, 0, 60));
    shown.Hold(SDL_SCANCODE_E, 3);
    CHECK(shown.IsAt(-60, 36, 60));
    shown.Hold(SDL_SCANCODE_Q, 6);
    CHECK(shown.IsAt(-60, -36, 60) && shown.Says("at -60, -36, 60"));
    shown.Hold(SDL_SCANCODE_I);
    shown.Hold(SDL_SCANCODE_RETURN);
    CHECK(shown.IsAt(0, 0, 0) && shown.viewer.GetState().room == 0);
}

// One flies where one looks.
static void Looks() {
    Shown shown("looks", MakeThree());
    shown.Hold(SDL_SCANCODE_LEFT, 10); // 0.3 to the left: the green one goes to the right
    CHECK(shown.Has(64, 0, kGreen) && shown.Has(-10, 0, kRed) && shown.Has(28, 0, {60, 70, 81}));
    shown.Hold(SDL_SCANCODE_W, 10);
    CHECK(shown.IsAt(-120 * std::sin(0.3f), 0, -120 * std::cos(0.3f)));
    shown.Hold(SDL_SCANCODE_RETURN);
    shown.Hold(SDL_SCANCODE_RIGHT, 10);
    CHECK(shown.Has(-64, 0, kGreen));
    shown.Hold(SDL_SCANCODE_D, 10);
    CHECK(shown.IsAt(120 * std::cos(0.3f), 0, 120 * std::sin(0.3f)));
    shown.Hold(SDL_SCANCODE_RETURN);
    shown.Hold(SDL_SCANCODE_UP, 10);
    CHECK(shown.Has(0, -100, kGreen) && shown.Has(0, 0, {60, 70, 81}));
    shown.Hold(SDL_SCANCODE_W, 10);
    CHECK(shown.IsAt(0, 120 * std::sin(0.3f), -120 * std::cos(0.3f)));
    shown.Hold(SDL_SCANCODE_RETURN);
    shown.Hold(SDL_SCANCODE_LEFT, 10);
    shown.Hold(SDL_SCANCODE_DOWN, 20);
    shown.Hold(SDL_SCANCODE_W, 10);
    CHECK(shown.IsAt(-120 * std::cos(0.6f) * std::sin(0.3f), -120 * std::sin(0.6f),
                     -120 * std::cos(0.6f) * std::cos(0.3f)));
    shown.Hold(SDL_SCANCODE_RETURN);
    shown.Hold(SDL_SCANCODE_DOWN, 100); // not further than nearly straight down
    CHECK(IsNear(shown.viewer.GetState().pitch, -1.5f));
}

// The light settings of a scene that does not go by the time, one after the other
static void Lights() {
    MadeScene scene = MakeThree();
    scene.rooms[1].models[0].materials[0] = MakeLit({255, 255, 255});
    Shown shown("lights", scene);
    CHECK(!shown.viewer.GoesByTime() && shown.Has(0, 0, {10, 10, 10}) && shown.Says("light setting 0 of 0 to 2"));
    shown.Hold(SDL_SCANCODE_J);
    CHECK(shown.Has(0, 0, {20, 20, 20}) && shown.Has(-100, 0, {60, 70, 82}) && shown.Says("light setting 1 of 0 to 2"));
    shown.Hold(SDL_SCANCODE_J);
    CHECK(shown.viewer.GetState().setting == 2);
    shown.Hold(SDL_SCANCODE_J);
    CHECK(shown.viewer.GetState().setting == 0);
    shown.Hold(SDL_SCANCODE_J);
    shown.Hold(SDL_SCANCODE_RETURN);
    CHECK(shown.viewer.GetState().setting == 0);

    scene.header.lights.clear(); // as bright as it is, and without a fog
    scene.rooms[0].models[0].materials[0].hasFog = true;
    Shown without("lights", scene);
    CHECK(without.Has(0, 0, {254, 254, 254}) && without.Has(-65, 0, kRed) && without.Says("no light settings"));
    without.Hold(SDL_SCANCODE_J);
    CHECK(without.viewer.GetState().setting == 0);
}

// Two hours later each time, and a new day at 6:00
static void Times() {
    MadeScene scene = MakeThree();
    scene.header.goesByTime = true;
    scene.header.lights.clear();
    for (int i = 0; i < 20; i++) {
        scene.header.lights.push_back(MakeLight(i));
    }
    scene.rooms[1].models[0].materials[0] = MakeLit({255, 255, 255});
    Shown shown("times", scene);
    const auto is = [&](int day, int hour) {
        const Scenes::Viewer::State& state = shown.viewer.GetState();
        return state.day == day && state.minutes == hour * 60;
    };
    CHECK(shown.viewer.GoesByTime() && is(1, 12) && shown.Has(0, 0, {10, 10, 10}) && shown.Says("day 1, 12:00"));
    CHECK(shown.Says("light setting 1"));
    shown.Hold(SDL_SCANCODE_J);
    shown.Hold(SDL_SCANCODE_J);
    CHECK(is(1, 16) && shown.Has(0, 0, {14, 14, 14}, 1) && shown.Says("light setting 1, 49% on the way to 2"));
    for (int i = 0; i < 6; i++) {
        shown.Hold(SDL_SCANCODE_J);
    }
    CHECK(is(1, 4) && shown.Has(0, 0, {30, 30, 30}));
    shown.Hold(SDL_SCANCODE_J);
    CHECK(is(2, 6) && shown.Has(0, 0, {120, 120, 120}));
    for (int i = 0; i < 12; i++) {
        shown.Hold(SDL_SCANCODE_J);
    }
    CHECK(is(3, 6) && shown.Has(0, 0, {160, 160, 160}));
    for (int i = 0; i < 12; i++) {
        shown.Hold(SDL_SCANCODE_J);
    }
    CHECK(is(1, 6));
    shown.Hold(SDL_SCANCODE_RETURN);
    CHECK(is(1, 12));
}

static void Fog() {
    MadeScene scene = MakeThree();
    scene.rooms[0].models[0].materials[0].hasFog = true;
    Shown shown("fog", scene);
    CHECK(shown.Has(-65, 0, {60, 70, 81}) && shown.Has(0, 0, kGreen) && shown.Says("fog from 1 to 2"));
    shown.Hold(SDL_SCANCODE_K);
    CHECK(shown.Has(-65, 0, kRed) && shown.Says("fog off"));
    shown.Hold(SDL_SCANCODE_K);
    CHECK(shown.Has(-65, 0, {60, 70, 81}));
}

// A texture whose left half is red and whose right half is green, and a material that shows it
static ModelBuilder MakeHalves() {
    std::string pixels;
    for (int i = 0; i < 64; i++) {
        const bool isRight = i & 0x10; // the third bit of x, whose bits are the even ones
        pixels += std::string({'\xFF', '\0', isRight ? '\xFF' : '\0', isRight ? '\0' : '\xFF'});
    }
    MadeMaterial material;
    material.stages = {{0x1E01, {0x84C0, 0x8577, 0x8577}, 0x1E01, {0x84C0, 0x8577, 0x8577}}};
    material.textures = {{}};
    ModelBuilder model = MakeModel(material, MakeRectangle(-90, -50, -10, 50, -kAway));
    model.textures = {{"halves", 0x6752, 0x1401, 8, 8, 1, pixels}};
    return model;
}

// Shows a constant of the material
static ModelBuilder MakeConstant(unsigned color) {
    MadeMaterial material;
    material.stages = {{0x1E01, {0x8576, 0x8577, 0x8577}, 0x1E01, {0x8577, 0x8577, 0x8577}}};
    material.constants[0] = color;
    return MakeModel(material, MakeRectangle(-25, -50, 25, 50, -kAway));
}

// What flows, and what changes its colour, 30 times a second and so with every other frame of the screen
static void Animates() {
    MadeScene scene = MakeThree();
    scene.rooms[0].models = {MakeHalves()};
    scene.rooms[1].models = {MakeConstant(0xFF000000)};
    AnimationBuilder flows{8};
    flows.changes = {{1, 0, 0, {{1, {{0, 0}, {8, 1}}}, {}}}};
    AnimationBuilder shines{20};
    shines.changes = {{4, 0, 0, {{}, {3, {{0, 0}, {4, 1}, {12, 0}}}, {}, {}}}};
    scene.animations = {{"ROOM0/flows.cmab", flows.Build()}, {"ROOM1/shines.cmab", shines.Build()}};
    Shown shown("animates", scene);
    const auto isLeft = [&](const Color& left, const Color& right) {
        return shown.Has(-70, 0, left) && shown.Has(-30, 0, right);
    };
    constexpr Color kBlack{0, 0, 0};
    CHECK(isLeft(kRed, kGreen) && shown.Has(0, 0, kBlack) && shown.Says("2 animations"));
    shown.Run(7);
    CHECK(shown.viewer.GetState().frame == 8 && shown.Has(0, 0, kBlack) && isLeft(kGreen, kRed));
    shown.Run(1);
    CHECK(shown.Has(0, 0, kGreen) && isLeft(kGreen, kRed));
    shown.Run(8);
    CHECK(shown.Has(0, 0, kGreen) && isLeft(kRed, kGreen));
    shown.Run(8);
    CHECK(shown.Has(0, 0, kBlack) && isLeft(kGreen, kRed));
    shown.Run(24); // and the longer one starts again, too
    CHECK(shown.viewer.GetState().frame == 49 && shown.Has(0, 0, kGreen) && isLeft(kRed, kGreen));

    shown.Hold(SDL_SCANCODE_U);
    const unsigned long long frame = shown.viewer.GetState().frame;
    CHECK(shown.Says("2 animations, stopped"));
    shown.Run(30);
    CHECK(shown.viewer.GetState().frame == frame && shown.Has(0, 0, kGreen));
    shown.Hold(SDL_SCANCODE_U, 20);
    CHECK(shown.viewer.GetState().frame == frame + 21 && !shown.Says("2 animations, stopped"));
    CHECK(shown.Has(0, 0, kBlack));
    shown.Hold(SDL_SCANCODE_I);
    CHECK(shown.Says("1 animation"));
    shown.Hold(SDL_SCANCODE_I);
    shown.Hold(SDL_SCANCODE_I);
    CHECK(shown.Says("no animations"));
    shown.Hold(SDL_SCANCODE_RETURN);
    CHECK(shown.viewer.GetState().frame == 2 && shown.viewer.GetState().moves);
}

// Windows that the time of day lights, in a room whose own light has a number, and what only the game moves
static void Windows() {
    MadeScene scene = MakeThree();
    scene.name = "z2_doujou";
    scene.rooms[1].models = {MakeConstant(0xFF000000)};
    AnimationBuilder still{100};
    AnimationBuilder window{7200};
    window.changes = {{4, 0, 0, {{1, {{0, 0}, {7200, 1}}}, {}, {}, {}}}};
    scene.animations = {{"ROOM1/still.cmab", still.Build()}, {"ROOM1/window.cmab", window.Build()}};
    Shown shown("windows", scene);
    CHECK(!shown.viewer.GoesByTime() && shown.Has(0, 0, {21, 0, 0}, 1) && shown.Says("day 1, 12:00"));
    CHECK(shown.Says("light setting 0 of 0 to 2"));
    shown.Run(40);
    shown.Hold(SDL_SCANCODE_J);
    CHECK(shown.Has(0, 0, {21, 0, 0}, 1) && shown.Says("light setting 1 of 0 to 2") && shown.Says("day 1, 12:00"));
    const Shown later("windows", scene, {.day = 3, .minutes = 5 * 60 + 59, .setting = 2});
    CHECK(later.Has(0, 0, {254, 0, 0}, 1) && later.Says("day 3, 05:59") && later.Says("light setting 2 of 0 to 2"));

    scene.name = "z2_secom";
    scene.animations = {{"ROOM1/machine.cmab", window.Build()}};
    Shown waits("windows", scene);
    waits.Run(60);
    CHECK(waits.Has(0, 0, {0, 0, 0}, 0) && waits.Says("z2_secom_1: an animation waits for the game"));
    CHECK(!waits.Says("day 1, 12:00") && waits.Says("1 animation"));
}

// What the program is asked to start with
static void Starts() {
    const MadeScene scene = MakeThree();
    Shown shown("starts", scene, {.setting = 2});
    CHECK(shown.viewer.GetState().setting == 2 && shown.Has(-100, 0, {60, 70, 83}));
    shown.Hold(SDL_SCANCODE_J);
    shown.Hold(SDL_SCANCODE_RETURN);
    CHECK(shown.viewer.GetState().setting == 2);

    MadeScene timed = scene;
    timed.header.goesByTime = true;
    timed.header.entrances.clear(); // the first place there is
    const Shown night("starts", timed, {.day = 3, .minutes = 23 * 60 + 5});
    CHECK(night.viewer.GetState().day == 3 && night.viewer.GetState().minutes == 23 * 60 + 5);
    CHECK(night.Says("day 3, 23:05") && night.IsAt(1000, 50, 0) && night.viewer.GetState().facing == 0);
}

// What does not look as in the game is named.
static void Says() {
    MadeScene scene = MakeThree();
    // The first room's texture coordinates are of a kind that no model of the game has.
    for (const auto& [room, kind] : {std::pair{0, 2}, std::pair{1, 4}}) {
        ModelBuilder& model = scene.rooms[room].models[0];
        model.textures = {{"light", 0x6757, 0x1401, 8, 8, 1, std::string(64, '\x40')}};
        model.materials[0].textures = {{0, kind}};
    }
    Shown shown("says", scene);
    CHECK(shown.viewer.GetRooms()[1].waitsForActor && !shown.viewer.GetRooms()[0].waitsForActor);
    CHECK(shown.Says("made_0 lacks a kind of texture coordinates"));
    CHECK(shown.Says("made_1: a texture waits for an actor"));
    CHECK(shown.Has(-65, 0, kRed) && shown.Has(65, 0, kBlue));
    shown.Hold(SDL_SCANCODE_I);
    shown.Hold(SDL_SCANCODE_I);
    CHECK(!shown.Says("made_0 lacks") && shown.Says("made_1: a texture waits for an actor"));

    // More than there is space for
    for (int i = 0; i < 10; i++) {
        scene.rooms.push_back(scene.rooms[1]);
    }
    const Shown many("says", scene);
    CHECK(Drawing::Shorten("abcdef", 4) == "..ef" && Drawing::Shorten("abcd", 4) == "abcd");
    CHECK(many.Says("made_1: a texture waits") && many.Says("and ") && !many.Says("made_12: a texture waits"));
}

static void Refused() {
    OpenDevice();
    Scenes::Viewer viewer;
    CHECK(viewer.Load("no_such_folder", "made") == "shaders/GzwShader.shbin can't be read");
    MadeScene scene = MakeThree();
    const auto load = [&](const Scenes::Start& start = {}) {
        const std::string error = viewer.Load(MakeFolder("refused", scene) / "romfs", "made", start);
        std::fprintf(stderr, "%s\n", error.c_str());
        return error;
    };
    CHECK(load() == "");
    const unsigned address = viewer.GetRooms()[0].placed[0].address;
    CHECK(load() == "" && viewer.GetRooms()[0].placed[0].address == address); // the first scene's space is free again
    CHECK(load({.setting = 2}) == "" && viewer.Load("made_up_scenes_refused/romfs", "other") ==
                                                            "scenes/other_info.zsi can't be read");
    CHECK(load({.setting = 3}) == "it has 3 light settings, from number 0 on");
    CHECK(load({.minutes = 60}) == "nothing in it goes by the time of day");
    CHECK(load({.day = 1}) == "nothing in it goes by the time of day");
    scene.header.goesByTime = true;
    CHECK(load({.setting = 1}) == "its light goes by the time of day, not by a number" && load({.day = 2}) == "");

    const fs::path files = MakeFolder("refused", scene) / "romfs";
    fs::remove(files / "scenes/made_1_info.zsi");
    CHECK(viewer.Load(files, "made") == "scenes/made_1_info.zsi: it can't be read");
    WriteFile(files / "scenes/made_1_info.zsi", "ZSI\t and no more");
    CHECK(viewer.Load(files, "made").starts_with("scenes/made_1_info.zsi: "));
    const fs::path animated = MakeFolder("refused", scene) / "romfs";
    WriteFile(animated / "scenes/made_info.gar", "GAR\2 and no more");
    CHECK(viewer.Load(animated, "made").starts_with("scenes/made_info.gar: "));
    WriteFile(animated / "scenes/made_info.gar",
              Assets::WriteArchive(MakeArchive({{"ROOM2/flows.cmab", "cmab and no more"}})));
    CHECK(viewer.Load(animated, "made").starts_with("scenes/made_info.gar: ROOM2/flows.cmab: "));
    WriteFile(files / "scenes/made_info.zsi", "nothing");
    CHECK(viewer.Load(files, "made").starts_with("scenes/made_info.zsi: "));
    for (MadeRoom& room : scene.rooms) {
        room.models.clear();
    }
    CHECK(load() == "its rooms have no models");
    scene.rooms.clear();
    CHECK(load() == "scenes/made_info.zsi names no rooms");
}

static void MakeForProgram() {
    MakeFolder("program", MakeThree());
}

static std::string ReadUnpacked(Image* image, int index) {
    std::string data(GetImageFileSize(image, index), '\0'), unpacked;
    CHECK(ReadImageFile(image, index, 0, data.data(), data.size()));
    if (!Assets::IsPacked(data)) {
        return data;
    }
    CHECK(Assets::Unpack(data, unpacked) == "");
    return unpacked;
}

// Shows every scene of the player's own copy from where it starts, by day and by night or with two settings. Its files
// are only in a folder while the scene is shown.
static void All() {
    const char* path = std::getenv("IMAMURA_IMAGE");
    if (!path || !*path) {
        Skip("IMAMURA_IMAGE does not name an image of the game");
    }
    const char* error = nullptr;
    Image* image = OpenImage(path, &error);
    CHECK(image && Assets::CheckVersion(image, Assets::kUsa11) == "");
    OpenDevice();
    const fs::path files = "scene_that_is_shown";
    fs::remove_all(files);
    std::vector<std::string> names;
    std::vector<std::pair<std::string, int>> places; // of the files of scenes and rooms
    for (int i = 0; i < GetImageFileCount(image); i++) {
        const std::string name = GetImageFilePath(image, i) + 1;
        const bool isShader = name == "shaders/GzwShader.shbin";
        const bool isArchive = name.ends_with("_info.gar"); // with a scene's animations
        if (!isShader && (!name.starts_with("scenes/") || (!name.ends_with("_info.zsi") && !isArchive))) {
            continue;
        }
        if (isShader) {
            WriteFile(files / name, ReadUnpacked(image, i));
        } else {
            places.emplace_back(name, i);
        }
    }
    int shown = 0, empty = 0, rooms = 0, draws = 0, waiting = 0, missing = 0, animated = 0, animations = 0;
    for (const auto& [name, place] : places) {
        if (name.ends_with(".gar")) {
            continue;
        }
        const std::string own = name.substr(7, name.size() - 16);
        const std::size_t end = own.rfind('_');
        const bool isRoom = end != std::string::npos && end + 1 < own.size() &&
                            own.find_first_not_of("0123456789", end + 1) == std::string::npos &&
                            std::ranges::any_of(places, [&](const auto& other) {
                                return other.first == "scenes/" + own.substr(0, end) + "_info.zsi";
                            });
        if (isRoom) {
            continue;
        }
        for (const auto& [part, i] : places) {
            if (part == name || part.starts_with("scenes/" + own + "_")) {
                WriteFile(files / part, ReadUnpacked(image, i));
            }
        }
        Scenes::Viewer viewer;
        const std::string reason = viewer.Load(files, own);
        if (reason == "its rooms have no models") {
            empty++;
        } else {
            if (!reason.empty()) {
                std::fprintf(stderr, "%s: %s\n", own.c_str(), reason.c_str());
            }
            CHECK(reason.empty() && viewer.RunFrame() && viewer.RunFrame());
            if (GetMissingFeature(0)) {
                std::fprintf(stderr, "%s: %s\n", own.c_str(), GetMissingFeature(0));
            }
            CHECK(!GetMissingFeature(0));
            shown++;
        }
        for (const Scenes::Viewer::Room& room : viewer.GetRooms()) {
            rooms++;
            waiting += room.waitsForActor;
            missing += !room.missing.empty();
            animated += !room.animations.empty();
            animations += static_cast<int>(room.animations.size());
            for (const Assets::Model& model : room.models) {
                draws += static_cast<int>(model.meshes.size());
            }
        }
        fs::remove_all(files / "scenes");
    }
    fs::remove_all(files);
    CloseImage(image);
    std::printf("%d scenes shown and %d without a model, %d rooms, %d draws; %d rooms wait for an actor, %d need more\n",
                shown, empty, rooms, draws, waiting, missing);
    std::printf("%d rooms have animations, %d in all\n", animated, animations);
    std::fflush(stdout);
    CHECK(shown == 110 && empty == 1 && rooms == 313 && waiting == 10 && missing == 0);
    CHECK(animated == 146 && animations == 155);
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"spans", Spans}, {"short", Short},   {"mixes", Mixes},     {"sun", Sun},     {"fixed", Fixed},
        {"paces", Paces}, {"animates", Animates}, {"windows", Windows},
        {"around", Around}, {"lit", Lit},     {"rooms", Rooms},     {"order", Order}, {"further", Further},
        {"flies", Flies}, {"looks", Looks},   {"lights", Lights},   {"times", Times}, {"fog", Fog},
        {"starts", Starts}, {"says", Says},   {"refused", Refused}, {"make", MakeForProgram}, {"all", All},
    };
    return RunCase(cases, argc, argv);
}
