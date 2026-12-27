#include "synth/machines.hpp"

#include "synth/dsp.hpp"

#include <array>

namespace chipisizer::synth {
namespace {

float part(std::uint8_t knob) { return static_cast<float>(knob) / kKnobMax; } // 0..1
float around(std::uint8_t knob) { return (static_cast<float>(knob) - 64.0f) / 64.0f; } // -1..1
// The same step on the knob is the same factor.
float between(float low, float high, float at) { return low * std::pow(high / low, at); }

constexpr int kChords[][4] = { // OFF MAJOR MINOR 7TH MINOR7 SUS4 FIFTH OCTAVE
    {0, 0, 0, 0}, {0, 4, 7, 12}, {0, 3, 7, 12}, {0, 4, 7, 10}, {0, 3, 7, 10}, {0, 5, 7, 12},
    {0, 7, 12, 19}, {0, 12, 0, 12},
};

// --- Bass line -----------------------------------------------------------------

class Bassline : public Voice {
public:
    void play(const Step& step, bool glide, const Knobs& knobs) override {
        target_ = static_cast<float>(step.note);
        if (!glide) {
            pitch_ = target_;
            accent_ = step.accent;
            sweep_ = 1.0f;
            loud_.start();
            if (accent_) { // charges up when they follow each other
                charge_ += (1.0f - charge_) * 0.45f * part(knobs[6]);
            }
        }
    }
    void release() override { loud_.stop(); }
    float held() const override { return 0.55f; }

    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const float tune = std::round(around(knobs[1]) * 12.0f);
        const float cutoff = between(170.0f, 5200.0f, part(knobs[2]));
        const float back = 16.4f * std::pow(part(knobs[3]), 0.8f); // of 17
        const float full = 1.4f * (1.0f + 0.28f * back);
        const float octaves = 5.0f * part(knobs[4]);
        const float decay = accent_ ? 0.2f : between(0.2f, 2.6f, part(knobs[5]));
        const float accent = accent_ ? part(knobs[6]) : 0.0f;
        const float glide = 1.0f - fall(between(0.02f, 0.6f, part(knobs[7])));
        const float sub = part(knobs[8]);
        const float bite = 1.0f + 5.0f * part(knobs[9]);
        const float sweep_fall = fall(decay);
        const float charge_fall = fall(0.6f);
        const float release = fall(0.012f);
        const float sustain = fall(3.5f);
        for (std::size_t i = 0; i < frames; ++i) {
            pitch_ += glide * (target_ - pitch_);
            const float step = note_frequency(pitch_ + tune + bend_) / kRate;
            (void)oscillator_.move(step);
            (void)below_.move(step * 0.5f);
            // The square of the box is no clean one: it leans.
            float x = knobs[0] == 0 ? oscillator_.saw(step)
                                    : 0.75f * oscillator_.pulse(step, 0.5f)
                                        + 0.12f * oscillator_.saw(step);
            x += sub * below_.pulse(step * 0.5f, 0.5f);
            sweep_ *= sweep_fall;
            charge_ *= charge_fall;
            const float up = octaves * sweep_ * (1.0f + 0.4f * accent) + 1.6f * accent * charge_
                - 0.3f * octaves;
            const float opened = std::clamp(cutoff * power_of_two(up), 60.0f, 16000.0f);
            const float loud = loud_.next(0.01f, sustain, 0.0f, release);
            float y = full * filter_.next(0.8f * x, opened, back);
            y *= loud * (0.62f + 0.6f * accent);
            y = soft(bite * y) / (1.0f + 0.35f * (bite - 1.0f));
            stereo[2u * i] = stereo[2u * i + 1u] = 0.82f * y;
        }
    }

private:
    Oscillator oscillator_;
    Oscillator below_;
    DiodeLadder filter_;
    Envelope loud_;
    float pitch_ = 36.0f;
    float target_ = 36.0f;
    float sweep_ = 0.0f;
    float charge_ = 0.0f;
    bool accent_ = false;
};

// --- Drums ---------------------------------------------------------------------

class Drums : public Voice {
public:
    explicit Drums(bool later) : later_(later) {} // 909, otherwise 808

