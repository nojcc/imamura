#include "assets/scene.h"

#include <algorithm>

#include "assets/bytes.h"
#include "scene_builder.h"
#include "test.h"

using Assets::Scene;

static Scene Read(const std::string& data) {
    Scene scene;
    const std::string error = Assets::ReadScene(data, scene);
    if (!error.empty()) {
        std::fprintf(stderr, "%s\n", error.c_str());
    }
    CHECK(error.empty() && !scene.headers.empty());
    return scene;
}

static std::string Fail(const std::string& data) {
    Scene scene;
    scene.headers.resize(1);
    const std::string error = Assets::ReadScene(data, scene);
    CHECK(!error.empty() && scene.headers.empty());
    return error;
}

static bool Fails(const std::string& data, const char* why) {
    return Fail(data).find(why) != std::string::npos;
}

static bool IsEqual(const int (&numbers)[3], int x, int y, int z) {
    return numbers[0] == x && numbers[1] == y && numbers[2] == z;
}

// Leaves no room for a zero at the end
static const std::string kLongestName = "scenes/" + std::string(0x34 - 5 - 7 - 4, 'x') + ".zsi";

static MadeHeader MakeSceneHeader() {
    MadeHeader header;
    header.rooms = {"scenes/made_0_info.zsi", kLongestName};
    header.places = {{{1, 2, 3}, 90}, {{-100, 32767, -32768}, 270}, {{0, 0, 0}, 359}};
    header.entrances = {{2, 0}, {1, 1}};
    header.lights = {{}, {{1, 2, 3}, {4, 5, 6}, {{127, -128, -1}, {7, 0, -7}}, {{250, 251, 252}, {253, 254, 255}},
                          {200, 100, 0}, 1023, 12800.5f, 25600}};
    header.goesByTime = true;
    return header;
}

static void OfScene() {
    const Scene scene = Read(SceneBuilder{{MakeSceneHeader()}}.Build());
    CHECK(scene.headers.size() == 1);
    const Scene::Header& header = scene.headers[0];
    CHECK(header.rooms.size() == 2 && header.rooms[0] == "scenes/made_0_info.zsi");
    CHECK(header.rooms[1] == kLongestName && header.models.empty());

    CHECK(header.places.size() == 3 && IsEqual(header.places[0].position, 1, 2, 3));
    CHECK(IsEqual(header.places[1].position, -100, 32767, -32768));
    CHECK(header.places[0].facing == 90 && header.places[1].facing == 270 && header.places[2].facing == 359);
    CHECK(header.entrances.size() == 2 && header.entrances[0].place == 2 && header.entrances[0].room == 0);
    CHECK(header.entrances[1].place == 1 && header.entrances[1].room == 1);

    CHECK(header.goesByTime && header.lights.size() == 2);
    const Scene::LightSetting& light = header.lights[1];
    CHECK(IsEqual(light.actorsLight, 1, 2, 3) && IsEqual(light.roomsLight, 4, 5, 6));
    CHECK(IsEqual(light.lights[0].direction, 127, -128, -1) && IsEqual(light.lights[1].direction, 7, 0, -7));
    CHECK(IsEqual(light.lights[0].color, 250, 251, 252) && IsEqual(light.lights[1].color, 253, 254, 255));
    CHECK(IsEqual(light.fogColor, 200, 100, 0) && light.fogNearest == 1023);
    CHECK(light.fogFarthest == 12800.5f && light.farthest == 25600 && header.lights[0].fogNearest == 1000);
}

