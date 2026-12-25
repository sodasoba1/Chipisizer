// Wave tables, bent phases, drawbars, struck things, singers, grains and two more drum boxes.
#include "synth/dsp.hpp"
#include "synth/machines.hpp"
#include "synth/many_keys.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace chipisizer::synth {
namespace {

// --- Wave tables --------------------------------------------------------------------------

constexpr int kTables = 8;
constexpr int kShapes = 16; // in a table
constexpr int kLevels = 6;  // each with half the harmonics of the one before
constexpr std::size_t kWave = 256;

struct WaveTables {
    std::vector<float> data = std::vector<float>(kTables * kShapes * kLevels * (kWave + 1u));

    float* wave(int table, int shape, int level) {
        return data.data() + static_cast<std::size_t>((table * kShapes + shape) * kLevels + level) * (kWave + 1u);
    }
    const float* wave(int table, int shape, int level) const {
        return const_cast<WaveTables*>(this)->wave(table, shape, level);
    }

    WaveTables() {
        std::array<float, kWave> sines{};
        for (std::size_t i = 0; i < kWave; ++i) {
            sines[i] = std::sin(2.0f * kPi * static_cast<float>(i) / kWave);
        }
        for (int table = 0; table < kTables; ++table) {
            for (int shape = 0; shape < kShapes; ++shape) {
                const float x = static_cast<float>(shape) / (kShapes - 1);
                float power = 0.0f;
                for (int level = kLevels - 1; level >= 0; --level) { // each adds to the duller one
                    float* const to = wave(table, shape, level);
                    if (level < kLevels - 1) {
                        std::copy_n(wave(table, shape, level + 1), kWave, to);
                    }
                    const int last = 64 >> level;
                    for (int harmonic = level == kLevels - 1 ? 1 : last / 2 + 1; harmonic <= last; ++harmonic) {
                        const float amount = strength(table, x, harmonic);
                        power += amount * amount;
                        for (std::size_t i = 0; i < kWave && amount != 0.0f; ++i) {
                            to[i] += amount * sines[i * static_cast<std::size_t>(harmonic) % kWave];
                        }
                    }
                }
                const float scale = 0.8f / std::sqrt(std::max(power, 1e-6f));
                for (int level = 0; level < kLevels; ++level) {
                    float* const to = wave(table, shape, level);
                    for (std::size_t i = 0; i < kWave; ++i) {
                        to[i] *= scale;
                    }
                    to[kWave] = to[0];
                }
            }
        }
    }

    // How strong a harmonic is.  x: 0..1 through the table
    static float strength(int table, float x, int harmonic) {
        const auto h = static_cast<float>(harmonic);
        const auto near = [&](float at, float width) { return std::exp(-(h - at) * (h - at) / (width * width)); };
        switch (table) {
        case 0: { // sine, triangle, saw, square
            const float saw = 1.0f / h;
            const float square = harmonic % 2 == 1 ? 1.27f / h : 0.0f;
            const float triangle = harmonic % 2 == 1 ? (harmonic % 4 == 1 ? 1.0f : -1.0f) / (h * h) : 0.0f;
            const float plain = harmonic == 1 ? 1.0f : 0.0f;
            const float at = 3.0f * x;
            return at < 1.0f ? plain + at * (triangle - plain) : at < 2.0f ? triangle + (at - 1.0f) * (saw - triangle)
                                                                           : saw + (at - 2.0f) * (square - saw);
        }
        case 1: return 1.27f * std::sin(kPi * h * (0.5f - 0.47f * x)) / h; // a pulse gets thin
        case 2: { // A E I O U
            constexpr float kFirst[5] = {5.0f, 3.2f, 2.0f, 3.6f, 2.2f};
            constexpr float kSecond[5] = {8.0f, 14.0f, 18.0f, 6.0f, 5.0f};
            const float at = 4.0f * x;
            const int one = std::min(static_cast<int>(at), 3);
            const float rest = at - static_cast<float>(one);
            return (0.25f + 1.4f * near(kFirst[one] + rest * (kFirst[one + 1] - kFirst[one]), 1.8f)
                    + 1.1f * near(kSecond[one] + rest * (kSecond[one + 1] - kSecond[one]), 2.2f)
                    + 0.4f * near(22.0f, 3.0f)) / std::sqrt(h);
        }
        case 3: { // bells: few harmonics that are far apart
            constexpr int kTones[8] = {1, 3, 7, 11, 17, 23, 31, 43};
            for (int i = 0; i < 8; ++i) {
                if (kTones[i] == harmonic) {
                    return (i == 0 ? 1.0f : 0.0f) + (i == 0 ? 0.0f : 1.0f) * std::exp(-std::fabs(static_cast<float>(i) - 7.0f * x) * 0.6f);
                }
            }
            return 0.0f;
        }
        case 4: { // like an oscillator that another one starts again
            const float peak = 1.0f + 22.0f * x;
            return 1.0f / (1.0f + std::fabs(h - peak)) + 0.5f / h;
        }
        case 5: { // numbers
            const auto bits = static_cast<unsigned>(harmonic) * (3u + static_cast<unsigned>(13.0f * x)) ^ (static_cast<unsigned>(harmonic) >> 1u);
            return ((bits & 1u) != 0u ? 1.0f : -0.6f) * ((bits & 4u) != 0u ? 1.0f : 0.15f) / std::pow(h, 0.8f);
        }
        case 6: { // an organ opens
            const bool pipe = (harmonic & (harmonic - 1)) == 0 || harmonic == 3 || harmonic == 6;
            return pipe ? std::pow(0.15f + 0.85f * x, std::log2(h)) : 0.0f;
        }
        default: return (harmonic % 3 == 1 ? 1.0f : 0.25f * x) * (harmonic % 2 == 0 ? x : 1.0f) / std::pow(h, 1.3f - 0.9f * x);
        }
    }
};
const WaveTables& tables() {
    static const WaveTables kAll;
    return kAll;
}

struct WaveKey : KeyState {
    float at[3] = {0.0f, 0.33f, 0.71f};
    float slow = 0.0f;
    Envelope open;
    StateFilter filters[2];