    void play(const Step& step, bool, const Knobs& knobs) override {
        for (int drum = 0; drum < kDrums; ++drum) {
            const auto bit = static_cast<std::uint16_t>(1u << drum);
            if ((step.hits & bit) == 0u) {
                continue;
            }
            Sound& sound = sounds_[static_cast<std::size_t>(drum)];
            sound.at = 0.0f;
            sound.time = 0.0f;
            sound.lately = 1.0f;
            sound.on = sound.starts = true;
            const float plain = 1.0f - 0.55f * part(knobs[10]);
            sound.level = (step.accents & bit) != 0u ? 1.0f : plain;
            if (drum == kClosed) { // the pedal goes down
                if (sounds_[kOpen].on) {
                    sounds_[kOpen].on = false;
                    sounds_[kOpen].rest = sounds_[kOpen].last;
                }
            }
        }
    }

    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        kick_long_ = later_ ? between(0.16f, 1.4f, part(knobs[1])) : between(0.25f, 3.6f, part(knobs[1]));
        for (std::size_t i = 0; i < frames; ++i) {
            const float white = noise_.next();
            float left = 0.0f;
            float right = 0.0f;
            for (std::size_t drum = 0; drum < sounds_.size(); ++drum) {
                Sound& sound = sounds_[drum];
                if (!sound.on && std::fabs(sound.rest) < 1e-5f) {
                    sound.last = sound.rest = 0.0f;
                    continue;
                }
                float y = sound.on ? sound.level * next(static_cast<int>(drum), sound, white, knobs) : 0.0f;
                if (sound.starts) { // goes on from where the last one was cut off, or it clicks
                    sound.rest = sound.last - y;
                    sound.starts = false;
                }
                y += sound.rest;
                sound.rest *= 0.985f;
                sound.last = y;
                sound.lately = std::max(0.9995f * sound.lately, std::fabs(y));
                constexpr float kSides[kDrums] = {0.0f, 0.0f, -0.35f, 0.0f, 0.35f, 0.2f,
                                                  -0.1f, 0.25f, 0.25f, -0.4f, 0.4f};
                left += y * (1.0f - std::max(kSides[drum], 0.0f));
                right += y * (1.0f + std::min(kSides[drum], 0.0f));
                sound.time += 1.0f / kRate;
                sound.on = sound.on && sound.lately > 0.0004f && sound.time < 6.0f;
            }
            stereo[2u * i] = left;
            stereo[2u * i + 1u] = right;
        }
    }

private:
    enum { kKick, kSnare, kLow, kMiddle, kHigh, kRim, kClap, kClosed, kOpen, kCrash, kLast };
    struct Sound {
        float at = 0.0f;   // of its tone, in turns
        float other = 0.0f;
        float time = 0.0f; // seconds
        float level = 0.0f;
        float lately = 0.0f; // how loud it was
        float last = 0.0f; // what it gave
        float rest = 0.0f; // of the one before
        bool on = false;
        bool starts = false;
        std::array<float, 6> metal{};
        StateFilter filter;
        StateFilter second;
    };
    std::array<Sound, kDrums> sounds_;
    Noise noise_;
    bool later_;
    float kick_long_ = 1.0f; // seconds

    static float tone(float& at, float frequency) {
        at += frequency / kRate;
        at -= std::floor(at);
        return sine(at);
    }
    static float down(float time, float seconds) { return power_of_two(-9.96578f * time / seconds); }

    // Six squares that do not fit together, for all that is made of metal.
    static float metal(Sound& sound, float tune) {
        constexpr float kTones[6] = {205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f};
        float sum = 0.0f;
        for (std::size_t i = 0; i < sound.metal.size(); ++i) {
            const float step = kTones[i] * tune / kRate;
            sound.metal[i] += step;
            sound.metal[i] -= std::floor(sound.metal[i]);
            sum += (sound.metal[i] < 0.48f ? 1.0f : -1.0f);
        }
        return sum / 6.0f;
    }

