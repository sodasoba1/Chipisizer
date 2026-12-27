#ifndef RECCA_AUDIO_EFFECT_PARTS_HPP
#define RECCA_AUDIO_EFFECT_PARTS_HPP

#include <array>
#include <cstddef>

// Small parts for effects that more than one of them uses.
namespace recca {

// A value between b and c, 0..1 from b on, with a curve through all four.
inline float between_four(float a, float b, float c, float d, float at) {
    const float one = 0.5f * (c - a);
    const float two = a - 2.5f * b + 2.0f * c - 0.5f * d;
    const float three = 0.5f * (d - a) + 1.5f * (b - c);
    return ((three * at + two) * at + one) * at + b;
}

// Spreads a sound in time without a color of its own, so that a room begins dense and not with
// single echoes.
template <std::size_t kFirst, std::size_t kSecond>
class Diffuser {
public:
    float next(float in) { return pass(second_, second_at_, pass(first_, first_at_, in)); }
    void clear() {
        first_ = {};
        second_ = {};
    }

private:
    std::array<float, kFirst> first_{};
    std::array<float, kSecond> second_{};
    std::size_t first_at_ = 0;
    std::size_t second_at_ = 0;

    template <std::size_t kLength>
    static float pass(std::array<float, kLength>& line, std::size_t& at, float in) {
        constexpr float kShare = 0.62f;
        const float old = line[at];
        const float into = in + kShare * old;
        line[at] = into;
        at = at + 1u == kLength ? 0u : at + 1u;
        return old - kShare * into;
    }
};

// Runs something that bends the sound at twice the rate.  What it adds above the highest tone
// would otherwise come back as wrong notes.
class TwiceAsFast {
public:
    template <typename Bend>
    float next(float in, const Bend& bend) {
        // The values between two samples
        push(up_, up_at_, in);
        const float between = 2.0f * sides(up_, up_at_);
        const float on = up_[(up_at_ + kHalf) % kLong];
        // Down again: every second value of a low-pass
        const float early = bend(on);
        const float late = bend(between);
        push(down_, down_at_, late);
        middle_[middle_at_] = early;
        middle_at_ = middle_at_ + 1u == middle_.size() ? 0u : middle_at_ + 1u;
        return 0.5f * middle_[middle_at_] + sides(down_, down_at_);
    }

private:
    // A half-band filter: beside the middle, only every second value counts.
    static constexpr std::size_t kHalf = 8;
    static constexpr std::size_t kLong = 2u * kHalf;
    static constexpr std::array<float, kHalf> kShares = {0.31504f, -0.09633f, 0.04845f, -0.02628f, 0.01384f, -0.00664f, 0.00268f, -0.00076f};
    std::array<float, kLong> up_{};
    std::array<float, kLong> down_{};
    std::array<float, kHalf + 1u> middle_{}; // waits for the others
    std::size_t up_at_ = 0;
    std::size_t down_at_ = 0;
    std::size_t middle_at_ = 0;

    static void push(std::array<float, kLong>& line, std::size_t& at, float value) {
        line[at] = value;
        at = (at + 1u) % kLong;
    }
    // at: the oldest one
    static float sides(const std::array<float, kLong>& line, std::size_t at) {
        float sum = 0.0f;
        for (std::size_t i = 0; i < kHalf; ++i) {
            sum += kShares[i] * (line[(at + kHalf - 1u - i) % kLong] + line[(at + kHalf + i) % kLong]);
        }
        return sum;
    }
};

} // namespace recca

#endif // RECCA_AUDIO_EFFECT_PARTS_HPP