static void OfRoom() {
    for (const bool isFlat : {false, true}) {
        MadeHeader made;
        made.models = {{"cmb first", {10, -20, 30}}, {"cmb second", {-1, 0, 1}}};
        made.hasFlatModels = isFlat;
        const std::string data = SceneBuilder{{made}}.Build();
        const Scene::Header header = Read(data).headers[0];
        CHECK(header.models.size() == 2 && header.rooms.empty() && header.lights.empty() && !header.goesByTime);
        CHECK(data.substr(header.models[0].offset, 9) == "cmb first");
        CHECK(data.substr(header.models[1].offset, 10) == "cmb second");
        CHECK(isFlat ? IsEqual(header.models[0].position, 0, 0, 0) : IsEqual(header.models[0].position, 10, -20, 30));
        CHECK(isFlat ? IsEqual(header.models[1].position, 0, 0, 0) : IsEqual(header.models[1].position, -1, 0, 1));
    }

    // An entry can have a second model, or none.
    MadeHeader made;
    made.models = {{"cmb one"}, {"cmb two"}};
    std::string data = SceneBuilder{{made}}.Build();
    const std::size_t first = Read(data).headers[0].models[0].offset;
    Bytes changed{data};
    const std::size_t entries = 0x10 + Assets::Read32(data, Assets::Read32(data, 0x14) + 0x10 + 4);
    changed.Put32(entries + 8, 0);
    changed.Put32(entries + 16 + 12, first - 0x10);
    const std::vector<Scene::RoomModel> models = Read(changed.data).headers[0].models;
    CHECK(models.size() == 2 && models[0].offset != first && models[1].offset == first);

    CHECK(Read(SceneBuilder{}.Build()).headers[0].models.empty());
}

// A scene says which sky it has, and a room whether it can be seen.
static void Skies() {
    MadeHeader made = MakeSceneHeader();
    CHECK(Read(SceneBuilder{{made}}.Build()).headers[0].sky == Scene::Sky::kNone);
    made.sky = 1;
    made.skyNumber = 10;
    const Scene::Header clear = Read(SceneBuilder{{made}}.Build()).headers[0];
    CHECK(clear.sky == Scene::Sky::kClear && clear.skyNumber == 10 && clear.goesByTime);
    made.sky = 2;
    CHECK(Read(SceneBuilder{{made}}.Build()).headers[0].sky == Scene::Sky::kFoggy);
    made.sky = 29; // only the two lowest bits count
    CHECK(Read(SceneBuilder{{made}}.Build()).headers[0].sky == Scene::Sky::kClear);
    made.sky = 3;
    CHECK(Fails(SceneBuilder{{made}}.Build(), "sky"));

    MadeHeader room;
    room.models = {{"cmb "}};
    for (int i = 0; i < 4; i++) {
        room.hidesSky = i & 1;
        room.hidesSun = i & 2;
        const Scene::Header header = Read(SceneBuilder{{room}}.Build()).headers[0];
        CHECK(header.hidesSky == room.hidesSky && header.hidesSun == room.hidesSun);
        CHECK(header.models.size() == 1 && header.sky == Scene::Sky::kNone);
    }
}

// A bit of an actor's number says for each angle whether it is one, or a number from -179 to 180.
static void Actors() {
    MadeHeader made;
    made.models = {{"cmb "}};
    made.actors = {{276, {1, -2, 32767}, {90, 270, 359}, 0xFFFF},
                   {0x8000 | 0x1FFF, {-1, 0, -32768}, {180, 181, 511}, 0x37F},
                   {0x4000, {0, 0, 0}, {181, 10, 360}},
                   {0x2000, {0, 0, 0}, {181, 181, 180}}};
    const std::string data = SceneBuilder{{made}}.Build();
    const std::vector<Scene::Actor> actors = Read(data).headers[0].actors;
    CHECK(actors.size() == 4 && actors[0].number == 276 && actors[1].number == 0x1FFF && actors[2].number == 0);
    CHECK(IsEqual(actors[0].position, 1, -2, 32767) && IsEqual(actors[1].position, -1, 0, -32768));
    CHECK(actors[0].parameters == 0xFFFF && actors[1].parameters == 0x37F && actors[2].parameters == 0);
    CHECK(IsEqual(actors[0].angles, 0x4000, -0x4000, -183) && IsEqual(actors[1].angles, -0x8000, -179, 27488));
    CHECK(IsEqual(actors[2].angles, -179, 1820, 0) && IsEqual(actors[3].angles, -32586, -32586, 180));
    CHECK(Read(SceneBuilder{{MakeSceneHeader()}}.Build()).headers[0].actors.empty());

    made.models.clear();
    const std::string only = SceneBuilder{{made}}.Build();
    CHECK(Fails(only.substr(0, only.size() - 1), "outside"));
}

