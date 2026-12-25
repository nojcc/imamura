// Checks the code against the player's own copy of the game, which IMAMURA_IMAGE names. Without it, every case is
// skipped. Prints counts only.
#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <set>
#include <string>
#include <string_view>

#include "assets/archive.h"
#include "assets/bytes.h"
#include "assets/compression.h"
#include "assets/extract.h"
#include "assets/material_animation.h"
#include "assets/model.h"
#include "assets/scene.h"
#include "assets/textures.h"
#include "assets/vertex_colors.h"
#include "imamura/file.h"
#include "test.h"

using namespace Imamura;

static const char* imagePath;

static Image* Open() {
    const char* error = nullptr;
    Image* image = OpenImage(imagePath, &error);
    if (!image) {
        std::fprintf(stderr, "IMAMURA_IMAGE: %s\n", error);
    }
    CHECK(image);
    CHECK(Assets::CheckVersion(image, Assets::kUsa11) == "");
    return image;
}

// Every file starts like one of the formats docs/asset_tools.md lists.
static void Formats() {
    using namespace std::string_view_literals;
    constexpr std::string_view kMagics[] = {"GAR\2"sv, "LzS\1"sv, "ZSI\t"sv, "ctxb"sv, "GMSG"sv, "GZFX"sv, "MFPJ"sv,
                                            "scd\1"sv, "JHNT"sv, "JSLD"sv, "CSAR"sv, "CSTM"sv, "DVLB"sv,
                                            "\x4C\x32\xAA\xAB"sv};
    int counts[std::size(kMagics)] = {};
    int others = 0;
    unsigned long long total = 0;
    Image* image = Open();
    const int count = GetImageFileCount(image);
    for (int i = 0; i < count; i++) {
        char start[4];
        CHECK(ReadImageFile(image, i, 0, start, 4));
        const auto found = std::ranges::find(kMagics, std::string_view(start, 4));
        if (found != std::end(kMagics)) {
            counts[found - kMagics]++;
        } else {
            const std::string_view path = GetImageFilePath(image, i);
            CHECK(path.ends_with(".raw") || path.ends_with(".ptxb"));
            others++;
        }
        total += GetImageFileSize(image, i);
    }
    CloseImage(image);
    std::printf("%d files, %llu bytes, %d without a magic\n", count, total, others);
    CHECK(count == 1851 && total == 645180086 && others == 7);
    CHECK(counts[0] == 515 && counts[1] == 400 && counts[2] == 242);
}

// Every packed file unpacks to the size it gives, and every archive is written back with the bytes it was read from, so
// nothing in it is left unexplained.
static void Archives() {
    int packed = 0, archives = 0, files = 0;
    unsigned long long total = 0;
    Image* image = Open();
    std::string data, unpacked;
    for (int i = 0; i < GetImageFileCount(image); i++) {
        data.resize(GetImageFileSize(image, i));
        CHECK(ReadImageFile(image, i, 0, data.data(), data.size()));
        if (Assets::IsPacked(data)) {
            CHECK(Assets::Unpack(data, unpacked) == "");
            data.swap(unpacked);
            packed++;
            total += data.size();
            CHECK(!Assets::IsPacked(data));
        }
        if (Assets::IsArchive(data)) {
            Assets::Archive archive;
            CHECK(Assets::ReadArchive(data, archive) == "" && Assets::WriteArchive(archive) == data);
            archives++;
            files += static_cast<int>(archive.files.size());
        }
    }
    CloseImage(image);
    std::printf("%d packed files, %llu bytes unpacked; %d archives, %d files in them\n", packed, total,
                archives, files);
    CHECK(packed == 400 && total == 137121800 && archives == 623);
}

