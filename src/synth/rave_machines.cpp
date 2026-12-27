// For raves, factories and radio studios: a kick that is a melody, the hoover, two kits from
// Berlin and Kirchhain, two Korgs, three Soviet synthesizers and the Subharchord.  From scratch,
// after what is known of the originals.
#include "synth/dsp.hpp"
#include "synth/machines.hpp"
#include "synth/many_keys.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace chipisizer::synth {
namespace {

float down(float time, float seconds) { return power_of_two(-9.96578f * time / seconds); }
float turn(float& at, float step) {
    at += step;
    at -= std::floor(at);
    return at;
}
// In the middle of the knob a slight beat, and outside of that whole notes
float interval(std::uint8_t knob, float beat) {
    const float apart = around(knob);
    return std::fabs(apart) < 0.35f ? beat * apart : std::round(12.0f * apart);
}

float clip(int kind, float x) {
    switch (kind) {
    case 1: return std::clamp(x, -1.0f, 1.0f);
    case 2: return sine(0.25f * std::clamp(x, -40.0f, 40.0f)); // folds back
    case 3: return x > 0.0f ? soft(x) : std::max(0.55f * x, -0.6f); // one side gives way first
    default: return soft(x);
    }
}

// What the ones with a single key share
class OneNote : public Voice {
public:
    void play(const Step& step, bool glide, const Knobs&) override {
        target_ = static_cast<float>(step.note);
        accent_ = step.accent;
        if (!glide) {
            pitch_ = fresh_ ? target_ : pitch_;
            fresh_ = false;
            loud_.start();
            open_.value *= 0.3f;
            open_.start();
        }
    }
    void release() override {
        loud_.stop();
        open_.stop();
    }

protected:
    Envelope loud_;
    Envelope open_;
    Noise noise_;
    float pitch_ = 48.0f;
    float target_ = 48.0f;
    bool accent_ = false;
    bool fresh_ = true;
};

// --- A kick that is driven until it is a square and has a note --------------------------------------

class GabberKick : public Voice {
public:
    void play(const Step& step, bool glide, const Knobs&) override {
        target_ = static_cast<float>(step.note);
        accent_ = step.accent;
        if (!glide || !on_) {
            pitch_ = target_;
            time_ = 0.0f;
            at_ = 0.0f;
            on_ = starts_ = true;
        }
    }
    float held() const override { return 1.0f; } // it ends by itself

    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const float punch = 42.0f * part(knobs[0]);                    // halftones
        const float quick = between(0.02f, 0.3f, part(knobs[1]));
        const float length = between(0.08f, 1.6f, part(knobs[2]));
        const float click = part(knobs[3]);
        const float gain = between(1.0f, 90.0f, part(knobs[4])) * (accent_ ? 1.5f : 1.0f);
        const float middle = between(120.0f, 3000.0f, part(knobs[6]));
        const float boost = 5.0f * part(knobs[7]);
        const float tone = between(300.0f, 17000.0f, part(knobs[8]));
        const float dirt = part(knobs[9]);
        const float glide = 1.0f - fall(between(0.004f, 0.4f, part(knobs[10])));
        for (std::size_t i = 0; i < frames; ++i) {
            float y = 0.0f;
            if (on_) {
                pitch_ += glide * (target_ - pitch_);
                const float now = pitch_ + bend_ + punch * down(time_, quick) + 0.35f * punch * down(time_, 0.25f * quick);
                const float step = std::min(note_frequency(now) / kRate, 0.2f);
                const float body = down(time_, 1.8f * length);
                const float tick = click * down(time_, 0.006f) + 0.7f * dirt * noise_.next() * down(time_, 0.05f + 0.4f * dirt * length);
                float sum = 0.0f;
                for (int half = 0; half < 2; ++half) { // the edges need twice the rate
                    const float x = sine(turn(at_, 0.5f * step)) * body + tick;
                    before_ += 0.22f * (clip(knobs[5], gain * x) - before_);
                    after_ += 0.55f * (before_ * 1.9f - after_);
                    sum += 0.5f * clip(0, 1.1f * after_);
                }
                bell_.next(sum, middle, 0.55f);
                y = clip(knobs[5] == 2 ? 0 : knobs[5], sum + boost * bell_.band);
                tone_.next(y, tone, 0.12f);
                // Cut like tape at its end
                const float left = length - time_;
                y = tone_.low * std::clamp(left * 60.0f, 0.0f, 1.0f) * std::min(time_ * 3000.0f + 0.05f, 1.0f);
                time_ += 1.0f / kRate;
                on_ = left > 0.0f;
            }
            if (starts_) { // no click from the last one that is cut off
                rest_ = last_ - y;
                starts_ = false;
            }
            y += rest_;
            rest_ *= 0.985f;
            last_ = y;
            stereo[2u * i] = stereo[2u * i + 1u] = 0.62f * y;
        }
    }

private:
    float at_ = 0.0f;
    float time_ = 0.0f;
    float pitch_ = 36.0f;
    float target_ = 36.0f;
    float before_ = 0.0f;
    float after_ = 0.0f;
    float last_ = 0.0f;
    float rest_ = 0.0f;
    StateFilter bell_;
    StateFilter tone_;
    Noise noise_;
    bool on_ = false;
    bool starts_ = false;
    bool accent_ = false;
};

// --- The hoover: a saw whose teeth change their width, and a chorus -----------------------------------

struct HooverKey : KeyState {
    Oscillator wave;
    Oscillator sub;
    FourPole filter;
    Noise noise;
    float slow = 0.0f;
    float other = 0.0f;
    float time = 0.0f;
    float gone = 0.0f; // seconds since the key went up
    float fell = 0.0f; // where the pitch was then

    void start(const Knobs&) { time = gone = fell = 0.0f; }

