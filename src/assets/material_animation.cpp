#include "assets/material_animation.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "assets/bytes.h"

namespace Assets {
namespace {

using namespace std::string_view_literals;

// How many numbers the value of each kind has. The first is for a kind that is not there.
constexpr int kCurveCounts[] = {0, 2, 1, 4, 4, 1, 2, 4, 4, 4, 4};

class Reader : CheckedBytes {
  public:
    explicit Reader(std::string_view data) : CheckedBytes(data) {}

    // As the game's functions at 0x229B94 and 0x22D700 go through it
    void Read(MaterialAnimation& animation) {
        Require(data.starts_with("cmab"sv), "it is not an animation of materials");
        Require(Get32(0x04) == 1 && Get32(0x10) == 1, "its version is not known");
        const std::size_t start = Get32(0x14);
        const std::uint32_t frames = Get32(start + 0x04);
        Require(frames > 0 && frames <= kMostFrames, "it has no frames, or too many");
        animation.frameCount = static_cast<int>(frames);
        animation.repeats = Get8(start + 0x08) != 0;

        const std::size_t list = start + Get32(start + 0x0C);
        Require(Get(list, 4) == "mads"sv, "its list of changes is not one");
        const std::uint32_t count = Get32(list + 4);
        for (std::uint32_t i = 0; i < count; i++) {
            animation.changes.push_back(ReadChange(list + Get32(list + 8 + 4 * std::size_t{i})));
        }
    }

  private:
    static constexpr std::uint32_t kMostFrames = 1 << 24; // so that a float holds each of them
    static constexpr float kLargestValue = 0x1p63f; // about as much as a number of the graphics chip can be

    MaterialAnimation::Change ReadChange(std::size_t start) {
        Require(Get(start, 4) == "mmad"sv, "a change is not one");
        const unsigned kind = Get8(start + 4);
        Require(kind > 0 && kind < std::size(kCurveCounts), "a change has a kind that is not known");
        const std::uint32_t material = Get32(start + 8);
        Require(material <= 0xFFFF, "a change is for a material that cannot be");
        MaterialAnimation::Change change{static_cast<MaterialAnimation::Kind>(kind), static_cast<int>(material), 0, {}};
        std::size_t curves = start + 12;
        if (HasNumber(change.kind)) {
            const std::uint32_t number = Get32(curves);
            Require(number <= 0xFFFF, "a change is for a part of a material that cannot be");
            change.number = static_cast<int>(number);
            curves += 4;
        }
        for (int i = 0; i < kCurveCounts[kind]; i++) {
            const unsigned offset = Get16(curves + 2 * i);
            change.curves.push_back(offset == 0 ? MaterialAnimation::Curve{MaterialAnimation::kJumps, {}}
                                                : ReadCurve(start + offset));
        }
        return change;
    }

    static bool HasNumber(MaterialAnimation::Kind kind) {
        switch (kind) {
        case MaterialAnimation::kTranslation:
        case MaterialAnimation::kTexture:
        case MaterialAnimation::kConstant:
        case MaterialAnimation::kRotation:
        case MaterialAnimation::kScale:
            return true;
        default:
            return false;
        }
    }

    MaterialAnimation::Curve ReadCurve(std::size_t start) {
        const unsigned kind = Get8(start);
        Require(kind >= MaterialAnimation::kStraight && kind <= MaterialAnimation::kJumps,
                "a curve has a kind that is not known");
        Require(Get8(start + 1) == 0, "a curve is compact, which none of the game's is");
        const std::size_t count = Get16(start + 2);
        Require(count > 0, "a curve has no keys");
        const bool isSmooth = kind == MaterialAnimation::kSmooth;
        const std::size_t size = isSmooth ? 16 : 8;
        // Several changes can name one curve, so a damaged file can have more keys than it holds.
        total += count * size;
        Require(total <= data.size(), "its curves have more keys than it holds");
        MaterialAnimation::Curve curve{static_cast<MaterialAnimation::CurveKind>(kind), {}};
        for (std::size_t key = start + 0x10; key < start + 0x10 + count * size; key += size) {
            const int frame = static_cast<int>(Get32(key));
            Require(std::abs(static_cast<long long>(frame)) <= kMostFrames, "a key has a frame that cannot be");
            curve.keys.push_back({frame, GetValue(key + 4), isSmooth ? GetValue(key + 8) : 0,
                                  isSmooth ? GetValue(key + 12) : 0});
        }
        return curve;
    }

    float GetValue(std::size_t offset) const {
        const float value = GetFloat(offset);
        Require(std::abs(value) <= kLargestValue, "a key has a value that cannot be");
        return value;
    }

    std::size_t total = 0; // of the keys
};

} // namespace

std::string ReadMaterialAnimation(std::string_view data, MaterialAnimation& animation) {
    animation = {};
    try {
        Reader(data).Read(animation);
    } catch (const char* error) {
        animation = {};
        return error;
    }
    return "";
}

// As the game's function at 0x1DFAC4 finds it
float GetValue(const MaterialAnimation::Curve& curve, float frame) {
    const auto next = std::ranges::find_if(
        curve.keys, [&](const MaterialAnimation::Key& key) { return static_cast<float>(key.frame) > frame; });
    if (next == curve.keys.begin()) {
        return next->value;
    }
    const MaterialAnimation::Key& last = *std::prev(next);
    if (next == curve.keys.end() || curve.kind == MaterialAnimation::kJumps) {
        return last.value;
    }
    const float since = frame - static_cast<float>(last.frame);
    const float share = since / static_cast<float>(next->frame - last.frame);
    if (curve.kind == MaterialAnimation::kStraight) {
        return last.value + (next->value - last.value) * share;
    }
    return last.value + (last.value - next->value) * (2 * share - 3) * share * share +
           since * (share - 1) * ((share - 1) * last.slopeAfter + share * next->slopeBefore);
}

} // namespace Assets
