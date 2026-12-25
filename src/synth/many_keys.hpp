#ifndef CHIPISIZER_SYNTH_MANY_KEYS_HPP
#define CHIPISIZER_SYNTH_MANY_KEYS_HPP

#include "synth/dsp.hpp"
#include "synth/machines.hpp"

#include <algorithm>
#include <array>
#include <cmath>

// What the machines with more than one key at once share.
namespace chipisizer::synth {

inline float part(std::uint8_t knob) { return static_cast<float>(knob) / kKnobMax; }
inline float around(std::uint8_t knob) { return (static_cast<float>(knob) - 64.0f) / 64.0f; }
inline float between(float low, float high, float at) { return low * std::pow(high / low, at); }
inline float octaves(std::uint8_t knob) { return 12.0f * std::round(2.0f * around(knob)); }

constexpr int kChords[][4] = {
    {0, 0, 0, 0}, {0, 4, 7, 12}, {0, 3, 7, 12}, {0, 4, 7, 10}, {0, 3, 7, 10}, {0, 5, 7, 12},
    {0, 7, 12, 19}, {0, 12, 0, 12},
};

struct Times {
    float rise;
    float fall_a;
    float level;
    float fall_b;
    Times(float attack, float decay, float sustain, float release)
        : rise(1.0f / (between(0.001f, 2.5f, attack) * kRate)), fall_a(fall(between(0.03f, 7.0f, decay))),
          level(sustain), fall_b(fall(between(0.01f, 6.0f, release))) {}
};

// A short line that is read at a place that moves, for two sides
struct Chorus {
    std::array<float, 2048> line{};
    std::size_t at = 0;
    float turn = 0.0f;

    void next(float in, float hertz, float middle, float depth, float& left, float& right) {
        line[at] = in;
        turn += hertz / kRate;
        turn -= std::floor(turn);
        const float wave = 4.0f * std::fabs(turn - 0.5f) - 1.0f;
        const auto read = [&](float back) {
            const float place = static_cast<float>(at + line.size()) - std::clamp(back, 1.0f, 2000.0f);
            const auto whole = static_cast<std::size_t>(place);
            const float a = line[whole % line.size()];
            return a + (place - static_cast<float>(whole)) * (line[(whole + 1u) % line.size()] - a);
        };
        left = read(middle + depth * wave);
        right = read(middle - depth * wave);
        at = (at + 1u) % line.size();
    }
};

// What all keys of a machine have
struct KeyState {
    Envelope loud;
    float note = 60.0f;
    float target = 60.0f;
    int number = -1;
    bool accent = false;
    bool by_hand = false;
    bool down = false;
    bool sounds = false;
    float lately = 0.0f;
    std::uint32_t age = 0;
};

// Shares its keys out to notes.  One has start(knobs) and render(stereo, frames, knobs, bend),
// which adds to what is there and sets lately.
template <class Key, std::size_t kKeys>
class ManyKeys : public Voice {
public:
    bool many_keys() const override { return true; }

    void play(const Step& step, bool glide, const Knobs& knobs) override {
        bool any = false;
        for (Key& key : keys_) {
            if (glide && key.sounds && key.down && !key.by_hand) {
                key.target += static_cast<float>(step.note - key.number);
                key.number = step.note;
                any = true;
            }
        }
        if (!any) {
            release();
            start(step.note, step.accent, false, knobs);
        }
    }
    void release() override {
        for (Key& key : keys_) {
            if (!key.by_hand && key.down) {
                let_go(key);
            }
        }
    }
    void press(int note, bool accent, const Knobs& knobs) override { start(note, accent, true, knobs); }
    void lift(int note) override {
        for (Key& key : keys_) {
            if (key.by_hand && key.down && key.number == note) {
                let_go(key);
            }
        }
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        std::fill(stereo, stereo + 2u * frames, 0.0f);
        for (Key& key : keys_) {
            if (key.sounds) {
                key.render(stereo, frames, knobs, bend_);
                key.sounds = key.lately > 0.0003f || (key.down && key.loud.rising);
            }
        }
        finish(stereo, frames, knobs);
    }

protected:
    std::array<Key, kKeys> keys_;
    std::uint32_t age_ = 0;

    virtual int chord(const Knobs&) const { return 0; }
    virtual void finish(float*, std::size_t, const Knobs&) {}

    static void let_go(Key& key) {
        key.down = false;
        key.loud.stop();
    }
    void start(int note, bool accent, bool by_hand, const Knobs& knobs) {
        const int which = std::clamp(chord(knobs), 0, 7);
        const int count = which == 0 ? 1 : which == 7 ? 2 : 4;
        for (int i = 0; i < count; ++i) {
            Key* best = &keys_[0];
            const auto worth = [&](const Key& key) {
                return !key.sounds ? 0u : (key.down ? 0x80000000u : 0x40000000u) - (age_ - key.age);
            };
            for (Key& key : keys_) {
                best = worth(key) < worth(*best) ? &key : best;
            }
            best->note = best->target = static_cast<float>(note + kChords[which][i]);
            best->number = note;
            best->accent = accent;
            best->by_hand = by_hand;
            best->down = best->sounds = true;
            best->lately = 1.0f;
            best->age = ++age_;
            best->start(knobs);
            best->loud.start();
        }
    }
};

} // namespace chipisizer::synth

#endif // CHIPISIZER_SYNTH_MANY_KEYS_HPP