    float next(int drum, Sound& sound, float white, const Knobs& knobs) {
        const float t = sound.time;
        switch (drum) {
        case kKick: {
            const float tune = power_of_two(around(knobs[0]));
            const float punch = part(knobs[2]);
            const float drive = 1.0f + 6.0f * part(knobs[3]);
            float y = 0.0f;
            if (later_) {
                const float pitch = 49.0f * tune
                    * (1.0f + (2.2f + 2.5f * punch) * down(t, 0.09f) + 3.0f * punch * down(t, 0.014f));
                (void)tone(sound.at, pitch);
                const float turned = sound.at + 0.25f - std::floor(sound.at + 0.25f);
                y = 1.09f * soft(1.55f * (1.0f - 4.0f * std::fabs(turned - 0.5f))) * std::min(down(t, kick_long_) * 1.5f, 1.0f);
                sound.filter.next(white, 3500.0f, 0.1f);
                y += punch * (0.5f * sound.filter.low * down(t, 0.012f)
                              + 0.55f * down(t, 0.004f));
            } else {
                // A bridged T that rings: 1 M and 46 k with two capacitors of 15 nF give 49.4 Hz.  For the
                // first 6 ms a transistor shorts most of the 46 k, which makes it 130 Hz, and while it is
                // loud the last resistor leaks, so the note sighs down from 58 Hz.
                const float shorted = t < 0.005f ? 1.0f : down(t - 0.005f, 0.006f);
                const float rests = 49.4f * (1.0f + 0.18f * down(t, 0.9f));
                const float pitch = tune * (rests + (130.0f - rests) * shorted);
                y = tone(sound.at, pitch) * down(t, kick_long_) * 1.12f + (t < 0.001f ? 0.45f * punch : 0.45f * punch * down(t - 0.001f, 0.003f));
            }
            return 0.95f * soft(drive * y) / soft(drive * 0.95f) * std::min(t * 2500.0f, 1.0f);
        }
        case kSnare: {
            const float tune = power_of_two(0.8f * around(knobs[4]));
            const float snap = part(knobs[5]);
            const float bend = later_ ? 1.0f + 0.7f * down(t, 0.03f) : 1.0f;
            const float body = tone(sound.at, (later_ ? 188.0f : 176.0f) * tune * bend)
                    * down(t, later_ ? 0.17f : 0.2f)
                + 0.6f * tone(sound.other, (later_ ? 330.0f : 342.0f) * tune * bend) * down(t, 0.12f);
            sound.filter.next(white, later_ ? 1100.0f : 1700.0f, 0.25f);
            sound.second.next(sound.filter.high, later_ ? 9000.0f : 7000.0f, 0.1f);
            const float wires = sound.second.low * down(t, 0.16f + 0.3f * snap);
            return soft(0.75f * body + (0.35f + 1.1f * snap) * wires);
        }
        case kLow: case kMiddle: case kHigh: {
            constexpr float kTomsLater[3] = {82.0f, 118.0f, 162.0f};
            constexpr float kToms[3] = {90.0f, 135.0f, 185.0f};
            const float pitch = (later_ ? kTomsLater : kToms)[drum - kLow]
                * power_of_two(0.7f * around(knobs[6])) * (1.0f + (later_ ? 0.9f : 0.35f) * down(t, 0.09f));
            const float length = later_ ? 0.42f : 0.6f;
            sound.filter.next(white, pitch * 5.0f, 0.1f);
            return 0.85f * soft(1.4f * tone(sound.at, pitch) * down(t, length)
                                + (later_ ? 0.5f : 0.15f) * sound.filter.low * down(t, 0.06f));
        }
        case kRim: {
            const float y = tone(sound.at, later_ ? 500.0f : 455.0f) + 0.8f * tone(sound.other, later_ ? 1120.0f : 1667.0f);
            sound.filter.next(soft(3.0f * y), 900.0f, 0.3f);
            return 0.8f * sound.filter.high * down(t, 0.035f);
        }
        case kClap: {
            // A few hands one after the other, then the room.
            const float size = part(knobs[9]);
            const float gap = 0.011f;
            const float hands = t < 3.0f * gap ? down(std::fmod(t, gap), 0.016f) : 0.0f;
            const float rest = t >= 3.0f * gap ? down(t - 3.0f * gap, 0.12f + 0.5f * size) : 0.0f;
            sound.filter.next(white, 1150.0f, 0.62f);
            sound.second.next(white, 2200.0f, 0.3f);
            return 1.25f * (sound.filter.band + 0.35f * sound.second.band)
                * std::max(hands, 0.85f * rest);
        }
        case kClosed: case kOpen: {
            const float tune = power_of_two(0.5f * around(knobs[7]));
            const float length = part(knobs[8]);
            const float loud = drum == kClosed ? down(t, 0.035f + 0.1f * length)
                                               : down(t, 0.2f + 0.9f * length);
            if (!later_) { // the six squares through a band at 7100 Hz and then only what is above it
                sound.filter.next(metal(sound, tune), 7100.0f, 0.62f);
                sound.second.next(sound.filter.band, 8000.0f, 0.2f);
                return 4.6f * sound.second.high * loud * std::min(t * 4000.0f, 1.0f);
            }
            const float source = 0.6f * white + 0.8f * metal(sound, 2.6f * tune);
            sound.filter.next(source, 7200.0f * tune, 0.35f);
            sound.second.next(sound.filter.high, 7500.0f, 0.0f);
            return 0.75f * sound.second.high * loud * std::min(t * 4000.0f, 1.0f);
        }
        case kCrash: case kLast: {
            if (!later_ && drum == kLast) { // cowbell
                sound.at += 540.0f / kRate;
                sound.other += 800.0f / kRate;
                sound.at -= std::floor(sound.at);
                sound.other -= std::floor(sound.other);
                const float two = 0.5f * (Oscillator{sound.at}.pulse(540.0f / kRate, 0.5f) + Oscillator{sound.other}.pulse(800.0f / kRate, 0.5f));
                sound.filter.next(two, 2640.0f, 0.6f);
                return 1.25f * sound.filter.band * (0.6f * down(t, 0.04f) + 0.4f * down(t, 0.45f));
            }
            if (!later_) { // two bands that die away in their own time
                const float strange = metal(sound, power_of_two(0.5f * around(knobs[7])));
                sound.filter.next(strange, 3440.0f, 0.65f);
                sound.second.next(strange, 7100.0f, 0.6f);
                return (1.5f * sound.filter.band * down(t, 0.9f) + 2.6f * sound.second.band * down(t, 2.4f)) * std::min(t * 2000.0f, 1.0f);
            }
            const bool ride = drum == kLast;
            const float tune = power_of_two(0.5f * around(knobs[7])) * (ride ? 2.1f : 1.7f);
            const float source = metal(sound, tune) * (ride ? 1.0f : 0.8f) + (ride ? 0.25f : 0.7f) * white;
            sound.filter.next(source, ride ? 5200.0f : 3600.0f, 0.2f);
            return 0.7f * sound.filter.high * down(t, ride ? 1.3f : 2.2f) * std::min(t * 2000.0f, 1.0f);
        }
        default: return 0.0f;
        }
    }
};

// --- Analog ----------------------------------------------------------------------

float wave_of(int wave, const Oscillator& oscillator, float step) {
    switch (wave) {
    case 0: return oscillator.saw(step);
    case 1: return oscillator.pulse(step, 0.5f);
    case 2: return 1.2f * oscillator.triangle(step);
    default: return oscillator.sine();
    }
}

struct Times { // of an envelope, from knobs
    float rise;
    float fall_a;
    float level;
    float fall_b;

    Times(std::uint8_t attack, std::uint8_t decay, std::uint8_t sustain, std::uint8_t release)
        : rise(1.0f / (between(0.001f, 2.0f, part(attack)) * kRate)),
          fall_a(fall(between(0.03f, 6.0f, part(decay)))), level(part(sustain)),
          fall_b(fall(between(0.01f, 6.0f, part(release)))) {}
};

