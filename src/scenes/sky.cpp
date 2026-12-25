#include "scenes/sky.h"

#include <algorithm>
#include <iterator>
#include <string_view>

#include "assets/archive.h"
#include "assets/bytes.h"
#include "assets/vertex_colors.h"
#include "models/animation.h"
#include "scenes/animation.h"

namespace Scenes {
namespace {

using Assets::Archive;
using Assets::Model;
using Kind = Assets::Scene::Sky;

constexpr float kPi = 3.14159265f;

constexpr const char* kPath = "kankyo/sky.gar.lzs";
constexpr float kSize = 320;       // the dome is 173 wide in its file
constexpr float kFarthest = 56000; // that far one can see it, whatever the scene says

// The files' numbers, from the table at 0x621C98. They are those of fine weather: there are a dome, clouds and colours
// for two more kinds of weather behind each of them.
constexpr std::size_t kDome = 0;
constexpr std::size_t kClouds = 3;
constexpr std::size_t kStars = 9;
constexpr std::size_t kFoggyDome = 10;
constexpr std::size_t kDomeColors = 0;
constexpr std::size_t kCloudColors = 312;
constexpr std::size_t kDrift = 0;
constexpr std::size_t kSetCount = 26;
constexpr std::size_t kWeatherCount = 3;

// The constants of the sky's materials that the game sets: what everything is multiplied with, and one star that only
// actors make shine
constexpr std::size_t kStrength = 4;
constexpr std::size_t kActorsStar = 5;

// The sets of colours that a scene's sky has, by its number
struct SkyColors {
    int set; // the first one
    enum { kOneForEachDay, kOneForAllDays, kAlwaysDay, kAlwaysNight } use;
};
constexpr SkyColors kSkies[] = {
    {0, SkyColors::kOneForEachDay},  {3, SkyColors::kOneForEachDay},  {6, SkyColors::kOneForEachDay},
    {9, SkyColors::kOneForEachDay},  {14, SkyColors::kOneForAllDays}, {16, SkyColors::kOneForAllDays},
    {0, SkyColors::kAlwaysDay},      {17, SkyColors::kOneForEachDay}, {20, SkyColors::kOneForEachDay},
    {2, SkyColors::kAlwaysNight},    {23, SkyColors::kOneForEachDay},
};

const Archive::File& GetFile(const Archive& archive, std::string_view type, std::size_t number) {
    const auto found = std::ranges::find(archive.types, type, &Archive::Type::name);
    Assets::Require(found != archive.types.end() && number < found->files.size(), "a file is missing in it");
    return archive.files[found->files[number]];
}

// A colour as the materials have it, with red in the lowest byte
unsigned PackColor(int red, int green, int blue, float alpha) {
    return static_cast<unsigned>(red | green << 8 | blue << 16) | static_cast<unsigned>(alpha * 255) << 24;
}

} // namespace

// As the game's functions Environment_NewDay, at 0x412CA8, and at 0x175C74 and 0x173D8C have it
Choice ChooseSky(int number, int day, int time) {
    if (number >= static_cast<int>(std::size(kSkies))) {
        number = 0;
        day = 1;
    }
    const SkyColors& sky = kSkies[number];
    const int first = sky.set * kDayPartCount;
    if (sky.use == SkyColors::kAlwaysDay) {
        return {first + kDayPart, first + kDayPart, 0};
    }
    if (sky.use == SkyColors::kAlwaysNight) {
        return {first + kNightPart, first + kNightPart, 0};
    }
    if (sky.use == SkyColors::kOneForAllDays) {
        Choice choice = ChooseDayParts(1, time);
        choice.second = choice.second == kNextMorning ? kMorningPart : choice.second;
        return {first + choice.first, first + choice.second, choice.share};
    }
    // The morning after one of the days is the first part of the next set.
    const int today = first + (day - 1) * kDayPartCount;
    const Choice choice = ChooseDayParts(day, time);
    if (choice.second == kNextMorning && day == kDayCount) { // there is no fourth morning
        return {today + kNightPart, today + kNightPart, 0};
    }
    return {today + choice.first, today + choice.second, choice.share};
}

bool DoesSkyChange(int number) {
    return ChooseSky(number, 1, 0).first != ChooseSky(number, 1, kWholeDay / 2).first;
}

float GetStarlight(const Choice& sky) {
    return (sky.first % kDayPartCount == kNightPart ? 1 - sky.share : 0) +
           (sky.second % kDayPartCount == kNightPart ? sky.share : 0);
}

std::string Sky::Load(const std::filesystem::path& files, Kind newKind, bool isUpsideDown, Models::Picture& picture) {
    kind = Kind::kNone;
    std::string data;
    if (!Models::ReadFile(files / kPath, data)) {
        return std::string(kPath) + " can't be read";
    }
    Archive archive;
    std::string error = Assets::ReadArchive(data, archive);

    const auto loadPart = [&](Part& part, std::size_t number, float turned) {
        part = {};
        const std::string& file = GetFile(archive, "cmb", number).data;
        if (error = Assets::ReadModel(file, part.model); !error.empty()) {
            throw error.c_str();
        }
        part.address = picture.AddFile(file);
        Assets::Require(part.address != 0, "there is no more space in the graphics memory");
        part.bones = Models::GetBones(part.model);
        const float angles[3] = {0, 0, turned};
        for (Models::Matrix& place : part.bones.places) {
            place = Models::Scale(kSize, kSize, kSize) * Models::Turn(angles) * place;
        }
    };
    // Each of these models has one shape.
    const auto loadColors = [&](Part& part, std::size_t number, std::size_t first) {
        constexpr const char* kUnfit = "it has colours that do not fit";
        Assets::Require(!part.model.shapes.empty(), kUnfit);
        const Model::Attribute& own = part.model.shapes[0].attributes[Model::kColor];
        Assets::Require(!own.isConstant && own.type == 1 && own.count == 4, kUnfit);
        part.colorsAddress = part.address + static_cast<unsigned>(own.offset);
        for (std::size_t i = 0; i < kSetCount * kDayPartCount; i++) {
            const std::size_t file = first + i / kDayPartCount * kWeatherCount * kDayPartCount + i % kDayPartCount;
            std::string_view colors;
            if (error = Assets::ReadVertexColors(GetFile(archive, "colb", file).data, colors); !error.empty()) {
                throw error.c_str();
            }
            Assets::Require(Assets::Contains(GetFile(archive, "cmb", number).data, own.offset, colors.size()) &&
                                (i == 0 || colors.size() == part.colors[0].size()), kUnfit);
            part.colors.emplace_back(colors);
        }
    };
    try {
        Assets::Require(error.empty(), error.c_str());
        const float turned = isUpsideDown ? kPi : 0;
        if (newKind == Kind::kFoggy) {
            loadPart(dome, kFoggyDome, turned);
        } else {
            loadPart(dome, kDome, turned);
            loadColors(dome, kDome, kDomeColors);
            loadPart(clouds, kClouds, turned);
            loadColors(clouds, kClouds, kCloudColors);
            loadPart(stars, kStars, turned * 0.01f); // the game's function at 0x196C6C hardly turns them
            error = Assets::ReadMaterialAnimation(GetFile(archive, "cmab", kDrift).data, drift);
            Assets::Require(error.empty(), error.c_str());
        }
    } catch (const char* reason) {
        return std::string(kPath) + ": " + reason;
    }
    kind = newKind;
    return "";
}

void Sky::SetColors(const Part& part, const Choice& choice, Models::Picture& picture) {
    const std::string& first = part.colors[static_cast<std::size_t>(choice.first)];
    const std::string& second = part.colors[static_cast<std::size_t>(choice.second)];
    mixed.resize(first.size());
    std::ranges::transform(first, second, mixed.begin(), [&](char from, char to) {
        return static_cast<char>(Mix(static_cast<unsigned char>(from), static_cast<unsigned char>(to), choice.share));
    });
    picture.Change(part.colorsAddress, mixed);
}

void Sky::SetStrength(Part& part, float strength) {
    for (Model::Material& material : part.model.materials) {
        material.constants[kStrength] = PackColor(255, 255, 255, strength);
        material.constants[kActorsStar] = PackColor(255, 255, 255, 0);
    }
}

void Sky::AddPart(const Part& part, const Look& look) {
    shown.push_back({&part.model, &part.bones, part.address, {look.eye[0], look.eye[1], look.eye[2]}});
}

// As the game's functions at 0x1971D8 and 0x196C6C do it
Models::Backdrop Sky::Show(const Look& look, Models::Picture& picture) {
    shown.clear();
    if (kind == Kind::kFoggy) {
        // The game draws it white, and then fills the screen with the colour of the fog (0x172D18). The dome is all
        // around, so it can have that colour itself.
        for (Model::Material& material : dome.model.materials) {
            material.constants[kStrength] = PackColor(look.fogColor[0], look.fogColor[1], look.fogColor[2], 1);
        }
        AddPart(dome, look);
    } else if (kind == Kind::kClear) {
        SetColors(dome, look.colors, picture);
        SetStrength(dome, 1);
        AddPart(dome, look);
        if (const float starlight = GetStarlight(look.colors); look.hasStars && starlight > 0) {
            if (look.frame != twinkled) {
                twinkled = look.frame;
                twinkle = static_cast<float>(random()) / static_cast<float>(std::minstd_rand::max());
            }
            SetStrength(stars, (0.7f + 0.3f * twinkle) * starlight);
            AddPart(stars, look);
        }
        SetColors(clouds, look.colors, picture);
        SetStrength(clouds, 1);
        Models::Animate(drift, GetSteadyFrame(drift, look.frame), clouds.model);
        AddPart(clouds, look);
    }
    return {shown, kFarthest};
}

} // namespace Scenes
