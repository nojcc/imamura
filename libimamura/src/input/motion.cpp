#include "input/motion.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace Imamura::Input {
namespace {

constexpr Nanoseconds kSampleTime = 10000000;
constexpr float kDegree = 3.14159265f / 180;

// The 3DS's settings, with speeds in degrees a second.
constexpr float kZeroPlay = 1.8f;
constexpr float kDriftRadius = 3.6f;
constexpr float kDriftPower = 0.02f;
constexpr float kLevelPower = 0.03f;
constexpr float kLevelRange = 0.4f; // around 1 g

// Not the 3DS's: how far the mouse may tilt it, short of straight up or down, where left and right would swap.
constexpr float kMaxPitch = 80;

Vector operator+(const Vector& a, const Vector& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

Vector operator*(const Vector& a, float b) {
    return {a.x * b, a.y * b, a.z * b};
}

float Dot(const Vector& a, const Vector& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vector Cross(const Vector& a, const Vector& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

Vector Normalize(const Vector& a) {
    return a * (1 / std::sqrt(Dot(a, a)));
}

} // namespace

void Motion::Reset() {
    const Nanoseconds time = time_;
    const Vector speed = speed_;
    *this = Motion();
    time_ = time;
    speed_ = speed;
}

// The more of the last second's samples lie near the newest one, the more it is taken for a gyroscope at rest: the
// sample moves toward their mean, and the drift that is subtracted moves toward the sample.
float Motion::Axis::Filter(float speed, bool hasZeroPlay, bool hasZeroDrift) {
    newest = (newest + 1) % kSamples;
    samples[newest] = speed;
    int count = 0;
    float sum = 0;
    for (float sample : samples) {
        if (std::fabs(sample - speed) <= kDriftRadius) {
            count++;
            sum += sample;
        }
    }
    const float stillness = std::pow(static_cast<float>(count - 1) / (kSamples - 1), 32.0f);
    speed += (sum / static_cast<float>(count) - speed) * stillness;
    if (hasZeroDrift) {
        drift += (speed - drift) * kDriftPower * stillness;
        speed -= drift;
    }
    return hasZeroPlay && std::fabs(speed) <= kZeroPlay ? 0 : speed;
}

void Motion::Advance(Nanoseconds now) {
    // After a pause, such as a computer put to sleep, only the last second counts.
    constexpr Nanoseconds kLongest = 1000000000;
    if (now > time_ + kLongest) {
        time_ = (now - kLongest) / kSampleTime * kSampleTime;
        turned_ = {};
    }
    while (time_ < now) {
        const Nanoseconds sampleEnd = (time_ / kSampleTime + 1) * kSampleTime;
        const Nanoseconds end = std::min(now, sampleEnd);
        turned_ = turned_ + speed_ * (static_cast<float>(end - time_) / 1e9f);
        time_ = end;
        if (end == sampleEnd) {
            constexpr float kPerSecond = 1e9f / kSampleTime;
            const Vector speed = turned_ * kPerSecond;
            turned_ = {};
            Rotate(Vector{axes_[0].Filter(speed.x, hasZeroPlay, hasZeroDrift),
                          axes_[1].Filter(speed.y, hasZeroPlay, hasZeroDrift),
                          axes_[2].Filter(speed.z, hasZeroPlay, hasZeroDrift)} *
                   (1 / kPerSecond));
        }
    }
}

void Motion::Turn(float pitch, float yaw) {
    Rotate(GetUp() * yaw);
    const float current = std::asin(std::clamp(-rows_[2].y, -1.0f, 1.0f)) / kDegree;
    const float lowest = std::min(-kMaxPitch, current);
    const float highest = std::max(kMaxPitch, current);
    Rotate({std::clamp(current + pitch, lowest, highest) - current, 0, 0});
}

void Motion::Level(const Vector& acceleration) {
    const float length = std::sqrt(Dot(acceleration, acceleration));
    const float excess = std::fabs(length - 1) / kLevelRange;
    if (excess >= 1) {
        return; // it is being moved, so this is not gravity alone
    }
    const Vector measured =
        (rows_[0] * acceleration.x + rows_[1] * acceleration.y + rows_[2] * acceleration.z) * (1 / length);
    const float power = kLevelPower * (1 - excess) * (1 - excess);
    Vector wanted = measured * (1 - power);
    wanted.y += power;
    if (Dot(wanted, wanted) < 1e-6f) {
        return;
    }
    wanted = Normalize(wanted);
    // Turns the measured direction into the wanted one by the shortest way.
    const Vector axis = Cross(measured, wanted);
    const float cosine = Dot(measured, wanted);
    for (Vector& row : rows_) {
        row = row * cosine + Cross(axis, row) + axis * (Dot(axis, row) / (1 + cosine));
    }
    Rotate({});
}

void Motion::Rotate(const Vector& turn) {
    const float angle = std::sqrt(Dot(turn, turn)) * kDegree;
    if (angle > 0) {
        const Vector axis = Normalize(turn);
        const float sine = std::sin(angle);
        const float cosine = std::cos(angle);
        // Each of the 3DS's axes after the turn, along the axes before it.
        const Vector units[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        Vector turned[3];
        for (int i = 0; i < 3; i++) {
            const Vector unit = units[i] * cosine + Cross(axis, units[i]) * sine +
                                axis * (Dot(axis, units[i]) * (1 - cosine));
            turned[i] = rows_[0] * unit.x + rows_[1] * unit.y + rows_[2] * unit.z;
        }
        std::copy(std::begin(turned), std::end(turned), rows_);
    }
    // Keeps rounding errors from adding up.
    rows_[0] = Normalize(rows_[0]);
    rows_[2] = Normalize(Cross(rows_[0], rows_[1]));
    rows_[1] = Cross(rows_[2], rows_[0]);
}

} // namespace Imamura::Input