class Analog : public Voice {
public:
    void play(const Step& step, bool glide, const Knobs&) override {
        target_ = static_cast<float>(step.note);
        if (!glide) {
            pitch_ = target_;
            loud_.start();
            open_.value *= 0.3f;
            open_.start();
        }
        accent_ = step.accent;
    }
    void release() override {
        loud_.stop();
        open_.stop();
    }

    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const Times times(knobs[7], knobs[8], knobs[9], knobs[10]);
        const float apart = around(knobs[2]);
        // In the middle a slight beat, and outside of that whole notes
        const float detune = std::fabs(apart) < 0.35f ? 0.9f * apart : std::round(apart * 12.0f);
        const float sub = part(knobs[3]);
        const float cutoff = between(60.0f, 12000.0f, part(knobs[4])) * (accent_ ? 1.5f : 1.0f);
        const float resonance = 0.97f * part(knobs[5]);
        const float octaves = 6.0f * part(knobs[6]);
        for (std::size_t i = 0; i < frames; ++i) {
            pitch_ += 0.0012f * (target_ - pitch_);
            const float step = note_frequency(pitch_ + bend_) / kRate;
            const float second = note_frequency(pitch_ + bend_ + detune) / kRate;
            (void)a_.move(step);
            (void)b_.move(second);
            (void)below_.move(0.5f * step);
            const float x = 0.5f * wave_of(knobs[0], a_, step) + 0.5f * wave_of(knobs[1], b_, second)
                + sub * 0.6f * below_.pulse(0.5f * step, 0.5f);
            const float loud = loud_.next(times.rise, times.fall_a, times.level, times.fall_b);
            const float open = open_.next(times.rise, times.fall_a, 0.5f * times.level, times.fall_b);
            const float y = filter_.next(
                0.7f * x, std::clamp(cutoff * power_of_two(octaves * open), 40.0f, 17000.0f), resonance,
                false);
            stereo[2u * i] = stereo[2u * i + 1u] = 0.8f * y * loud * (accent_ ? 1.25f : 0.9f);
        }
    }

private:
    Oscillator a_;
    Oscillator b_{0.37f};
    Oscillator below_;
    Ladder filter_;
    Envelope loud_;
    Envelope open_;
    float pitch_ = 48.0f;
    float target_ = 48.0f;
    bool accent_ = false;
};

// --- Many saws ---------------------------------------------------------------------

class SuperSaw : public Voice {
public:
    void play(const Step& step, bool glide, const Knobs&) override {
        note_ = static_cast<float>(step.note);
        accent_ = step.accent;
        if (!glide) {
            loud_.start();
            open_.start();
        }
    }
    void release() override {
        loud_.stop();
        open_.stop();
    }

    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        constexpr float kApart[kSaws] = {0.0f, -0.11f, 0.11f, -0.06f, 0.06f, -0.02f, 0.02f};
        const int chord = std::min<int>(knobs[0], 7);
        const int notes = chord == 0 ? 1 : chord == 7 ? 2 : 4;
        const float detune = 1.6f * part(knobs[1]) * part(knobs[1]) + 0.02f;
        const float sides = part(knobs[2]);
        const float cutoff = between(120.0f, 16000.0f, part(knobs[3])) * (accent_ ? 1.4f : 1.0f);
        const float resonance = 0.9f * part(knobs[4]);
        const float octaves = 5.0f * part(knobs[5]);
        const Times times(knobs[6], knobs[7], knobs[8], knobs[9]);
        const float octave = 12.0f * std::round(2.0f * around(knobs[10]));
        float steps[kNotes][kSaws];
        for (int note = 0; note < notes; ++note) {
            for (int saw = 0; saw < kSaws; ++saw) {
                steps[note][saw] = note_frequency(note_ + bend_ + octave
                    + static_cast<float>(kChords[chord][note]) + detune * 10.0f * kApart[saw]) / kRate;
            }
        }
        const float level = 0.34f / std::sqrt(static_cast<float>(notes)) * (accent_ ? 1.25f : 1.0f);
        for (std::size_t i = 0; i < frames; ++i) {
            float left = 0.0f;
            float right = 0.0f;
            for (int note = 0; note < notes; ++note) {
                for (int saw = 0; saw < kSaws; ++saw) {
                    Oscillator& each = saws_[note][saw];
                    (void)each.move(steps[note][saw]);
                    const float x = each.saw(steps[note][saw]) * (saw == 0 ? 1.0f : 0.85f * sides);
                    const float pan = saw == 0 ? 0.5f : saw % 2 == 0 ? 0.85f : 0.15f;
                    left += x * (1.0f - pan);
                    right += x * pan;
                }
            }
            const float loud = loud_.next(times.rise, times.fall_a, times.level, times.fall_b);
            const float open = open_.next(times.rise, times.fall_a, 0.3f * times.level, times.fall_b);
            const float now = std::clamp(cutoff * power_of_two(octaves * (open - 0.4f)), 60.0f, 18000.0f);
            filters_[0].next(left, now, resonance);
            filters_[1].next(right, now, resonance);
            low_[0] += 0.008f * (filters_[0].low - low_[0]); // makes room for a bass
            low_[1] += 0.008f * (filters_[1].low - low_[1]);
            stereo[2u * i] = level * loud * (filters_[0].low - low_[0]);
            stereo[2u * i + 1u] = level * loud * (filters_[1].low - low_[1]);
        }
    }

private:
    static constexpr int kSaws = 7;
    static constexpr int kNotes = 4;
    Oscillator saws_[kNotes][kSaws] = {
        {{0.1f}, {0.7f}, {0.3f}, {0.9f}, {0.5f}, {0.2f}, {0.8f}},
        {{0.4f}, {0.15f}, {0.65f}, {0.35f}, {0.95f}, {0.55f}, {0.05f}},
        {{0.6f}, {0.25f}, {0.75f}, {0.45f}, {0.85f}, {0.12f}, {0.52f}},
        {{0.33f}, {0.91f}, {0.17f}, {0.68f}, {0.07f}, {0.42f}, {0.77f}},
    };
    StateFilter filters_[2];
    float low_[2] = {};
    Envelope loud_;
    Envelope open_;
    float note_ = 60.0f;
    bool accent_ = false;
};

