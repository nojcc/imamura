// Turns the gyroscope's speeds into the direction the 3DS points in, with the filters the 3DS applies.
//
// Vectors are along the 3DS's own axes: x to its left, y up, z away from the player. A positive turn around x looks
// down, and one around y looks left.
#pragma once

#include "imamura/time.h"

namespace Imamura::Input {

struct Vector {
    float x = 0;
    float y = 0;
    float z = 0;
};

class Motion {
public:
    // Level, facing ahead, with the zero play off and the zero drift on.
    void Reset();

    // The gyroscope's speed from now on, in degrees a second.
    void SetSpeed(const Vector& speed) { speed_ = speed; }

    // Follows the speed up to this time, in samples of a hundredth of a second.
    void Advance(Nanoseconds now);

    // Turns by angles in degrees, past the filters: around the 3DS's own x axis, and around the line straight up.
    void Turn(float pitch, float yaw);

    // Pulls the direction toward the one in which this acceleration, in g and positive upwards at rest, points up.
    void Level(const Vector& acceleration);

    const Vector* GetRows() const { return rows_; }

    // The acceleration at rest in this direction, positive upwards.
    Vector GetUp() const { return {rows_[0].y, rows_[1].y, rows_[2].y}; }

    bool hasZeroPlay = false;
    bool hasZeroDrift = true;

private:
    // The filters for the speed around one axis.
    struct Axis {
        static constexpr int kSamples = 100;
        float samples[kSamples] = {};
        int newest = 0;
        float drift = 0;

        float Filter(float speed, bool hasZeroPlay, bool hasZeroDrift);
    };

    void Rotate(const Vector& turn); // in degrees, around the 3DS's own axes

    Vector rows_[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    Vector speed_;
    Vector turned_; // since the last sample, in degrees
    Nanoseconds time_ = 0;
    Axis axes_[3];
};

} // namespace Imamura::Input
