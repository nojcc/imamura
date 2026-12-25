// Builds scenes and rooms of the game's format, for tests.
#pragma once

#include <bit>
#include <string>
#include <vector>

#include "image_builder.h"

struct MadePlace {
    int position[3] = {0, 0, 0};
    int facing = 0; // degrees
};

struct MadeRoomModel {
    std::string data;
    int position[3] = {0, 0, 0};
};

struct MadeActor {
    int number;
    int position[3] = {0, 0, 0};
    int angles[3] = {0, 0, 0}; // degrees
    int parameters = 0;
};

struct MadeLight {
    int actorsLight[3] = {0, 0, 0};
    int roomsLight[3] = {0, 0, 0};
    int directions[2][3] = {{0, 127, 0}, {0, -127, 0}};
    int colors[2][3] = {};
    int fogColor[3] = {0, 0, 0};
    int fogNearest = 1000;
    float fogFarthest = 5000;
    float farthest = 10000;
};

// One list of commands. What is empty gets no command.
struct MadeHeader {
    std::vector<std::string> rooms;
    std::vector<MadePlace> places;
    std::vector<std::pair<int, int>> entrances; // a place and a room
    std::vector<MadeRoomModel> models;
    std::vector<MadeActor> actors;
    std::vector<MadeLight> lights;
    bool goesByTime = false;
    bool hasFlatModels = false; // the kind of list without positions
    int sky = 0;                // written with the lights
    int skyNumber = 0;
    bool hidesSky = false; // what a room says about it
    bool hidesSun = false;
};

struct SceneBuilder {
    std::vector<MadeHeader> headers = {{}};

    std::string Build() const {
        Bytes file;
        file.PutText(0, "ZSI\t");
        file.PutText(4, "made up");
        std::vector<std::size_t> starts;
        file.Put64(0x10 + 8 * kCommands - 8, 0);
        starts.push_back(0x10);
        for (std::size_t i = 1; i < headers.size(); i++) {
            starts.push_back(file.Size());
            file.Put64(file.Size() + 8 * kCommands - 8, 0);
        }
        for (std::size_t i = 0; i < headers.size(); i++) {
            std::size_t command = starts[i];
            // As in the game's files, the list of the others comes first. It can have gaps.
            if (i == 0 && headers.size() > 1) {
                AddCommand(file, command, 0x18, headers.size(), file.Size());
                file.Put32(file.Size(), 0);
                for (std::size_t j = 1; j < headers.size(); j++) {
                    file.Put32(file.Size(), starts[j] - 0x10);
                }
                file.Align(16);
            }
            AddHeader(file, command, headers[i]);
        }
        return file.data;
    }

  private:
    static constexpr std::size_t kCommands = 10;

    static void AddCommand(Bytes& file, std::size_t& command, int code, std::size_t count, std::size_t list) {
        file.Put(command, code, 1);
        file.Put(command + 1, count, 1);
        file.Put32(command + 4, list - 0x10);
        command += 8;
    }

    static void AddHeader(Bytes& file, std::size_t command, const MadeHeader& header) {
        if (!header.places.empty()) {
            AddCommand(file, command, 0x00, header.places.size(), file.Size());
            for (const MadePlace& place : header.places) {
                const std::size_t entry = file.Size();
                file.Put16(entry + 14, 0xFFFF);
                for (int i = 0; i < 3; i++) {
                    file.Put16(entry + 2 + 2 * i, place.position[i] & 0xFFFF);
                }
                file.Put16(entry + 10, (place.facing << 7 | 0x55) & 0xFFFF);
            }
        }
        if (!header.rooms.empty()) {
            AddCommand(file, command, 0x04, header.rooms.size(), file.Size());
            for (const std::string& room : header.rooms) {
                const std::size_t entry = file.Size();
                file.Put32(entry + 0x30, 0);
                file.PutText(entry, "rom:/" + room);
            }
        }
        if (!header.entrances.empty()) {
            AddCommand(file, command, 0x06, header.entrances.size(), file.Size());
            for (const auto& [place, room] : header.entrances) {
                file.Put16(file.Size(), place | room << 8);
            }
            file.Align(16);
        }
        if (!header.lights.empty()) {
            AddCommand(file, command, 0x0F, header.lights.size(), file.Size());
            for (const MadeLight& light : header.lights) {
                AddLight(file, light);
            }
            file.Put(command, 0x11, 1);
            file.Put(command + 4, header.sky, 1);
            file.Put(command + 5, header.skyNumber, 1);
            file.Put(command + 6, !header.goesByTime, 1);
            command += 8;
        }
        if (header.hidesSky || header.hidesSun) {
            file.Put(command, 0x12, 1);
            file.Put(command + 4, header.hidesSky, 1);
            file.Put(command + 5, header.hidesSun, 1);
            command += 8;
        }
        if (!header.actors.empty()) {
            AddCommand(file, command, 0x01, header.actors.size(), file.Size());
            for (const MadeActor& actor : header.actors) {
                const std::size_t entry = file.Size();
                file.Put16(entry, actor.number);
                file.Put16(entry + 14, actor.parameters);
                for (int i = 0; i < 3; i++) {
                    file.Put16(entry + 2 + 2 * i, actor.position[i] & 0xFFFF);
                    file.Put16(entry + 8 + 2 * i, (actor.angles[i] << 7 | 0x55) & 0xFFFF);
                }
            }
        }
        if (!header.models.empty()) {
            const std::size_t list = file.Size();
            const std::size_t size = header.hasFlatModels ? 8 : 16;
            AddCommand(file, command, 0x0A, 0, list);
            file.Put(list, header.hasFlatModels ? 0 : 2, 1);
            file.Put(list + 1, header.models.size(), 1);
            file.Put32(list + 4, list + 16 - 0x10);
            file.Put32(list + 16 + size * header.models.size() - 4, 0);
            for (std::size_t i = 0; i < header.models.size(); i++) {
                const std::size_t entry = list + 16 + size * i;
                for (int axis = 0; !header.hasFlatModels && axis < 3; axis++) {
                    file.Put16(entry + 2 * axis, header.models[i].position[axis] & 0xFFFF);
                }
                file.Align(16);
                file.Put32(entry + size - 8, file.Size() - 0x10);
                file.PutText(file.Size(), header.models[i].data);
            }
            file.Align(16);
        }
        file.Put(command, 0x14, 1);
    }

    static void AddLight(Bytes& file, const MadeLight& light) {
        const std::size_t entry = file.Size();
        for (int i = 0; i < 3; i++) {
            file.Put(entry + i, light.actorsLight[i], 1);
            file.Put(entry + 0x03 + i, light.roomsLight[i], 1);
            for (int j = 0; j < 2; j++) {
                file.Put(entry + 0x06 + 6 * j + i, light.directions[j][i] & 0xFF, 1);
                file.Put(entry + 0x09 + 6 * j + i, light.colors[j][i], 1);
            }
            file.Put(entry + 0x12 + i, light.fogColor[i], 1);
        }
        file.Put16(entry + 0x16, light.fogNearest | 5 << 10); // the high bits say how fast it changes
        file.Put32(entry + 0x18, std::bit_cast<unsigned>(light.fogFarthest));
        file.Put32(entry + 0x1C, std::bit_cast<unsigned>(light.farthest));
    }
};
