#include "models/animation.h"

#include <algorithm>
#include <iterator>
#include <span>

namespace Models {
namespace {

using Assets::GetValue;
using Assets::MaterialAnimation;
using Assets::Model;

void Set(const MaterialAnimation::Change& change, float frame, std::span<float> values) {
    for (std::size_t i = 0; i < values.size(); i++) {
        if (!change.curves[i].keys.empty()) {
            values[i] = GetValue(change.curves[i], frame);
        }
    }
}

// The game keeps colours as bytes, and its function at 0x223DB8 cuts off what is left.
int ToByte(float value) {
    return value > 0 ? static_cast<int>(std::min(value, 1.f) * 255) : 0;
}

void SetColor(const MaterialAnimation::Change& change, float frame, float (&color)[4]) {
    Set(change, frame, color);
    for (std::size_t i = 0; i < std::size(color); i++) {
        if (!change.curves[i].keys.empty()) {
            color[i] = static_cast<float>(ToByte(color[i])) / 255;
        }
    }
}

void SetConstant(const MaterialAnimation::Change& change, float frame, unsigned& constant) {
    for (unsigned i = 0; i < 4; i++) {
        if (!change.curves[i].keys.empty()) {
            constant = (constant & ~(0xFFu << 8 * i)) |
                       static_cast<unsigned>(ToByte(GetValue(change.curves[i], frame))) << 8 * i;
        }
    }
}

} // namespace

// Of what the animation changes, the game's function at 0x5E9C7C gives the chip only what the material uses.
void Animate(const MaterialAnimation& animation, float frame, Model& model) {
    for (const MaterialAnimation::Change& change : animation.changes) {
        const std::size_t number = static_cast<std::size_t>(change.number);
        if (static_cast<std::size_t>(change.material) >= model.materials.size()) {
            continue;
        }
        Model::Material& material = model.materials[static_cast<std::size_t>(change.material)];
        const bool hasCoordinates = number < material.coordinates.size();
        switch (change.kind) {
        case MaterialAnimation::kTranslation:
            if (hasCoordinates) {
                Set(change, frame, material.coordinates[number].translation);
            }
            break;
        case MaterialAnimation::kRotation:
            if (hasCoordinates) {
                Set(change, frame, {&material.coordinates[number].rotation, 1});
            }
            break;
        case MaterialAnimation::kScale:
            if (hasCoordinates) {
                Set(change, frame, material.coordinates[number].scale);
            }
            break;
        case MaterialAnimation::kConstant:
            if (number < std::size(material.constants)) {
                SetConstant(change, frame, material.constants[number]);
            }
            break;
        case MaterialAnimation::kDiffuse:
            SetColor(change, frame, material.diffuse);
            break;
        case MaterialAnimation::kAmbient:
            SetColor(change, frame, material.ambient);
            break;
        case MaterialAnimation::kFirstHighlight:
            SetColor(change, frame, material.lighting.highlights[0]);
            break;
        case MaterialAnimation::kSecondHighlight:
            SetColor(change, frame, material.lighting.highlights[1]);
            break;
        case MaterialAnimation::kEmission:
            SetColor(change, frame, material.lighting.emission);
            break;
        case MaterialAnimation::kTexture:
            break;
        }
    }
}

} // namespace Models