    // Saw up to width and nothing after it, with both corners rounded
    static float cut_saw(const Oscillator& at, float step, float width) {
        float other = at.at + 1.0f - width;
        other -= other >= 1.0f ? 1.0f : 0.0f;
        return (at.at < width ? 2.0f * at.at - 1.0f : 0.0f) - 0.5f * corner(at.at, step)
            + 0.5f * (1.0f - 2.0f * width) * corner(other, step) - width * (width - 1.0f);
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        const Times times(0.05f, 0.85f, 0.85f, part(knobs[9]));
        const float seconds = static_cast<float>(frames) / kRate;
        note += 0.06f * (target - note);
        slow += between(0.4f, 14.0f, part(knobs[3])) * seconds;
        slow -= std::floor(slow);
        const float swing = 0.49f * part(knobs[4]) * (4.0f * std::fabs(slow - 0.5f) - 1.0f);
        // It comes from below or above, and falls when the key is up
        // The envelope of the factory's WHAT THE goes to 68 of 127 in one time, then on to the top in a
        // shorter one, and back down when the key is up.  All of it turns the pitch.
        const float whole = between(0.05f, 1.6f, part(knobs[6]));
        const float climbed = time < 0.6f * whole ? 0.535f * time / (0.6f * whole) : std::min(0.535f + 0.465f * (time / whole - 0.6f) / 0.4f, 1.0f);
        const float height = 24.0f * around(knobs[5]);
        fell = down ? height * (climbed - 1.0f) : fell - (fell + std::max(height, 0.0f)) * std::min(seconds * 5.0f / whole, 1.0f);
        const float step = std::min(note_frequency(note + bend + fell) / kRate, 0.4f);
        other += 5.2f * seconds; // the slow wave that turns the filter comes late
        other -= std::floor(other);
        const float shake = 0.5f * std::min(time * 1.2f, 1.0f) * sine(other);
        const float cutoff = std::min(between(120.0f, 15000.0f, part(knobs[7])) * (accent ? 1.35f : 1.0f) * power_of_two(shake), 18000.0f);
        const float resonance = 1.02f * part(knobs[8]);
        const float strength = accent ? 0.62f : 0.46f;
        time += seconds;
        gone += down ? 0.0f : seconds;
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            (void)wave.move(step);
            (void)sub.move(0.25f * step); // two octaves lower
            const float x = 1.1f * part(knobs[0]) * cut_saw(wave, step, 0.5f + swing) + 0.55f * part(knobs[1]) * wave.pulse(step, 0.5f + swing)
                + 0.6f * part(knobs[2]) * sub.pulse(0.25f * step, 0.25f) + 0.03f * noise.next();
            const float y = 2.1f * filter.next(0.7f * x, cutoff, resonance, 0.15f);
            const float gain = strength * loud.next(times.rise, times.fall_a, times.level, times.fall_b);
            stereo[2u * i] += gain * y;
            stereo[2u * i + 1u] += gain * y;
            lately = std::max(lately, gain);
        }
    }

};

class Hoover : public ManyKeys<HooverKey, 6> {
    Chorus chorus_;
    void finish(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const float wet = part(knobs[10]);
        for (std::size_t i = 0; wet > 0.01f && i < frames; ++i) {
            float left = 0.0f;
            float right = 0.0f;
            chorus_.next(stereo[2u * i], 0.9f + 2.2f * wet, 230.0f, 30.0f + 130.0f * wet, left, right);
            stereo[2u * i] = 0.8f * stereo[2u * i] + 0.85f * wet * left;
            stereo[2u * i + 1u] = 0.8f * stereo[2u * i + 1u] + 0.85f * wet * right;
        }
    }
};

// --- Two kits: the XBase 09 from Berlin and the Rave-O-Lution 309 --------------------------------------

class GermanDrums : public Voice {
public:
    explicit GermanDrums(bool rave) : rave_(rave) {}