// Every texture is found and every level of it decodes. The counts are those of docs/textures.md.
static void Textures() {
    struct Holder {
        const char* name;
        int expected;
        int count = 0;
    };
    Holder rooms{"models of rooms", 5365}, models{"models in archives", 3081}, files{"files of their own", 446},
        members{"files in archives", 272}, slides{"hint slides", 83}, effects{"gfb", 12}, fonts{"font sheets", 3};
    int counts[kTextureFormatCount] = {};
    std::set<std::string> different[kTextureFormatCount];
    int images = 0;
    unsigned long long pixels = 0;
    Image* image = Open();
    std::string data, unpacked;
    std::vector<Assets::Texture> textures;
    for (int i = 0; i < GetImageFileCount(image); i++) {
        char start[4];
        CHECK(ReadImageFile(image, i, 0, start, 4));
        if (!Assets::IsPacked({start, 4}) && !Assets::CanHoldTextures({start, 4})) {
            continue;
        }
        data.resize(GetImageFileSize(image, i));
        CHECK(ReadImageFile(image, i, 0, data.data(), data.size()));
        if (Assets::IsPacked(data)) {
            CHECK(Assets::Unpack(data, unpacked) == "");
            data.swap(unpacked);
        }
        const std::string error = Assets::ListTextures(data, textures);
        if (!error.empty()) {
            std::fprintf(stderr, "file %d: %s\n", i, error.c_str());
        }
        CHECK(error.empty());
        for (const Assets::Texture& texture : textures) {
            const bool isInArchive = Assets::IsArchive(data);
            const bool isModel = texture.name.find(".cmb") != std::string::npos;
            const bool isEffect = texture.name.find(".gfb") != std::string::npos;
            Holder& holder = isInArchive ? (isModel ? models : isEffect ? effects : members)
                             : data.starts_with("ZSI") ? rooms
                             : data.starts_with("JSLD") ? slides
                             : data.starts_with("GZFX") ? fonts : files;
            holder.count++;
            counts[texture.format]++;
            Sha256 hash;
            hash.Add(&texture.width, sizeof(int));
            hash.Add(&texture.height, sizeof(int));
            hash.Add(data.data() + texture.offset, texture.size);
            unsigned char result[kSha256Size];
            hash.Finish(result);
            different[texture.format].insert(Assets::FormatHash(result));
            for (int level = 0; level < texture.levels; level++) {
                const std::vector<unsigned char> decoded = Assets::DecodeLevel(data, texture, level);
                CHECK(!decoded.empty());
                images++;
                pixels += decoded.size() / 4;
            }
        }
    }
    CloseImage(image);
    const auto holders = {&rooms, &models, &files, &members, &slides, &effects, &fonts};
    for (const Holder* holder : holders) {
        std::printf("%5d in %s\n", holder->count, holder->name);
    }
    for (int i = 0; i < kTextureFormatCount; i++) {
        std::printf("%5d %-8s %5zu different\n", counts[i], GetTextureFormatName(static_cast<TextureFormat>(i)),
                    different[i].size());
    }
    std::printf("%d images with the smaller levels, %llu pixels\n", images, pixels);
    std::fflush(stdout);

    for (const Holder* holder : holders) {
        CHECK(holder->count == holder->expected);
    }
    // By the number of the format: how many there are, and how many different ones
    constexpr int kCounts[kTextureFormatCount][2] = {
        {15, 12},   {0, 0},   {21, 17}, {525, 335}, {33, 24}, {34, 28},     {0, 0},
        {497, 314}, {14, 12}, {2, 2},   {0, 0},     {3, 3},   {6142, 3861}, {1976, 1381},
    };
    for (int i = 0; i < kTextureFormatCount; i++) {
        CHECK(counts[i] == kCounts[i][0] && static_cast<int>(different[i].size()) == kCounts[i][1]);
    }
    CHECK(images == 20445);
}

// Every model is read. The counts are those of docs/graphics.md.
static void Models() {
    int models = 0, materials = 0, shapes = 0, draws = 0, narrow = 0, moving = 0, lit = 0, inFog = 0, curves = 0;
    Image* image = Open();
    std::string data, unpacked;
    for (int i = 0; i < GetImageFileCount(image); i++) {
        char start[4];
        CHECK(ReadImageFile(image, i, 0, start, 4));
        if (!Assets::IsPacked({start, 4}) && !Assets::CanHoldTextures({start, 4})) {
            continue;
        }
        data.resize(GetImageFileSize(image, i));
        CHECK(ReadImageFile(image, i, 0, data.data(), data.size()));
        if (Assets::IsPacked(data)) {
            CHECK(Assets::Unpack(data, unpacked) == "");
            data.swap(unpacked);
        }
        for (std::size_t at = data.find("cmb "); at != std::string::npos; at = data.find("cmb ", at + 4)) {
            if (!Assets::Contains(data, at, 0x48) || Assets::Read32(data, at + 8) != 10) {
                continue; // these letters are in names, too
            }
            Assets::Model model;
            const std::string error =
                Assets::ReadModel(std::string_view(data).substr(at, Assets::Read32(data, at + 4)), model);
            if (!error.empty()) {
                std::fprintf(stderr, "file %d: %s\n", i, error.c_str());
            }
            CHECK(error.empty());
            models++;
            materials += static_cast<int>(model.materials.size());
            shapes += static_cast<int>(model.shapes.size());
            curves += static_cast<int>(model.curves.size());
            for (const Assets::Model::Material& material : model.materials) {
                lit += material.hasPixelLighting;
                inFog += material.hasFog;
            }
            for (const Assets::Model::Shape& shape : model.shapes) {
                for (const Assets::Model::Part& part : shape.parts) {
                    draws++;
                    narrow += !part.hasWideIndices;
                    moving += part.bones.size() > 1;
                }
            }
        }
    }
    CloseImage(image);
    std::printf("%d models, %d materials, %d shapes, %d draws: %d with indices of 8 bits, %d with several bones\n",
                models, materials, shapes, draws, narrow, moving);
    std::printf("%d materials with lighting, %d with fog, %d curves\n", lit, inFog, curves);
    std::fflush(stdout);
    CHECK(models == 1788 && materials == 8278 && shapes == 10027 && draws == 10475);
    CHECK(narrow == 8065 && moving == 1205);
    CHECK(lit == 7895 && inFog == 6528 && curves == 753);
}

