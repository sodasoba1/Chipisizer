// After famous keyboards and boxes: their oscillators, filters and habits, made from scratch.
#include "synth/dsp.hpp"
#include "synth/machines.hpp"
#include "synth/many_keys.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace chipisizer::synth {
namespace {

float wave_of(int wave, const Oscillator& oscillator, float step, float width = 0.5f) {
    switch (wave) {
    case 0: return oscillator.saw(step);
    case 1: return oscillator.pulse(step, width);
    case 2: return 1.2f * oscillator.triangle(step);
    default: return sine(oscillator.at);
    }
}

// --- One key at a time: the Subsequent 37 and the 2600 --------------------------------------------

class OneKey : public Voice {
public:
    explicit OneKey(bool patched) : patched_(patched) {}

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
    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        patched_ ? render_patched(stereo, frames, knobs) : render_thick(stereo, frames, knobs);
    }

private:
    bool patched_;
    bool fresh_ = true;
    bool accent_ = false;
    float pitch_ = 36.0f;
    float target_ = 36.0f;
    Oscillator a_;
    Oscillator b_{0.4f};
    Oscillator c_{0.7f};
    Oscillator clock_;
    float held_ = 0.0f;
    float pink_ = 0.0f;
    float last_ = 0.0f;
    float room_[3][1200] = {}; // a spring
    std::size_t room_at_[3] = {};
    Noise noise_;
    Ladder filter_;
    Envelope loud_;
    Envelope open_;

    // Two oscillators whose waves go from triangle over saw to a thin pulse
    static float morph(const Oscillator& oscillator, float step, float x) {
        if (x < 0.34f) {
            const float rest = x / 0.34f;
            return (1.0f - rest) * 1.2f * oscillator.triangle(step) + rest * oscillator.saw(step);
        }
        if (x < 0.67f) {
            const float rest = (x - 0.34f) / 0.33f;
            return (1.0f - rest) * oscillator.saw(step) + rest * oscillator.pulse(step, 0.5f);
        }
        return oscillator.pulse(step, 0.5f - 0.44f * (x - 0.67f) / 0.33f);
    }

    void render_thick(float* stereo, std::size_t frames, const Knobs& knobs) {
        const Times times(0.02f, part(knobs[8]), part(knobs[9]), 0.25f + 0.4f * part(knobs[8]));
        const float apart = around(knobs[1]);
        const float detune = std::fabs(apart) < 0.35f ? 0.6f * apart : std::round(apart * 12.0f);
        const float cutoff = between(45.0f, 11000.0f, part(knobs[4])) * (accent_ ? 1.5f : 1.0f);
        const float resonance = 0.99f * part(knobs[5]);
        const float drive = 1.0f + 7.0f * part(knobs[6]) * part(knobs[6]);
        const float glide = 1.0f - fall(between(0.004f, 0.9f, part(knobs[10])));
        for (std::size_t i = 0; i < frames; ++i) {
            pitch_ += glide * (target_ - pitch_);
            const float step = note_frequency(pitch_ + bend_) / kRate;
            const float second = note_frequency(pitch_ + bend_ + detune) / kRate;
            (void)a_.move(step);
            (void)b_.move(second);
            (void)c_.move(0.5f * step);
            float x = 0.5f * morph(a_, step, part(knobs[0])) + 0.5f * morph(b_, second, part(knobs[0]))
                + 0.7f * part(knobs[2]) * c_.pulse(0.5f * step, 0.5f) + 0.5f * part(knobs[3]) * noise_.next();
            x = soft(drive * 0.7f * x);
            const float open = open_.next(times.rise, times.fall_a, 0.5f * times.level, times.fall_b);
            const float loud = loud_.next(times.rise, times.fall_a, times.level, times.fall_b);
            float y = filter_.next(x, std::clamp(cutoff * power_of_two(6.0f * part(knobs[7]) * open), 30.0f, 16000.0f), resonance, false);
            y = soft((0.8f + 0.25f * drive) * y) * loud;
            stereo[2u * i] = stereo[2u * i + 1u] = (accent_ ? 0.95f : 0.75f) * y;
        }
    }