    void play(const Step& step, bool, const Knobs& knobs) override {
        for (std::size_t drum = 0; drum < sounds_.size(); ++drum) {
            const auto bit = static_cast<std::uint16_t>(1u << drum);
            if ((step.hits & bit) == 0u) {
                continue;
            }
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
    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        constexpr float kSides[kDrums] = {0.0f, 0.0f, -0.35f, 0.0f, 0.35f, 0.2f, -0.15f, 0.25f, 0.25f, -0.4f, 0.4f};
        const float cutoff = between(150.0f, 18000.0f, part(knobs[7]));
        const float resonance = 0.95f * part(knobs[8]);
        const float blast = part(knobs[9]);
        for (std::size_t i = 0; i < frames; ++i) {
            const float white = noise_.next();
            float sides[2] = {};
            for (std::size_t drum = 0; drum < sounds_.size(); ++drum) {
                Sound& sound = sounds_[drum];
                if (!sound.on && std::fabs(sound.rest) < 1e-5f) {
                    sound.last = sound.rest = 0.0f;
                    continue;
                }
                float y = 0.0f;
                if (sound.on) {
                    y = sound.level * (rave_ ? next_rave(static_cast<int>(drum), sound, white, knobs) : next_base(static_cast<int>(drum), sound, white, knobs));
                    sound.lately = std::max(0.9995f * sound.lately, std::fabs(y));
                    sound.time += 1.0f / kRate;
                    sound.on = sound.lately > 0.0004f && sound.time < 6.0f;
                }
                if (sound.starts) {
                    sound.rest = sound.last - y;
                    sound.starts = false;
                }
                y += sound.rest;
                sound.rest *= 0.985f;
                sound.last = y;
                sides[0] += y * (1.0f - std::max(kSides[drum], 0.0f));
                sides[1] += y * (1.0f + std::min(kSides[drum], 0.0f));
            }
            if (rave_) { // the whole kit goes through the filter of the synthesizer
                for (std::size_t side = 0; side < 2u; ++side) {
                    if (knobs[7] < 125 || knobs[8] > 5) {
                        sides[side] = filters_[side].next(sides[side], cutoff, resonance, false);
                    }
                    low_[side] += 0.012f * (sides[side] - low_[side]);
                    sides[side] = soft((1.0f + 0.8f * blast) * sides[side] + 2.2f * blast * low_[side]) / (1.0f + 0.35f * blast);
                }
            }
            stereo[2u * i] = sides[0];
            stereo[2u * i + 1u] = sides[1];
        }
    }

private:
    struct Sound {
        float at = 0.0f;
        float other = 0.0f;
        float time = 0.0f;
        float level = 0.0f;
        float lately = 1.0f;
        float last = 0.0f;
        float rest = 0.0f; // of the one before, so that it does not click
        bool on = false;
        bool starts = false;
        std::array<float, 6> metal{};
        StateFilter filter;
        StateFilter second;
    };
    std::array<Sound, kDrums> sounds_;
    Ladder filters_[2];
    float low_[2] = {};
    Noise noise_;
    bool rave_;

    static float metal(Sound& sound, float hertz) {
        constexpr float kTones[6] = {1.0f, 1.342f, 1.2312f, 1.6532f, 1.9523f, 2.1523f};
        float sum = 0.0f;
        for (std::size_t i = 0; i < 6u; ++i) {
            sum += turn(sound.metal[i], hertz * kTones[i] / kRate) < 0.5f ? 0.17f : -0.17f;
        }
        return sum;
    }
    static float triangle(float at) { return 4.0f * std::fabs(at - 0.5f) - 1.0f; }

    // What both have: toms, rim, clap and the metal
    float others(int drum, Sound& sound, float white, float tune, float length, float edge) const {
        const float t = sound.time;
        switch (drum) {
        case 2: case 3: case 4: {
            constexpr float kToms[3] = {78.0f, 112.0f, 158.0f};
            return 0.85f * soft(1.5f * sine(turn(sound.at, kToms[drum - 2] * (1.0f + 1.1f * down(t, 0.1f)) / kRate)) * down(t, 0.45f) + 0.3f * white * down(t, 0.01f));
        }
        case 5:
            sound.filter.next(soft(3.0f * (sine(turn(sound.at, 455.0f / kRate)) + sine(turn(sound.other, 1210.0f / kRate)))), 850.0f, 0.3f);
            return 0.8f * sound.filter.high * down(t, 0.04f);
        case 6: {
            sound.filter.next(white, 1250.0f, 0.55f);
            const float hands = t < 0.03f ? down(std::fmod(t, 0.0098f), 0.015f) : 0.0f;
            return 1.3f * sound.filter.band * std::max(hands, t < 0.03f ? 0.0f : 0.85f * down(t - 0.03f, 0.26f));
        }
        case 7: case 8:
            sound.filter.next(edge * white + metal(sound, 1300.0f * tune), 7000.0f * std::min(tune, 1.8f), 0.3f);
            return 0.95f * sound.filter.high * down(t, (drum == 7 ? 0.05f : 0.45f) * length) * std::min(t * 5000.0f, 1.0f);
        default:
            sound.filter.next((drum == 9 ? 0.6f : 0.15f) * white + metal(sound, (drum == 9 ? 820.0f : 1130.0f) * tune), drum == 9 ? 3400.0f : 5600.0f, 0.25f);
            return 0.8f * sound.filter.high * down(t, drum == 9 ? 2.0f : 1.2f) * std::min(t * 2500.0f, 1.0f);
        }
    }

    float next_base(int drum, Sound& sound, float white, const Knobs& knobs) const {
        const float t = sound.time;
        if (drum == 0) {
            const float length = between(0.12f, 2.5f, part(knobs[2]));
            const float hertz = 48.0f * power_of_two(around(knobs[0])) * (1.0f + 7.0f * part(knobs[1]) * down(t, 0.03f + 0.05f * length));
            const float limit = 1.0f + 9.0f * part(knobs[3]) * part(knobs[3]); // two diodes
            const float x = soft(limit * sine(turn(sound.at, hertz / kRate)) * std::min(1.4f * down(t, length), 1.0f)) / soft(limit);
            const float tick = part(knobs[4]) * ((t < 0.0012f ? 0.9f : 0.0f) + 0.6f * white * down(t, 0.014f));
            sound.filter.next(x + tick, between(300.0f, 16000.0f, 1.0f - part(knobs[5])), 0.05f);
            return 0.95f * sound.filter.low;
        }
        if (drum == 1) { // two triangles that can be far apart, up to a cowbell
            const float tune = 180.0f * power_of_two(around(knobs[6])) * (1.0f + 0.5f * down(t, 0.03f));
            const float body = 0.6f * triangle(turn(sound.at, tune / kRate)) + 0.5f * triangle(turn(sound.other, tune * (1.02f + 1.4f * part(knobs[7])) / kRate));
            sound.filter.next(white, 1400.0f, 0.2f);
            return soft(0.9f * body * down(t, 0.17f) + (0.2f + 1.3f * part(knobs[8])) * sound.filter.high * down(t, 0.12f + 0.25f * part(knobs[8])));
        }
        return others(drum, sound, white, 1.0f, between(0.4f, 2.6f, part(knobs[9])), 0.55f);
    }

    // Short recordings and calculated tones, a little too clean and then driven
    float next_rave(int drum, Sound& sound, float white, const Knobs& knobs) const {
        const float t = sound.time;
        if (drum == 0) {
            const float length = between(0.14f, 1.5f, part(knobs[1]));
            const float hertz = 50.0f * power_of_two(around(knobs[0])) * (1.0f + 5.0f * down(t, 0.07f) + 5.0f * down(t, 0.012f));
            const float x = sine(turn(sound.at, hertz / kRate) + 0.12f * part(knobs[2]) * sine(2.0f * sound.at));
            const float hot = 1.0f + 14.0f * part(knobs[2]) * part(knobs[2]);
            return 0.95f * std::clamp(hot * x * down(t, length) + 0.4f * down(t, 0.004f), -1.0f, 1.0f);
        }
        if (drum == 1) {
            const float tune = power_of_two(around(knobs[3]));
            sound.filter.next(std::round(white * 24.0f) / 24.0f, between(700.0f, 6000.0f, part(knobs[4])), 0.45f);
            return soft(0.8f * sine(turn(sound.at, 205.0f * tune * (1.0f + 0.8f * down(t, 0.02f)) / kRate)) * down(t, 0.12f)
                        + (0.9f * sound.filter.band + 0.5f * sound.filter.high) * down(t, 0.24f));
        }
        return others(drum, sound, std::round(white * 40.0f) / 40.0f, power_of_two(0.6f * around(knobs[5])), between(0.35f, 2.4f, part(knobs[6])), 0.35f);
    }
};

// --- The MS-20: a high and a low filter that both scream ------------------------------------------------

class Ms20 : public OneNote {
public:
    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const Times times(part(knobs[8]), part(knobs[9]), part(knobs[10]), 0.5f * part(knobs[9]) + 0.1f);
        const float detune = interval(knobs[2], 0.7f);
        const float under = between(35.0f, 4000.0f, part(knobs[3]));
        const float cutoff = between(60.0f, 11000.0f, part(knobs[5])) * (accent_ ? 1.5f : 1.0f);
        for (std::size_t i = 0; i < frames; ++i) {
            pitch_ += 0.005f * (target_ - pitch_);
            const float step = std::min(note_frequency(pitch_ + bend_) / kRate, 0.4f);
            const float second = std::min(note_frequency(pitch_ + bend_ + detune) / kRate, 0.4f);
            (void)a_.move(step);
            (void)b_.move(second);
            const float one = knobs[0] == 0 ? 1.2f * a_.triangle(step) : knobs[0] == 1 ? a_.saw(step) : knobs[0] == 2 ? a_.pulse(step, 0.3f) : noise_.next();
            const float two = knobs[1] == 0 ? b_.saw(second) : knobs[1] == 1 ? b_.pulse(second, 0.5f)
                                                                            : 1.2f * (a_.at < 0.5f ? 1.0f : -1.0f) * b_.pulse(second, 0.5f);
            const float now = open_.next(times.rise, times.fall_a, 0.5f * times.level, times.fall_b);
            const float loud = loud_.next(times.rise, times.fall_a, times.level, times.fall_b);
            const float opened = std::clamp(cutoff * power_of_two(5.5f * part(knobs[7]) * now), 40.0f, 13000.0f);
            const float x = high_.next(0.55f * one + 0.5f * two, std::min(under, 9000.0f), part(knobs[4]), true);
            const float y = low_.next(x, opened, part(knobs[6]), false);
            stereo[2u * i] = stereo[2u * i + 1u] = (accent_ ? 0.95f : 0.75f) * soft(1.3f * y) * loud;
        }
    }

private:
    Oscillator a_;
    Oscillator b_{0.4f};
    Korg35 high_;
    Korg35 low_;
};

