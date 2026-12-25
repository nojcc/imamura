// Shows one of the game's models on the top screen, turned with the Circle Pad.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "assets/model.h"
#include "models/commands.h"
#include "models/picture.h"

namespace Models {

inline constexpr char kLogoFile[] = "actors/zelda2_mag.gar.lzs";
inline constexpr char kLogoName[] = "title_logo";

class Viewer {
  public:
    // Reads a model and the vertex program from the folder with the game's files, and draws the first picture. The file
    // is an archive with the model or the model itself, and without a name its first one is taken. Needs
    // Imamura::OpenGraphics. Returns why it failed, or an empty string.
    std::string Load(const std::filesystem::path& files, const std::string& file = kLogoFile,
                     const std::string& name = kLogoName);

    // Does what the buttons ask for, and shows the model. False, with the reason on the error output, when it can't be
    // drawn. Meant to be called once a frame.
    bool RunFrame();

    const Assets::Model& GetModel() const { return model; }

    // The names of all models in the file, also when Load did not find the one it was to show
    const std::vector<std::string>& GetNames() const { return names; }

    // The picture of the top screen, 4 bytes a pixel
    const std::vector<unsigned char>& GetPixels() const { return picture.GetPixels(); }

  private:
    void FindSize(std::string_view data);
    void ReadInput();
    Camera GetCamera() const;
    Surroundings GetSurroundings() const;
    bool Draw();

    Assets::Model model;
    Bones bones;
    std::vector<std::string> names;
    Picture picture;
    unsigned address = 0; // of the model's file in the graphics memory

    float center[3] = {};
    float radius = 1; // of a ball that everything fits in, however it is turned
    float height = 1; // that has to be seen at the center for all of the front to be

    float turnRight = 0;
    float turnUp = 0;
    float zoom = 1;
    bool hasFog = false;
};

} // namespace Models