    // Cables between everything: a ring modulator, one oscillator on the other, sample and hold
    void render_patched(float* stereo, std::size_t frames, const Knobs& knobs) {
        const Times times(part(knobs[9]), part(knobs[10]), 0.45f, 0.4f * part(knobs[10]) + 0.15f);
        const float detune = std::round(24.0f * around(knobs[0])) + 0.07f;
        const float ring = part(knobs[1]);
        const float change = 6.0f * part(knobs[2]) * part(knobs[2]);
        const float cutoff = between(50.0f, 12000.0f, part(knobs[4])) * (accent_ ? 1.5f : 1.0f);
        const float resonance = 0.985f * part(knobs[5]);
        const float held = part(knobs[7]);
        const float clock = between(1.5f, 16.0f, held) / kRate;
        const float spring = part(knobs[8]);
        for (std::size_t i = 0; i < frames; ++i) {
            pitch_ += 0.004f * (target_ - pitch_);
            const float white = noise_.next();
            pink_ += 0.12f * (white - pink_);
            if (clock_.move(clock)) {
                held_ = white;
            }
            const float second = note_frequency(pitch_ + bend_ + detune) / kRate;
            (void)b_.move(second);
            const float other = sine(b_.at);
            const float step = std::clamp(note_frequency(pitch_ + bend_) * (1.0f + change * other) / kRate, 0.00001f, 0.45f);
            (void)a_.move(step);
            (void)c_.move(0.5f * second);
            const float one = a_.saw(step);
            const float two = b_.pulse(second, 0.5f);
            const float x = (1.0f - ring) * (0.55f * one + 0.4f * two + 0.35f * c_.saw(0.5f * second)) + 1.3f * ring * one * other
                + part(knobs[3]) * (0.4f * white + 1.6f * pink_);
            const float open = open_.next(times.rise, times.fall_a, 0.25f, times.fall_b);
            const float loud = loud_.next(times.rise, times.fall_a, times.level, times.fall_b);
            const float up = 6.0f * part(knobs[6]) * open + 3.5f * held * held_;
            const float y = loud * soft(1.4f * filter_.next(0.7f * x, std::clamp(cutoff * power_of_two(up), 30.0f, 16000.0f), resonance, false));
            float sides[2] = {};
            constexpr std::size_t kLengths[3] = {1187, 947, 743};
            for (std::size_t line = 0; line < 3u; ++line) { // thin and it bounces
                float& slot = room_[line][room_at_[line]];
                const float back = slot;
                sides[line % 2u] += back;
                last_ += 0.45f * (back - last_);
                slot = 0.82f * last_ * (line == 1u ? -1.0f : 1.0f) + 0.5f * spring * y;
                room_at_[line] = (room_at_[line] + 1u) % kLengths[line];
            }
            stereo[2u * i] = 0.72f * y + 0.6f * spring * sides[0];
            stereo[2u * i + 1u] = 0.72f * y + 0.6f * spring * (sides[1] + 0.4f * sides[0]);
        }
    }
};

// --- The CS-80: two layers through a high and a low filter ------------------------------------------

struct CsKey : KeyState {
    Oscillator layers[2] = {{0.0f}, {0.5f}};
    StateFilter high[2];
    StateFilter low[2];
    Envelope open;
    float drift = 0.0f;
    float since = 0.0f;

    void start(const Knobs&) {
        open.value = 0.0f;
        open.start();
        since = 0.0f;
        drift = 0.04f * std::sin(static_cast<float>(age) * 2.4f); // no two keys are quite the same
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        const Times times(part(knobs[7]), 0.75f, 0.8f, part(knobs[9]));
        const float opens = 1.0f / (between(0.004f, 2.0f, part(knobs[7])) * 1.3f * kRate);
        const float closes = fall(between(0.1f, 5.0f, part(knobs[8])));
        note += 0.03f * (target - note);
        const float apart = 0.35f * part(knobs[4]);
        const float base = note + bend + drift;
        const float steps[2] = {note_frequency(base - 0.5f * apart) / kRate, note_frequency(base + 0.5f * apart) / kRate};
        const float cutoff = between(130.0f, 9000.0f, part(knobs[0]));
        const float resonance = 0.88f * part(knobs[1]);
        const float under = between(15.0f, 1500.0f, part(knobs[2]));
        const float ring = part(knobs[5]);
        const float width = 0.5f + 0.4f * part(knobs[10]) * sine(since * 0.6f + drift * 9.0f);
        since += static_cast<float>(frames) / kRate;
        const float strength = accent ? 0.72f : 0.5f;
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            const float gain = strength * loud.next(times.rise, times.fall_a, times.level, times.fall_b);
            const float now = open.next(opens, closes, 0.35f, times.fall_b);
            const float opened = std::clamp(cutoff * power_of_two((accent ? 3.4f : 2.6f) * part(knobs[6]) * now), 80.0f, 16000.0f);
            float sides[2];
            for (std::size_t layer = 0; layer < 2u; ++layer) {
                (void)layers[layer].move(steps[layer]);
                const float x = layer == 0u ? layers[0].saw(steps[0])
                                            : 0.6f * layers[1].saw(steps[1]) + 0.5f * layers[1].pulse(steps[1], width);
                high[layer].next(x, under, 0.1f);
                low[layer].next(high[layer].high, opened, resonance);
                sides[layer] = low[layer].low + 0.6f * part(knobs[3]) * sine(layers[layer].at);
            }
            const float both = sides[0] * sides[1] * 1.6f;
            stereo[2u * i] += gain * ((1.0f - ring) * (0.8f * sides[0] + 0.35f * sides[1]) + ring * both);
            stereo[2u * i + 1u] += gain * ((1.0f - ring) * (0.35f * sides[0] + 0.8f * sides[1]) + ring * both);
            lately = std::max(lately, gain);
        }
    }
};
class Cs80 : public ManyKeys<CsKey, 8> {};

// --- The Prophet-5 ---------------------------------------------------------------------------------

struct ProphetKey : KeyState {
    Oscillator a;
    Oscillator b{0.3f};
    FourPole filter;
    Envelope open;
    float drift = 0.0f;

