// From Kachkanar, Moscow and Berlin: the Polivoks, the ANS and the Trautonium, from scratch.
#include "synth/dsp.hpp"
#include "synth/machines.hpp"
#include "synth/many_keys.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace chipisizer::synth {
namespace {

// --- The Polivoks: a filter that shouts --------------------------------------------------------

class Polivoks : public Voice {
public:
    void play(const Step& step, bool glide, const Knobs&) override {
        target_ = static_cast<float>(step.note);
        accent_ = step.accent;
        if (!glide) {
            pitch_ = target_;
            loud_.start();
            open_.value = 0.0f;
            open_.start();
        }
    }
    void release() override {
        loud_.stop();
        open_.stop();
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const Times times(0.03f, part(knobs[9]), part(knobs[10]), 0.5f * part(knobs[9]) + 0.1f);
        const float apart = around(knobs[2]);
        const float detune = std::fabs(apart) < 0.35f ? 0.8f * apart : std::round(12.0f * apart);
        const float change = 3.0f * part(knobs[3]) * part(knobs[3]);
        const float cutoff = between(60.0f, 9000.0f, part(knobs[5])) * (accent_ ? 1.6f : 1.0f);
        const float back = 1.9f - 1.93f * part(knobs[6]); // it can go below nothing, and the rails hold it
        const bool band = knobs[7] != 0;
        for (std::size_t i = 0; i < frames; ++i) {
            pitch_ += 0.002f * (target_ - pitch_);
            drift_ += 0.00002f * (noise_.next() - drift_);
            const float second = note_frequency(pitch_ + bend_ + detune - 30.0f * drift_) / kRate;
            (void)b_.move(second);
            const float other = wave(knobs[1], b_, second);
            const float step = std::clamp(note_frequency(pitch_ + bend_ + 30.0f * drift_) * (1.0f + change * other) / kRate, 1e-5f, 0.4f);
            (void)a_.move(step);
            const float x = 0.6f * wave(knobs[0], a_, step) + 0.6f * other + 0.8f * part(knobs[4]) * noise_.next();
            const float now = open_.next(times.rise, times.fall_a, 0.4f * times.level, times.fall_b);
            const float loud = loud_.next(times.rise, times.fall_a, times.level, times.fall_b);
            const float opened = std::clamp(cutoff * power_of_two(5.5f * part(knobs[8]) * now), 40.0f, 13000.0f);
            const float g = std::min(2.0f * kPi * opened / (3.0f * kRate), 0.62f);
            for (int third = 0; third < 3; ++third) { // three times as fast as the sound
                const float high = 1.3f * x - low_ - back * band_;
                band_ = std::clamp(band_ + g * soft(1.2f * high), -1.35f, 1.35f); // hard rails
                low_ = std::clamp(low_ + g * band_, -1.5f, 1.5f);
            }
            const float y = soft(1.5f * (band ? band_ : low_)) * loud;
            stereo[2u * i] = stereo[2u * i + 1u] = (accent_ ? 0.85f : 0.66f) * y;
        }
    }

private:
    Oscillator a_;
    Oscillator b_{0.4f};
    Noise noise_;
    Envelope loud_;
    Envelope open_;
    float low_ = 0.0f;
    float band_ = 0.0f;
    float drift_ = 0.0f;
    float pitch_ = 36.0f;
    float target_ = 36.0f;
    bool accent_ = false;

    static float wave(int kind, const Oscillator& oscillator, float step) {
        switch (kind) {
        case 0: return 1.2f * oscillator.triangle(step);
        case 1: return oscillator.saw(step);
        case 2: return oscillator.pulse(step, 0.5f);
        case 3: return oscillator.pulse(step, 0.25f);
        default: return oscillator.pulse(step, 0.1f);
        }
    }
};

// --- The ANS: light through glass discs, 72 tones in an octave --------------------------------------

struct AnsKey : KeyState {
    static constexpr int kTones = 14;
    std::array<float, kTones> at{};
    std::array<float, kTones> phase{};
    std::array<float, kTones> pan{};
    float time = 0.0f;