    void start(const Knobs&) { open.start(); }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        const WaveTables& all = tables();
        const Times times(part(knobs[7]), part(knobs[8]), part(knobs[9]), part(knobs[10]));
        note += 0.05f * (target - note);
        const float hertz = note_frequency(note + bend);
        const float apart = 0.5f * part(knobs[4]) * part(knobs[4]);
        const float steps[3] = {hertz / kRate, hertz * power_of_two(apart / 12.0f) / kRate,
                                hertz * power_of_two(-apart / 12.0f) / kRate};
        const int level = std::clamp(static_cast<int>(std::ceil(std::log2(std::max(hertz * 64.0f / 20000.0f, 1.0f)))), 0, kLevels - 1);
        slow += between(0.05f, 12.0f, part(knobs[3])) * static_cast<float>(frames) / kRate;
        slow -= std::floor(slow);
        const float place = std::clamp(part(knobs[1]) + 0.5f * part(knobs[2]) * sine(slow), 0.0f, 1.0f) * (kShapes - 1);
        const int shape = std::min(static_cast<int>(place), kShapes - 2);
        const float rest = place - static_cast<float>(shape);
        const int table = std::min<int>(knobs[0], kTables - 1);
        const float* const one = all.wave(table, shape, level);
        const float* const two = all.wave(table, shape + 1, level);
        const float cutoff = between(120.0f, 18000.0f, part(knobs[5]));
        const float resonance = 0.9f * part(knobs[6]);
        const float strength = accent ? 0.62f : 0.44f;
        const float other = apart > 0.0005f ? 0.75f : 0.0f;
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            float values[3] = {};
            for (int each = 0; each < (other > 0.0f ? 3 : 1); ++each) {
                at[each] += steps[each];
                at[each] -= std::floor(at[each]);
                const float x = at[each] * kWave;
                const auto index = std::min(static_cast<std::size_t>(x), kWave - 1u);
                const float between_two = x - static_cast<float>(index);
                const float a = one[index] + between_two * (one[index + 1u] - one[index]);
                const float b = two[index] + between_two * (two[index + 1u] - two[index]);
                values[each] = a + rest * (b - a);
            }
            const float gain = strength * loud.next(times.rise, times.fall_a, times.level, times.fall_b);
            const float now = open.next(times.rise, times.fall_a, 0.6f + 0.4f * times.level, times.fall_b);
            const float opened = std::clamp(cutoff * (0.35f + 0.65f * now) * (accent ? 1.4f : 1.0f), 60.0f, 18000.0f);
            filters[0].next(values[0] + other * values[1], opened, resonance);
            filters[1].next(values[0] + other * values[2], opened, resonance);
            stereo[2u * i] += gain * filters[0].low;
            stereo[2u * i + 1u] += gain * filters[1].low;
            lately = std::max(lately, gain);
        }
    }
};
class Wavetable : public ManyKeys<WaveKey, 8> {};

// --- The PPG Wave: small numbers, steps that can be heard, and a warm filter ------------------

struct PpgKey : KeyState {
    float at[2] = {0.0f, 0.4f};
    float slow = 0.0f;
    Envelope open;
    StateFilter one;
    StateFilter two;

    void start(const Knobs&) {
        open.value = 0.0f;
        open.start();
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        const WaveTables& all = tables();
        const Times times(part(knobs[8]), part(knobs[9]), 0.6f, part(knobs[10]));
        note += 0.05f * (target - note);
        const int table = std::min<int>(knobs[0], kTables - 1);
        const float apart = around(knobs[4]);
        const float detune = std::fabs(apart) < 0.35f ? 0.5f * apart : std::round(12.0f * apart);
        const float steps[2] = {note_frequency(note + bend) / kRate, note_frequency(note + bend + detune) / kRate};
        slow += 0.8f * static_cast<float>(frames) / kRate;
        const float cutoff = between(100.0f, 14000.0f, part(knobs[5])) * (accent ? 1.4f : 1.0f);
        const float resonance = 0.92f * part(knobs[6]);
        const float strength = accent ? 0.66f : 0.48f;
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            const float now = open.next(times.rise, times.fall_a, 0.25f, times.fall_b);
            const float place = part(knobs[1]) + part(knobs[2]) * now + 0.5f * part(knobs[3]) * sine(slow);
            const int shape = std::clamp(static_cast<int>(place * (kShapes - 1)), 0, kShapes - 1); // it jumps
            float x = 0.0f;
            for (int each = 0; each < 2; ++each) {
                at[each] += steps[each];
                at[each] -= std::floor(at[each]);
                // 128 numbers of eight bits for a wave
                const float value = all.wave(table, shape, 1)[2u * static_cast<std::size_t>(at[each] * 128.0f)];
                x += std::round(value * 48.0f) / 48.0f;
            }
            const float opened = std::clamp(cutoff * power_of_two(5.0f * part(knobs[7]) * now), 60.0f, 16000.0f);
            one.next(0.6f * x, opened, resonance);
            two.next(soft(one.low), opened, 0.2f);
            const float gain = strength * loud.next(times.rise, times.fall_a, times.level, times.fall_b);
            stereo[2u * i] += gain * two.low;
            stereo[2u * i + 1u] += gain * two.low;
            lately = std::max(lately, gain);
        }
    }
};
class Ppg : public ManyKeys<PpgKey, 8> {};

// --- Bent phases ----------------------------------------------------------------------------

struct PhaseKey : KeyState {
    float at[2] = {0.0f, 0.0f};
    float bright = 0.0f;