// --- Strings that are plucked --------------------------------------------------------

class Pluck : public Voice {
public:
    void play(const Step& step, bool, const Knobs& knobs) override {
        const int chord = std::min<int>(knobs[4], 7);
        const int notes = chord == 0 ? 1 : chord == 7 ? 2 : 4;
        for (int i = 0; i < kStrings; ++i) {
            String& string = strings_[i];
            string.wait = i < notes
                ? static_cast<int>(static_cast<float>(i) * 0.06f * part(knobs[5]) * kRate) + 1 : 0;
            if (i < notes) {
                const float octave = 12.0f * std::round(2.0f * around(knobs[6]));
                string.next = note_frequency(static_cast<float>(step.note + kChords[chord][i]) + octave);
                string.level = (step.accent ? 1.0f : 0.72f) / std::sqrt(static_cast<float>(notes));
            }
        }
    }

    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const float tone = part(knobs[0]);
        const float decay = between(0.15f, 9.0f, part(knobs[1]));
        const float place = 0.05f + 0.45f * part(knobs[2]);
        const float body = part(knobs[3]);
        const float shorter = power_of_two(-bend_ / 12.0f);
        for (std::size_t i = 0; i < frames; ++i) {
            float left = 0.0f;
            float right = 0.0f;
            for (int number = 0; number < kStrings; ++number) {
                String& string = strings_[number];
                if (i == 0u) {
                    string.stay = std::pow(0.001f, string.length / kRate / decay);
                }
                if (string.wait > 0 && --string.wait == 0) {
                    pick(string, tone, place);
                    string.stay = std::pow(0.001f, string.length / kRate / decay);
                }
                if (string.length <= 0.0f) {
                    continue;
                }
                // The way around is as long as the wave.
                float back = static_cast<float>(string.at)
                    - std::min(string.length * shorter, static_cast<float>(kLongest - 4u));
                back += back < 0.0f ? static_cast<float>(kLongest) : 0.0f;
                const auto first = static_cast<std::size_t>(back) % kLongest;
                const float rest = back - std::floor(back);
                const float x = string.line[first]
                    + rest * (string.line[(first + 1u) % kLongest] - string.line[first]);
                string.dull += (0.25f + 0.74f * tone) * (x - string.dull);
                string.line[string.at] = string.dull * string.stay;
                string.at = (string.at + 1u) % kLongest;
                left += x * (number % 2 == 0 ? 0.8f : 0.5f);
                right += x * (number % 2 == 0 ? 0.5f : 0.8f);
            }
            low_ += 0.035f * (left + right - low_);
            stereo[2u * i] = 1.1f * left + body * 0.5f * low_;
            stereo[2u * i + 1u] = 1.1f * right + body * 0.5f * low_;
        }
    }

private:
    static constexpr std::size_t kLongest = 4096;
    static constexpr int kStrings = 4;
    struct String {
        std::array<float, kLongest> line{};
        std::size_t at = 0;
        float length = 0.0f;
        float dull = 0.0f;
        float stay = 0.99f;
        float next = 0.0f;
        float level = 0.0f;
        int wait = 0;
    };
    std::array<String, kStrings> strings_;
    Noise noise_;
    float low_ = 0.0f;

    void pick(String& string, float tone, float place) {
        // The filter in the loop is late by a part of a sample.
        const float late = 1.0f / (0.25f + 0.74f * tone) - 1.0f;
        string.length = std::clamp(kRate / string.next - late, 4.0f, static_cast<float>(kLongest - 4u));
        const auto count = static_cast<std::size_t>(string.length) + 1u;
        std::array<float, kLongest> burst;
        float smooth = 0.0f;
        for (std::size_t i = 0; i < count; ++i) {
            smooth += (0.15f + 0.85f * tone) * (noise_.next() - smooth);
            burst[i] = smooth;
        }
        const auto apart = std::max<std::size_t>(static_cast<std::size_t>(place * string.length), 1u);
        for (std::size_t i = 0; i < count; ++i) {
            const float x = burst[i] - burst[(i + count - apart % count) % count];
            const std::size_t to = (string.at + kLongest - count + i) % kLongest;
            string.line[to] = 0.35f * string.line[to] + 0.75f * string.level * x;
        }
    }
};

// --- Frequency modulation --------------------------------------------------------------

// Who changes whom, as in the chips with four parts.  Part 0 has the way back.
struct Algorithm {
    std::uint8_t from[4]; // one bit for each part that changes this one
    std::uint8_t heard;
};
constexpr Algorithm kAlgorithms[8] = {
    {{0, 1, 2, 4}, 8},  {{0, 0, 3, 4}, 8},  {{0, 0, 2, 5}, 8},   {{0, 1, 0, 6}, 8},
    {{0, 1, 0, 4}, 10}, {{0, 1, 1, 1}, 14}, {{0, 1, 0, 0}, 14}, {{0, 0, 0, 0}, 15},
};

class Fm : public Voice {
public:
    explicit Fm(Machine machine) : machine_(machine) {}