// --- The M1: house piano and organ, calculated ------------------------------------------------------------

constexpr std::size_t kWave = 1024;
constexpr int kShapes = 5;   // piano, organ, bass, glass, voices
constexpr int kOctaves = 8;  // each with as many harmonics as fit

struct HouseWaves {
    // [shape][bright or dull][octave]
    std::array<std::array<std::array<std::array<float, kWave + 1u>, kOctaves>, 2>, kShapes> all;

    static float amount(int shape, int harmonic) {
        const auto h = static_cast<float>(harmonic);
        switch (shape) {
        case 0: return std::pow(h, -0.75f) * (0.55f + 0.45f * std::fabs(std::sin(h * kPi / 7.5f))) * (h > 26.0f ? 0.4f : 1.0f);
        case 1: return harmonic == 1 ? 1.0f : harmonic == 2 ? 0.55f : harmonic == 3 ? 0.62f : harmonic == 4 ? 0.12f : harmonic == 6 ? 0.22f : harmonic == 8 ? 0.1f : 0.0f;
        case 2: return std::pow(h, -1.0f) * (harmonic % 2 == 0 ? 0.6f : 1.0f);
        case 3: return harmonic == 1 ? 0.8f : harmonic == 3 ? 0.35f : harmonic == 7 ? 0.4f : harmonic == 11 ? 0.28f : harmonic == 16 ? 0.2f : 0.0f;
        default: return std::pow(h, -1.35f) * (1.0f + 1.7f * std::exp(-(h - 3.0f) * (h - 3.0f) / 2.0f) + 0.8f * std::exp(-(h - 9.0f) * (h - 9.0f) / 6.0f));
        }
    }
    HouseWaves() {
        std::vector<float> sines(kWave);
        for (std::size_t i = 0; i < kWave; ++i) {
            sines[i] = std::sin(2.0f * kPi * static_cast<float>(i) / static_cast<float>(kWave));
        }
        for (int shape = 0; shape < kShapes; ++shape) {
            for (int dull = 0; dull < 2; ++dull) {
                for (int octave = 0; octave < kOctaves; ++octave) {
                    auto& to = all[static_cast<std::size_t>(shape)][static_cast<std::size_t>(dull)][static_cast<std::size_t>(octave)];
                    to.fill(0.0f);
                    // The highest note of this octave has no harmonic above 20 kHz
                    const int most = std::clamp(static_cast<int>(20000.0f / (55.0f * power_of_two(static_cast<float>(octave)))), 1, 40);
                    float sum = 0.0f;
                    for (int harmonic = 1; harmonic <= most; ++harmonic) {
                        const float level = amount(shape, harmonic) * (dull != 0 ? std::exp(-0.45f * static_cast<float>(harmonic - 1)) : 1.0f);
                        sum += level * level;
                        const auto phase = static_cast<std::size_t>(harmonic * harmonic * 37); // no sharp peak
                        for (std::size_t i = 0; level > 0.0005f && i <= kWave; ++i) {
                            to[i] += level * sines[(i * static_cast<std::size_t>(harmonic) + phase) % kWave];
                        }
                    }
                    for (float& sample : to) {
                        sample /= std::sqrt(std::max(sum, 0.01f));
                    }
                }
            }
        }
    }
};
const HouseWaves& house_waves() {
    static const auto kAll = std::make_unique<const HouseWaves>();
    return *kAll;
}