    void start(const Knobs&) {
        bright = 1.0f;
        at[0] = at[1] = 0.0f;
    }
    // A cosine that is read at another speed in each part.  d: 0 is a plain one
    static float wave(int shape, float x, float d) {
        const float bend = 0.5f - 0.49f * d;
        const auto cosine = [](float turn) { return -sine(turn + 0.25f); };
        const auto knee = [&](float y) { return y < bend ? 0.5f * y / bend : 0.5f + 0.5f * (y - bend) / (1.0f - bend); };
        switch (shape) {
        case 0: return cosine(knee(x)); // saw
        case 1: { // square
            const float half = x < 0.5f ? 2.0f * x : 2.0f * x - 1.0f;
            const float quick = std::min(half / std::max(1.0f - d, 0.02f), 1.0f);
            return cosine((x < 0.5f ? 0.0f : 0.5f) + 0.5f * quick);
        }
        case 2: return cosine(std::min(x / std::max(1.0f - 0.97f * d, 0.03f), 1.0f)); // pulse
        case 3: return cosine(x < 0.5f ? 2.0f * knee(x) : 2.0f * x); // two in one
        case 4: return x < 0.5f ? cosine(knee(2.0f * x)) : cosine(std::min((2.0f * x - 1.0f) / std::max(1.0f - d, 0.03f), 1.0f));
        default: { // a filter that sings, without a filter
            const float window = shape == 5 ? 1.0f - x : shape == 6 ? 1.0f - std::fabs(2.0f * x - 1.0f)
                                                                    : std::min(2.0f - 2.0f * x, 1.0f);
            const float times = 1.0f + 15.0f * d;
            return window * (cosine(x * times) + 1.0f) - 1.0f + 0.5f * (1.0f - window);
        }
        }
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        const Times times(part(knobs[6]), part(knobs[7]), part(knobs[8]), part(knobs[9]));
        note += 0.05f * (target - note);
        const float shift = octaves(knobs[10]);
        const float step = std::min(note_frequency(note + bend + shift) / kRate, 0.4f);
        const float second = std::min(note_frequency(note + bend + shift + 0.4f * part(knobs[4])) / kRate, 0.4f);
        const float bright_fall = fall(between(0.05f, 6.0f, part(knobs[3])));
        // Less of it for high notes, where it would only be noise
        const float most = std::clamp(0.35f / (step * 14.0f), 0.1f, 1.0f);
        const float strength = accent ? 0.42f : 0.30f;
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            bright *= bright_fall;
            const float d = std::min(part(knobs[1]) * (1.0f - part(knobs[2])) + part(knobs[2]) * bright * (accent ? 1.2f : 1.0f), 1.0f) * most;
            at[0] += step;
            at[0] -= at[0] >= 1.0f ? 1.0f : 0.0f;
            at[1] += second;
            at[1] -= at[1] >= 1.0f ? 1.0f : 0.0f;
            const float a = wave(knobs[0], at[0], d);
            const float b = knobs[4] == 0 ? a : wave(knobs[0], at[1], d);
            const float gain = strength * loud.next(times.rise, times.fall_a, times.level, times.fall_b);
            stereo[2u * i] += gain * (a + 0.4f * b);
            stereo[2u * i + 1u] += gain * (0.4f * a + b);
            lately = std::max(lately, gain);
        }
    }
};
class Phase : public ManyKeys<PhaseKey, 8> {
    int chord(const Knobs& knobs) const override { return knobs[5]; }
};

// --- Drawbars ---------------------------------------------------------------------------------

struct OrganKey : KeyState {
    std::array<float, 7> at{};
    float ping = 0.0f;
    float ping_at = 0.0f;
    float click = 0.0f;
    Noise noise;

    void start(const Knobs&) { ping = click = 1.0f; }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        constexpr float kPipes[7] = {0.5f, 1.4983f, 1.0f, 2.0f, 2.9966f, 4.0f, 8.0f};
        note += 0.05f * (target - note);
        const float hertz = note_frequency(note + bend);
        float steps[7];
        float bars[7];
        for (std::size_t i = 0; i < at.size(); ++i) {
            float pipe = hertz * kPipes[i];
            while (pipe > 6000.0f) { // the wheels end there and start again an octave lower
                pipe *= 0.5f;
            }
            steps[i] = pipe / kRate;
            bars[i] = part(knobs[i]) * part(knobs[i]);
        }
        const float ping_fall = fall(0.35f);
        const float click_fall = fall(0.012f);
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            float y = 0.0f;
            for (std::size_t pipe = 0; pipe < at.size(); ++pipe) {
                at[pipe] += steps[pipe];
                at[pipe] -= at[pipe] >= 1.0f ? 1.0f : 0.0f;
                y += bars[pipe] * sine(at[pipe]);
            }
            ping *= ping_fall;
            click *= click_fall;
            ping_at += std::min(hertz * 3.0f, 9000.0f) / kRate;
            ping_at -= std::floor(ping_at);
            y += 1.2f * part(knobs[7]) * ping * sine(ping_at) + 0.9f * part(knobs[8]) * click * noise.next();
            const float gain = (accent ? 0.24f : 0.19f) * loud.next(0.006f, 1.0f, 1.0f, 0.995f);
            stereo[2u * i] += gain * y;
            stereo[2u * i + 1u] += gain * y;
            lately = std::max(lately, gain);
        }
    }
};
class Organ : public ManyKeys<OrganKey, 10> {
    std::array<float, 2048> line_{};
    std::size_t at_ = 0;
    float turn_ = 0.0f;
    float speed_ = 0.8f;

