// Reads the game's scenes and rooms, which start with "ZSI". docs/scenes.md describes them.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace Assets {

// A scene's file and that of a room have the same format. Either leaves some of this empty.
struct Scene {
    struct Place {
        int position[3];
        int facing; // degrees around the y axis: 0 looks along z, 90 along x
    };
    // Two of the game's own entrances have a place that is not in the list.
    struct Entrance {
        int place;
        int room;
    };
    struct RoomModel {
        int position[3];
        std::size_t offset; // from the start of the file
    };
    // Something that a room puts somewhere. What the parameters mean depends on what it is.
    struct Actor {
        int number;
        int position[3];
        int angles[3]; // around x, y and z, from -32768 for half a turn. Some mean other things
        unsigned parameters;
    };

    // The colours are bytes, and the directions go up to 127.
    struct Light {
        int direction[3]; // to the light
        int color[3];
    };
    struct LightSetting {
        int actorsLight[3]; // what everything gets evenly: actors, and the rooms
        int roomsLight[3];
        Light lights[2];
        int fogColor[3];
        float fogNearest; // the distances where it starts, and where nothing else is left
        float fogFarthest;
        float farthest; // how far one can see. 0 in nine empty settings that one scene has
    };

    enum class Sky {
        kNone,
        kClear, // with stars, clouds and a sun. The colours have a number and go by the time of day
        kFoggy  // the colour of the fog
    };

    // What one list of commands says
    struct Header {
        std::vector<std::string> rooms; // the files, from the game's top folder
        std::vector<Place> places;      // where the player can appear
        std::vector<Entrance> entrances;
        std::vector<RoomModel> models;
        std::vector<Actor> actors;
        std::vector<LightSetting> lights;
        bool goesByTime; // the time of day chooses the light setting
        Sky sky;
        int skyNumber;
        bool hidesSky; // a room says these two
        bool hidesSun; // and the stars
    };

    std::vector<Header> headers; // the first, then the further ones it names. There is at least one
};

// The data is the whole file. Returns why it failed, or an empty string. Every model starts inside the file.
std::string ReadScene(std::string_view data, Scene& scene);

} // namespace Assets