struct M1Key : KeyState {
    float at[3] = {0.0f, 0.37f, 0.11f};
    float hit = 0.0f;
    float time = 0.0f;
    Noise noise;

    void start(const Knobs&) { time = 0.0f; }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        const auto shape = static_cast<std::size_t>(std::min<int>(knobs[0], kShapes - 1));
        const Times times(part(knobs[5]), part(knobs[6]), part(knobs[7]), part(knobs[8]));
        note += 0.06f * (target - note);
        const float hertz = note_frequency(note + bend);
        const float apart = 0.012f * part(knobs[4]);
        const float steps[3] = {std::min(hertz / kRate, 0.4f), std::min(hertz * (1.0f + apart) / kRate, 0.4f), std::min(2.0f * hertz / kRate, 0.4f)};
        const auto level_of = [](float step) { return static_cast<std::size_t>(std::clamp(static_cast<int>(std::ceil(std::log2(std::max(step * kRate, 1.0f) / 55.0f))), 0, kOctaves - 1)); };
        const auto& waves = house_waves().all[shape];
        const std::size_t levels[3] = {level_of(steps[0]), level_of(steps[1]), level_of(steps[2])};
        // It starts bright; high notes get dull sooner
        const float fade = between(0.25f, 5.0f, part(knobs[1])) * std::min(400.0f / hertz, 1.6f);
        const float octave_ = part(knobs[3]);
        const float strength = accent ? 0.42f : 0.31f;
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            const float bright = std::min((accent ? 1.2f : 0.95f) * part(knobs[1]) + 0.12f, 1.0f) * (0.18f + 0.82f * fall_off(time, fade));
            float values[3];
            for (std::size_t each = 0; each < 3u; ++each) {
                const float place = turn(at[each], steps[each]) * static_cast<float>(kWave);
                const auto index = std::min(static_cast<std::size_t>(place), kWave - 1u);
                const float rest = place - static_cast<float>(index);
                const auto read = [&](std::size_t dull) {
                    const auto& wave = waves[dull][levels[each]];
                    return wave[index] + rest * (wave[index + 1u] - wave[index]);
                };
                values[each] = bright * read(0) + (1.0f - bright) * read(1);
            }
            const float knock = part(knobs[2]) * (0.8f * noise.next() * fall_off(time, 0.012f)
                + 0.9f * sine(turn(hit, 3.0f * steps[0])) * fall_off(time, shape == 1u ? 0.11f : 0.03f));
            time += 1.0f / kRate;
            const float gain = strength * loud.next(times.rise, times.fall_a, times.level, times.fall_b);
            stereo[2u * i] += gain * (values[0] + 0.7f * octave_ * values[2] + knock);
            stereo[2u * i + 1u] += gain * (values[1] + 0.7f * octave_ * values[2] + knock);
            lately = std::max(lately, gain);
        }
    }
    static float fall_off(float t, float seconds) { return power_of_two(-9.96578f * t / seconds); }
};
class M1 : public ManyKeys<M1Key, 12> {
    int chord(const Knobs& knobs) const override { return knobs[10]; }
    Chorus chorus_;
    void finish(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const float wet = 0.6f * part(knobs[9]);
        for (std::size_t i = 0; wet > 0.005f && i < frames; ++i) {
            float left = 0.0f;
            float right = 0.0f;
            chorus_.next(0.5f * (stereo[2u * i] + stereo[2u * i + 1u]), 0.45f, 620.0f, 120.0f, left, right);
            stereo[2u * i] = (1.0f - 0.35f * wet) * stereo[2u * i] + wet * left;
            stereo[2u * i + 1u] = (1.0f - 0.35f * wet) * stereo[2u * i + 1u] + wet * right;
        }
    }
};

// --- The Aelita, the Altair 231 and the Ritm-2 ----------------------------------------------------------------

class Aelita : public OneNote {
public:
    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const Times times(0.02f, part(knobs[8]), part(knobs[9]), 0.5f * part(knobs[8]) + 0.12f);
        const float second = interval(knobs[1], 0.6f);
        const float third = interval(knobs[2], 0.6f);
        const float cross = part(knobs[3]);
        const float unison = part(knobs[4]);
        const float cutoff = between(70.0f, 14000.0f, part(knobs[5])) * (accent_ ? 1.5f : 1.0f);
        const float resonance = 1.12f * part(knobs[6]); // past the point where it sings
        const float shake = part(knobs[10]);
        slow_ += 5.6f * static_cast<float>(frames) / kRate;
        slow_ -= std::floor(slow_);
        for (std::size_t i = 0; i < frames; ++i) {
            pitch_ += 0.004f * (target_ - pitch_);
            const float base = pitch_ + bend_;
            const float strings = 0.22f * shake; // each oscillator shakes for itself
            const float steps[6] = {note_frequency(base + strings * wobble(0.0f)) / kRate, note_frequency(base + second + strings * wobble(0.33f)) / kRate,
                                    note_frequency(base + third + strings * wobble(0.71f)) / kRate, note_frequency(base - 12.0f - 0.08f) / kRate,
                                    note_frequency(base + 12.05f) / kRate, note_frequency(base + 24.0f - 0.07f) / kRate};
            float values[6] = {};
            for (std::size_t each = 0; each < (unison > 0.01f ? 6u : 3u); ++each) {
                const float step = std::min(steps[each], 0.4f);
                (void)tones_[each].move(step);
                values[each] = knobs[0] == 0 ? tones_[each].saw(step) : tones_[each].pulse(step, knobs[0] == 1 ? 0.5f : 0.18f);
            }
            // The first one rings the third.  UNISON sounds them in every octave at once.
            const float x = 0.42f * values[0] + 0.42f * values[1] + 0.42f * values[2] * (1.0f - cross + 1.5f * cross * values[0])
                + 0.4f * unison * (values[3] + values[4] + 0.7f * values[5]);
            const float now = open_.next(times.rise, times.fall_a, 0.4f * times.level, times.fall_b);
            const float loud = loud_.next(times.rise, times.fall_a, times.level, times.fall_b);
            const float opened = std::clamp(cutoff * power_of_two(6.0f * part(knobs[7]) * now), 40.0f, 15000.0f);
            const float y = filter_.next(1.1f * x, opened, resonance, true);
            stereo[2u * i] = stereo[2u * i + 1u] = (accent_ ? 0.85f : 0.68f) * soft(1.6f * y) * loud;
        }
    }