    // A loudspeaker that turns: the pitch, the loudness and the side move.
    void finish(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const float wanted = between(0.5f, 7.5f, part(knobs[9]));
        const float depth = part(knobs[10]);
        for (std::size_t i = 0; i < frames; ++i) {
            speed_ += 0.00003f * (wanted - speed_); // it takes a moment
            turn_ += speed_ / kRate;
            turn_ -= std::floor(turn_);
            line_[at_] = soft(1.3f * stereo[2u * i]);
            for (std::size_t side = 0; side < 2u; ++side) {
                const float wave = sine(turn_ + (side == 0u ? 0.0f : 0.5f));
                const float back = static_cast<float>(at_ + line_.size()) - 60.0f - 45.0f * depth * (1.0f + wave);
                const auto whole = static_cast<std::size_t>(back);
                const float rest = back - static_cast<float>(whole);
                const float a = line_[whole % line_.size()];
                const float b = line_[(whole + 1u) % line_.size()];
                stereo[2u * i + side] = (a + rest * (b - a)) * (1.0f - 0.35f * depth * (0.5f - 0.5f * wave));
            }
            at_ = (at_ + 1u) % line_.size();
        }
    }
};

// --- Things that are struck ---------------------------------------------------------------------

struct ModalKey : KeyState {
    static constexpr int kModes = 8;
    struct Mode {
        float a = 0.0f; // the last two values
        float b = 0.0f;
        float turn = 0.0f; // 2 cos
        float stay = 0.0f;
        float level = 0.0f;
    };
    std::array<Mode, kModes> modes;
    float push = 0.0f;
    float push_fall = 0.9f;
    float dull = 0.0f;
    Noise noise;

    void start(const Knobs& knobs) {
        constexpr float kTones[8][kModes] = {
            {1.0f, 3.98f, 10.2f, 9.1f, 16.6f, 2.0f, 6.0f, 19.0f},      // wood
            {1.0f, 2.32f, 4.25f, 6.63f, 9.38f, 12.2f, 15.5f, 19.1f},   // glass
            {0.5f, 1.0f, 1.19f, 1.5f, 2.0f, 2.52f, 3.01f, 4.17f},      // a bell
            {1.0f, 2.0f, 3.01f, 4.1f, 5.43f, 2.02f, 6.8f, 8.2f},       // a steel pan
            {1.0f, 1.004f, 2.71f, 2.72f, 5.15f, 5.17f, 8.21f, 11.9f},  // a bowl
            {1.0f, 1.59f, 2.14f, 2.3f, 2.65f, 2.92f, 3.5f, 4.06f},     // a skin
            {1.0f, 1.42f, 1.77f, 2.09f, 2.76f, 3.36f, 4.83f, 5.42f},   // a plate
            {0.56f, 0.92f, 1.19f, 1.71f, 2.0f, 2.74f, 3.0f, 3.76f},    // a gong
        };
        constexpr float kLasts[8] = {0.35f, 1.5f, 4.0f, 1.0f, 7.0f, 0.4f, 2.0f, 6.0f};
        const auto kind = static_cast<std::size_t>(std::min<int>(knobs[0], 7));
        const float seconds = kLasts[kind] * between(0.2f, 4.0f, part(knobs[1]));
        const float hertz = note_frequency(note + octaves(knobs[9]));
        const float place = 0.08f + 0.42f * part(knobs[3]);
        const float spread = 0.5f * around(knobs[4]);
        for (std::size_t i = 0; i < modes.size(); ++i) {
            const float tone = std::pow(kTones[kind][i], 1.0f + spread);
            const float now = hertz * tone;
            Mode& mode = modes[i];
            mode.level = now > 15000.0f ? 0.0f
                : (0.25f + std::fabs(std::sin(kPi * place * static_cast<float>(i + 1u)))) / (1.0f + 0.35f * static_cast<float>(i));
            mode.turn = 2.0f * std::cos(2.0f * kPi * std::min(now, 15000.0f) / kRate);
            mode.stay = fall(seconds / (1.0f + 0.45f * static_cast<float>(i)));
            mode.level *= std::sqrt(std::max(1.0f - 0.25f * mode.turn * mode.turn, 1e-6f)); // as loud at each pitch
        }
        push = 1.0f;
        const float hard = part(knobs[2]);
        push_fall = fall(between(0.02f, 0.0012f, hard));
        dull = 0.0f;
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        const float hard = 0.05f + 0.95f * part(knobs[2]) * part(knobs[2]);
        const float rattle = part(knobs[6]);
        const float damped = down || part(knobs[7]) > 0.5f ? 1.0f : 0.9992f; // a hand on it
        const float body = part(knobs[5]);
        const bool bent = std::fabs(bend) > 0.01f;
        const float strength = accent ? 1.5f : 1.0f;
        lately *= 0.98f;
        for (std::size_t i = 0; i < frames; ++i) {
            push *= push_fall;
            dull += hard * (noise.next() * push - dull);
            float left = 0.0f;
            float right = 0.0f;
            for (std::size_t each = 0; each < modes.size(); ++each) {
                Mode& mode = modes[each];
                const float stay = mode.stay * damped;
                const float turn = bent ? mode.turn - bend * 0.0578f * (2.0f - mode.turn) : mode.turn;
                const float y = stay * (turn * mode.a - stay * mode.b) + dull * mode.level;
                mode.b = mode.a;
                mode.a = y;
                left += each % 2u == 0u ? y : 0.55f * y;
                right += each % 2u == 0u ? 0.7f * y : y;
            }
            if (rattle > 0.01f) {
                const float buzz = std::max(std::fabs(left) - 0.12f, 0.0f) * noise.next() * 2.0f * rattle;
                left += buzz;
                right -= buzz;
            }
            const float knock = body * dull * 0.6f;
            stereo[2u * i] += strength * soft(0.55f * left + knock);
            stereo[2u * i + 1u] += strength * soft(0.55f * right + knock);
            lately = std::max({lately, std::fabs(left), push});
        }
        loud.rising = false;
    }
};
class Modal : public ManyKeys<ModalKey, 10> {
    int chord(const Knobs& knobs) const override { return knobs[8]; }
};