// Every scene and room is read, and the scenes name the rooms there are. The counts are those of docs/scenes.md.
static void Scenes() {
    int scenes = 0, rooms = 0, headers = 0, lights = 0, byTime = 0, fixed = 0, named = 0, models = 0;
    int clear = 0, foggy = 0, withoutSky = 0, withoutSun = 0;
    std::set<std::string> paths, roomNames;
    Image* image = Open();
    std::string data, unpacked;
    for (int i = 0; i < GetImageFileCount(image); i++) {
        const std::string path = GetImageFilePath(image, i);
        paths.insert(path.substr(path.find_first_not_of('/')));
        if (!path.ends_with(".zsi")) {
            continue;
        }
        data.resize(GetImageFileSize(image, i));
        CHECK(ReadImageFile(image, i, 0, data.data(), data.size()));
        if (Assets::IsPacked(data)) {
            CHECK(Assets::Unpack(data, unpacked) == "");
            data.swap(unpacked);
        }
        Assets::Scene scene;
        const std::string error = Assets::ReadScene(data, scene);
        if (!error.empty()) {
            std::fprintf(stderr, "file %d: %s\n", i, error.c_str());
        }
        CHECK(error.empty());
        headers += static_cast<int>(scene.headers.size());
        const auto used = std::ranges::find_if(scene.headers, [](const Assets::Scene::Header& header) {
            return !header.lights.empty() || !header.models.empty();
        });
        const Assets::Scene::Header& first = used == scene.headers.end() ? scene.headers.front() : *used;
        lights += static_cast<int>(first.lights.size());
        if (!first.lights.empty()) {
            scenes++;
            (first.goesByTime ? byTime : fixed)++;
            clear += first.sky == Assets::Scene::Sky::kClear;
            foggy += first.sky == Assets::Scene::Sky::kFoggy;
            CHECK(!first.places.empty() && !first.entrances.empty() && !first.rooms.empty());
        } else {
            rooms++;
            models += static_cast<int>(first.models.size());
            withoutSky += first.hidesSky;
            withoutSun += first.hidesSun;
        }
        named += static_cast<int>(first.rooms.size());
        roomNames.insert(first.rooms.begin(), first.rooms.end());
    }
    CloseImage(image);
    std::printf("%d scenes, %d rooms, %d lists of commands\n", scenes, rooms, headers);
    std::printf("%d light settings, %d scenes by the time of day, %d with a fixed one\n", lights, byTime, fixed);
    std::printf("%d rooms named, %d models\n", named, models);
    std::printf("%d scenes with a clear sky, %d with a foggy one\n", clear, foggy);
    std::printf("%d rooms hide the sky, %d the sun\n", withoutSky, withoutSun);
    std::fflush(stdout);
    CHECK(scenes == 111 && rooms == 313 && headers == 636);
    CHECK(lights == 1621 && byTime == 56 && fixed == 55 && named == 313 && models == 311);
    CHECK(clear == 55 && foggy == 11 && withoutSky == 217 && withoutSun == 223);
    for (const std::string& room : roomNames) {
        CHECK(paths.contains(room));
    }
}