private:
    Oscillator tones_[6] = {{0.0f}, {0.3f}, {0.6f}, {0.8f}, {0.15f}, {0.45f}};
    Ladder filter_;
    float slow_ = 0.0f;
    float wobble(float ahead) const { return sine(slow_ + ahead); }
};

class Altair : public OneNote {
public:
    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const Times times(0.02f, part(knobs[9]), part(knobs[10]), part(knobs[9])); // it has no release of its own
        const float second = interval(knobs[3], 0.6f);
        const float third = part(knobs[4]);
        const float change = part(knobs[5]);
        const float cutoff = between(40.0f, 16000.0f, part(knobs[6])) * (accent_ ? 1.45f : 1.0f);
        const float resonance = 1.03f * part(knobs[7]);
        // The register LF makes the third oscillator slow
        const bool slow = knobs[4] < 40;
        for (std::size_t i = 0; i < frames; ++i) {
            pitch_ += 0.004f * (target_ - pitch_);
            for (float& each : drift_) {
                each += 0.00002f * (noise_.next() - each);
            }
            const float white = noise_.next();
            pink_ += 0.15f * (white - pink_);
            const float base = pitch_ + bend_;
            const float turner = std::min((slow ? between(0.4f, 30.0f, third / 0.31f) : note_frequency(base + interval(knobs[4], 0.6f) + 40.0f * drift_[2])) / kRate, 0.4f);
            (void)c_.move(turner);
            const float other = knobs[2] == 5 ? 3.0f * pink_ : wave(knobs[2], c_, turner);
            const float swing = change * change * other;
            const float one = std::min(note_frequency(base + 40.0f * drift_[0] + 7.0f * swing) / kRate, 0.4f);
            const float two = std::min(note_frequency(base + second + 40.0f * drift_[1] + 7.0f * swing) / kRate, 0.4f);
            (void)a_.move(one);
            (void)b_.move(two);
            const float x = 0.5f * wave(knobs[0], a_, one) + 0.45f * wave(knobs[1], b_, two) + (slow ? 0.0f : 0.42f * other);
            const float now = open_.next(times.rise, times.fall_a, 0.45f * times.level, times.fall_b);
            const float loud = loud_.next(times.rise, times.fall_a, times.level, times.fall_b);
            const float opened = std::clamp(cutoff * power_of_two(5.5f * part(knobs[8]) * now + 2.5f * swing), 30.0f, 17000.0f);
            const float hot = 1.25f * x + 0.12f; // a little to one side: even harmonics
            const float y = (1.0f + 1.3f * resonance) * filter_.next(soft(hot) - 0.12f, opened, resonance, 0.0f);
            stereo[2u * i] = stereo[2u * i + 1u] = (accent_ ? 0.9f : 0.72f) * soft(1.15f * y) * loud;
        }
    }

private:
    Oscillator a_;
    Oscillator b_{0.35f};
    Oscillator c_{0.7f};
    FourPole filter_; // 24 dB, and like its model it loses bass when it sings
    float drift_[3] = {};
    float pink_ = 0.0f;

    static float wave(int kind, const Oscillator& oscillator, float step) {
        switch (kind) {
        case 0: return 1.2f * oscillator.triangle(step);
        case 1: return oscillator.saw(step);
        case 2: return oscillator.pulse(step, 0.5f);
        case 3: return oscillator.pulse(step, 0.2f);
        default: return sine(oscillator.at);
        }
    }
};

class Ritm : public OneNote {
public:
    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const Times times(0.02f, part(knobs[7]), 0.55f, 0.6f * part(knobs[7]) + 0.1f);
        const float shape = part(knobs[0]);
        const float cutoff = between(60.0f, 12000.0f, part(knobs[3])) * (accent_ ? 1.5f : 1.0f);
        const float resonance = 1.05f * part(knobs[4]);
        const float speed = between(0.3f, 28.0f, part(knobs[9])) / kRate;
        const float depth = 3.5f * part(knobs[10]);
        for (std::size_t i = 0; i < frames; ++i) {
            pitch_ += 0.004f * (target_ - pitch_);
            const float step = std::min(note_frequency(pitch_ + bend_) / kRate, 0.4f);
            (void)tone_.move(step);
            if (slow_.move(speed)) {
                held_ = noise_.next();
            }
            // One wave, a random step, or the envelope again and again
            const float turned = knobs[8] == 0 ? slow_.triangle(0.0f) : knobs[8] == 1 ? (slow_.at < 0.5f ? 1.0f : -1.0f)
                : knobs[8] == 2 ? held_ : 2.0f * down(slow_.at, 0.8f) - 0.6f;
            smooth_ += 0.02f * (turned - smooth_);
            const float x = 1.5f * ((1.0f - shape) * 1.2f * tone_.triangle(step) + shape * tone_.saw(step) + part(knobs[1]) * tone_.pulse(step, 0.5f))
                + 0.9f * part(knobs[2]) * noise_.next();
            const float now = open_.next(times.rise, times.fall_a, 0.4f, times.fall_b);
            const float loud = loud_.next(times.rise, times.fall_a, times.level, times.fall_b);
            const float opened = std::clamp(cutoff * power_of_two(6.0f * part(knobs[6]) * now + depth * smooth_), 35.0f, 15000.0f);
            float y = (1.0f + 1.6f * resonance) * filter_.next(0.6f * x, opened, resonance, 0.0f);
            if (knobs[5] != 0) { // the same stages as a band
                y = 3.0f * filter_.band();
            }
            stereo[2u * i] = stereo[2u * i + 1u] = (accent_ ? 0.9f : 0.7f) * soft(1.6f * y) * loud;
        }
    }