// The first list may have nothing but the offsets of the others, and one of these may lead back to it.
static void FurtherHeaders() {
    MadeHeader room;
    room.models = {{"cmb "}};
    const Scene scene = Read(SceneBuilder{{{}, MakeSceneHeader(), room}}.Build());
    CHECK(scene.headers.size() == 3 && scene.headers[0].rooms.empty() && scene.headers[0].models.empty());
    CHECK(scene.headers[1].rooms.size() == 2 && scene.headers[1].goesByTime && scene.headers[1].models.empty());
    CHECK(scene.headers[2].models.size() == 1 && scene.headers[2].rooms.empty());

    // Further ones that name further ones
    Bytes nested{SceneBuilder{{{}, {}}}.Build()};
    const std::size_t second = 0x10 + 8 * 10;
    const std::size_t third = nested.Size() + 16;
    nested.Put32(third - 16, third - 0x10);
    nested.Put32(third - 12, second - 0x10);
    nested.Put64(third + 8, 0x14);
    nested.Put64(third, 0);
    nested.Put(third + 1, 0, 1);
    nested.Put(second, 0x18, 1);
    nested.Put(second + 1, 2, 1);
    nested.Put32(second + 4, third - 16 - 0x10);
    nested.Put64(second + 8, 0x14);
    CHECK(Read(nested.data).headers.size() == 3);
}

static void Refused() {
    const std::string data = SceneBuilder{{MakeSceneHeader()}}.Build();
    CHECK(Fails("", "not a scene") && Fails("ZSI\1" + data.substr(4), "not a scene"));
    CHECK(Fails(std::string("ZSI\t").append(12, '\0').append(8, '\2'), "do not end"));
    CHECK(Fails(data.substr(0, data.size() - 1), "outside"));

    MadeHeader made = MakeSceneHeader();
    made.lights[0].farthest = 0;
    CHECK(Read(SceneBuilder{{made}}.Build()).headers[0].lights[0].farthest == 0);
    made.lights[0].farthest = -1;
    CHECK(Fails(SceneBuilder{{made}}.Build(), "distance"));
    made.lights[0].farthest = std::bit_cast<float>(0x7FC00000);
    CHECK(Fails(SceneBuilder{{made}}.Build(), "distance"));
    made.lights[0] = {.fogFarthest = std::bit_cast<float>(0x7F800000)};
    CHECK(Fails(SceneBuilder{{made}}.Build(), "distance"));

    made = {};
    made.models = {{"ctxb"}};
    CHECK(Fails(SceneBuilder{{made}}.Build(), "model"));
    made.models = {{"cmb "}};
    Bytes room{SceneBuilder{{made}}.Build()};
    room.Put(0x10 + Assets::Read32(room.data, 0x14), 1, 1);
    CHECK(Fails(room.data, "kind"));

    // Cut off in the middle of a place, before its direction
    made = {};
    made.places = {{{1, 2, 3}, 90}};
    const std::string places = SceneBuilder{{made}}.Build();
    CHECK(Fails(places.substr(0, places.size() - 6), "outside"));

    const std::size_t rooms = data.find("rom:/");
    std::string changed = data;
    changed[rooms] = 'R';
    CHECK(Fails(changed, "name of a room"));
}

// Whatever is wrong with a file, reading it ends, and what it gives can be used.
static void Damaged() {
    MadeHeader room;
    room.models = {{"cmb one"}, {"cmb two"}};
    const std::string data = SceneBuilder{{room, MakeSceneHeader()}}.Build();
    const auto readAll = [](const std::string& changed) {
        Scene scene;
        if (!Assets::ReadScene(changed, scene).empty()) {
            CHECK(scene.headers.empty());
            return;
        }
        CHECK(!scene.headers.empty());
        for (const Scene::Header& header : scene.headers) {
            for (const Scene::RoomModel& model : header.models) {
                CHECK(changed.compare(model.offset, 4, "cmb ") == 0);
            }
        }
    };
    for (std::size_t size = 0; size < data.size(); size++) {
        readAll(data.substr(0, size));
    }
    for (std::size_t i = 0; i < data.size(); i++) {
        for (const int value : {0x00, 0x04, 0x06, 0x0A, 0x0F, 0x14, 0x18, 0x40, 0x7F, 0x80, 0xFF}) {
            std::string changed = data;
            changed[i] = static_cast<char>(value);
            readAll(changed);
        }
    }
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"scene", OfScene},     {"room", OfRoom},       {"further_headers", FurtherHeaders},
        {"skies", Skies},       {"actors", Actors},     {"refused", Refused},   {"damaged", Damaged},
    };
    return RunCase(cases, argc, argv);
}
