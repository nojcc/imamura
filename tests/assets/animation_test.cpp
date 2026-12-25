#include "assets/material_animation.h"

#include <cmath>

#include "animation_builder.h"
#include "assets/bytes.h"
#include "test.h"

using Assets::GetValue;
using Assets::MaterialAnimation;

static MaterialAnimation Read(const std::string& data) {
    MaterialAnimation animation;
    const std::string error = Assets::ReadMaterialAnimation(data, animation);
    if (!error.empty()) {
        std::fprintf(stderr, "%s\n", error.c_str());
    }
    CHECK(error.empty() && animation.frameCount > 0);
    return animation;
}

static bool Fails(const std::string& data, const char* why) {
    MaterialAnimation animation;
    animation.frameCount = 7;
    animation.changes.resize(1);
    const std::string error = Assets::ReadMaterialAnimation(data, animation);
    CHECK(!error.empty() && animation.changes.empty() && animation.frameCount == 0);
    if (error.find(why) == std::string::npos) {
        std::fprintf(stderr, "%s and not %s\n", error.c_str(), why);
        return false;
    }
    return true;
}

static const MadeCurve kNone;

static MadeCurve Keep(float value) {
    return {3, {{0, value}}};
}

// Every kind of change, with the numbers it has
static void Reads() {
    AnimationBuilder made;
    made.frameCount = 90;
    made.changes = {
        {1, 0, 2, {{1, {{0, 0}, {90, -1.5f}}}, kNone}},
        {2, 1, 1, {{3, {{-5, 0}, {30, 1}, {60, 2}}}}},
        {3, 2, 0, {Keep(0.1f), Keep(0.2f), Keep(0.3f), Keep(0.4f)}},
        {4, 3, 5, {kNone, kNone, kNone, {2, {{10, 0.5f, 0.1f, 0.2f}, {20, 1, -0.3f, 0.4f}}}}},
        {5, 4, 0, {Keep(3)}},
        {6, 5, 1, {Keep(2), Keep(0.5f)}},
        {7, 6, 0, {Keep(0.7f), kNone, kNone, kNone}},
        {8, 7, 0, {kNone, Keep(0.8f), kNone, kNone}},
        {9, 8, 0, {kNone, kNone, Keep(0.9f), kNone}},
        {10, 300, 0, {kNone, kNone, kNone, Keep(1)}},
    };
    const MaterialAnimation animation = Read(made.Build());
    CHECK(animation.frameCount == 90 && animation.repeats && animation.changes.size() == 10);
    constexpr std::size_t kCurves[] = {2, 1, 4, 4, 1, 2, 4, 4, 4, 4};
    for (std::size_t i = 0; i < 10; i++) {
        const MaterialAnimation::Change& change = animation.changes[i];
        CHECK(change.kind == static_cast<int>(i) + 1 && change.material == (i == 9 ? 300 : static_cast<int>(i)));
        CHECK(change.number == made.changes[i].number && change.curves.size() == kCurves[i]);
        for (std::size_t j = 0; j < change.curves.size(); j++) {
            const MadeCurve& expected = made.changes[i].curves[j];
            const MaterialAnimation::Curve& curve = change.curves[j];
            CHECK(curve.keys.size() == expected.frames.size());
            for (std::size_t k = 0; k < curve.keys.size(); k++) {
                CHECK(curve.kind == expected.kind && curve.keys[k].frame == expected.frames[k].frame);
                CHECK(curve.keys[k].value == expected.frames[k].value);
                CHECK(curve.keys[k].slopeBefore == expected.frames[k].before);
                CHECK(curve.keys[k].slopeAfter == expected.frames[k].after);
            }
        }
    }
    made.repeats = false;
    made.changes.clear();
    CHECK(!Read(made.Build()).repeats && Read(made.Build()).changes.empty());
}

static bool Is(float value, float expected) {
    if (std::abs(value - expected) < 1e-5f) {
        return true;
    }
    std::fprintf(stderr, "%g and not %g\n", value, expected);
    return false;
}

static void Values() {
    using Curve = MaterialAnimation::Curve;
    const Curve straight{MaterialAnimation::kStraight, {{10, 1, 9, 9}, {20, 3, 9, 9}, {24, 1, 9, 9}}};
    CHECK(Is(GetValue(straight, 0), 1) && Is(GetValue(straight, 10), 1) && Is(GetValue(straight, 12.5f), 1.5f));
    CHECK(Is(GetValue(straight, 19), 2.8f) && Is(GetValue(straight, 20), 3) && Is(GetValue(straight, 21), 2.5f));
    CHECK(Is(GetValue(straight, 24), 1) && Is(GetValue(straight, 1000), 1));

    const Curve jumps{MaterialAnimation::kJumps, {{0, 1, 0, 0}, {5, 2, 0, 0}, {9, 4, 0, 0}}};
    CHECK(Is(GetValue(jumps, -1), 1) && Is(GetValue(jumps, 4.9f), 1) && Is(GetValue(jumps, 5), 2));
    CHECK(Is(GetValue(jumps, 8.9f), 2) && Is(GetValue(jumps, 9), 4) && Is(GetValue(jumps, 100), 4));

    // Without slopes it goes flat into every key. With them it leaves the first as steep as it says after it, and comes
    // to the next as steep as that says before it.
    const Curve smooth{MaterialAnimation::kSmooth, {{0, 1, 7, 0}, {4, 3, 0, 0.5f}, {8, 3, -0.25f, 7}}};
    CHECK(Is(GetValue(smooth, -3), 1) && Is(GetValue(smooth, 0), 1) && Is(GetValue(smooth, 1), 1.3125f));
    CHECK(Is(GetValue(smooth, 2), 2) && Is(GetValue(smooth, 3), 2.6875f) && Is(GetValue(smooth, 4), 3));
    CHECK(Is(GetValue(smooth, 6), 3.375f) && Is(GetValue(smooth, 7), 3.234375f) && Is(GetValue(smooth, 8), 3));
    CHECK(Is(GetValue(smooth, 9), 3));

    // One key, and two at the same frame: the later one counts.
    CHECK(Is(GetValue({MaterialAnimation::kSmooth, {{5, 2, 1, 1}}}, 0), 2));
    const Curve jump{MaterialAnimation::kStraight, {{0, 0, 0, 0}, {5, 1, 0, 0}, {5, 7, 0, 0}, {10, 8, 0, 0}}};
    CHECK(Is(GetValue(jump, 4), 0.8f) && Is(GetValue(jump, 5), 7) && Is(GetValue(jump, 7.5f), 7.5f));
}

