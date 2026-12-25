#include "audio/filter.h"

#include <algorithm>
#include <utility>

namespace Imamura::Sound {
namespace {

short Clamp(long long value) {
    return static_cast<short>(std::clamp(value, -32768ll, 32767ll));
}

} // namespace

Sample LowPass::Apply(Sample sample) {
    const auto apply = [this](short value, short before) {
        return Clamp((static_cast<long long>(input) * value + static_cast<long long>(last) * before) >> 15);
    };
    played = {apply(sample.left, played.left), apply(sample.right, played.right)};
    return played;
}

short TwoPole::Apply(Side& side, short sample) const {
    long long sum = static_cast<long long>(numbers.input) * sample;
    for (int i = 0; i < 2; i++) {
        sum += static_cast<long long>(numbers.inputBefore[i]) * side.input[i];
        sum += static_cast<long long>(numbers.playedBefore[i]) * side.played[i];
    }
    const int result = static_cast<int>(std::clamp(sum, -2147483648ll, 2147483647ll) >> 14);
    side.input[1] = std::exchange(side.input[0], sample);
    side.played[1] = std::exchange(side.played[0], result);
    return Clamp(result);
}

Sample TwoPole::Apply(Sample sample) {
    return {Apply(left, sample.left), Apply(right, sample.right)};
}

} // namespace Imamura::Sound