    void play(const Step& step, bool glide, const Knobs& knobs) override {
        target_ = static_cast<float>(step.note);
        accent_ = step.accent;
        if (!glide) {
            pitch_ = target_;
            loud_.start();
            bright_.value = 1.0f;
            bright_.on = true;
            if (machine_ != Machine::kFm || knobs[7] < 20) {
                at_ = {};
            }
        }
    }
    void release() override { loud_.stop(); }
    float held() const override { return 0.85f; }

    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const bool two = machine_ == Machine::kAdLib;
        const Times times(knobs[7], knobs[8], knobs[9], knobs[10]);
        constexpr float kRatios[] = {0.5f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f,
                                     10.0f, 11.0f, 12.0f, 14.0f, 1.41f, 3.46f};
        const auto ratio = [&](std::size_t knob) {
            return kRatios[std::min<std::size_t>(knobs[knob], 15u)];
        };
        const float back = 1.3f * part(knobs[1]) * part(knobs[1]);
        const float amount = 1.6f * part(knobs[5]) * part(knobs[5]) * (accent_ ? 1.35f : 1.0f);
        const float bright_fall = fall(between(0.03f, 6.0f, part(knobs[6])));
        const Algorithm& algorithm = kAlgorithms[two ? (knobs[0] == 0 ? 4 : 7)
                                                     : std::min<int>(knobs[0], 7)];
        // The last one is the note itself; the others have a ratio.
        const float ratios[4] = {ratio(2), two ? 1.0f : ratio(3), two ? 0.0f : ratio(4), 1.0f};
        int heard = 0;
        for (int i = 0; i < 4; ++i) {
            heard += (algorithm.heard >> i) & 1;
        }
        const float level = (accent_ ? 0.62f : 0.48f) / std::sqrt(static_cast<float>(two ? 1 : heard));
        for (std::size_t i = 0; i < frames; ++i) {
            pitch_ += 0.0015f * (target_ - pitch_);
            const float step = note_frequency(pitch_ + bend_) / kRate;
            const float loud = loud_.next(times.rise, times.fall_a, times.level, times.fall_b);
            bright_.value *= bright_fall;
            const float strength = amount * (0.25f + 0.75f * bright_.value);
            float values[4] = {};
            float sum = 0.0f;
            const int count = two ? 2 : 4;
            for (int number = 0; number < count; ++number) {
                const auto place = static_cast<std::size_t>(number);
                at_[place] += step * ratios[two && number == 1 ? 3 : number];
                at_[place] -= std::floor(at_[place]);
                float turn = at_[place];
                if (number == 0) {
                    turn += back * 0.5f * (before_[0] + before_[1]);
                }
                const std::uint8_t from = two ? static_cast<std::uint8_t>(number == 1 && knobs[0] == 0)
                                              : algorithm.from[number];
                for (int other = 0; other < number; ++other) {
                    turn += ((from >> other) & 1) != 0 ? strength * values[other] : 0.0f;
                }
                values[number] = wave(turn, two ? knobs[number == 0 ? 3 : 4] : 0);
                if (two ? number == 1 || knobs[0] != 0 : ((algorithm.heard >> number) & 1) != 0) {
                    sum += values[number];
                }
            }
            before_[1] = before_[0];
            before_[0] = values[0];
            float y = level * sum * loud;
            if (machine_ == Machine::kMegaDrive) { // a converter with nine bits and a gap at zero
                y = std::round(y * 256.0f) / 256.0f + (y > 0.0f ? 0.006f : y < 0.0f ? -0.006f : 0.0f);
            } else if (two) {
                y = std::round(y * 1024.0f) / 1024.0f;
            }
            stereo[2u * i] = stereo[2u * i + 1u] = y;
        }
    }

private:
    Machine machine_;
    std::array<float, 4> at_{};
    float before_[2] = {};
    Envelope loud_;
    Envelope bright_;
    float pitch_ = 60.0f;
    float target_ = 60.0f;
    bool accent_ = false;

    static float wave(float turn, int shape) {
        turn -= std::floor(turn);
        const float y = std::sin(2.0f * kPi * turn);
        switch (shape) {
        case 1: return std::max(y, 0.0f);
        case 2: return std::fabs(y);
        case 3: return turn < 0.25f || (turn >= 0.5f && turn < 0.75f) ? std::fabs(y) : 0.0f;
        default: return y;
        }
    }
};

// --- Sound chips of consoles --------------------------------------------------------------

// 32 values of 0..15 or 0..31, as the chips keep them
float table(int wave, float at) {
    const float x = std::floor(at * 32.0f) / 32.0f;
    const auto turns = [&](float times) { return std::sin(2.0f * kPi * times * x); };
    float y = 0.0f;
    switch (wave) {
    case 0: y = 1.0f - 2.0f * x; break;                                         // saw
    case 1: y = 4.0f * std::fabs(x - 0.5f) - 1.0f; break;                       // triangle
    case 2: y = turns(1); break;                                                // sine
    case 3: y = 0.5f * (turns(1) + 0.7f * turns(2) + 0.6f * turns(4)); break;   // organ
    case 4: y = 0.55f * (turns(1) + 0.8f * turns(5) + 0.4f * turns(9)); break;  // bell
    case 5: y = 0.6f * (turns(1) + 0.75f * turns(2) + 0.6f * turns(3) + 0.4f * turns(4)); break;
    case 6: y = 0.55f * (turns(1) + 0.5f * turns(3) - 0.6f * turns(6) + 0.4f * turns(7)); break;
    default: y = std::tanh(2.4f * turns(1)); break;                             // bass
    }
    return std::round(std::clamp(y, -1.0f, 1.0f) * 7.5f) / 7.5f;
}

class Chip : public Voice {
public:
    explicit Chip(Machine machine) : machine_(machine) {}