    void start(const Knobs&) {
        open.value *= 0.2f;
        open.start();
        drift = 0.05f * std::sin(static_cast<float>(age) * 1.7f);
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        const Times times(part(knobs[8]), part(knobs[9]), 0.65f, part(knobs[10]));
        note += 0.04f * (target - note);
        const float apart = around(knobs[2]);
        const float detune = std::fabs(apart) < 0.35f ? 0.6f * apart : std::round(12.0f * apart);
        const bool sync = knobs[3] != 0;
        const float poly = part(knobs[4]);
        const float base = note_frequency(note + bend + drift);
        const float second = std::min(note_frequency(note + bend + detune - drift) / kRate, 0.4f);
        const float cutoff = between(90.0f, 13000.0f, part(knobs[5])) * (accent ? 1.4f : 1.0f);
        const float resonance = 1.04f * part(knobs[6]);
        const float strength = accent ? 0.62f : 0.45f;
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            const float now = open.next(times.rise, times.fall_a, 0.4f, times.fall_b);
            const float gain = strength * loud.next(times.rise, times.fall_a, times.level, times.fall_b);
            const bool round = b.move(second);
            const float other = wave_of(knobs[1], b, second);
            // Its envelope and the second oscillator turn the first one.
            const float moved = 1.0f + poly * ((sync ? 2.6f : 0.0f) * now + (sync ? 0.0f : 1.6f) * other * (0.3f + now));
            const float step = std::clamp(base * moved / kRate, 0.00001f, 0.4f);
            (void)a.move(step);
            if (sync && round) {
                a.at = b.at / std::max(second, 1e-6f) * step;
                a.at -= std::floor(a.at);
            }
            const float x = 0.6f * wave_of(knobs[0], a, step) + 0.5f * other;
            const float opened = std::clamp(cutoff * power_of_two(5.5f * part(knobs[7]) * now), 60.0f, 16000.0f);
            const float y = 1.9f * gain * filter.next(0.9f * x, opened, resonance, 0.12f);
            stereo[2u * i] += y;
            stereo[2u * i + 1u] += y;
            lately = std::max(lately, gain);
        }
    }
};
class Prophet : public ManyKeys<ProphetKey, 5> {};

// --- The Juno-60 -----------------------------------------------------------------------------------

// Its times, corners and chorus as they were measured on a real one by Andy Harman, see
// github.com/pendragon-andyh/Juno60.
struct JunoKey : KeyState {
    Oscillator wave;
    Oscillator sub;
    FourPole filter;
    Noise noise;
    float hiss = 0.0f;
    float under = 0.0f;
    float slow = 0.0f;

    void start(const Knobs&) {}
    static float attack(float slider) { return 0.001f + (std::exp(5.0f * slider) - 1.0f) / 147.41f * 3.25f; }
    static float release(float slider) { return 0.002f + (std::exp(4.0f * slider) - 1.0f) / 53.6f * slider * 17.46f; }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        const float rise = 1.0f / (attack(part(knobs[8])) * kRate);
        const float decay = fall(1.97f * release(0.6f)); // to a thousandth, not to the end of the slider's time
        const float let_go = fall(1.97f * release(part(knobs[9])));
        note += 0.3f * (target - note);
        const float step = std::min(note_frequency(note + bend) / kRate, 0.4f); // from one clock: no drift
        slow += 0.9f * static_cast<float>(frames) / kRate;
        const float width = 0.5f - 0.45f * part(knobs[2]) * (0.5f + 0.5f * sine(slow));
        const float cutoff = between(50.0f, 18000.0f, part(knobs[5])) * (accent ? 1.4f : 1.0f);
        const float resonance = 1.03f * part(knobs[6]);
        constexpr float kCorners[4] = {0.0f, 154.0f, 339.0f, 720.0f}; // of the slider with four places
        const float corner_ = kCorners[(knobs[4] * 3 + 63) / 127];
        const float keeps = 1.0f - std::exp(-2.0f * kPi * corner_ / kRate);
        const float strength = accent ? 0.60f : 0.44f;
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            (void)wave.move(step);
            (void)sub.move(0.5f * step);
            hiss += 0.48f * (noise.next() - hiss); // 5 kHz
            const float x = 0.55f * part(knobs[0]) * wave.saw(step) + 0.55f * part(knobs[1]) * wave.pulse(step, width)
                + 0.6f * part(knobs[3]) * sub.pulse(0.5f * step, 0.5f) + 0.006f * hiss;
            const float now = loud.next(rise, decay, 0.62f, let_go); // one for both
            const float opened = std::clamp(cutoff * power_of_two(5.5f * part(knobs[7]) * now), 40.0f, 18000.0f);
            const float y = filter.next(0.75f * x, opened, resonance, 0.15f);
            under += keeps * (y - under);
            const float out = 2.35f * strength * now * (y - under);
            stereo[2u * i] += out;
            stereo[2u * i + 1u] += out;
            lately = std::max(lately, strength * now);
        }
    }
};
class Juno : public ManyKeys<JunoKey, 6> {
    Chorus chorus_;
    void finish(float* stereo, std::size_t frames, const Knobs& knobs) override {
        if (knobs[10] == 0) {
            return;
        }
        const bool both = knobs[10] == 3; // quick, shallow and the same on both sides
        const float hertz = both ? 9.75f : knobs[10] == 1 ? 0.513f : 0.863f;
        const float middle = (both ? 0.0035f : 0.003505f) * kRate;
        const float depth = (both ? 0.0002f : 0.001845f) * kRate;
        for (std::size_t i = 0; i < frames; ++i) {
            float left = 0.0f;
            float right = 0.0f;
            chorus_.next(stereo[2u * i], hertz, middle, depth, left, right);
            stereo[2u * i] = 0.72f * (stereo[2u * i] + left);
            stereo[2u * i + 1u] = 0.72f * (stereo[2u * i + 1u] + (both ? left : right));
        }
    }
};