    void start(const Knobs&) {
        Noise noise{0x51F15EEDu * (age | 1u) | 1u};
        time = 0.0f;
        for (std::size_t i = 0; i < at.size(); ++i) {
            at[i] = 0.5f + 0.5f * noise.next();
            phase[i] = 0.5f + 0.5f * noise.next();
            pan[i] = 0.5f + 0.45f * noise.next();
        }
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        const Times times(part(knobs[7]), part(knobs[8]), part(knobs[9]), part(knobs[10]));
        const int count = 2 + static_cast<int>(part(knobs[0]) * (kTones - 2));
        const float spread = part(knobs[1]);
        const float shimmer = part(knobs[3]);
        const float shake = between(0.05f, 11.0f, part(knobs[4]));
        const float smear = part(knobs[6]);
        note += 0.02f * (target - note);
        const float seconds = static_cast<float>(frames) / kRate;
        time += seconds;
        float steps[kTones];
        float levels[kTones];
        for (int i = 0; i < count; ++i) {
            const auto place = static_cast<std::size_t>(i);
            // From harmonics to a cluster; every tone sits on one of the 72 tracks.
            const float harmonic = 12.0f * std::log2(static_cast<float>(i + 1));
            const float cluster = (static_cast<float>(i) - 0.5f * static_cast<float>(count)) * 2.0f * std::fabs(around(knobs[2]))
                + 7.0f * around(knobs[2]);
            const float slide = smear * 9.0f * (phase[place] - 0.5f) * std::exp(-time * 0.9f);
            const float tone = note + bend + harmonic + spread * (cluster - harmonic) + slide;
            const float track = smear > 0.02f ? tone : std::round(tone * 6.0f) / 6.0f;
            const float hertz = note_frequency(track);
            steps[i] = std::min(hertz / kRate, 0.45f);
            const float wave = sine(phase[place] + time * shake * (0.6f + 0.8f * pan[place]));
            levels[i] = hertz > 14000.0f ? 0.0f
                : (1.0f - shimmer * (0.5f + 0.5f * wave)) * power_of_two(-static_cast<float>(i) * 0.75f * (1.0f - part(knobs[5])));
        }
        const float strength = (accent ? 0.62f : 0.45f) / std::sqrt(static_cast<float>(count) * 0.35f);
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            float left = 0.0f;
            float right = 0.0f;
            for (int each = 0; each < count; ++each) {
                const auto place = static_cast<std::size_t>(each);
                at[place] += steps[each];
                at[place] -= at[place] >= 1.0f ? 1.0f : 0.0f;
                const float y = levels[each] * sine(at[place]);
                left += y * (1.0f - pan[place]);
                right += y * pan[place];
            }
            const float gain = strength * loud.next(times.rise, times.fall_a, times.level, times.fall_b);
            stereo[2u * i] += gain * left;
            stereo[2u * i + 1u] += gain * right;
            lately = std::max(lately, gain);
        }
    }
};
class Ans : public ManyKeys<AnsKey, 6> {};

// --- The Trautonium: a wire, and tones below the tone ---------------------------------------------------

class Trautonium : public Voice {
public:
    void play(const Step& step, bool glide, const Knobs& knobs) override {
        target_ = static_cast<float>(step.note);
        accent_ = step.accent;
        if (!glide) {
            pitch_ = part(knobs[8]) > 0.4f && !fresh_ ? pitch_ : target_; // a finger slides on the wire
            loud_.start();
        }
        fresh_ = false;
    }
    void release() override { loud_.stop(); }
    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const Times times(part(knobs[9]), 0.95f, 0.9f, part(knobs[10]));
        const float glide = 1.0f - fall(between(0.004f, 1.2f, part(knobs[8])));
        const float mixed = part(knobs[3]);
        const float formants[2] = {between(150.0f, 3000.0f, part(knobs[4])), between(400.0f, 9000.0f, part(knobs[5]))};
        const float resonance = 0.5f + 0.48f * part(knobs[6]);
        for (std::size_t i = 0; i < frames; ++i) {
            pitch_ += glide * (target_ - pitch_);
            const float step = std::min(note_frequency(pitch_ + bend_) / kRate, 0.4f);
            float x = 0.0f;
            for (std::size_t each = 0; each < 3u; ++each) { // each counts so many waves for one
                const float mine = step / static_cast<float>(knobs[each] + 1);
                (void)tones_[each].move(mine);
                x += (each == 0u ? 1.0f - 0.5f * mixed : mixed) * tones_[each].saw(mine);
            }
            // The noise of the string and of the first tubes
            grit_ += 0.2f * (noise_.next() - grit_);
            x = soft(0.8f * x) + 0.8f * part(knobs[7]) * grit_;
            for (std::size_t each = 0; each < 2u; ++each) {
                filters_[each].next(x, formants[each], resonance);
            }
            low_.next(x, 700.0f, 0.1f);
            const float y = soft(0.75f * filters_[0].band + 0.6f * filters_[1].band + 0.45f * low_.low)
                * loud_.next(times.rise, times.fall_a, times.level, times.fall_b);
            stereo[2u * i] = stereo[2u * i + 1u] = (accent_ ? 0.95f : 0.72f) * y;
        }
    }

private:
    Oscillator tones_[3];
    StateFilter filters_[2];
    StateFilter low_;
    Envelope loud_;
    Noise noise_;
    float grit_ = 0.0f;
    float pitch_ = 48.0f;
    float target_ = 48.0f;
    bool accent_ = false;
    bool fresh_ = true;
};

} // namespace

std::unique_ptr<Voice> make_eastern_voice(Machine machine) {
    switch (machine) {
    case Machine::kPolivoks: return std::make_unique<Polivoks>();
    case Machine::kAns: return std::make_unique<Ans>();
    case Machine::kTrautonium: return std::make_unique<Trautonium>();
    default: return make_chip_voice(machine);
    }
}

} // namespace chipisizer::synth