// --- Singers ------------------------------------------------------------------------------------

struct ChoirKey : KeyState {
    Oscillator singers[3] = {{0.1f}, {0.5f}, {0.8f}};
    StateFilter throats[2][4];
    float slow = 0.0f;
    float shake = 0.0f;
    Noise noise;

    void start(const Knobs&) {}
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        // A E I O U: three resonances and how loud they are
        constexpr float kVowels[5][6] = {
            {800, 1150, 2900, 1.0f, 0.5f, 0.12f}, {400, 1700, 2600, 1.0f, 0.3f, 0.2f},
            {300, 2200, 3000, 1.0f, 0.25f, 0.2f}, {450, 800, 2830, 1.0f, 0.4f, 0.08f},
            {325, 700, 2700, 1.0f, 0.2f, 0.04f}};
        const Times times(part(knobs[7]), 0.8f, 0.9f, part(knobs[8]));
        const float seconds = static_cast<float>(frames) / kRate;
        slow += between(0.05f, 9.0f, part(knobs[2])) * seconds;
        shake += 5.4f * seconds;
        const float place = std::clamp(part(knobs[0]) + 0.6f * part(knobs[1]) * sine(slow), 0.0f, 1.0f) * 4.0f;
        const int one = std::min(static_cast<int>(place), 3);
        const float rest = place - static_cast<float>(one);
        const float size = power_of_two(0.7f * around(knobs[3]));
        float formants[6];
        for (int i = 0; i < 6; ++i) {
            formants[i] = kVowels[one][i] + rest * (kVowels[one + 1][i] - kVowels[one][i]);
        }
        note += 0.04f * (target - note);
        const float vibrato = 0.45f * part(knobs[6]) * sine(shake);
        const float apart = 0.35f * part(knobs[5]);
        const float base = note + bend + vibrato + octaves(knobs[9]);
        const float steps[3] = {note_frequency(base) / kRate, note_frequency(base + apart) / kRate,
                                note_frequency(base - 0.8f * apart) / kRate};
        const float breath = 0.5f * part(knobs[4]);
        const float robot = part(knobs[10]);
        const float strength = accent ? 0.95f : 0.7f;
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            float voices[3];
            for (int singer = 0; singer < 3; ++singer) {
                (void)singers[singer].move(steps[singer]);
                const float soft_edge = singers[singer].saw(steps[singer]);
                voices[singer] = robot > 0.5f ? singers[singer].pulse(steps[singer], 0.08f) : soft_edge;
            }
            const float air = breath * noise.next();
            const float sources[2] = {(1.0f - 0.6f * breath) * (0.6f * voices[0] + 0.6f * voices[1]) + air,
                                      (1.0f - 0.6f * breath) * (0.6f * voices[0] + 0.6f * voices[2]) + air};
            const float gain = strength * loud.next(times.rise, times.fall_a, times.level, times.fall_b);
            for (std::size_t side = 0; side < 2u; ++side) {
                float y = 0.0f;
                for (std::size_t formant = 0; formant < 3u; ++formant) {
                    StateFilter& throat = throats[side][formant];
                    throat.next(sources[side], formants[formant] * size, 0.93f);
                    y += 0.4f * formants[3u + formant] * throat.band;
                }
                throats[side][3].next(sources[side], 250.0f, 0.2f);
                stereo[2u * i + side] += gain * (y + 0.18f * throats[side][3].low);
            }
            lately = std::max(lately, gain);
        }
    }
};
class Choir : public ManyKeys<ChoirKey, 6> {};

// --- Grains ---------------------------------------------------------------------------------------

constexpr int kSources = 6;
constexpr std::size_t kSourceFrames = 48000; // a second, at the note C4

struct Sources {
    std::array<std::vector<float>, kSources> all;

    Sources() {
        Noise noise;
        const float c = note_frequency(60.0f) / kRate;
        for (int number = 0; number < kSources; ++number) {
            std::vector<float>& to = all[static_cast<std::size_t>(number)];
            to.resize(kSourceFrames);
            Oscillator voices[4] = {{0.0f}, {0.3f}, {0.6f}, {0.9f}};
            StateFilter filter;
            StateFilter second;
            float held = 0.0f;
            float drops = 0.0f;
            float most = 0.0f;
            for (std::size_t i = 0; i < kSourceFrames; ++i) {
                const float x = static_cast<float>(i) / kSourceFrames;
                const float turn = static_cast<float>(i) * c;
                float y = 0.0f;
                switch (number) {
                case 0: // strings that open
                    for (int voice = 0; voice < 4; ++voice) {
                        const float step = c * (1.0f + 0.003f * (static_cast<float>(voice) - 1.5f));
                        (void)voices[voice].move(step);
                        y += voices[voice].saw(step);
                    }
                    filter.next(y, 500.0f + 5500.0f * x, 0.2f);
                    y = filter.low;
                    break;
                case 1: // a mouth from A to U
                    (void)voices[0].move(c);
                    y = voices[0].saw(c);
                    filter.next(y, 850.0f - 550.0f * x, 0.94f);
                    second.next(y, 1300.0f + 900.0f * std::sin(6.28f * x), 0.94f);
                    y = filter.band + 0.6f * second.band;
                    break;
                case 2: // bells
                    y = sine(turn) + 0.6f * sine(2.76f * turn) * (1.0f - x) + 0.5f * sine(5.4f * turn) * x
                        + 0.3f * sine(8.93f * turn) * (1.0f - x) * (1.0f - x);
                    break;
                case 3: // a radio between two stations
                    if (i % (6u + static_cast<std::size_t>(40.0f * std::fabs(std::sin(9.0f * x)))) == 0u) {
                        held = sine(turn * (1.0f + std::floor(8.0f * x))) + 0.4f * noise.next();
                    }
                    y = held;
                    break;
                case 4: // rain on glass
                    drops = 0.5f + 0.5f * noise.next() < 0.0022f ? 1.0f : drops * 0.9985f;
                    held = drops > 0.99f ? 1.0f + std::floor(4.0f * (0.5f + 0.5f * noise.next())) : held;
                    y = drops * sine(turn * std::max(held, 1.0f)) + 0.08f * noise.next();
                    break;
                default: // an old tape
                    y = std::tanh(2.5f * (sine(turn * 0.5f) + 0.6f * sine(turn * 1.5f + 0.02f * std::sin(40.0f * x))))
                        + 0.15f * noise.next() * (0.5f + 0.5f * sine(3.0f * x));
                    break;
                }
                to[i] = y;
                most = std::max(most, std::fabs(y));
            }
            for (float& sample : to) {
                sample *= 0.9f / std::max(most, 0.01f);
            }
        }
    }
};
const Sources& sources() {
    static const Sources kAll;
    return kAll;
}