// --- The Virus ---------------------------------------------------------------------------------------

struct VirusKey : KeyState {
    Oscillator saws[6] = {{0.1f}, {0.6f}, {0.3f}, {0.8f}, {0.45f}, {0.95f}};
    Oscillator sub;
    StateFilter low[2];
    StateFilter high[2];
    Envelope open;

    void start(const Knobs&) {
        open.value *= 0.2f;
        open.start();
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        constexpr float kApart[6] = {-0.12f, 0.11f, -0.05f, 0.06f, -0.2f, 0.19f};
        const Times times(part(knobs[8]), part(knobs[9]), 0.6f, part(knobs[10]));
        note += 0.05f * (target - note);
        const int count = 1 + static_cast<int>(5.0f * part(knobs[0]) + 0.5f);
        const float spread = 2.2f * part(knobs[1]);
        float steps[6];
        for (int i = 0; i < count; ++i) {
            steps[i] = std::min(note_frequency(note + bend + (count == 1 ? 0.0f : spread * kApart[i])) / kRate, 0.4f);
        }
        const float below = 0.5f * note_frequency(note + bend) / kRate;
        const float cutoff = between(90.0f, 15000.0f, part(knobs[3]));
        const float under = between(15.0f, 3000.0f, part(knobs[4]));
        const float resonance = 0.93f * part(knobs[5]);
        const float hot = 1.0f + 9.0f * part(knobs[6]);
        const float change = 0.35f * part(knobs[2]);
        const float level = 0.75f / std::sqrt(static_cast<float>(count));
        const float strength = accent ? 0.55f : 0.42f;
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            (void)sub.move(below);
            const float inner = change * sine(3.0f * sub.at * 2.0f);
            float sides[2] = {};
            for (int saw = 0; saw < count; ++saw) {
                (void)saws[saw].move(steps[saw]);
                float y = saws[saw].saw(steps[saw]);
                if (change > 0.003f) {
                    y = (1.0f - part(knobs[2])) * y + part(knobs[2]) * 1.3f * sine(saws[saw].at + inner * 2.0f);
                }
                sides[saw % 2] += y * (count == 1 ? 0.7f : 0.9f);
                sides[1 - saw % 2] += y * (count == 1 ? 0.7f : 0.45f);
            }
            const float now = open.next(times.rise, times.fall_a, 0.35f, times.fall_b);
            const float gain = strength * loud.next(times.rise, times.fall_a, times.level, times.fall_b);
            const float opened = std::clamp(cutoff * power_of_two(5.0f * part(knobs[7]) * (now - 0.2f)) * (accent ? 1.3f : 1.0f), 60.0f, 17000.0f);
            for (std::size_t side = 0; side < 2u; ++side) {
                const float x = level * sides[side] + 0.25f * sub.pulse(below, 0.5f);
                low[side].next(x, opened, resonance);
                high[side].next(low[side].low, under, 0.15f);
                stereo[2u * i + side] += gain * soft(hot * high[side].high) * (1.6f / (1.0f + 0.16f * hot));
            }
            lately = std::max(lately, gain);
        }
    }
};
class Virus : public ManyKeys<VirusKey, 6> {};

// --- The Volca Keys: three oscillators, one filter -----------------------------------------------------