    void play(const Step& step, bool glide, const Knobs&) override {
        note_ = static_cast<float>(step.note);
        accent_ = step.accent;
        if (!glide) {
            pitch_ = note_;
            frame_ = 0;
            until_frame_ = 0;
            loud_.value = 1.0f;
            loud_.on = true;
        }
    }
    void release() override { loud_.on = false; }
    float held() const override { return 0.85f; }

    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const bool sid = machine_ == Machine::kSid;
        for (std::size_t i = 0; i < frames; ++i) {
            if (until_frame_-- == 0) { // music programs run once for each picture
                until_frame_ = static_cast<int>(kRate / 60.0f) - 1;
                tick(knobs, sid);
            }
            if (level_ <= 0.0f && smooth_ < 1e-4f) {
                stereo[2u * i] = stereo[2u * i + 1u] = 0.0f;
                continue;
            }
            constexpr int kFiner = 4;
            float a = 0.0f;
            float b = 0.0f;
            for (int k = 0; k < kFiner; ++k) {
                a += sample(first_, step_, wave_) / kFiner;
                if (other_step_ > 0.0f) {
                    b += sample(second_, other_step_, wave_) / kFiner;
                }
            }
            smooth_ += 0.02f * (level_ - smooth_);
            if (sid) {
                filter_.next(a, cutoff_, resonance_);
                const float y = soft(1.1f * (filter_.low + 0.35f * filter_.band)) * smooth_;
                stereo[2u * i] = stereo[2u * i + 1u] = 0.42f * y;
            } else {
                stereo[2u * i] = 0.32f * smooth_ * (a + 0.55f * b);
                stereo[2u * i + 1u] = 0.32f * smooth_ * (0.55f * b + a);
            }
        }
    }