private:
    Oscillator tone_;
    Oscillator slow_;
    FourPole filter_;
    float held_ = 0.0f;
    float smooth_ = 0.0f;
};

// --- The Subharchord: a tone and four of its undertones, cut into bands ---------------------------------------

class Subharchord : public OneNote {
public:
    void play(const Step& step, bool glide, const Knobs& knobs) override {
        OneNote::play(step, glide, knobs);
        gate_.at = glide ? gate_.at : 0.0f;
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const Times times(part(knobs[8]), 0.95f, 0.92f, part(knobs[9]));
        const float mixed = part(knobs[4]);
        const float beat = between(0.8f, 24.0f, part(knobs[7]));
        const bool beats = knobs[7] > 2;
        const float walk = between(0.4f, 16.0f, part(knobs[10]));
        for (std::size_t i = 0; i < frames; ++i) {
            pitch_ += 0.0015f * (target_ - pitch_); // a finger that presses
            if (steps_.move(walk / kRate)) {
                band_ = (band_ + 5) % 9;
            }
            const float step = std::min(note_frequency(pitch_ + bend_) / kRate, 0.4f);
            (void)first_.move(step);
            const float x = (1.0f - 0.6f * mixed) * first_.pulse(step, 0.5f); // flip-flops give squares
            float sides[2] = {x, x};
            for (std::size_t each = 0; each < 4u; ++each) {
                const float mine = step / static_cast<float>(knobs[each] + 1);
                (void)tones_[each].move(mine);
                const float y = 0.62f * mixed * (each % 2u == 0u ? tones_[each].saw(mine) : 0.8f * tones_[each].pulse(mine, 0.5f));
                sides[each % 2u] += y;
                sides[1u - each % 2u] += 0.45f * y;
            }
            // Fourteen switches, as far apart as the ear hears it: the scale of mels
            const float place = std::clamp(std::round(13.0f * part(knobs[5])) + (knobs[10] > 2 ? static_cast<float>(band_) - 4.0f : 0.0f), 0.0f, 13.0f);
            const float open = 0.5f + 6.5f * part(knobs[6]); // how many of them are down
            bottom_ += 0.01f * (mel(place - open) - bottom_);
            top_ += 0.01f * (mel(place + open) - top_);
            // The rhythm cuts a long note into short ones
            (void)gate_.move(beat / kRate);
            const float cut = !beats || gate_.at < 0.45f ? 1.0f : 0.0f;
            cut_ += 0.01f * (cut - cut_);
            const float loud = loud_.next(times.rise, times.fall_a, times.level, times.fall_b) * cut_;
            for (std::size_t side = 0; side < 2u; ++side) {
                high_[side].next(sides[side], std::max(bottom_, 20.0f), 0.35f);
                low_[side].next(high_[side].high, std::max(top_, 60.0f), 0.35f);
                stereo[2u * i + side] = (accent_ ? 0.62f : 0.48f) * soft(1.5f * low_[side].low) * loud;
            }
        }
    }

private:
    Oscillator first_;
    Oscillator tones_[4];
    Oscillator steps_;
    Oscillator gate_;
    int band_ = 4;
    float cut_ = 1.0f;
    float bottom_ = 60.0f;
    float top_ = 4000.0f;
    StateFilter high_[2];
    StateFilter low_[2];

    // Hertz of a place on the scale, 0..13 from 100 to 2800 mel
    static float mel(float place) {
        const float mels = 100.0f + 207.7f * std::clamp(place, -1.0f, 14.0f);
        return std::max(700.0f * (power_of_two(mels / 781.17f) - 1.0f), 20.0f);
    }
};

// --- No real machine: for gabber and drum and bass ---------------------------------------------------
//
// SOURCE -> without its lows -> the screaming filter, which MOVE turns -> DISTORT -> together with a
// clean sine below.  The two sides of the source differ and the sine is in the middle, so the
// bass stays firm.  A kick is distorted first and filtered then.

