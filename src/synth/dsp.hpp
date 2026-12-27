#ifndef CHIPISIZER_SYNTH_DSP_HPP
#define CHIPISIZER_SYNTH_DSP_HPP

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#if defined(__SSE__)
#include <xmmintrin.h>
#endif

// Small parts that the machines are made of.  All of it runs at 48 kHz.
namespace chipisizer::synth {

constexpr float kRate = 48000.0f;
constexpr float kPi = 3.14159265f;

// Filters and echoes that die away end in numbers so small that a CPU is slow with them.  For
// the calling thread these become 0.
inline void drop_tiny_numbers() {
#if defined(__aarch64__)
    std::uint64_t mode = 0;
    __asm__ volatile("mrs %0, fpcr" : "=r"(mode));
    __asm__ volatile("msr fpcr, %0" : : "r"(mode | (std::uint64_t{1} << 24u)));
#elif defined(__SSE__)
    _mm_setcsr(_mm_getcsr() | 0x8040u);
#endif
}

// 2 to the power of x, with an error far below what can be heard.
inline float power_of_two(float x) {
    x = std::clamp(x, -120.0f, 120.0f);
    const float whole = std::floor(x);
    const float part = x - whole;
    const float y = 1.0f + part * (0.69314718f + part * (0.24022651f + part * (0.05550411f
        + part * (0.00961813f + part * 0.00133336f))));
    const std::uint32_t bits = static_cast<std::uint32_t>(static_cast<std::int32_t>(whole) + 127) << 23u;
    float scale = 0.0f;
    std::memcpy(&scale, &bits, sizeof(scale));
    return y * scale;
}

// The sine of a place in a turn, 0..1, with less than 0.00001 of error.
inline float sine(float turn) {
    float x = turn - std::floor(turn + 0.25f); // -0.25..0.75
    x = x > 0.25f ? 0.5f - x : x;              // -0.25..0.25
    const float y = 6.2831853f * x;
    const float square = y * y;
    return y * (1.0f - square * (0.16666667f - square * (0.008333333f - square * (0.0001984127f - square * 2.7557319e-6f))));
}

inline float note_frequency(float note) {
    return 440.0f * power_of_two((note - 69.0f) / 12.0f);
}

// Like tanh, but quick.
inline float soft(float x) {
    x = std::clamp(x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

// How much is left after one sample of something that falls to a thousandth in a time.
inline float fall(float seconds) {
    return std::exp(-6.9078f / (std::max(seconds, 0.0005f) * kRate));
}

struct Noise {
    std::uint32_t state = 0x1234567u;
    float next() {
        state ^= state << 13u;
        state ^= state >> 17u;
        state ^= state << 5u;
        return static_cast<float>(static_cast<std::int32_t>(state)) * 4.6566129e-10f;
    }
};

// What is missing of a jump, and of a bend, so many samples after it, when nothing above the
// highest tone may be in it: a jump by one that went through a short, windowed low-pass.
struct Corners {
    static constexpr int kReach = 4; // samples on both sides
    static constexpr int kFine = 64; // places in each
    static constexpr std::size_t kSize = static_cast<std::size_t>(kReach * kFine) + 2u;
    std::array<float, kSize> jump{};
    std::array<float, kSize> bend{};

    Corners() {
        constexpr double kTop = 0.92; // of the highest tone
        constexpr double kTurn = 6.283185307179586;
        std::array<double, kSize> pulse{};
        for (std::size_t i = 0; i < kSize; ++i) {
            const double x = std::min(static_cast<double>(i) / kFine, static_cast<double>(kReach));
            const double window = 0.42 + 0.5 * std::cos(0.5 * kTurn * x / kReach) + 0.08 * std::cos(kTurn * x / kReach);
            pulse[i] = window * (i == 0u ? 1.0 : std::sin(0.5 * kTurn * kTop * x) / (0.5 * kTurn * kTop * x));
        }
        const auto add_up = [](const std::array<double, kSize>& from) { // from the end on
            std::array<double, kSize> sums{};
            for (std::size_t i = kSize - 2u; i-- > 0u;) {
                sums[i] = sums[i + 1u] + 0.5 * (from[i] + from[i + 1u]) / kFine;
            }
            return sums;
        };
        std::array<double, kSize> tail = add_up(pulse);
        const double half = 2.0 * tail[0];
        for (double& each : tail) {
            each /= half;
        }
        const std::array<double, kSize> twice = add_up(tail);
        for (std::size_t i = 0; i < kSize; ++i) {
            jump[i] = static_cast<float>(tail[i]);
            bend[i] = static_cast<float>(twice[i]);
        }
    }
    // x: samples, 0..kReach
    static float at(const std::array<float, kSize>& table, float x) {
        const float place = x * kFine;
        const auto whole = static_cast<std::size_t>(place);
        return table[whole] + (place - static_cast<float>(whole)) * (table[whole + 1u] - table[whole]);
    }
};
inline const Corners kCorners;

// Rounds the corner of a jump by two, so that there are no false tones.  at: 0..1 in the wave
inline float corner(float at, float step) {
    float result = 0.0f;
    if (const float after = at; after < Corners::kReach * step) {
        result -= 2.0f * Corners::at(kCorners.jump, after / step);
    }
    if (const float before = 1.0f - at; before < Corners::kReach * step) {
        result += 2.0f * Corners::at(kCorners.jump, std::max(before / step, 0.0f));
    }
    return result;
}

// The same for a line that changes its direction; times how much its slope changes in a sample.
inline float bend_corner(float at, float step) {
    const float away = std::min(at, 1.0f - at);
    float result = away < Corners::kReach * step ? Corners::at(kCorners.bend, std::max(away / step, 0.0f)) : 0.0f;
    if (const float other = 1.0f - away; other < Corners::kReach * step) { // the next one is near, too
        result += Corners::at(kCorners.bend, other / step);
    }
    return result;
}

struct Oscillator {
    float at = 0.0f;

    // Moves on; true at the start of each round.
    bool move(float step) {
        at += step;
        if (at >= 1.0f) {
            at -= std::floor(at);
            return true;
        }
        return false;
    }
    float saw(float step) const { return 2.0f * at - 1.0f - corner(at, step); }
    float pulse(float step, float width) const {
        float other = at + 1.0f - width;
        other -= other >= 1.0f ? 1.0f : 0.0f;
        return (at < width ? 1.0f : -1.0f) + corner(at, step) - corner(other, step)
            - (2.0f * width - 1.0f); // without a steady part
    }
    float triangle(float step) const {
        const float other = at < 0.5f ? at + 0.5f : at - 0.5f;
        return 4.0f * std::fabs(at - 0.5f) - 1.0f + 8.0f * step * (bend_corner(other, step) - bend_corner(at, step));
    }
    float sine() const { return synth::sine(at); }
};

// Four stages in a row with a way back, as in the famous synthesizers.
struct Ladder {
    float stage[4] = {};
    float last = 0.0f;
    float slow = 0.0f; // of the way back

    // cutoff in Hz, resonance 0..1.  slim: less bass in the way back, as in a bass line box
    float next(float in, float cutoff, float resonance, bool slim) {
        const float g = 1.0f - power_of_two(-9.0647203f * std::min(cutoff, 18000.0f) / (2.0f * kRate));
        float out = 0.0f;
        for (int half = 0; half < 2; ++half) { // twice as fast as the sound
            float back = last;
            if (slim) {
                slow += 0.0098f * (back - slow); // 75 Hz
                back -= slow;
            }
            float x = soft(in - 4.1f * resonance * back);
            for (float& each : stage) {
                each += g * (x - each);
                x = each;
            }
            last = 0.5f * (last + x);
            out += 0.5f * x;
        }
        return out * (1.0f + 1.6f * resonance);
    }
};

// Four equal stages without a delay in the way back, as in the chips of the Juno and the Prophet and
// in the ladder of the Minimoog.  It sings at resonance 1.
struct FourPole {
    float stage[4] = {};

    // full: how much of the bass stays when the resonance goes up, 0 as in the Minimoog
    float next(float in, float cutoff, float resonance, float full) {
        if (std::fabs(cutoff - cutoff_) > 0.001f * cutoff) {
            cutoff_ = cutoff;
            const float g = std::tan(kPi * std::min(cutoff, 20000.0f) / kRate);
            big_ = g / (1.0f + g);
            rest_ = 1.0f / (1.0f + g);
        }
        const float back = 4.0f * resonance;
        const float kept = rest_ * (big_ * (big_ * (big_ * stage[0] + stage[1]) + stage[2]) + stage[3]);
        const float all = big_ * big_ * big_ * big_;
        const float x = in * (1.0f + full * back);
        const float guess = (all * x + kept) / (1.0f + back * all);
        float y = soft(x - back * guess); // the first pair of transistors gives way
        for (float& each : stage) {
            const float moved = big_ * (y - each);
            y = moved + each;
            each = y + moved;
        }
        return y;
    }
    float band() const { return stage[1] - stage[3]; }

private:
    float cutoff_ = -1.0f;
    float big_ = 0.0f;
    float rest_ = 1.0f;
};

// The filter of the 303: four capacitors between diodes, so that each stage loads the one before,
// and the first capacitor has half the value.  In the way back is a high pass.  It would sing at
// a feedback of 17 to 19, which the box never reaches.  Its poles are those of
// s^4 + 2^(11/4) s^3 + 10 sqrt(2) s^2 + 2^(13/4) s + 1; see the test.
struct DiodeLadder {
    float v[4] = {};
    float slow = 0.0f;

    float next(float in, float cutoff, float back) {
        const float h = std::tan(kPi * std::min(cutoff, 17000.0f) / kRate) / 1.189207f; // the fourth root of 2
        // Both halves of a step, (1 - hA) new = (1 + hA) old + 2h in; A has three diagonals
        const float now[4] = {v[0] + 2.0f * h * (v[1] - v[0] + pushed_), v[1] + h * (v[0] - 2.0f * v[1] + v[2]),
                              v[2] + h * (v[1] - 2.0f * v[2] + v[3]), v[3] + h * (v[2] - 2.0f * v[3])};
        const float a = 1.0f + 2.0f * h; // on the diagonal, the same for all four
        const float c0 = -2.0f * h / a;
        const float d1 = a + h * c0;
        const float c1 = -h / d1;
        const float d2 = a + h * c1;
        const float c2 = -h / d2;
        const float d3 = a + h * c2;
        const auto solve = [&](const float (&from)[4], float (&to)[4]) {
            to[0] = from[0] / a;
            to[1] = (from[1] + h * to[0]) / d1;
            to[2] = (from[2] + h * to[1]) / d2;
            to[3] = (from[3] + h * to[2]) / d3;
            to[2] -= c2 * to[3];
            to[1] -= c1 * to[2];
            to[0] -= c0 * to[1];
        };
        float plain[4];
        float pushed[4];
        solve(now, plain);
        solve({2.0f * h, 0.0f, 0.0f, 0.0f}, pushed); // twice, for the small capacitor
        constexpr float kSlow = 0.006548f; // 100 Hz
        const float turned = back * (1.0f - kSlow);
        const float guess = (plain[3] + pushed[3] * (in + turned * slow)) / (1.0f + turned * pushed[3]);
        const float push = soft(in - turned * (guess - slow));
        for (int i = 0; i < 4; ++i) {
            v[i] = plain[i] + pushed[i] * push;
        }
        pushed_ = push;
        slow += 2.0f * kSlow * (v[3] - slow);
        return v[3];
    }

private:
    float pushed_ = 0.0f;
};

// A filter of the MS-20: two stages, and the way back goes into the foot of the first capacitor
// through a pair of diodes.  As a low pass the sound enters at the first stage and falls by 12 dB
// in an octave, as a high pass at the foot of the second one, with 6 dB.
struct Korg35 {
    float one = 0.0f;
    float two = 0.0f;
    float last = 0.0f;

    static float diodes(float x) { return 0.7f * soft(1.45f * x + 0.1f) - 0.0695f; }

    float next(float in, float cutoff, float peak, bool high) {
        const float g = std::tan(kPi * std::min(cutoff, 20000.0f) / (2.0f * kRate));
        const float big = g / (1.0f + g);
        const float rest = 1.0f - big;
        float out = 0.0f;
        for (int half = 0; half < 2; ++half) { // the diodes need twice the rate
            const float gain = 2.35f * peak * (std::fabs(last) > 0.02f ? diodes(last) / last : 1.0f);
            const float loop = 1.0f - std::clamp(gain, 0.0f, 3.6f) * big * rest;
            const float first = high ? 0.0f : in;
            const float foot = high ? in : 0.0f;
            const float y = (big * (big * first + rest * one) + rest * (two + foot)) / loop;
            const float back = std::clamp(gain, 0.0f, 3.6f) * y;
            const float a = big * (first - back - one);
            const float middle = back + a + one;
            one += 2.0f * a;
            const float b = big * (middle - foot - two);
            two += 2.0f * b;
            last = std::clamp(y, -4.0f, 4.0f);
            out += 0.5f * last;
        }
        return out;
    }
};

// Low, band and high in one.
struct StateFilter {
    float low = 0.0f;
    float band = 0.0f;
    float high = 0.0f;

    void next(float in, float cutoff, float resonance) {
        if (std::fabs(cutoff - cutoff_) > 0.002f * cutoff || resonance != resonance_) {
            cutoff_ = cutoff;
            resonance_ = resonance;
            g_ = std::tan(kPi * std::min(cutoff, 20000.0f) / kRate);
            k_ = 2.0f - 1.96f * std::clamp(resonance, 0.0f, 1.0f);
            a_ = 1.0f / (1.0f + g_ * (g_ + k_));
        }
        const float v3 = in - ic2_;
        const float v1 = a_ * (ic1_ + g_ * v3);
        const float v2 = ic2_ + g_ * v1;
        ic1_ = 2.0f * v1 - ic1_;
        ic2_ = 2.0f * v2 - ic2_;
        low = v2;
        band = v1;
        high = in - k_ * v1 - v2;
    }

private:
    float ic1_ = 0.0f;
    float ic2_ = 0.0f;
    float cutoff_ = -1.0f; // that the next ones are for
    float resonance_ = 0.0f;
    float g_ = 0.0f;
    float k_ = 0.0f;
    float a_ = 0.0f;
};

// Rises, falls to a level, stays, and falls when the key goes up.
struct Envelope {
    float value = 0.0f;
    bool on = false;
    bool rising = false;

    void start() { on = rising = true; }
    void stop() { on = rising = false; }
    float next(float rise, float fall_a, float level, float fall_b) {
        if (rising) {
            value += rise;
            if (value >= 1.0f) {
                value = 1.0f;
                rising = false;
            }
        } else if (on) {
            value = level + (value - level) * fall_a;
        } else {
            value *= fall_b;
        }
        return value;
    }
};

} // namespace chipisizer::synth

#endif // CHIPISIZER_SYNTH_DSP_HPP
