// Checks the direction against the angles mm3d-decomp measured in the running game (its docs/motion.md).
#include <cmath>

#include "input/motion.h"
#include "test.h"

using namespace Imamura;
using Input::Motion;
using Input::Vector;

constexpr Nanoseconds kSecond = 1000000000;
constexpr float kDegree = 3.14159265f / 180;

static bool IsNear(float value, float expected, float tolerance) {
    if (std::fabs(value - expected) <= tolerance) {
        return true;
    }
    std::fprintf(stderr, "%f is not within %f of %f\n", value, tolerance, expected);
    return false;
}

// The angles the game takes from the direction: the yaw is that of the first axis over the ground, and the pitch is
// what is left once that yaw is undone.
struct Angles {
    float pitch;
    float yaw;
};

static Angles GetAngles(const Motion& motion) {
    const Vector* rows = motion.GetRows();
    const float yaw = std::atan2(-rows[0].z, rows[0].x);
    const float ahead = rows[2].x * std::sin(yaw) + rows[2].z * std::cos(yaw);
    return {std::atan2(-rows[2].y, ahead) / kDegree, yaw / kDegree};
}

static void Run(Motion& motion, Nanoseconds* now, Vector speed, float seconds) {
    motion.SetSpeed(speed);
    *now += static_cast<Nanoseconds>(seconds * 1e9f);
    motion.Advance(*now);
}

static void Turns() {
    // Positive around x looks down and around y looks left, as fast as the speed says.
    Motion motion;
    Nanoseconds now = 0;
    motion.hasZeroDrift = false;
    Run(motion, &now, {0, 40, 0}, 0.5f);
    Run(motion, &now, {}, 0.1f);
    CHECK(IsNear(GetAngles(motion).yaw, 20, 0.6f) && IsNear(GetAngles(motion).pitch, 0, 0.01f));

    Motion down;
    now = 0;
    Run(down, &now, {300, 0, 0}, 0.1f);
    CHECK(IsNear(GetAngles(down).pitch, 30, 0.2f) && IsNear(GetAngles(down).yaw, 0, 0.01f));
    CHECK(down.GetRows()[2].y < 0); // the axis away from the player points at the ground

    // The step in which events arrive makes no difference.
    Motion steps;
    for (now = 0; now < kSecond / 10;) {
        Run(steps, &now, {300, 0, 0}, 0.000997f);
    }
    CHECK(IsNear(GetAngles(steps).pitch, 30, 0.5f));
}

static void Level() {
    // 13.0 degrees of pitch are 5.5 after a second of being held level and 0.9 after three.
    Motion motion;
    motion.Turn(13, 40);
    for (int frame = 1; frame <= 90; frame++) {
        motion.Level({0, 1, 0});
        // The acceleration is along the 3DS's axes, so this says that it is level whatever the direction says.
        if (frame == 30) {
            CHECK(IsNear(GetAngles(motion).pitch, 5.5f, 0.4f));
        }
    }
    CHECK(IsNear(GetAngles(motion).pitch, 0.9f, 0.2f));
    CHECK(IsNear(GetAngles(motion).yaw, 40, 0.1f));

    // An acceleration that agrees changes nothing, and neither does one far from 1 g.
    Motion still;
    still.Turn(30, 10);
    for (int frame = 0; frame < 100; frame++) {
        still.Level(still.GetUp());
        still.Level({0, 1.5f, 0});
        still.Level({0, 0.5f, 0});
        still.Level({});
    }
    CHECK(IsNear(GetAngles(still).pitch, 30, 0.01f) && IsNear(GetAngles(still).yaw, 10, 0.01f));

    Motion upsideDown;
    upsideDown.Level({0, -1, 0});
    for (int i = 0; i < 3; i++) {
        const Vector& row = upsideDown.GetRows()[i];
        CHECK(IsNear(row.x * row.x + row.y * row.y + row.z * row.z, 1, 0.001f));
    }
}