class Wrecker : public OneNote {
public:
    void play(const Step& step, bool glide, const Knobs& knobs) override {
        OneNote::play(step, glide, knobs);
        kick_ = knobs[0] == 0;
        if (!glide) {
            time_ = 0.0f;
            slow_ = 0.0f;
            under_ = 0.0f; // the sine starts at zero, always the same
            starts_ = true;
            if (kick_) {
                pitch_ = target_;
                at_ = 0.0f;
            }
        }
    }
    float held() const override { return kick_ ? 1.0f : 0.92f; }

    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const int source = knobs[0];
        const bool kick = source == 0;
        const float shape = part(knobs[1]);
        const float below = part(knobs[2]);
        const float punch = (kick ? 46.0f : 19.0f) * part(knobs[3]); // halftones
        const float quick = kick ? between(0.05f, 0.16f, shape) : 0.05f;
        const float cutoff = between(60.0f, 14000.0f, part(knobs[4]));
        const float scream = part(knobs[5]);
        const float move = 2.6f * part(knobs[6]);
        const float speed = between(0.1f, 24.0f, part(knobs[7])) / kRate;
        const float gain = between(0.8f, kick ? 70.0f : 24.0f, part(knobs[8])) * (accent_ ? 1.4f : 1.0f);
        const float longer = part(knobs[10]);
        const float length = between(0.08f, 1.6f, longer);
        const Times times(0.02f, 0.25f + 0.5f * longer, std::clamp(2.0f * longer - 1.0f, 0.0f, 1.0f), kick ? 0.5f : 0.22f);
        for (std::size_t i = 0; i < frames; ++i) {
            pitch_ += 0.0012f * (target_ - pitch_);
            const float now = pitch_ + bend_ + punch * down(time_, quick) + 0.35f * punch * down(time_, 0.25f * quick);
            const float step = std::min(note_frequency(now) / kRate, 0.2f);
            const float turned = sine(turn(slow_, speed)); // starts with each note
            float sides[2] = {};
            switch (source) {
            case 0: {
                const float tick = down(time_, 0.006f) * (0.3f + 0.5f * part(knobs[3]));
                sides[0] = sides[1] = sine(turn(at_, step)) * down(time_, 1.8f * length) + tick;
                break;
            }
            case 1: { // three saws, a little apart, and not the same on both sides
                const float apart = 0.55f * shape * shape + 0.02f;
                const float wide[3] = {step, step * power_of_two(apart / 12.0f), step * power_of_two(-0.8f * apart / 12.0f)};
                float saws[3];
                for (std::size_t each = 0; each < 3u; ++each) {
                    (void)tones_[each].move(wide[each]);
                    saws[each] = tones_[each].saw(wide[each]);
                }
                sides[0] = 0.55f * saws[0] + 0.7f * saws[1] + 0.35f * saws[2];
                sides[1] = 0.55f * saws[0] + 0.35f * saws[1] + 0.7f * saws[2];
                break;
            }
            case 2: { // saws whose teeth change their width, apart in time
                const float half = 0.5f * step;
                (void)tones_[0].move(step);
                (void)tones_[1].move(half);
                (void)turn(teeth_, (2.0f + 7.0f * shape) / kRate);
                for (std::size_t side = 0; side < 2u; ++side) {
                    const float place = teeth_ + 0.25f * static_cast<float>(side);
                    const float swing = 0.46f * shape * sine(place);
                    sides[side] = 1.1f * HooverKey::cut_saw(tones_[0], step, 0.5f + swing) + 0.6f * tones_[1].pulse(half, 0.5f + swing);
                }
                break;
            }
            case 3: { // a sine bent by two others, more when MOVE is up
                const float deep = (0.15f + 0.85f * shape) * (0.55f + 0.45f * turned * part(knobs[6]));
                const float slower = sine(turn(tones_[1].at, 0.5f * step));
                const float faster = sine(turn(tones_[2].at, 3.003f * step) + 0.35f * deep * slower);
                (void)turn(at_, step);
                sides[0] = 1.1f * sine(at_ + 0.75f * deep * slower + 0.3f * deep * faster);
                sides[1] = 1.1f * sine(at_ + 0.75f * deep * slower + 0.3f * deep * faster + 0.06f * deep);
                break;
            }
            default: { // one rings the other, and dividers below them
                const float other = std::min(step * power_of_two((1.0f + std::round(22.0f * shape)) / 12.0f + 0.01f), 0.4f);
                (void)tones_[0].move(step);
                (void)tones_[1].move(other);
                (void)tones_[2].move(step / 3.0f);
                const float ring = tones_[0].saw(step) * tones_[1].pulse(other, 0.5f);
                sides[0] = 1.1f * ring + 0.5f * tones_[2].saw(step / 3.0f);
                sides[1] = 1.1f * ring + 0.5f * tones_[2].pulse(step / 3.0f, 0.3f);
                break;
            }
            }

            const float opened = std::clamp(cutoff * power_of_two(move * turned), 40.0f, 16000.0f);
            const float left = length - time_;
            float body = loud_.next(times.rise, times.fall_a, times.level, times.fall_b);
            if (kick) { // cut like tape at its end
                body *= std::clamp(left * 60.0f, 0.0f, 1.0f);
            }
            const float deep = sine(turn(under_, step));
            const float sub = soft(1.3f * deep) * body * (kick ? down(time_, 2.5f * length) : 1.0f);
            time_ += 1.0f / kRate;
            for (std::size_t side = 0; side < 2u; ++side) {
                float x = sides[side];
                if (kick) {
                    x = low_[side].next(crush(side, knobs[9], gain * x), opened, scream, false);
                } else {
                    high_[side].next(x, 40.0f + 110.0f * below, 0.1f); // room for the sine
                    x = low_[side].next(high_[side].high, opened, scream, false);
                    x = crush(side, knobs[9], gain * x);
                }
                dull_[side] += 0.7f * (x - dull_[side]);
                float y = soft(0.62f * dull_[side] * body + 0.75f * below * sub);
                if (starts_) { // no click from the last one that is cut off
                    rest_[side] = last_[side] - y;
                }
                y += rest_[side];
                rest_[side] *= 0.985f;
                last_[side] = y;
                stereo[2u * i + side] = 0.75f * y;
            }
            starts_ = false;
        }
    }

private:
    Oscillator tones_[3] = {{0.0f}, {0.37f}, {0.71f}};
    Korg35 low_[2];
    StateFilter high_[2];
    float at_ = 0.0f;
    float under_ = 0.0f;
    float slow_ = 0.0f;
    float teeth_ = 0.0f;
    float time_ = 0.0f;
    float before_[2] = {};
    float dull_[2] = {};
    float rest_[2] = {};
    float last_[2] = {};
    bool starts_ = false;
    bool kick_ = false;

    // At twice the rate, because the edges are sharp
    float crush(std::size_t side, int kind, float x) {
        const float between_ = 0.5f * (x + before_[side]);
        before_[side] = x;
        return 0.5f * (clip(kind, between_) + clip(kind, x));
    }
};

} // namespace

void prepare_rave() { (void)house_waves(); }

std::unique_ptr<Voice> make_rave_voice(Machine machine) {
    switch (machine) {
    case Machine::kGabber: return std::make_unique<GabberKick>();
    case Machine::kHoover: return std::make_unique<Hoover>();
    case Machine::kDrumsBase: return std::make_unique<GermanDrums>(false);
    case Machine::kDrumsRave: return std::make_unique<GermanDrums>(true);
    case Machine::kMs20: return std::make_unique<Ms20>();
    case Machine::kM1: return std::make_unique<M1>();
    case Machine::kAelita: return std::make_unique<Aelita>();
    case Machine::kAltair: return std::make_unique<Altair>();
    case Machine::kRitm: return std::make_unique<Ritm>();
    case Machine::kSubharchord: return std::make_unique<Subharchord>();
    case Machine::kWrecker: return std::make_unique<Wrecker>();
    default: return nullptr;
    }
}

} // namespace chipisizer::synth
