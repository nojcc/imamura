#include "scenes/viewer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string_view>

#include "assets/archive.h"
#include "assets/bytes.h"
#include "drawing/canvas.h"
#include "imamura/graphics.h"
#include "imamura/input.h"
#include "imamura/video.h"
#include "models/animation.h"

namespace Scenes {
namespace {

using namespace Imamura;
using Assets::Scene;
using Drawing::Color;

constexpr float kPi = 3.14159265f;

constexpr float kEyes = 50;       // above the place where the player would stand
constexpr float kFlySpeed = 12;   // how far a frame moves the camera with the Circle Pad pushed all the way
constexpr float kLookSpeed = 0.03f;
constexpr float kSteepest = 1.5f;

constexpr int kWholeDayMinutes = 24 * 60;
constexpr int kNoon = 12 * 60;
constexpr int kDayStart = 6 * 60;
constexpr int kLightMinutes = 2 * 60; // how much later the button makes it
constexpr int kScreenFrames = 60 / kAnimationRate; // the screen's frames for one of an animation

constexpr Color kBackground{22, 24, 32};
constexpr Color kWhite{235, 235, 235};
constexpr Color kGrey{140, 145, 160};
constexpr Color kBlue{120, 180, 255};
constexpr Color kYellow{250, 200, 90};
constexpr int kLineHeight = 11;
constexpr int kLineLength = (kTouchWidth - 16) / Drawing::kCharacterWidth;

// The first list of commands that has what is needed. The game's one scene without rooms in its first list has them in
// the next.
template <typename Test> const Scene::Header* FindHeader(const Scene& scene, Test hasIt) {
    const auto header = std::ranges::find_if(scene.headers, hasIt);
    return header == scene.headers.end() ? nullptr : &*header;
}

bool WaitsForActor(const Assets::Model& model) {
    return std::ranges::any_of(model.materials, [](const Assets::Model::Material& material) {
        return std::ranges::any_of(material.coordinates, [](const auto& coordinates) { return coordinates.kind == 4; });
    });
}

std::string FormatTime(int minutes) {
    char text[16];
    std::snprintf(text, sizeof(text), "%02d:%02d", minutes / 60, minutes % 60);
    return text;
}

} // namespace

std::string Viewer::Load(const std::filesystem::path& files, const std::string& sceneName, const Start& start) {
    name = sceneName;
    rooms.clear();
    if (const std::string error = picture.Load(files); !error.empty()) {
        return error;
    }
    const std::string file = "scenes/" + name + "_info.zsi";
    std::string data;
    if (!Models::ReadFile(files / file, data)) {
        return file + " can't be read";
    }
    Scene read;
    if (const std::string error = Assets::ReadScene(data, read); !error.empty()) {
        return file + ": " + error;
    }
    const Scene::Header* header = FindHeader(read, [](const Scene::Header& one) { return !one.rooms.empty(); });
    if (!header) {
        return file + " names no rooms";
    }
    scene = *header;
    for (const std::string& room : scene.rooms) {
        if (const std::string error = LoadRoom(files, room); !error.empty()) {
            return room + ": " + error;
        }
    }
    if (std::ranges::all_of(rooms, [](const Room& room) { return room.models.empty(); })) {
        return "its rooms have no models";
    }
    if (const std::string error = LoadAnimations(files); !error.empty()) {
        return error;
    }
    if (std::ranges::any_of(rooms, [&](const Room& room) { return HasSky(room); })) {
        if (const std::string error = sky.Load(files, scene.sky, IsUpsideDown(name), picture); !error.empty()) {
            return error;
        }
    }

    if (scene.goesByTime && start.setting >= 0) {
        return "its light goes by the time of day, not by a number";
    }
    if (!HasTime() && (start.day >= 0 || start.minutes >= 0)) {
        return "nothing in it goes by the time of day";
    }
    if (start.setting >= 0 && start.setting >= static_cast<int>(scene.lights.size())) {
        return "it has " + std::to_string(scene.lights.size()) + " light settings, from number 0 on";
    }
    first = {{0, 0, 0}, 0, 0, kAllRooms, std::max(start.day, 1), start.minutes < 0 ? kNoon : start.minutes,
             std::max(start.setting, 0), true, true, 0};
    GoToEntrance();
    state = first;
    touch.assign(kTouchWidth * kTouchHeight * 4, 0);
    return "";
}

std::string Viewer::LoadRoom(const std::filesystem::path& files, const std::string& file) {
    std::string data;
    if (!Models::ReadFile(files / file, data)) {
        return "it can't be read";
    }
    Scene read;
    if (const std::string error = Assets::ReadScene(data, read); !error.empty()) {
        return error;
    }
    Room& room = rooms.emplace_back();
    room.name = std::filesystem::path(file).stem().string();
    if (const std::size_t end = room.name.rfind("_info"); end != std::string::npos) {
        room.name.resize(end);
    }
    room.waitsForActor = false;
    const Scene::Header* header = FindHeader(read, [](const Scene::Header& one) { return !one.models.empty(); });
    room.hidesSky = header && header->hidesSky;
    room.hidesSun = header && header->hidesSun;
    if (!header) {
        return "";
    }
    room.models.resize(header->models.size()); // these stay as large as they are, because the placed ones point there
    room.bones.resize(room.models.size());
    for (std::size_t i = 0; i < room.models.size(); i++) {
        const Scene::RoomModel& place = header->models[i];
        Assets::Model& model = room.models[i];
        std::string_view own = std::string_view(data).substr(place.offset);
        if (own.size() >= 8) {
            own = own.substr(0, Assets::Read32(own, 4)); // it says how long it is
        }
        if (const std::string error = Assets::ReadModel(own, model); !error.empty()) {
            return error;
        }
        const unsigned address = picture.AddFile(own);
        if (address == 0) {
            return "there is no more space in the graphics memory";
        }
        room.bones[i] = Models::GetBones(model);
        Models::PlacedModel& placed =
            room.placed.emplace_back(Models::PlacedModel{&model, &room.bones[i], address, {}});
        std::ranges::copy(place.position, placed.position);
        room.waitsForActor |= WaitsForActor(model);
        if (const std::string missing = Models::GetMissing(model); !missing.empty() && room.missing.empty()) {
            room.missing = missing;
        }
    }
    return room.moon.Load(files, header->actors, picture);
}

// Every scene of the game has an archive, but one without it only has nothing that moves.
std::string Viewer::LoadAnimations(const std::filesystem::path& files) {
    const std::string file = "scenes/" + name + "_info.gar";
    std::string data;
    if (!Models::ReadFile(files / file, data)) {
        return "";
    }
    Assets::Archive archive;
    if (const std::string error = Assets::ReadArchive(data, archive); !error.empty()) {
        return file + ": " + error;
    }
    for (std::size_t i = 0; i < rooms.size(); i++) {
        if (rooms[i].models.empty()) {
            continue;
        }
        const std::string error = ReadRoomAnimations(archive, name, static_cast<int>(i), rooms[i].animations);
        if (!error.empty()) {
            return file + ": " + error;
        }
    }
    return "";
}

bool Viewer::HasPace(Pace pace) const {
    return std::ranges::any_of(rooms, [&](const Room& room) {
        return std::ranges::any_of(room.animations, [&](const RoomAnimation& one) { return one.pace == pace; });
    });
}

bool Viewer::HasTime() const {
    return scene.goesByTime || HasPace(Pace::kTimeOfDay) ||
           (scene.sky == Scene::Sky::kClear && DoesSkyChange(scene.skyNumber) &&
            std::ranges::any_of(rooms, [&](const Room& room) { return HasSky(room); }));
}

// In the game the room the player is in says whether there is a sky, and where the moon is. With all rooms it is the
// one the scene starts in.
std::size_t Viewer::GetSkyRoom() const {
    return state.room == kAllRooms ? entranceRoom : static_cast<std::size_t>(state.room);
}

bool Viewer::IsShown(std::size_t room) const {
    return state.room == kAllRooms || state.room == static_cast<int>(room);
}

void Viewer::GoToEntrance() {
    const Scene::Place* place = scene.places.empty() ? nullptr : &scene.places[0];
    entranceRoom = 0;
    for (const Scene::Entrance& entrance : scene.entrances) {
        if (entrance.place < static_cast<int>(scene.places.size())) {
            place = &scene.places[entrance.place];
            entranceRoom = entrance.room < static_cast<int>(rooms.size()) ? static_cast<std::size_t>(entrance.room) : 0;
            break;
        }
    }
    if (place) {
        std::ranges::copy(place->position, first.position);
        first.facing = static_cast<float>(place->facing) * kPi / 180;
    }
    first.position[1] += kEyes;
}

LightSetting Viewer::GetSetting() const {
    if (scene.lights.empty()) {
        // Everything is as bright as its colours, and there is no fog.
        LightSetting even{};
        std::ranges::fill(even.roomsLight, 255);
        std::ranges::fill(even.actorsLight, 255);
        return even;
    }
    return scene.goesByTime ? GetLight(scene, state.day, GetTime(0, state.minutes), IsUpsideDown(name))
                            : GetLight(scene, state.setting);
}

void Viewer::GoToNextLight() {
    if (!scene.goesByTime) {
        state.setting = scene.lights.empty() ? 0 : (state.setting + 1) % static_cast<int>(scene.lights.size());
        return;
    }
    const int before = state.minutes;
    state.minutes = (before + kLightMinutes) % kWholeDayMinutes;
    if (before < kDayStart && state.minutes >= kDayStart) {
        state.day = state.day % kDayCount + 1;
    }
}

void Viewer::ReadInput() {
    PadState pad;
    ReadPad(&pad);
    if (pad.pressed & kPadStart) {
        const int room = state.room;
        state = first;
        state.room = room;
    }
    if (pad.pressed & kPadX) {
        state.room = state.room + 1 < static_cast<int>(rooms.size()) ? state.room + 1 : kAllRooms;
    }
    if (pad.pressed & kPadB) {
        GoToNextLight();
    }
    if (pad.pressed & kPadA) {
        state.hasFog = !state.hasFog;
    }
    if (pad.pressed & kPadY) {
        state.moves = !state.moves;
    }

    const auto direction = [&](unsigned more, unsigned less) {
        return static_cast<float>(((pad.held & more) != 0) - ((pad.held & less) != 0));
    };
    state.facing = std::remainder(state.facing + kLookSpeed * direction(kPadLeft, kPadRight), 2 * kPi);
    state.pitch = std::clamp(state.pitch + kLookSpeed * direction(kPadUp, kPadDown), -kSteepest, kSteepest);

    const float ahead = kFlySpeed * static_cast<float>(pad.y) / kCirclePadRange;
    const float aside = kFlySpeed * static_cast<float>(pad.x) / kCirclePadRange;
    const float sine = std::sin(state.facing);
    const float cosine = std::cos(state.facing);
    state.position[0] += ahead * std::cos(state.pitch) * sine - aside * cosine;
    state.position[1] += ahead * std::sin(state.pitch) + kFlySpeed * direction(kPadR, kPadL);
    state.position[2] += ahead * std::cos(state.pitch) * cosine + aside * sine;
}

void Viewer::Animate() {
    for (Room& room : rooms) {
        for (const RoomAnimation& one : room.animations) {
            float frame = 0; // where the game has not counted anything yet
            if (one.pace == Pace::kSteady) {
                frame = GetSteadyFrame(one.animation, state.frame / kScreenFrames);
            } else if (one.pace == Pace::kTimeOfDay) {
                frame = GetTimeFrame(state.day, GetTime(0, state.minutes));
            }
            Models::Animate(one.animation, frame, room.models[0]);
        }
    }
}

bool Viewer::DrawTop() {
    shown.clear();
    for (std::size_t i = 0; i < rooms.size(); i++) {
        if (IsShown(i)) {
            shown.insert(shown.end(), rooms[i].placed.begin(), rooms[i].placed.end());
        }
    }
    const LightSetting setting = GetSetting();
    const Models::Matrix view = Models::TurnUp(state.pitch) * Models::TurnRight(kPi - state.facing) *
                                Models::Move(-state.position[0], -state.position[1], -state.position[2]);
    Models::Surroundings surroundings = GetSurroundings(setting, view);
    surroundings.hasFog &= state.hasFog;
    Models::Surroundings actorSurroundings = surroundings;
    std::ranges::copy(setting.actorsLight, actorSurroundings.ambient);
    if (Moon& moon = rooms[GetSkyRoom()].moon; moon.IsThere()) {
        shown.push_back(moon.Show(state.day, GetTime(0, state.minutes), state.position));
        shown.back().surroundings = &actorSurroundings;
    }

    // The game clears the picture with black. With a foggy sky it then fills it with the colour of the fog, whether the
    // room hides the sky or not.
    unsigned background = 0x000000FF;
    if (scene.sky == Scene::Sky::kFoggy) {
        const auto [red, green, blue] = setting.fogColor;
        background |= static_cast<unsigned>(red) << 24 | static_cast<unsigned>(green) << 16 |
                      static_cast<unsigned>(blue) << 8;
    }
    Models::Backdrop backdrop{};
    if (HasSky()) {
        Sky::Look look{};
        std::ranges::copy(state.position, look.eye);
        look.view = view;
        look.colors = ChooseSky(scene.skyNumber, state.day, GetTime(0, state.minutes));
        look.sun = GetSun(GetTime(0, state.minutes), IsUpsideDown(name));
        look.hasSun = !rooms[GetSkyRoom()].hidesSun;
        std::ranges::copy(setting.fogColor, look.fogColor);
        look.frame = state.frame / kScreenFrames;
        backdrop = sky.Show(look, picture);
    }
    return picture.Draw(shown, GetCamera(setting, view), surroundings, background, backdrop);
}

void Viewer::DrawTouch() {
    Drawing::Canvas canvas(touch, kTouchWidth);
    canvas.Clear(kBackground);
    int y = 8;
    const auto write = [&](const std::string& text, const Color& color) {
        canvas.Text(8, y, Drawing::Shorten(text, kLineLength), color);
        y += kLineHeight;
    };
    write(name, kBlue);
    const std::string count = std::to_string(rooms.size());
    if (state.room == kAllRooms) {
        write(rooms.size() == 1 ? "its only room" : "all " + count + " rooms", kWhite);
    } else {
        write("room " + std::to_string(state.room) + " of 0 to " + std::to_string(rooms.size() - 1), kWhite);
    }

    y += 4;
    const std::string last = std::to_string(std::max<std::size_t>(scene.lights.size(), 1) - 1);
    if (HasTime()) {
        write("day " + std::to_string(state.day) + ", " + FormatTime(state.minutes), kWhite);
    }
    if (scene.lights.empty()) {
        write("no light settings", kWhite);
    } else if (scene.goesByTime) {
        const Choice choice =
            ChooseSettings(state.day, GetTime(0, state.minutes), static_cast<int>(scene.lights.size()));
        write("light setting " + std::to_string(choice.first) +
                  (choice.share > 0 ? ", " + std::to_string(static_cast<int>(choice.share * 100)) + "% on the way to " +
                                          std::to_string(choice.second)
                                    : ""), kWhite);
    } else {
        write("light setting " + std::to_string(state.setting) + " of 0 to " + last, kWhite);
    }
    const LightSetting setting = GetSetting();
    write(state.hasFog ? "fog from " + std::to_string(static_cast<int>(setting.fogNearest)) + " to " +
                             std::to_string(static_cast<int>(setting.fogFarthest))
                       : "fog off", kWhite);
    const auto round = [](float number) { return std::to_string(static_cast<int>(std::lround(number))); };
    const float(&at)[3] = state.position;
    write("at " + round(at[0]) + ", " + round(at[1]) + ", " + round(at[2]), kWhite);
    std::size_t animations = 0;
    for (std::size_t i = 0; i < rooms.size(); i++) {
        animations += IsShown(i) ? rooms[i].animations.size() : 0;
    }
    write(animations == 0 ? "no animations"
                          : std::to_string(animations) + (animations == 1 ? " animation" : " animations") +
                                (state.moves ? "" : ", stopped"), kWhite);

    // What does not look as in the game
    y += 4;
    constexpr int kHelpStart = 146;
    int more = 0; // that there is no space for
    const auto warn = [&](const std::string& text) {
        if (y + 2 * kLineHeight > kHelpStart) {
            more++;
        } else {
            write(text, kYellow);
        }
    };
    const char* feature = nullptr;
    for (int i = 0; (feature = GetMissingFeature(i)) != nullptr; i++) {
        warn(std::string("left out: ") + feature);
    }
    for (std::size_t i = 0; i < rooms.size(); i++) {
        if (!IsShown(i)) {
            continue;
        }
        const Room& room = rooms[i];
        if (room.models.empty()) {
            warn(room.name + " has no model");
        }
        if (!room.missing.empty()) {
            warn(room.name + " lacks " + room.missing);
        }
        if (room.waitsForActor) {
            warn(room.name + ": a texture waits for an actor");
        }
        if (std::ranges::any_of(room.animations, [](const RoomAnimation& one) { return one.pace == Pace::kGame; })) {
            warn(room.name + ": an animation waits for the game");
        }
    }
    if (more > 0) {
        write("and " + std::to_string(more) + " more", kYellow);
    }

    y = kHelpStart;
    for (const char* help : {"W A S D  fly", "arrows   look around", "Q E      down, up",
                             "I        next room, or all", "J        next light, or two hours later",
                             "K        fog", "U        stop or start what moves",
                             "Return   back to the entrance"}) {
        write(help, kGrey);
    }
}

bool Viewer::RunFrame() {
    ReadInput();
    Animate();
    if (!DrawTop()) {
        return false;
    }
    DrawTouch();
    if (!picture.Show()) {
        return false;
    }
    ShowImages(nullptr, touch.data());
    state.frame += state.moves;
    return true;
}

} // namespace Scenes