class Volca : public Voice {
public:
    bool many_keys() const override { return true; }
    void play(const Step& step, bool glide, const Knobs&) override {
        const int hand = hands();
        if (hand == 0) {
            notes_[0] = notes_[1] = notes_[2] = static_cast<float>(step.note);
            count_ = 1;
            begin(!glide, step.accent);
        }
        sequenced_ = true;
    }
    void release() override {
        sequenced_ = false;
        if (hands() == 0) {
            loud_.stop();
            open_.stop();
        }
    }
    void press(int note, bool accent, const Knobs&) override {
        keys_[next_++ % keys_.size()] = note;
        spread();
        begin(true, accent);
    }
    void lift(int note) override {
        std::replace(keys_.begin(), keys_.end(), note, 0);
        if (hands() > 0) {
            spread();
        } else if (!sequenced_) {
            loud_.stop();
            open_.stop();
        }
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        constexpr float kVoices[6][3] = {{0, 0, 0}, {0, 0, 0}, {0, 12, -12}, {0, 7, 12}, {0, 0, 0}, {0, 0, 0}};
        const int voicing = std::min<int>(knobs[0], 5);
        const float apart = 0.6f * part(knobs[1]) * part(knobs[1]);
        const float glide = 1.0f - fall(between(0.003f, 0.8f, part(knobs[2])));
        const Times times(part(knobs[6]), part(knobs[7]), part(knobs[8]), 0.6f * part(knobs[7]));
        const float cutoff = between(80.0f, 12000.0f, part(knobs[4]));
        const float resonance = 0.96f * part(knobs[5]);
        const float speed = between(0.2f, 25.0f, part(knobs[9])) / kRate;
        for (std::size_t i = 0; i < frames; ++i) {
            slow_ += speed;
            slow_ -= std::floor(slow_);
            float y[3];
            for (std::size_t each = 0; each < 3u; ++each) {
                pitches_[each] += glide * (notes_[each] - pitches_[each]);
                const float detune = apart * (static_cast<float>(each) - 1.0f);
                const float step = std::min(note_frequency(pitches_[each] + kVoices[voicing][each] + bend_ + detune) / kRate, 0.4f);
                (void)saws_[each].move(step);
                y[each] = voicing >= 4 ? saws_[each].pulse(step, 0.5f) : saws_[each].saw(step);
            }
            const float x = voicing >= 4 ? 0.8f * y[0] * y[1] + 0.4f * y[2] : 0.45f * (y[0] + y[1] + y[2]);
            const float now = open_.next(times.rise, times.fall_a, 0.5f * times.level, times.fall_b);
            const float gain = loud_.next(times.rise, times.fall_a, times.level, times.fall_b) * (accent_ ? 0.8f : 0.6f);
            const float up = 5.0f * part(knobs[3]) * now + 2.5f * part(knobs[10]) * (4.0f * std::fabs(slow_ - 0.5f) - 1.0f);
            filter_.next(soft(x), std::clamp(cutoff * power_of_two(up), 50.0f, 16000.0f), resonance);
            stereo[2u * i] = stereo[2u * i + 1u] = gain * soft(1.2f * filter_.low);
        }
    }

private:
    Oscillator saws_[3] = {{0.0f}, {0.35f}, {0.7f}};
    std::array<int, 3> keys_{}; // by hand; 0 is none
    std::array<float, 3> notes_{60.0f, 60.0f, 60.0f};
    std::array<float, 3> pitches_{60.0f, 60.0f, 60.0f};
    std::size_t next_ = 0;
    int count_ = 0;
    bool sequenced_ = false;
    bool accent_ = false;
    StateFilter filter_;
    Envelope loud_;
    Envelope open_;
    float slow_ = 0.0f;

    int hands() const { return static_cast<int>(std::count_if(keys_.begin(), keys_.end(), [](int key) { return key != 0; })); }
    void spread() { // the oscillators go to the keys that are held
        std::vector<int> held;
        for (const int key : keys_) {
            if (key != 0) {
                held.push_back(key);
            }
        }
        for (std::size_t i = 0; i < notes_.size() && !held.empty(); ++i) {
            notes_[i] = static_cast<float>(held[i % held.size()]);
        }
    }
    void begin(bool again, bool accent) {
        accent_ = accent;
        if (again) {
            loud_.start();
            open_.value *= 0.3f;
            open_.start();
        }
    }
};

// --- Tape keys, as in the Mellotron, and layers, as in the JV-1080 ---------------------------------------
//
// Both play loops.  They are calculated from harmonics, so nobody's recordings are in here.

constexpr std::size_t kLoop = 24000; // half a second
constexpr int kReels = 8;

struct Loops {
    std::array<std::vector<float>, kReels> all;