private:
    struct Part {
        float at = 0.0f;
        float ring = 0.0f;
        std::uint32_t bits = 0x7FFFu; // of the noise
        float value = 1.0f;
    };

    Machine machine_;
    Part first_;
    Part second_;
    StateFilter filter_;
    Envelope loud_;
    float note_ = 60.0f;
    float pitch_ = 60.0f;
    float step_ = 0.0f;
    float other_step_ = 0.0f;
    float level_ = 0.0f;
    float smooth_ = 0.0f; // against clicks
    float width_ = 0.5f;
    float cutoff_ = 1000.0f;
    float resonance_ = 0.0f;
    int wave_ = 0;
    int frame_ = 0;
    int until_frame_ = 0;
    bool accent_ = false;

    // The chips count whole steps of a clock, so high notes are a little off.
    float real(float frequency) const {
        const auto divided = [&](float clock, float most) {
            const float count = std::clamp(std::round(clock / frequency), 1.0f, most);
            return clock / count;
        };
        switch (machine_) {
        case Machine::kNes: return divided(1789773.0f / 16.0f, 2048.0f);
        case Machine::kGameBoy: return divided(131072.0f, 2048.0f);
        case Machine::kMasterSystem: return divided(3579545.0f / 32.0f, 1023.0f);
        case Machine::kPcEngine: return divided(3579545.0f / 32.0f, 4095.0f);
        case Machine::kPokey: return divided(63921.0f / 2.0f, 256.0f);
        default: return frequency;
        }
    }

    void tick(const Knobs& knobs, bool sid) {
        // The knobs that both kinds have, in their places
        const std::size_t decay = sid ? 5u : 2u;
        const float frame = 1.0f / 60.0f;
        const auto per_frame = [&](std::uint8_t knob, float low, float high) {
            return std::exp(-6.9078f * frame / between(low, high, part(knob)));
        };
        if (loud_.on) {
            const float level = part(knobs[decay + 1u]);
            loud_.value = level + (loud_.value - level) * per_frame(knobs[decay], 0.04f, 5.0f);
        } else {
            loud_.value *= per_frame(knobs[decay + 2u], 0.01f, 4.0f);
        }
        const int arp = std::min<int>(knobs[decay + 3u], 7);
        const int speed = 1 + (kKnobMax - knobs[decay + 4u]) / 16; // frames for each note
        const int notes = arp == 0 ? 1 : arp == 7 ? 2 : arp == 3 || arp == 4 ? 4 : 3;
        const int offset = kChords[arp][(frame_ / speed) % notes];
        const float vibrato = part(knobs[decay + 5u]);
        const float seconds = static_cast<float>(frame_) * frame;
        const float shake = 0.7f * vibrato * std::min(seconds * 3.0f, 1.0f)
            * std::sin(2.0f * kPi * 6.0f * seconds);
        pitch_ += 0.45f * (note_ - pitch_);
        float pitch = pitch_ + bend_ + static_cast<float>(offset) + shake;
        const float steps = accent_ ? 1.0f : 0.76f;
        if (sid) {
            wave_ = knobs[0];
            width_ = std::clamp(0.05f + 0.45f * part(knobs[1])
                                    + 0.4f * part(knobs[2]) * std::sin(2.0f * kPi * 0.9f * time_),
                                0.04f, 0.96f);
            time_ += frame;
            cutoff_ = between(90.0f, 11000.0f, part(knobs[3])) * (0.55f + 0.9f * loud_.value);
            resonance_ = 0.92f * part(knobs[4]);
            level_ = steps * std::round(loud_.value * 15.0f) / 15.0f;
        } else {
            const int start = knobs[1]; // 0 is the same wave
            wave_ = frame_ < 2 && start > 0 ? start - 1 : knobs[0];
            const float sweep = around(knobs[8]);
            pitch += std::fabs(sweep) < 0.02f ? 0.0f : 60.0f * sweep * std::fabs(sweep) * seconds * 4.0f;
            level_ = steps * std::round(loud_.value * 15.0f) / 15.0f;
            if (machine_ == Machine::kNes && wave_ == 4) { // its triangle is on or off
                level_ = loud_.value > 0.08f ? 0.85f : 0.0f;
            }
            const float apart = part(knobs[9]);
            other_step_ = apart > 0.01f
                ? std::min(real(std::min(note_frequency(pitch + 0.35f * apart), 14000.0f)) / (4.0f * kRate), 0.45f) : 0.0f;
        }
        pitch += sid ? 0.0f : 12.0f * std::round(2.0f * around(knobs[10]));
        if (!sid && other_step_ > 0.0f) {
            other_step_ *= power_of_two(std::round(2.0f * around(knobs[10])));
        }
        step_ = std::min(real(std::clamp(note_frequency(pitch), 16.0f, 14000.0f)) / (4.0f * kRate), 0.45f);
        ++frame_;
    }
    float time_ = 0.0f;

    static float pulse(float at, float width) { return (at < width ? 1.0f : -1.0f) - (2.0f * width - 1.0f); }

    // Bits that go around in a register.  Each chip has another one.
    static void shuffle(Part& part, unsigned tap, unsigned length) {
        const std::uint32_t bit = (part.bits ^ (part.bits >> tap)) & 1u;
        part.bits = (part.bits >> 1u) | (bit << (length - 1u));
        part.value = (part.bits & 1u) != 0u ? 1.0f : -1.0f;
    }

    // Noise is stepped faster than the note, so that notes sound like in the games.
    static float noise(Part& part, float step, float times, unsigned tap, unsigned length) {
        part.at += step * times;
        while (part.at >= 1.0f) {
            part.at -= 1.0f;
            shuffle(part, tap, length);
        }
        return 0.8f * part.value;
    }

    float sample(Part& part, float step, int wave) {
        const auto turn = [&] {
            part.at += step;
            const bool round = part.at >= 1.0f;
            part.at -= round ? 1.0f : 0.0f;
            return round;
        };
        constexpr float kWidths[4] = {0.125f, 0.25f, 0.5f, 0.75f};
        constexpr int kTables[4] = {0, 1, 3, 7};
        switch (machine_) {
        case Machine::kNes:
            if (wave == 5 || wave == 6) {
                return 1.7f * noise(part, step, 16.0f, wave == 5 ? 1u : 6u, 15u);
            }
            (void)turn();
            if (wave == 4) {
                return 1.5f * (std::floor(std::fabs(part.at - 0.5f) * 32.0f) / 7.5f - 1.0f);
            }
            return wave == 7 ? 1.1f * (std::floor(part.at * 7.0f) / 3.0f - 1.0f) // the VRC6's saw
                             : pulse(part.at, kWidths[wave & 3]);
        case Machine::kGameBoy:
            if (wave >= 8) {
                return 1.7f * noise(part, step, 16.0f, 1u, wave == 8 ? 15u : 7u);
            }
            (void)turn();
            return wave < 4 ? pulse(part.at, kWidths[wave]) : 1.2f * table(kTables[wave - 4], part.at);
        case Machine::kMasterSystem:
            if (wave == 1) {
                return noise(part, step, 16.0f, 3u, 16u);
            }
            (void)turn();
            return wave == 0 ? pulse(part.at, 0.5f) : pulse(part.at, 1.0f / 16.0f) * 1.3f;
        case Machine::kPcEngine:
            if (wave == 8) {
                return 1.7f * noise(part, step, 16.0f, 1u, 15u);
            }
            (void)turn();
            return wave == 7 ? pulse(part.at, 0.5f) : 1.2f * table(wave, part.at);
        case Machine::kPokey: {
            switch (wave) {
            case 1: return noise(part, step, 15.0f, 1u, 4u); // once around for each wave
            case 2: return noise(part, step, 31.0f, 2u, 5u);
            case 3: return noise(part, step, 31.0f / 7.0f, 2u, 5u);
            case 4: return 1.6f * noise(part, step, 16.0f, 5u, 17u);
            default: break;
            }
            (void)turn();
            return pulse(part.at, 0.5f);
        }
        default: break; // SID
        }
        if (wave == 3) {
            return noise(part, step, 16.0f, 5u, 23u);
        }
        (void)turn();
        const float triangle = 2.0f * std::fabs(2.0f * part.at - 1.0f) - 1.0f;
        const float saw = 2.0f * part.at - 1.0f;
        switch (wave) {
        case 0: return 1.3f * triangle;
        case 1: return saw;
        case 2: return pulse(part.at, width_);
        case 4: // a second voice turns it upside down
            part.ring += step * 2.76f;
            part.ring -= std::floor(part.ring);
            return 1.3f * triangle * (part.ring < 0.5f ? 1.0f : -1.0f);
        case 5: return part.at < width_ ? 1.3f * triangle : -1.0f; // both at once
        default: return part.at < width_ ? saw : -1.0f;
        }
    }
};

} // namespace

std::unique_ptr<Voice> make_voice(Machine machine) {
    switch (machine) {
    case Machine::kDrums909: return std::make_unique<Drums>(true);
    case Machine::kDrums808: return std::make_unique<Drums>(false);
    case Machine::kAnalog: return std::make_unique<Analog>();
    case Machine::kSuperSaw: return std::make_unique<SuperSaw>();
    case Machine::kPluck: return std::make_unique<Pluck>();
    case Machine::kFm: case Machine::kMegaDrive: case Machine::kAdLib:
        return std::make_unique<Fm>(machine);
    case Machine::kNes: case Machine::kGameBoy: case Machine::kSid: case Machine::kMasterSystem:
    case Machine::kPcEngine: case Machine::kPokey:
        return std::make_unique<Chip>(machine);
    case Machine::kFm1: return make_fm_voice();
    case Machine::kBassline: return std::make_unique<Bassline>();
    default: return make_other_voice(machine);
    }
}

} // namespace chipisizer::synth
