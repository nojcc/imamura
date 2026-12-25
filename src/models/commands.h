// Writes the graphics chip's commands for one of the game's models. They set the registers that the game's functions
// set, which docs/graphics.md lists, with the values its vertex program for models expects.
#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "assets/model.h"
#include "imamura/commands.h"
#include "models/matrix.h"

namespace Models {

// The picture the top screen's is made from. The screen lies on its side, so 400 is its width, and it is drawn at twice
// its height.
constexpr int kPictureWidth = 480;
constexpr int kPictureHeight = 400;
constexpr unsigned kPictureSize = kPictureWidth * kPictureHeight * 4;
constexpr unsigned kColorAddress = Imamura::kVideoMemory;
constexpr unsigned kDepthAddress = kColorAddress + kPictureSize;

struct Camera {
    Matrix view;     // turns and moves. It looks along -z, and y is up
    float height;    // of what is seen, at a distance of 1
    float nearest;   // the distances between which things are seen
    float farthest;
};

// A light so far away that it comes from the same side everywhere. The colours are bytes, as in the game.
struct Light {
    float direction[3]; // to the light, as the camera sees it
    int ambient[3];
    int diffuse[3];
    int highlights[3];
};

// What there is around a model. In the game it comes from the scene.
struct Surroundings {
    std::vector<Light> lights; // up to 8
    int ambient[3];
    bool hasFog;
    int fogColor[3];
    float fogNearest; // the distances where it starts, and where nothing else is left
    float fogFarthest;
};

// Names something the model needs that WriteModels does not have, or is empty. The model would not look right without
// it.
std::string GetMissing(const Assets::Model& model);

// Where the bones of a model are, and the way back from where each of them is at rest
struct Bones {
    std::vector<Matrix> places;
    std::vector<Matrix> back;
};

// The bones of a model at rest, which is then moved as a whole
Bones GetBones(const Assets::Model& model, const Matrix& place = {});

// What one of the bones of a part does to the vertices that move with it
Matrix GetMove(const Assets::Model::Part& part, const Bones& bones, std::size_t number);

struct PlacedModel {
    const Assets::Model* model;
    const Bones* bones;
    unsigned address; // of its file in the graphics memory, a multiple of 128
    float position[3];
    const Surroundings* surroundings = nullptr; // when its light is not that of the others. The fog is the same
};

// What is behind everything, such as the sky. It is drawn first: one model after the other, each with all its shapes in
// their order, without light or fog, and seen up to a distance of its own.
struct Backdrop {
    std::span<const PlacedModel> models;
    float farthest;
};

// Writes everything a picture of the models needs but clearing the picture. The solid shapes come first, from the last
// model to the first, and then the others from the first model to the last, as in the game. False when the shader file,
// the game's GzwShader.shbin, can't be read.
bool WriteModels(Imamura::CommandWriter& writer, std::span<const PlacedModel> models, std::string_view shaders,
                 const Camera& camera, const Surroundings& surroundings, const Backdrop& backdrop = {});

} // namespace Models