// Every animation of materials and every file of vertex colours is read. The counts are those of docs/scenes.md.
static void Animations() {
    int animations = 0, curves = 0, repeating = 0, ofRooms = 0, forWater = 0, colors = 0;
    int kinds[11] = {}, kindsOfRooms[11] = {}, curveKinds[4] = {};
    std::set<std::string> scenes;
    Image* image = Open();
    std::string data, unpacked;
    for (int i = 0; i < GetImageFileCount(image); i++) {
        data.resize(GetImageFileSize(image, i));
        CHECK(ReadImageFile(image, i, 0, data.data(), data.size()));
        if (Assets::IsPacked(data)) {
            CHECK(Assets::Unpack(data, unpacked) == "");
            data.swap(unpacked);
        }
        if (!Assets::IsArchive(data)) {
            continue;
        }
        Assets::Archive archive;
        CHECK(Assets::ReadArchive(data, archive) == "");
        for (const Assets::Archive::File& file : archive.files) {
            if (std::string_view read; file.path.ends_with(".colb")) {
                CHECK(Assets::ReadVertexColors(file.data, read) == "");
                colors++;
            }
            if (!file.path.ends_with(".cmab")) {
                continue;
            }
            Assets::MaterialAnimation animation;
            const std::string error = Assets::ReadMaterialAnimation(file.data, animation);
            if (!error.empty()) {
                std::fprintf(stderr, "file %d: %s\n", i, error.c_str());
            }
            CHECK(error.empty());
            const bool isOfRoom = file.path.starts_with("ROOM");
            const bool isForWater = file.path.ends_with("_w.cmab");
            animations++;
            repeating += animation.repeats;
            ofRooms += isOfRoom;
            forWater += isOfRoom && isForWater;
            if (isOfRoom) {
                scenes.insert(GetImageFilePath(image, i));
            }
            for (const Assets::MaterialAnimation::Change& change : animation.changes) {
                kinds[change.kind]++;
                kindsOfRooms[change.kind] += isOfRoom && !isForWater;
                for (const Assets::MaterialAnimation::Curve& curve : change.curves) {
                    curves += !curve.keys.empty();
                    curveKinds[curve.kind] += !curve.keys.empty();
                }
            }
        }
    }
    CloseImage(image);
    std::printf("%d animations of materials, %d repeat, %d curves\n", animations, repeating, curves);
    std::printf("%d of them for the rooms of %zu scenes, %d for their water\n", ofRooms, scenes.size(), forWater);
    for (int i = 1; i < 11; i++) {
        std::printf("kind %2d: %4d changes, %3d of them in rooms\n", i, kinds[i], kindsOfRooms[i]);
    }
    std::printf("curves: %d straight, %d smooth, %d with jumps\n", curveKinds[1], curveKinds[2], curveKinds[3]);
    std::printf("%d files of vertex colours\n", colors);
    std::fflush(stdout);
    CHECK(colors == 632);
    CHECK(animations == 629 && repeating == 242 && curves == 3475);
    CHECK(ofRooms == 168 && scenes.size() == 68 && forWater == 13);
    constexpr int kKinds[11] = {0, 1773, 150, 4, 345, 54, 29, 2, 5, 4, 0};
    constexpr int kKindsOfRooms[11] = {0, 902, 0, 0, 41, 7, 2, 0, 0, 0, 0};
    CHECK(std::ranges::equal(kinds, kKinds) && std::ranges::equal(kindsOfRooms, kKindsOfRooms));
    CHECK(curveKinds[1] == 2620 && curveKinds[2] == 705 && curveKinds[3] == 150);
}

// Extracts the game, checks the folder and removes it again.
static void Extract() {
    const std::filesystem::path folder = std::filesystem::current_path() / "local_test_game";
    Image* image = Open();
    const std::string error = Assets::Extract(image, Assets::kUsa11, folder);
    std::printf("%s\n", error.empty() ? "extracted" : error.c_str());
    CHECK(error.empty() && Assets::CheckFolder(folder, Assets::kUsa11) == "");

    // Every file is found by the name the game would use, and holds what it has in the image, unpacked.
    CHECK(MountFolder("rom", Assets::GetFilesFolder(folder).string().c_str()));
    const int count = GetImageFileCount(image);
    unsigned long long total = 0;
    std::string expected, unpacked, read;
    for (int i = 0; i < count; i++) {
        expected.resize(GetImageFileSize(image, i));
        CHECK(ReadImageFile(image, i, 0, expected.data(), expected.size()));
        if (Assets::IsPacked(expected)) {
            CHECK(Assets::Unpack(expected, unpacked) == "");
            expected.swap(unpacked);
        }
        File* file = nullptr;
        CHECK(OpenFile((std::string("rom:") + GetImageFilePath(image, i)).c_str(), &file) == kOpened);
        read.resize(static_cast<std::size_t>(GetFileSize(file)));
        CHECK(ReadFile(file, 0, read.data(), GetFileSize(file)) == GetFileSize(file) && read == expected);
        CloseFile(file);
        total += read.size();
    }
    std::printf("%d files read by name, %llu bytes\n", count, total);
    CHECK(count == 1851);
    UnmountFolder("rom");
    CloseImage(image);
    std::filesystem::remove_all(folder);
}

int main(int argc, char** argv) {
    imagePath = std::getenv("IMAMURA_IMAGE");
    if (!imagePath || !*imagePath) {
        std::printf("IMAMURA_IMAGE is not set\n");
        return 77;
    }
    const TestCase cases[] = {
        {"formats", Formats},
        {"archives", Archives},
        {"textures", Textures},
        {"models", Models},
        {"scenes", Scenes},
        {"animations", Animations},
        {"extract", Extract},
    };
    return RunCase(cases, argc, argv);
}