struct GrainKey : KeyState {
    struct Grain {
        float at = 0.0f;
        float step = 1.0f;
        float life = 1.0f; // 0..1
        float older = 0.0f;
        float left = 0.5f;
        bool on = false;
    };
    std::array<Grain, 12> grains;
    float until = 0.0f;
    float drift = 0.0f;
    Noise noise;

    void start(const Knobs&) {
        until = 0.0f;
        noise.state = 0x9E3779B9u * (age | 1u) | 1u;
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        const std::vector<float>& source = sources().all[static_cast<std::size_t>(std::min<int>(knobs[0], kSources - 1))];
        const Times times(part(knobs[8]), 0.9f, 0.9f, part(knobs[9]));
        const float size = between(0.012f, 0.45f, part(knobs[2])) * kRate;
        const float gap = size / between(0.6f, 9.0f, part(knobs[3]));
        const float spray = part(knobs[4]);
        const float strength = (accent ? 0.8f : 0.58f) / std::sqrt(std::max(size / gap, 1.0f));
        note += 0.05f * (target - note);
        const float speed = power_of_two((note + bend - 60.0f) / 12.0f);
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            if ((until -= 1.0f) <= 0.0f) {
                until = gap * (1.0f + 0.4f * spray * noise.next());
                for (Grain& grain : grains) {
                    if (grain.on) {
                        continue;
                    }
                    drift += 0.02f * part(knobs[10]);
                    const float place = part(knobs[1]) + drift + 0.5f * spray * noise.next();
                    grain.at = (place - std::floor(place)) * static_cast<float>(kSourceFrames);
                    const float jump = part(knobs[5]);
                    const float other = noise.next();
                    const float interval = jump < 0.02f ? 0.0f : other < -jump ? 0.0f
                        : other > 0.6f ? 12.0f : other > 0.2f ? 7.0f : other > -0.2f ? -12.0f : 0.0f;
                    grain.step = speed * power_of_two(interval / 12.0f) * (part(knobs[7]) > 0.5f && noise.next() > 0.0f ? -1.0f : 1.0f);
                    grain.life = 0.0f;
                    grain.older = 1.0f / size;
                    grain.left = 0.5f + 0.5f * part(knobs[6]) * noise.next();
                    grain.on = true;
                    break;
                }
            }
            float left = 0.0f;
            float right = 0.0f;
            for (Grain& grain : grains) {
                if (!grain.on) {
                    continue;
                }
                const auto index = static_cast<std::size_t>(grain.at);
                const float rest = grain.at - static_cast<float>(index);
                const float a = source[index % kSourceFrames];
                const float b = source[(index + 1u) % kSourceFrames];
                const float window = 4.0f * grain.life * (1.0f - grain.life);
                const float y = window * (a + rest * (b - a));
                left += y * grain.left;
                right += y * (1.0f - grain.left);
                grain.at += grain.step;
                grain.at += grain.at < 0.0f ? static_cast<float>(kSourceFrames) : 0.0f;
                grain.at -= grain.at >= static_cast<float>(kSourceFrames) ? static_cast<float>(kSourceFrames) : 0.0f;
                grain.life += grain.older;
                grain.on = grain.life < 1.0f;
            }
            const float gain = strength * loud.next(times.rise, times.fall_a, times.level, times.fall_b);
            stereo[2u * i] += 1.6f * gain * left;
            stereo[2u * i + 1u] += 1.6f * gain * right;
            lately = std::max(lately, gain);
        }
    }
};
class Grains : public ManyKeys<GrainKey, 6> {};

// --- Two more drum boxes -----------------------------------------------------------------------------

float down(float time, float seconds) { return power_of_two(-9.96578f * time / seconds); }

class SmallDrums : public Voice {
public:
    enum class Kind { kFm, kChip, kDisco };
    explicit SmallDrums(Kind kind) : kind_(kind) {}

