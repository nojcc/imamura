// Reads the game's animations of a model's materials, which start with "cmab": what flows, turns, or changes its colour
// or texture.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace Assets {

struct MaterialAnimation {
    enum CurveKind { kStraight = 1, kSmooth, kJumps }; // the way from one key to the next
    struct Key {
        int frame;
        float value;
        float slopeBefore; // what the value gains in a frame there. Only smooth curves have slopes
        float slopeAfter;
    };
    struct Curve {
        CurveKind kind;
        std::vector<Key> keys; // none for a number that stays as it is
    };

    enum Kind {
        kTranslation = 1,
        kTexture,
        kDiffuse,
        kConstant,
        kRotation,
        kScale,
        kAmbient,
        kFirstHighlight,
        kSecondHighlight,
        kEmission
    };
    struct Change {
        Kind kind;
        int material;
        int number; // of the coordinates, the texture or the constant, and 0 for the other kinds
        std::vector<Curve> curves; // one for each number of the value
    };

    int frameCount; // the game goes through 30 in a second
    bool repeats;
    std::vector<Change> changes;
};

// The data is the animation alone. Returns why it failed, or an empty string. Whether a model has the materials and
// what they need for the changes is not known here.
std::string ReadMaterialAnimation(std::string_view data, MaterialAnimation& animation);

// The value of a curve that has keys. The frame may lie between two, or outside all of them
float GetValue(const MaterialAnimation::Curve& curve, float frame);

} // namespace Assets
