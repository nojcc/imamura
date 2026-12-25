// Shows a scene of the game, or one of its rooms, from a camera that flies through it.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "assets/model.h"
#include "assets/scene.h"
#include "models/picture.h"
#include "scenes/animation.h"
#include "scenes/light.h"
#include "scenes/moon.h"
#include "scenes/sky.h"

namespace Scenes {

// What a scene starts with. What is not given is -1.
struct Start {
    int day = -1;     // 1 to 3, for a scene where the time of day changes something
    int minutes = -1; // since midnight, for the same
    int setting = -1; // the number of a light setting, for a scene whose light does not go by the time
};

class Viewer {
  public:
    static constexpr int kAllRooms = -1;

    struct Room {
        std::string name;
        std::vector<Assets::Model> models;
        std::vector<Models::Bones> bones;        // of each of them
        std::vector<Models::PlacedModel> placed; // the same ones
        std::vector<RoomAnimation> animations;   // of the first one's materials
        Moon moon;
        std::string missing;  // what they need that can't be drawn, or empty
        bool waitsForActor;   // a texture on it gets its place from an actor
        bool hidesSky;
        bool hidesSun;        // and the stars
    };

    // Where the camera is, and what it shows
    struct State {
        float position[3];
        float facing; // angles around the y axis: 0 looks along z, a quarter turn along x
        float pitch;  // up
        int room;     // or kAllRooms
        int day;
        int minutes;
        int setting;
        bool hasFog;
        bool moves;
        unsigned long long frame; // of what moves
    };

    // Reads a scene, such as "z2_clocktower", from the folder with the game's files. Needs Imamura::OpenGraphics.
    // Returns why it failed, or an empty string.
    std::string Load(const std::filesystem::path& files, const std::string& name, const Start& start = {});

    // Does what the buttons ask for, and shows the scene. False, with the reason on the error output, when it can't be
    // drawn. Meant to be called once a frame.
    bool RunFrame();

    const std::vector<Room>& GetRooms() const { return rooms; }
    const State& GetState() const { return state; }
    bool GoesByTime() const { return scene.goesByTime; } // its light
    bool HasSky() const { return HasSky(rooms[GetSkyRoom()]); } // that can be seen from the rooms that are shown

    // The light, fog and distance the scene has now
    LightSetting GetSetting() const;

    // The pictures of the screens, 4 bytes a pixel
    const std::vector<unsigned char>& GetPixels() const { return picture.GetPixels(); }
    const std::vector<unsigned char>& GetTouchPixels() const { return touch; }

  private:
    std::string LoadRoom(const std::filesystem::path& files, const std::string& file);
    std::string LoadAnimations(const std::filesystem::path& files);
    bool HasPace(Pace pace) const;
    bool HasTime() const; // something in it goes by the time of day
    std::size_t GetSkyRoom() const;
    bool HasSky(const Room& room) const { return scene.sky != Assets::Scene::Sky::kNone && !room.hidesSky; }
    bool IsShown(std::size_t room) const;
    void GoToEntrance();
    void ReadInput();
    void GoToNextLight();
    void Animate();
    bool DrawTop();
    void DrawTouch();

    std::string name;
    Assets::Scene::Header scene; // the list of commands that is used
    std::vector<Room> rooms;
    std::vector<Models::PlacedModel> shown;
    Models::Picture picture;
    Sky sky;
    std::size_t entranceRoom = 0; // where the scene starts
    std::vector<unsigned char> touch;
    State first{}; // what Start goes back to
    State state{};
};

} // namespace Scenes