    void play(const Step& step, bool, const Knobs& knobs) override {
        for (std::size_t drum = 0; drum < sounds_.size(); ++drum) {
            const auto bit = static_cast<std::uint16_t>(1u << drum);
            if ((step.hits & bit) != 0u) {
                const float last = sounds_[drum].last;
                sounds_[drum] = {};
                sounds_[drum].last = last;
                sounds_[drum].on = sounds_[drum].starts = true;
                sounds_[drum].level = (step.accents & bit) != 0u ? 1.0f : 1.0f - 0.5f * part(knobs[10]);
                if (drum == 7u && sounds_[8].on) {
                    sounds_[8].on = false;
                    sounds_[8].rest = sounds_[8].last;
                }
            }
        }
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        // Bits and rate, as in the first boxes with samples
        const float levels = power_of_two(9.0f - 6.5f * part(knobs[9]));
        const float hold = 1.0f + 11.0f * part(knobs[9]) * part(knobs[9]);
        for (std::size_t i = 0; i < frames; ++i) {
            constexpr float kSides[kDrums] = {0.0f, 0.0f, -0.35f, 0.0f, 0.35f, 0.2f, -0.15f, 0.25f, 0.25f, -0.4f, 0.4f};
            float left = 0.0f;
            float right = 0.0f;
            for (std::size_t drum = 0; drum < sounds_.size(); ++drum) {
                Sound& sound = sounds_[drum];
                if (!sound.on && std::fabs(sound.rest) < 1e-5f) {
                    sound.last = sound.rest = 0.0f;
                    continue;
                }
                float y = !sound.on ? 0.0f
                    : sound.level * (kind_ == Kind::kChip ? next_chip(static_cast<int>(drum), sound, knobs)
                                         : kind_ == Kind::kFm ? next_fm(static_cast<int>(drum), sound, knobs)
                                                              : next_disco(static_cast<int>(drum), sound, knobs));
                if (sound.starts) { // no click where the last one is cut off
                    sound.rest = sound.last - y;
                    sound.starts = false;
                }
                y += sound.rest;
                sound.rest *= 0.985f;
                sound.last = y;
                left += y * (1.0f - std::max(kSides[drum], 0.0f));
                right += y * (1.0f + std::min(kSides[drum], 0.0f));
                sound.lately = std::max(0.9995f * sound.lately, std::fabs(y));
                sound.time += 1.0f / kRate;
                sound.on = sound.on && sound.lately > 0.0004f && sound.time < 5.0f;
            }
            if ((since_ += 1.0f) >= hold) {
                since_ -= hold;
                held_[0] = std::round(left * levels) / levels;
                held_[1] = std::round(right * levels) / levels;
            }
            stereo[2u * i] = held_[0];
            stereo[2u * i + 1u] = held_[1];
        }
    }

private:
    struct Sound {
        float at = 0.0f;
        float other = 0.0f;
        float clock = 0.0f;
        float time = 0.0f;
        float level = 0.0f;
        float lately = 1.0f;
        float held = 0.0f;
        std::uint32_t bits = 0x5A5Au;
        float last = 0.0f;
        float rest = 0.0f; // of the one before
        bool on = false;
        bool starts = false;
    };
    std::array<Sound, kDrums> sounds_;
    float held_[2] = {};
    float since_ = 0.0f;
    Kind kind_;

    // Bits from a register, so many in a second
    static float hiss(Sound& sound, float hertz, unsigned tap) {
        sound.clock += hertz / kRate;
        while (sound.clock >= 1.0f) {
            sound.clock -= 1.0f;
            const std::uint32_t bit = (sound.bits ^ (sound.bits >> tap)) & 1u;
            sound.bits = (sound.bits >> 1u) | (bit << 14u);
            sound.held = (sound.bits & 1u) != 0u ? 1.0f : -1.0f;
        }
        return sound.held;
    }
    static float turn(float& at, float hertz) {
        at += hertz / kRate;
        at -= std::floor(at);
        return at;
    }
    static float steps(float value) { return std::round(value * 15.0f) / 15.0f; }

    float next_chip(int drum, Sound& sound, const Knobs& knobs) const {
        const float t = std::floor(sound.time * 120.0f) / 120.0f; // the program runs twice for each picture
        const float kick = power_of_two(around(knobs[0]));
        const float snare = power_of_two(around(knobs[3]));
        const float tom = power_of_two(0.8f * around(knobs[5]));
        const float hat = power_of_two(1.2f * around(knobs[6]));
        const float hats = between(0.4f, 3.0f, part(knobs[7]));
        const float dirt = part(knobs[8]);
        const auto triangle = [&](float hertz) {
            return std::floor(std::fabs(turn(sound.at, hertz) - 0.5f) * 32.0f) / 7.5f - 1.0f;
        };
        const auto pulse = [&](float hertz, float width) { return turn(sound.other, hertz) < width ? 1.0f : -1.0f; };
        switch (drum) {
        case 0: {
            const float length = between(0.12f, 0.9f, part(knobs[1]));
            const float hertz = 44.0f * kick * (1.0f + (3.0f + 6.0f * part(knobs[2])) * down(t, 0.12f));
            return (0.95f * triangle(hertz) + 0.35f * dirt * hiss(sound, 9000.0f, 1u) * down(t, 0.05f)) * steps(down(t, length));
        }
        case 1: return 0.62f * hiss(sound, 11000.0f * snare, 1u) * steps(down(t, between(0.1f, 0.5f, part(knobs[4]))))
                    + 0.5f * triangle(190.0f * snare * (1.0f + down(t, 0.06f))) * steps(down(t, 0.12f));
        case 2: case 3: case 4: {
            constexpr float kToms[3] = {90.0f, 130.0f, 185.0f};
            return 0.85f * triangle(kToms[drum - 2] * tom * (1.0f + 1.3f * down(t, 0.15f))) * steps(down(t, 0.32f));
        }
        case 5: return 0.5f * pulse(1750.0f, 0.25f) * steps(down(t, 0.03f));
        case 6: return 0.6f * hiss(sound, 6500.0f, 1u) * steps(t < 0.03f ? down(std::fmod(t, 0.0101f), 0.02f) : down(t - 0.03f, 0.2f));
        case 7: return 0.35f * hiss(sound, 30000.0f * hat, dirt > 0.5f ? 6u : 1u) * steps(down(t, 0.05f * hats));
        case 8: return 0.35f * hiss(sound, 30000.0f * hat, dirt > 0.5f ? 6u : 1u) * steps(down(t, 0.35f * hats));
        case 9: return 0.42f * hiss(sound, 17000.0f * hat, 1u) * steps(down(t, 1.2f));
        default: { // a coin
            return 0.4f * pulse(t < 0.07f ? 988.0f * hat : 1319.0f * hat, 0.5f) * steps(down(t, 0.6f));
        }
        }
    }