static void Drift() {
    // A slow, steady speed is taken for the gyroscope's own drift, so after 3 seconds it hardly turns any more.
    Motion motion;
    Nanoseconds now = 0;
    for (int i = 0; i < 6; i++) {
        Run(motion, &now, {0, 0.53f, 0}, 0.5f);
    }
    const float first = GetAngles(motion).yaw;
    CHECK(first > 0.1f && first < 0.9f);
    for (int i = 0; i < 6; i++) {
        Run(motion, &now, {0, 0.53f, 0}, 0.5f);
    }
    CHECK(GetAngles(motion).yaw - first < first * 0.05f);
    // When the turn stops, the direction goes back until the drift is forgotten.
    const float highest = GetAngles(motion).yaw;
    for (int i = 0; i < 6; i++) {
        Run(motion, &now, {}, 0.5f);
    }
    CHECK(GetAngles(motion).yaw < highest - 0.1f);

    // With the zero drift off, the same speed keeps turning. It is spread over a second, so the end comes later.
    Motion off;
    off.hasZeroDrift = false;
    now = 0;
    for (int i = 0; i < 12; i++) {
        Run(off, &now, {0, 0.53f, 0}, 0.5f);
    }
    Run(off, &now, {}, 1);
    Run(off, &now, {}, 1);
    CHECK(IsNear(GetAngles(off).yaw, 6 * 0.53f, 0.05f));
}

static void ZeroPlay() {
    // Under 1.8 degrees a second nothing turns; above it, everything does.
    Motion motion;
    motion.hasZeroPlay = true;
    motion.hasZeroDrift = false;
    Nanoseconds now = 0;
    for (int i = 0; i < 6; i++) {
        Run(motion, &now, {0, 1.7f, 0}, 0.5f);
    }
    CHECK(GetAngles(motion).yaw == 0);
    for (int i = 0; i < 6; i++) {
        Run(motion, &now, {0, 10, 0}, 0.5f);
    }
    CHECK(IsNear(GetAngles(motion).yaw, 30, 0.5f));
    motion.Reset();
    CHECK(!motion.hasZeroPlay && motion.hasZeroDrift && GetAngles(motion).yaw == 0);
}

static void Steep() {
    // Turning 55 degrees around the 3DS's own y axis at 18.4 degrees of pitch brings the pitch to about 10.
    Motion motion;
    motion.Turn(18.4f, 0);
    Nanoseconds now = 0;
    Run(motion, &now, {0, 550, 0}, 0.1f);
    CHECK(IsNear(GetAngles(motion).pitch, 9.9f, 1));

    // Around the line straight up, the pitch stays: 42.57 degrees of yaw at 17.07 of pitch.
    Motion level;
    level.Turn(17.07f, 0);
    now = 0;
    const float speed = 425.7f;
    Run(level, &now, {0, speed * std::cos(17.07f * kDegree), -speed * std::sin(17.07f * kDegree)}, 0.1f);
    CHECK(IsNear(GetAngles(level).pitch, 17.07f, 0.02f) && IsNear(GetAngles(level).yaw, 42.57f, 0.05f));
}

static void Mouse() {
    Motion motion;
    for (int i = 0; i < 100; i++) {
        motion.Turn(0.3f, -0.5f);
    }
    CHECK(IsNear(GetAngles(motion).pitch, 30, 0.02f) && IsNear(GetAngles(motion).yaw, -50, 0.02f));
    // It stops short of straight down, and comes back at once.
    motion.Turn(100, 0);
    CHECK(IsNear(GetAngles(motion).pitch, 80, 0.05f) && IsNear(GetAngles(motion).yaw, -50, 0.05f));
    motion.Turn(-10, 0);
    CHECK(IsNear(GetAngles(motion).pitch, 70, 0.05f));
    motion.Turn(-200, 0);
    CHECK(IsNear(GetAngles(motion).pitch, -80, 0.05f));
}

static void Pause() {
    // After an hour in which nothing was read, only the last second counts.
    Motion motion;
    motion.hasZeroDrift = false;
    motion.SetSpeed({0, 90, 0});
    motion.Advance(3600 * kSecond);
    CHECK(IsNear(GetAngles(motion).yaw, 90, 5));
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"turns", Turns}, {"level", Level}, {"drift", Drift}, {"zero_play", ZeroPlay},
                              {"steep", Steep}, {"mouse", Mouse}, {"pause", Pause}};
    return RunCase(cases, argc, argv);
}
