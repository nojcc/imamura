#include "assets/scene.h"

#include <algorithm>
#include <cmath>

#include "assets/bytes.h"

namespace Assets {
namespace {

using namespace std::string_view_literals;

constexpr std::size_t kStart = 0x10; // of the first list of commands. The offsets in the file count from here
constexpr std::size_t kCommandSize = 8;
constexpr std::size_t kPlaceSize = 0x10;
constexpr std::size_t kActorSize = 0x10;
constexpr std::size_t kRoomNameSize = 0x34;
constexpr std::size_t kLightSize = 0x20;
constexpr std::string_view kTopFolder = "rom:/"sv;
constexpr std::size_t kMostHeaders = 256;

enum Command {
    kPlaces = 0x00,
    kActors = 0x01,
    kRooms = 0x04,
    kEntrances = 0x06,
    kModels = 0x0A,
    kLights = 0x0F,
    kSky = 0x11,
    kRoomSky = 0x12,
    kEnd = 0x14,
    kFurtherHeaders = 0x18
};

class Reader : CheckedBytes {
  public:
    explicit Reader(std::string_view data) : CheckedBytes(data) {}

    void Read(Scene& scene) {
        Require(data.starts_with("ZSI\t"sv), "it is not a scene or a room");
        for (std::size_t i = 0; i < headers.size(); i++) {
            scene.headers.push_back(ReadHeader(headers[i]));
        }
    }

  private:
    Scene::Header ReadHeader(std::size_t command) {
        Scene::Header header{};
        for (;; command += kCommandSize) {
            Require(Contains(data, command, kCommandSize), "its commands do not end");
            const std::size_t count = Get8(command + 1);
            const std::size_t list = kStart + Get32(command + 4);
            switch (Get8(command)) {
            case kPlaces:
                ReadPlaces(list, count, header);
                break;
            case kActors:
                ReadActors(list, count, header);
                break;
            case kRooms:
                ReadRooms(list, count, header);
                break;
            case kEntrances:
                for (std::size_t i = 0; i < count; i++) {
                    header.entrances.push_back({static_cast<int>(Get8(list + 2 * i)),
                                                static_cast<int>(Get8(list + 2 * i + 1))});
                }
                break;
            case kModels:
                ReadModels(list, header);
                break;
            case kLights:
                ReadLights(list, count, header);
                break;
            case kSky:
                header.sky = ReadSky(Get8(command + 4));
                header.skyNumber = static_cast<int>(Get8(command + 5));
                header.goesByTime = Get8(command + 6) == 0;
                break;
            case kRoomSky:
                header.hidesSky = Get8(command + 4) != 0;
                header.hidesSun = Get8(command + 5) != 0;
                break;
            case kFurtherHeaders:
                for (std::size_t i = 0; i < count; i++) {
                    AddHeader(kStart + Get32(list + 4 * i));
                }
                break;
            case kEnd:
                return header;
            }
        }
    }

    // The game's function at 0x4ECCB8 only takes the two lowest bits. One scene has others, too.
    static Scene::Sky ReadSky(unsigned kind) {
        Require((kind & 3) != 3, "it has a sky that is not known");
        return static_cast<Scene::Sky>(kind & 3);
    }

    // An offset of 0 stands for the first list.
    void AddHeader(std::size_t header) {
        if (std::ranges::find(headers, header) == headers.end()) {
            Require(headers.size() < kMostHeaders, "it has more lists of commands than there can be");
            headers.push_back(header);
        }
    }

    void ReadPlaces(std::size_t list, std::size_t count, Scene::Header& header) const {
        for (std::size_t place = list; place < list + count * kPlaceSize; place += kPlaceSize) {
            // The low bits of an angle say other things.
            header.places.push_back({{GetSigned16(place + 2), GetSigned16(place + 4), GetSigned16(place + 6)},
                                     static_cast<int>(Get16(place + 10) >> 7)});
        }
    }