    Loops() {
        struct Kind {
            int players;   // that are not quite together
            float slope;   // how fast the harmonics get weaker
            float odd;     // how strong the even ones are
            float formant; // a resonance, by harmonic
            float breath;
            float shake;
        };
        // flutes, violins, choir, brass, cello, organ, sax, bells
        constexpr Kind kKinds[kReels] = {
            {2, 2.4f, 0.5f, 2.0f, 0.10f, 0.5f}, {5, 1.05f, 1.0f, 6.0f, 0.03f, 0.6f},
            {6, 1.6f, 0.9f, 3.0f, 0.06f, 0.4f}, {3, 0.9f, 1.0f, 4.0f, 0.01f, 0.2f},
            {2, 1.1f, 0.8f, 3.0f, 0.03f, 0.7f}, {1, 1.3f, 0.3f, 8.0f, 0.02f, 0.0f},
            {1, 0.8f, 0.7f, 5.0f, 0.05f, 0.5f}, {1, 0.4f, 0.2f, 9.0f, 0.0f, 0.0f}};
        // Whole waves in the loop, near C4
        constexpr int kWaves = 131;
        std::vector<float> sines(kLoop);
        for (std::size_t i = 0; i < kLoop; ++i) {
            sines[i] = std::sin(2.0f * kPi * static_cast<float>(i) / static_cast<float>(kLoop));
        }
        Noise noise;
        for (std::size_t number = 0; number < all.size(); ++number) {
            const Kind& kind = kKinds[number];
            std::vector<float>& to = all[number];
            to.assign(kLoop, 0.0f);
            for (int harmonic = 1; harmonic <= 20; ++harmonic) {
                const auto h = static_cast<float>(harmonic);
                const float amount = std::pow(h, -kind.slope) * (harmonic % 2 == 0 ? kind.odd : 1.0f)
                    * (1.0f + 1.8f * std::exp(-(h - kind.formant) * (h - kind.formant) / 5.0f));
                for (int player = 0; player < kind.players; ++player) {
                    // Players that beat slowly: one wave more or less in the loop
                    const int waves = number == 7u ? static_cast<int>(131.0f * h * std::sqrt(1.0f + 0.02f * h * h))
                                                   : kWaves * harmonic + (player - kind.players / 2) * (harmonic + 1) / 2;
                    if (waves <= 0 || static_cast<float>(waves) > 0.45f * static_cast<float>(kLoop)) {
                        continue;
                    }
                    auto place = static_cast<std::size_t>(12000.0f + 11999.0f * noise.next());
                    const float level = amount / std::sqrt(static_cast<float>(kind.players));
                    for (std::size_t i = 0; i < kLoop; ++i) {
                        to[i] += level * sines[place];
                        place = (place + static_cast<std::size_t>(waves)) % kLoop;
                    }
                }
            }
            float dull = 0.0f;
            float most = 0.0f;
            for (std::size_t i = 0; i < kLoop; ++i) {
                dull += 0.25f * (noise.next() - dull);
                const float slow = 1.0f + 0.12f * kind.shake * sines[(3u * i) % kLoop];
                to[i] = to[i] * slow + 6.0f * kind.breath * dull;
                most = std::max(most, std::fabs(to[i]));
            }
            for (float& sample : to) {
                sample *= 0.95f / most;
            }
        }
    }
    // Hertz of a loop.  With an even number of players one more is below the note than above it.
    static float base(int reel) {
        const bool even = reel == 0 || reel == 2 || reel == 4;
        return 2.0f * (131.0f - (even ? 0.5f : 0.0f));
    }
};
const Loops& loops() {
    static const Loops kAll;
    return kAll;
}

float read_loop(const std::vector<float>& loop, float at) {
    const auto index = static_cast<std::size_t>(at);
    const float a = loop[index % kLoop];
    return a + (at - static_cast<float>(index)) * (loop[(index + 1u) % kLoop] - a);
}

struct TapeKey : KeyState {
    float at = 0.0f;
    float played = 0.0f; // seconds; a tape is eight long
    float wow = 0.0f;
    float dull = 0.0f;
    float bass = 0.0f;
    Noise noise;

    void start(const Knobs&) {
        at = static_cast<float>((age * 7919u) % kLoop);
        played = 0.0f;
        wow = static_cast<float>(age % 17u) / 17.0f;
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        const std::vector<float>& loop = loops().all[static_cast<std::size_t>(std::min<int>(knobs[0], kReels - 1))];
        const Times times(0.25f * part(knobs[4]) + 0.05f, 0.9f, 1.0f, part(knobs[5]));
        const float seconds = static_cast<float>(frames) / kRate;
        wow += 0.7f * seconds;
        played += seconds;
        note += 0.05f * (target - note);
        const float flutter = part(knobs[2]) * (0.35f * sine(wow) + 0.12f * sine(wow * 9.3f));
        const float start_up = -3.0f * std::exp(-played * 40.0f); // the wheel has to catch the tape
        const float slower = knobs[6] != 0 ? -12.0f : 0.0f;
        const float step = note_frequency(note + bend + flutter + start_up + slower) / Loops::base(knobs[0]);
        const float tone = between(0.05f, 0.95f, part(knobs[1]));
        const float age_of_tape = part(knobs[3]);
        const float limit = knobs[7] != 0 && played > 8.0f ? 0.0f : 1.0f;
        const float strength = accent ? 0.6f : 0.45f;
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            at += step;
            at -= at >= static_cast<float>(kLoop) ? static_cast<float>(kLoop) : 0.0f;
            const float hiss = noise.next();
            bass += 0.0015f * (hiss - bass);
            const float worn = 1.0f - 6.0f * age_of_tape * std::fabs(bass);
            dull += tone * (soft((1.0f + age_of_tape) * read_loop(loop, at)) * worn + 0.02f * age_of_tape * hiss - dull);
            const float gain = strength * limit * loud.next(times.rise, times.fall_a, times.level, times.fall_b);
            stereo[2u * i] += gain * dull;
            stereo[2u * i + 1u] += gain * dull;
            lately = std::max(lately, gain);
        }
    }
};
class Tape : public ManyKeys<TapeKey, 8> {};

struct LayerKey : KeyState {
    float at[3] = {0.0f, 9000.0f, 17000.0f};
    float time = 0.0f;
    float hit_at = 0.0f;
    float other_at = 0.0f;
    StateFilter filters[2];
    Envelope open;
    Noise noise;