static void Refused() {
    AnimationBuilder made;
    made.changes = {{1, 0, 0, {{2, {{0, 0}, {60, 1}}}, kNone}}};
    const std::string data = made.Build();
    const std::size_t change = data.find("mmad");
    const std::size_t curve = data.size() - 8 - 2 * 16 - 16;
    const auto change32 = [&](std::size_t offset, unsigned value) {
        Bytes changed{data};
        changed.Put32(offset, value);
        return changed.data;
    };
    Read(data);
    CHECK(Fails("", "not an animation") && Fails("cmb " + data.substr(4), "not an animation"));
    CHECK(Fails(change32(0x04, 2), "version") && Fails(change32(0x10, 2), "version"));
    CHECK(Fails(change32(0x24, 0), "no frames") && Fails(change32(0x24, (1 << 24) + 1), "too many"));
    CHECK(Fails(change32(0x34, 0), "list of changes") && Fails(change32(change, 0), "a change is not one"));
    CHECK(Fails(change32(change + 4, 0), "kind") && Fails(change32(change + 4, 11), "kind"));
    CHECK(Fails(change32(change + 8, 0x10000), "material that"));
    CHECK(Fails(change32(change + 12, 0x10000), "part of a material"));
    CHECK(Fails(change32(curve, 0x00020000), "a curve has a kind"));
    CHECK(Fails(change32(curve, 0x00020004), "a curve has a kind"));
    CHECK(Fails(change32(curve, 0x00020102), "compact") && Fails(change32(curve, 0x00000002), "no keys"));
    CHECK(Fails(change32(curve, 0x7FFF0002), "more keys"));
    CHECK(Fails(change32(curve + 16, 0x7FFFFFFF), "frame that"));
    CHECK(Fails(change32(curve + 16, 0x80000000), "frame that"));
    for (const int number : {4, 8, 12}) {
        CHECK(Fails(change32(curve + 16 + number, 0x7FC00000), "value that"));
        CHECK(Fails(change32(curve + 16 + number, 0xDF000001), "value that"));
    }
    CHECK(Fails(change32(0x14, 0xFFFFFF00), "outside") && Fails(change32(0x38, 0x7FFFFFFF), "outside"));
    CHECK(Fails(data.substr(0, data.size() - 12), "outside"));

    // Changes can share a curve, but not so that it is read over and over.
    made.changes[0].curves[0].frames.resize(40, {1, 1});
    made.changes.resize(20, made.changes[0]);
    Bytes shared{made.Build()};
    const std::size_t list = shared.data.find("mads");
    for (int i = 1; i < 20; i++) {
        shared.Put32(list + 8 + 4 * i, Assets::Read32(shared.data, list + 8));
    }
    CHECK(Read(shared.data).changes[19].curves[0].keys.size() == 40);
    shared.data.resize(shared.data.size() / 2);
    CHECK(Fails(shared.data, "more keys"));
}

// Whatever is wrong with a file, reading it ends, and what it gives can be used.
static void Damaged() {
    AnimationBuilder made;
    made.changes = {{1, 0, 0, {{1, {{0, 0}, {60, 1}}}, kNone}},
                    {4, 1, 2, {Keep(1), {2, {{0, 0, 1, 1}, {30, 1, 0, 0}, {60, 0, 1, 1}}}, kNone, Keep(0.5f)}},
                    {3, 1, 0, {Keep(1), Keep(1), Keep(1), Keep(1)}}};
    const std::string data = made.Build();
    const auto readAll = [](const std::string& changed) {
        MaterialAnimation animation;
        if (!Assets::ReadMaterialAnimation(changed, animation).empty()) {
            CHECK(animation.changes.empty());
            return;
        }
        CHECK(animation.frameCount > 0);
        for (const MaterialAnimation::Change& change : animation.changes) {
            CHECK(change.material >= 0 && change.number >= 0 && !change.curves.empty());
            for (const MaterialAnimation::Curve& curve : change.curves) {
                for (const float frame : {-1.f, 0.f, 29.5f, 60.f, 1e9f}) {
                    CHECK(curve.keys.empty() || std::isfinite(GetValue(curve, frame)));
                }
            }
        }
    };
    for (std::size_t size = 0; size < data.size(); size++) {
        readAll(data.substr(0, size));
    }
    for (std::size_t i = 0; i < data.size(); i++) {
        for (const int value : {0x00, 0x01, 0x02, 0x03, 0x04, 0x0C, 0x10, 0x40, 0x7F, 0x80, 0xFF}) {
            std::string changed = data;
            changed[i] = static_cast<char>(value);
            readAll(changed);
        }
    }
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"reads", Reads}, {"values", Values}, {"refused", Refused}, {"damaged", Damaged}};
    return RunCase(cases, argc, argv);
}
