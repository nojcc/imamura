// Draws the game's models into a picture of the top screen. Needs Imamura::OpenGraphics.
#pragma once

#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "models/commands.h"

namespace Models {

// The whole file. False when it can't be read or is empty.
bool ReadFile(const std::filesystem::path& path, std::string& data);

class Picture {
  public:
    Picture();

    // Reads the vertex program from the folder with the game's files, and forgets the models' files. Returns why it
    // failed, or an empty string.
    std::string Load(const std::filesystem::path& files);

    // Puts the file of a model into the graphics memory, behind those that are there. Its address, or 0 when it is full
    unsigned AddFile(std::string_view data);

    // Writes over a part of a file that is there.
    void Change(unsigned address, std::string_view data);

    // The background has red in the highest byte. False, with the reason on the error output, when the picture can't be
    // drawn. What the library does not have is left out; Imamura::GetMissingFeature names it.
    bool Draw(std::span<const PlacedModel> models, const Camera& camera, const Surroundings& surroundings,
              unsigned background, const Backdrop& backdrop = {});

    // Shows what was drawn last on the top screen. False, with the reason on the error output, when nothing was.
    bool Show() const;

    // The same, 4 bytes a pixel. Waits until it is drawn. Black when nothing was
    const std::vector<unsigned char>& GetPixels() const;

  private:
    std::string shaders;
    unsigned next;
    mutable std::vector<unsigned char> pixels;
    mutable bool areOld = false; // the pixels
};

} // namespace Models
