// Moves the materials of a model as the game does.
#pragma once

#include "assets/material_animation.h"
#include "assets/model.h"

namespace Models {

// Gives the materials what they have at a frame of the animation. All else about them stays, and what the model does
// not have is passed over. Changes of textures are left out: none of the game's rooms has one.
void Animate(const Assets::MaterialAnimation& animation, float frame, Assets::Model& model);

} // namespace Models