    void start(const Knobs&) {
        time = hit_at = other_at = 0.0f;
        open.value = 0.0f;
        open.start();
    }
    // The first moments of a sound
    float hit(int kind, float hertz) {
        const auto gone = [&](float seconds) { return power_of_two(-9.96578f * time / seconds); };
        hit_at += hertz / kRate;
        hit_at -= std::floor(hit_at);
        other_at += hertz * 3.51f / kRate;
        other_at -= std::floor(other_at);
        switch (kind) {
        case 1: return (sine(hit_at * 1.0f + 0.35f * sine(other_at) * gone(0.2f)) + 0.35f * noise.next() * gone(0.012f)) * gone(1.2f); // hammer
        case 2: return (sine(hit_at) + 0.8f * sine(other_at)) * gone(0.35f);         // bell
        case 3: return 1.2f * noise.next() * gone(0.05f);                            // breath
        case 4: return soft(3.0f * sine(hit_at + 0.6f * sine(other_at) * gone(0.03f))) * gone(0.28f); // pluck
        case 5: return sine(hit_at * 4.0f) * gone(0.06f) + sine(hit_at) * gone(0.4f); // mallet
        case 6: return (hit_at < 0.5f ? 1.0f : -1.0f) * gone(0.09f);                 // key click
        default: return 0.0f;
        }
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        const std::vector<float>& loop = loops().all[static_cast<std::size_t>(std::min<int>(knobs[1], kReels - 1))];
        const Times times(part(knobs[6]), part(knobs[7]), part(knobs[8]), part(knobs[9]));
        note += 0.05f * (target - note);
        const float hertz = note_frequency(note + bend);
        const float steps[3] = {hertz / Loops::base(knobs[1]), 1.0035f * hertz / Loops::base(knobs[1]), 0.9965f * hertz / Loops::base(knobs[1])};
        const float cutoff = between(150.0f, 17000.0f, part(knobs[3])) * (accent ? 1.4f : 1.0f);
        const float resonance = 0.88f * part(knobs[4]);
        const float balance = part(knobs[2]);
        const float strength = accent ? 0.9f : 0.68f;
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            float values[3];
            for (std::size_t each = 0; each < 3u; ++each) {
                at[each] += steps[each];
                at[each] -= at[each] >= static_cast<float>(kLoop) ? static_cast<float>(kLoop) : 0.0f;
                values[each] = read_loop(loop, at[each]);
            }
            const float first = (1.0f - balance) * 1.2f * hit(knobs[0], hertz);
            time += 1.0f / kRate;
            const float now = open.next(times.rise, times.fall_a, 0.4f, times.fall_b);
            const float body = balance * loud.next(times.rise, times.fall_a, times.level, times.fall_b);
            const float opened = std::clamp(cutoff * power_of_two(4.0f * part(knobs[5]) * (now - 0.3f)), 80.0f, 18000.0f);
            filters[0].next(first + body * (0.6f * values[0] + 0.7f * values[1]), opened, resonance);
            filters[1].next(first + body * (0.6f * values[0] + 0.7f * values[2]), opened, resonance);
            const float gate = down ? 1.0f : loud.value;
            stereo[2u * i] += strength * filters[0].low * (body > 0.0f ? 1.0f : gate);
            stereo[2u * i + 1u] += strength * filters[1].low * (body > 0.0f ? 1.0f : gate);
            lately = std::max({lately, 0.5f * body, 0.5f * std::fabs(first)});
        }
    }
};
class Rompler : public ManyKeys<LayerKey, 8> {
    Chorus chorus_;
    void finish(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const float wet = 0.7f * part(knobs[10]);
        for (std::size_t i = 0; wet > 0.005f && i < frames; ++i) {
            float left = 0.0f;
            float right = 0.0f;
            chorus_.next(0.5f * (stereo[2u * i] + stereo[2u * i + 1u]), 0.7f, 500.0f, 110.0f, left, right);
            stereo[2u * i] = (1.0f - 0.4f * wet) * stereo[2u * i] + wet * left;
            stereo[2u * i + 1u] = (1.0f - 0.4f * wet) * stereo[2u * i + 1u] + wet * right;
        }
    }
};

// --- A pocket full of small engines, as in the OP-1 and the NTS-1 ----------------------------------------

struct PocketKey : KeyState {
    float at[6] = {};
    float lines[2][2048] = {};
    std::size_t line_at = 0;
    float dull = 0.0f;
    float held = 0.0f;
    float time = 0.0f;
    StateFilter filter;
    Noise noise;

