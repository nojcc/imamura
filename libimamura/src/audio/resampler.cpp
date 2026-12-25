#include "audio/resampler.h"

#include <algorithm>
#include <cmath>

namespace Imamura::Sound {

unsigned ToStep(float rate) {
    constexpr unsigned kSlowest = kOneSample / 160;
    if (rate == 0 && !std::signbit(rate)) {
        return 0;
    }
    if (!std::isfinite(rate) || rate < 0) {
        return kSlowest;
    }
    // Only the lowest 32 bits are kept, as on the chip.
    const double step = std::fmod(std::floor(static_cast<double>(rate) * kOneSample), 4294967296.0);
    return std::max(static_cast<unsigned>(step), kSlowest);
}

Sample Resampler::Interpolate(Interpolation interpolation, const Curve* curve) const {
    const unsigned fraction = static_cast<unsigned>(place);
    if (interpolation == Interpolation::kLine) {
        const auto mix = [&](short from, short to) {
            const int change = std::clamp(to - from, -32768, 32767);
            return static_cast<short>(from + (static_cast<long long>(change) * (fraction >> 8) >> 16));
        };
        return {mix(window[1].left, window[2].left), mix(window[1].right, window[2].right)};
    }
    if (interpolation == Interpolation::kCurve && curve) {
        const short* weights = curve->weights[fraction >> 17];
        const auto mix = [&](short Sample::*side) {
            long long sum = 0;
            for (int i = 0; i < 4; i++) {
                sum += weights[i] * (window[i].*side);
            }
            return static_cast<short>(std::clamp(sum >> 15, -32768ll, 32767ll));
        };
        return {mix(&Sample::left), mix(&Sample::right)};
    }
    return window[1];
}

} // namespace Imamura::Sound
