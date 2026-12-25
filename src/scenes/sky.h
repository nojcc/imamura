// The sky behind a scene. The game chooses, mixes and draws it the same way.
#pragma once

#include <filesystem>
#include <random>
#include <string>
#include <vector>

#include "assets/material_animation.h"
#include "assets/model.h"
#include "assets/scene.h"
#include "models/picture.h"
#include "scenes/light.h"

namespace Scenes {

// Which colours a clear sky has on a day from 1 to 3. There are 26 sets of them for the four parts of a day, so the
// result has 4 times the set, and the part. A scene says which of its skies, 0 to 10, it is.
Choice ChooseSky(int number, int day, int time);

// Whether the time changes that sky
bool DoesSkyChange(int number);

// How bright the stars are, from 0 to 1
float GetStarlight(const Choice& sky);

class Sky {
  public:
    struct Look {
        float eye[3]; // where the camera is, because the sky goes with it
        Models::Matrix view;
        int fogColor[3]; // for a foggy sky
        // For a clear one
        Choice colors; // from ChooseSky
        Sun sun;
        bool hasSun;              // and the stars
        unsigned long long frame; // of the clouds, 30 a second
    };

    // Reads one of the two kinds from the folder with the game's files, and puts it into the graphics memory. Returns
    // why it failed, or an empty string.
    std::string Load(const std::filesystem::path& files, Assets::Scene::Sky kind, bool isUpsideDown,
                     Models::Picture& picture);

    // Gives the sky a look. What it returns is there until the next time.
    Models::Backdrop Show(const Look& look, Models::Picture& picture);

  private:
    struct Part {
        Assets::Model model;
        Models::Bones bones;
        unsigned address;
        unsigned colorsAddress;          // of the first vertex's
        std::vector<std::string> colors; // that the vertices can have, in the order ChooseSky counts them
    };

    static void Place(Part& part, const Models::Matrix& place);
    static void SetStrength(Part& part, float strength);
    void SetColors(const Part& part, const Choice& choice, Models::Picture& picture);
    void SetSun(const Look& look);
    void AddPart(const Part& part, const Look& look);

    Assets::Scene::Sky kind = Assets::Scene::Sky::kNone;
    Part dome;
    Part clouds;
    Part stars;
    Part sun;
    Part glow; // around the sun
    Assets::MaterialAnimation drift; // of the clouds
    std::minstd_rand random;
    float twinkle = 1; // of the stars, new with every frame
    unsigned long long twinkled = 0;
    std::string mixed;
    std::vector<Models::PlacedModel> shown;
};

} // namespace Scenes
