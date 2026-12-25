// The moon above a scene, which is an actor of its rooms. The game places, sizes and draws it the same way.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "assets/model.h"
#include "assets/scene.h"
#include "models/picture.h"

namespace Scenes {

struct MoonPlace {
    float position[3];
    float size; // what its model is multiplied with
};

// Where a moon is on a day from 1 to 3, when the camera is at the eye. Most of them never get further away from it than
// a certain distance.
MoonPlace GetMoonPlace(const Assets::Scene::Actor& moon, int day, int time, const float (&eye)[3]);

class Moon {
  public:
    // Looks for a moon among the actors of a room, and puts its model from the folder with the game's files into the
    // graphics memory. Moons that only cutscenes show do not count. Returns why it failed, or an empty string.
    std::string Load(const std::filesystem::path& files, const std::vector<Assets::Scene::Actor>& actors,
                     Models::Picture& picture);

    bool IsThere() const { return address != 0; }

    // What this returns is there until the next time.
    Models::PlacedModel Show(int day, int time, const float (&eye)[3]);

  private:
    Assets::Scene::Actor actor{};
    Assets::Model model;
    Models::Bones bones;
    unsigned address = 0;
};

} // namespace Scenes