    void start(const Knobs& knobs) {
        time = 0.0f;
        if (knobs[0] == 4) { // a string gets its push
            const auto length = static_cast<std::size_t>(std::clamp(kRate / note_frequency(note + octaves(knobs[10])), 8.0f, 2040.0f));
            for (std::size_t i = 0; i < length; ++i) {
                dull += (0.1f + 0.9f * part(knobs[1])) * (noise.next() - dull);
                lines[0][(line_at + 2048u - length + i) % 2048u] = 0.9f * dull;
            }
        }
    }
    float turn(int number, float step) {
        at[number] += step;
        at[number] -= std::floor(at[number]);
        return at[number];
    }
    float engine(const Knobs& knobs, float step) {
        const float shape = part(knobs[1]);
        const float other = part(knobs[2]);
        switch (knobs[0]) {
        case 0: { // a cluster of saws
            float y = 0.0f;
            for (int i = 0; i < 6; ++i) {
                const float mine = step * (1.0f + 0.02f * shape * (static_cast<float>(i) - 2.5f));
                const float x = turn(i, mine);
                y += (2.0f * x - 1.0f - corner(x, mine)) * (i % 2 == 0 ? 1.0f : other);
            }
            return 0.34f * y;
        }
        case 1: { // digital: few steps
            const float x = turn(0, step);
            const float levels = 2.0f + std::floor(14.0f * (1.0f - shape));
            const auto bits = static_cast<unsigned>(x * 256.0f);
            const float mixed = static_cast<float>((bits ^ static_cast<unsigned>(other * 255.0f)) & 255u) / 127.5f - 1.0f;
            return 0.7f * std::round(mixed * levels) / levels;
        }
        case 2: { // two pulses
            const float a = turn(0, step);
            const float b = turn(1, step * (1.0f + 0.012f * other));
            const float width = 0.5f - 0.45f * shape;
            return 0.45f * ((a < width ? 1.0f : -1.0f) + corner(a, step) + (b < width ? 1.0f : -1.0f) + corner(b, step)) - 0.9f * (width - 0.5f);
        }
        case 3: { // folds
            const float x = (1.0f + 5.0f * shape) * sine(turn(0, step)) + 1.2f * other;
            return 0.75f * sine(0.25f * x);
        }
        case 4: { // a string
            const float length = std::clamp(1.0f / step - 0.5f, 8.0f, 2040.0f);
            float place = static_cast<float>(line_at) + 2048.0f - length;
            const auto whole = static_cast<std::size_t>(place);
            const float a = lines[0][whole % 2048u];
            const float x = a + (place - static_cast<float>(whole)) * (lines[0][(whole + 1u) % 2048u] - a);
            dull += (0.35f + 0.6f * shape) * (x - dull);
            lines[0][line_at] = dull * (0.99f + 0.0098f * other);
            line_at = (line_at + 1u) % 2048u;
            return 1.3f * x;
        }
        case 5: { // held noise that has a pitch
            if (at[0] + step * (2.0f + 14.0f * shape) >= 1.0f) {
                held = other * noise.next() + (1.0f - other) * sine(turn(1, step * 8.0f));
            }
            (void)turn(0, step * (2.0f + 14.0f * shape));
            return 0.7f * held;
        }
        case 6: { // one that starts another again
            if (at[0] + step >= 1.0f) {
                at[1] = 0.0f;
            }
            (void)turn(0, step);
            const float x = turn(1, step * (1.0f + 7.0f * shape));
            return 0.7f * ((1.0f - other) * (2.0f * x - 1.0f) + other * sine(x));
        }
        default: { // two sines, one inside the other
            const float inner = sine(turn(1, step * (1.0f + std::floor(8.0f * other))));
            return 0.8f * sine(turn(0, step) + 1.1f * shape * inner);
        }
        }
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        const Times times(part(knobs[6]), part(knobs[7]), part(knobs[8]), part(knobs[9]));
        note += 0.05f * (target - note);
        const float step = std::min(note_frequency(note + bend + octaves(knobs[10])) / kRate, 0.24f);
        const float cutoff = between(100.0f, 17000.0f, part(knobs[3])) * (accent ? 1.4f : 1.0f);
        const float strength = accent ? 0.55f : 0.42f;
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            filter.next(engine(knobs, step), cutoff, 0.92f * part(knobs[4]));
            const float gain = strength * loud.next(times.rise, times.fall_a, times.level, times.fall_b);
            stereo[2u * i] += gain * filter.low;
            stereo[2u * i + 1u] += gain * filter.low;
            lately = std::max(lately, gain);
        }
    }
};
class Pocket : public ManyKeys<PocketKey, 6> {
    Chorus chorus_;
    void finish(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const float wet = part(knobs[5]);
        for (std::size_t i = 0; wet > 0.01f && i < frames; ++i) {
            float left = 0.0f;
            float right = 0.0f;
            chorus_.next(stereo[2u * i], 0.25f + 1.2f * wet, 260.0f, 160.0f * wet, left, right);
            stereo[2u * i] = 0.8f * stereo[2u * i] + 0.6f * wet * left;
            stereo[2u * i + 1u] = 0.8f * stereo[2u * i + 1u] + 0.6f * wet * right;
        }
    }
};

} // namespace

void prepare_classics() { (void)loops(); }

std::unique_ptr<Voice> make_classic_voice(Machine machine) {
    switch (machine) {
    case Machine::kSub37: return std::make_unique<OneKey>(false);
    case Machine::k2600: return std::make_unique<OneKey>(true);
    case Machine::kCs80: return std::make_unique<Cs80>();
    case Machine::kProphet: return std::make_unique<Prophet>();
    case Machine::kJuno: return std::make_unique<Juno>();
    case Machine::kVirus: return std::make_unique<Virus>();
    case Machine::kVolca: return std::make_unique<Volca>();
    case Machine::kTape: return std::make_unique<Tape>();
    case Machine::kRompler: return std::make_unique<Rompler>();
    case Machine::kPocket: return std::make_unique<Pocket>();
    default: return make_eastern_voice(machine);
    }
}

} // namespace chipisizer::synth
