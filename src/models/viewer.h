// Shows the logo of the title screen on the top screen, turned with the Circle Pad.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "assets/model.h"
#include "models/commands.h"

namespace Models {

class Viewer {
  public:
    // Reads the model and the vertex program from the folder with the game's files, and draws the first picture. Needs
    // Imamura::OpenGraphics. Returns why it failed, or an empty string.
    std::string Load(const std::filesystem::path& files);

    // Does what the buttons ask for, and shows the model. False, with the reason on the error output, when it can't be
    // drawn. Meant to be called once a frame.
    bool RunFrame();

    const Assets::Model& GetModel() const { return model; }

    // The picture of the top screen, 4 bytes a pixel
    const std::vector<unsigned char>& GetPixels() const { return pixels; }

  private:
    void FindSize(std::string_view data);
    void ReadInput();
    Camera GetCamera() const;
    bool Draw();

    Assets::Model model;
    std::string shaders;
    std::vector<unsigned char> pixels;

    float center[3] = {};
    float radius = 1; // of a ball that everything fits in, however it is turned
    float height = 1; // that has to be seen at the center for all of the front to be

    float turnRight = 0;
    float turnUp = 0;
    float zoom = 1;
};

} // namespace Models