    // As the game's function Actor_SpawnEntry, at 0x15DA78, reads them. The low bits of the angles say on which days
    // and nights an actor is there.
    void ReadActors(std::size_t list, std::size_t count, Scene::Header& header) const {
        constexpr unsigned kIsNoAngle[] = {0x4000, 0x8000, 0x2000};
        for (std::size_t entry = list; entry < list + count * kActorSize; entry += kActorSize) {
            const unsigned kind = Get16(entry);
            Scene::Actor actor{static_cast<int>(kind & 0x1FFF), {}, {}, Get16(entry + 14)};
            for (int axis = 0; axis < 3; axis++) {
                actor.position[axis] = GetSigned16(entry + 2 + 2 * axis);
                const int degrees = static_cast<int>(Get16(entry + 8 + 2 * axis) >> 7);
                actor.angles[axis] = (kind & kIsNoAngle[axis]) != 0
                                         ? degrees - (degrees > 180 ? 360 : 0)
                                         : static_cast<std::int16_t>(static_cast<int>(degrees * (0x10000 / 360.f)));
            }
            header.actors.push_back(actor);
        }
    }

    void ReadRooms(std::size_t list, std::size_t count, Scene::Header& header) const {
        for (std::size_t i = 0; i < count; i++) {
            std::string_view name = Get(list + i * kRoomNameSize, kRoomNameSize);
            name = name.substr(0, name.find('\0'));
            Require(name.starts_with(kTopFolder), "the name of a room is damaged");
            header.rooms.emplace_back(name.substr(kTopFolder.size()));
        }
    }

    // As the game's function at 0x50C968 goes through them
    void ReadModels(std::size_t list, Scene::Header& header) const {
        const unsigned kind = Get8(list);
        const unsigned count = Get8(list + 1);
        Require(kind == 0 || kind == 2, "its list of models has a kind that is not known");
        const bool havePlaces = kind == 2;
        const std::size_t size = havePlaces ? 16 : 8;
        for (unsigned i = 0; i < count; i++) {
            const std::size_t entry = kStart + Get32(list + 4) + i * size;
            for (const std::size_t field : {entry + size - 8, entry + size - 4}) {
                if (const std::uint32_t offset = Get32(field); offset != 0) {
                    Scene::RoomModel model{{}, kStart + offset};
                    for (int axis = 0; havePlaces && axis < 3; axis++) {
                        model.position[axis] = GetSigned16(entry + 2 * axis);
                    }
                    Require(Get(model.offset, 4) == "cmb "sv, "a model of a room is not one");
                    header.models.push_back(model);
                }
            }
        }
    }

    void ReadLights(std::size_t list, std::size_t count, Scene::Header& header) const {
        for (std::size_t i = 0; i < count; i++) {
            const std::size_t entry = list + i * kLightSize;
            Scene::LightSetting light{};
            for (int part = 0; part < 3; part++) {
                light.actorsLight[part] = static_cast<int>(Get8(entry + part));
                light.roomsLight[part] = static_cast<int>(Get8(entry + 0x03 + part));
                for (int number = 0; number < 2; number++) {
                    light.lights[number].direction[part] = GetSigned8(entry + 0x06 + 6 * number + part);
                    light.lights[number].color[part] = static_cast<int>(Get8(entry + 0x09 + 6 * number + part));
                }
                light.fogColor[part] = static_cast<int>(Get8(entry + 0x12 + part));
            }
            light.fogNearest = static_cast<float>(Get16(entry + 0x16) & 0x3FF);
            light.fogFarthest = GetFloat(entry + 0x18);
            light.farthest = GetFloat(entry + 0x1C);
            Require(std::isfinite(light.fogFarthest) && std::isfinite(light.farthest) && light.farthest >= 0,
                    "a light setting has a distance that cannot be");
            header.lights.push_back(light);
        }
    }

    std::vector<std::size_t> headers = {kStart};
};

} // namespace

std::string ReadScene(std::string_view data, Scene& scene) {
    scene = {};
    try {
        Reader(data).Read(scene);
    } catch (const char* error) {
        scene = {};
        return error;
    }
    return "";
}

} // namespace Assets