    // Pads of the Formanta UDS: a tone that falls, a slow wave on it, and noise
    float next_disco(int drum, Sound& sound, const Knobs& knobs) const {
        constexpr float kTones[kDrums] = {62, 210, 110, 165, 240, 900, 1200, 6000, 6000, 3500, 480};
        constexpr float kLasts[kDrums] = {0.4f, 0.25f, 0.6f, 0.55f, 0.5f, 0.07f, 0.25f, 0.06f, 0.4f, 1.6f, 1.2f};
        constexpr float kNoises[kDrums] = {0.05f, 0.75f, 0.1f, 0.1f, 0.1f, 0.2f, 1.0f, 1.0f, 1.0f, 0.9f, 0.0f};
        const float t = sound.time;
        const float tune = power_of_two(around(knobs[drum == 0 ? 0 : drum == 1 ? 3 : drum < 5 ? 5 : 6]));
        const float length = kLasts[drum] * between(0.4f, 2.6f, part(knobs[drum == 0 ? 1 : drum == 1 ? 4 : 7]));
        const float fall_far = drum < 5 || drum == 10 ? 7.0f * part(knobs[2]) * part(knobs[2]) : 0.0f;
        const float shake = drum == 10 || (drum >= 2 && drum <= 4) ? part(knobs[8]) : 0.0f;
        const float slow = sine(t * 9.0f);
        const float hertz = kTones[drum] * tune * (1.0f + fall_far * down(t, 0.8f * length + 0.05f)) * (1.0f + 0.5f * shake * slow);
        const float x = turn(sound.at, std::min(hertz, 15000.0f));
        const float tone = soft(1.8f * (4.0f * std::fabs(x - 0.5f) - 1.0f));
        const float white = hiss(sound, 26000.0f, 1u);
        sound.other += 0.35f * (white - sound.other);
        const float noisy = drum >= 7 && drum <= 9 ? white - sound.other : sound.other;
        return 0.8f * ((1.0f - kNoises[drum]) * tone + 0.8f * kNoises[drum] * noisy) * down(t, length);
    }

    float next_fm(int drum, Sound& sound, const Knobs& knobs) const {
        const float t = sound.time;
        const float kick = power_of_two(around(knobs[0]));
        const float snare = power_of_two(around(knobs[3]));
        const float tom = power_of_two(0.8f * around(knobs[5]));
        const float hat = power_of_two(0.8f * around(knobs[6]));
        const float hats = between(0.4f, 3.0f, part(knobs[7]));
        const float metal = 0.3f + 1.7f * part(knobs[8]);
        // One sine that changes another
        const auto two = [&](float hertz, float ratio, float amount) {
            const float inner = sine(turn(sound.other, hertz * ratio));
            return sine(turn(sound.at, hertz) + amount * inner);
        };
        switch (drum) {
        case 0: {
            const float hertz = 46.0f * kick * (1.0f + (2.0f + 6.0f * part(knobs[2])) * down(t, 0.08f));
            return soft(1.4f * two(hertz, 1.0f, 0.35f * metal * down(t, 0.06f)) * down(t, between(0.15f, 1.6f, part(knobs[1]))));
        }
        case 1: return 0.8f * soft(two(185.0f * snare, 1.47f, 0.9f * metal) * down(t, 0.12f)
                                  + 0.9f * two(331.0f * snare, 7.13f, 2.6f) * down(t, between(0.1f, 0.6f, part(knobs[4]))));
        case 2: case 3: case 4: {
            constexpr float kToms[3] = {80.0f, 118.0f, 168.0f};
            return 0.85f * two(kToms[drum - 2] * tom * (1.0f + 0.8f * down(t, 0.08f)), 1.41f, 0.3f * metal * down(t, 0.12f)) * down(t, 0.55f);
        }
        case 5: return 0.7f * two(820.0f, 2.73f, 0.5f * metal) * down(t, 0.045f);
        case 6: return 0.75f * two(1130.0f, 3.77f, 2.4f) * (t < 0.03f ? down(std::fmod(t, 0.0102f), 0.02f) : down(t - 0.03f, 0.24f));
        case 7: return 0.42f * two(5230.0f * hat, 1.483f, 1.3f * metal) * down(t, 0.05f * hats);
        case 8: return 0.42f * two(5230.0f * hat, 1.483f, 1.3f * metal) * down(t, 0.4f * hats);
        case 9: return 0.4f * two(3170.0f * hat, 1.713f, 1.8f * metal) * down(t, 2.0f);
        default: return 0.5f * two(640.0f * hat, 2.417f, 0.7f * metal * down(t, 0.8f)) * down(t, 1.3f); // a bell
        }
    }
};

} // namespace

void prepare_machines() {
    (void)tables();
    (void)sources();
    (void)fm_factory(0);
    prepare_classics();
    prepare_chips();
}

std::unique_ptr<Voice> make_other_voice(Machine machine) {
    switch (machine) {
    case Machine::kWavetable: return std::make_unique<Wavetable>();
    case Machine::kPhase: return std::make_unique<Phase>();
    case Machine::kPpg: return std::make_unique<Ppg>();
    case Machine::kOrgan: return std::make_unique<Organ>();
    case Machine::kModal: return std::make_unique<Modal>();
    case Machine::kChoir: return std::make_unique<Choir>();
    case Machine::kGrains: return std::make_unique<Grains>();
    case Machine::kDrumsFm: return std::make_unique<SmallDrums>(SmallDrums::Kind::kFm);
    case Machine::kDrumsChip: return std::make_unique<SmallDrums>(SmallDrums::Kind::kChip);
    case Machine::kDrumsUds: return std::make_unique<SmallDrums>(SmallDrums::Kind::kDisco);
    default: return make_classic_voice(machine);
    }
}

} // namespace chipisizer::synth
