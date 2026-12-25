// The FM-1: six sines, 32 ways to connect them, twelve keys at once.
#include "synth/dsp.hpp"
#include "synth/fm_patch.hpp"
#include "synth/machines.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace chipisizer::synth {
namespace {

constexpr std::size_t kSlice = 32; // frames between two looks at the envelopes
constexpr float kSliceSeconds = static_cast<float>(kSlice) / kRate;
constexpr float kTop = 3840.0f; // of a level; 256 are twice as loud
constexpr float kSilent = 16.0f;

float part(std::uint8_t knob) { return static_cast<float>(knob) / kKnobMax; }
float around(std::uint8_t knob) { return (static_cast<float>(knob) - 64.0f) / 64.0f; }

constexpr int kChords[][4] = {
    {0, 0, 0, 0}, {0, 4, 7, 12}, {0, 3, 7, 12}, {0, 4, 7, 10}, {0, 3, 7, 10}, {0, 5, 7, 12},
    {0, 7, 12, 19}, {0, 12, 0, 12},
};

// A number 0..99 for a level in steps that get finer at the top.
int fine_level(int level) {
    constexpr int kLow[20] = {0, 5, 9, 13, 17, 20, 23, 25, 27, 29, 31, 33, 35, 37, 39, 41, 42, 43, 45, 46};
    return level >= 20 ? 28 + level : kLow[std::max(level, 0)];
}

struct Shape { // an envelope with four times and four levels
    float level = kSilent;
    int stage = 0;

    void start(bool from_zero) {
        stage = 0;
        level = from_zero ? kSilent : level;
    }
    void stop() { stage = 3; }

    // rate: 0..63
    void move(float target, int rate) {
        const float step = static_cast<float>(4 + (rate & 3)) * static_cast<float>(1u << (2u + (static_cast<unsigned>(rate) >> 2u)))
            / 65536.0f * static_cast<float>(kSlice) * (44100.0f / kRate);
        if (level < target) { // quick at first and then slower
            level = std::max(level, 1716.0f);
            level += step * std::max((4352.0f - level) / 256.0f, 1.0f);
            level = std::min(level, target);
        } else {
            level = std::max(level - step, target);
        }
        if (level == target && stage < 2) {
            ++stage;
        }
    }
};

struct Operator {
    Shape shape;
    float at = 0.0f;    // in turns
    float gain = 0.0f;  // turns that it moves others
    float slope = 0.0f; // until the next slice
    float step = 0.0f;
    float base = 0.0f;  // level from its output, the key and the touch
    int quicker = 0;    // from the key
};

struct Key {
    std::array<Operator, kFmOperators> operators;
    float note = 60.0f;
    float target = 60.0f;
    float loop[2] = {};
    float lfo = 0.0f; // in turns
    float held_value = 0.0f; // of its steps by chance
    float since = 0.0f;
    float pitch = 0.0f; // of its own envelope, in octaves
    int pitch_stage = 0;
    int number = -1; // of the key that was pressed; -1 is none
    int wait = 0;    // slices, for a strummed chord
    bool by_hand = false;
    bool down = false;
    bool sounds = false;
    std::uint32_t age = 0;
};

float pitch_octaves(int level) { // of the pitch envelope: four at the ends, fine in the middle
    const float x = static_cast<float>(level - 50) / 49.0f;
    return x * (0.5f + 3.5f * x * x * x * x);
}

float lfo_hertz(int speed) {
    return speed <= 64 ? 0.06f + 0.165f * static_cast<float>(speed)
                       : 10.6f * power_of_two(static_cast<float>(speed - 64) / 15.8f);
}

class FmVoice : public Voice {
public:
    bool many_keys() const override { return true; }
    using Voice::use;
    void use(const FmPatch& patch) override { patch_ = &patch; }
    float held() const override { return 0.8f; }

    void play(const Step& step, bool glide, const Knobs& knobs) override {
        if (glide) {
            bool any = false;
            for (Key& key : keys_) {
                if (key.sounds && key.down && !key.by_hand) {
                    key.target += static_cast<float>(step.note - key.number);
                    key.number = step.note;
                    any = true;
                }
            }
            if (any) {
                return;
            }
        }
        release();
        start(step.note, step.accent, false, knobs);
    }
    void release() override {
        for (Key& key : keys_) {
            if (!key.by_hand) {
                let_go(key);
            }
        }
    }
    void press(int note, bool accent, const Knobs& knobs) override { start(note, accent, true, knobs); }
    void lift(int note) override {
        for (Key& key : keys_) {
            if (key.by_hand && key.number == note) {
                let_go(key);
            }
        }
    }

    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        while (frames > 0u) {
            if (left_ == 0u) {
                left_ = kSlice;
                for (Key& key : keys_) {
                    if (key.sounds) {
                        slice(key, knobs);
                    }
                }
            }
            const std::size_t count = std::min(frames, left_);
            float mono[kSlice] = {};
            for (Key& key : keys_) {
                if (key.sounds && key.wait <= 0) {
                    render_key(key, mono, count);
                }
            }
            for (std::size_t i = 0; i < count; ++i) {
                stereo[2u * i] = stereo[2u * i + 1u] = 0.25f * mono[i];
            }
            stereo += 2u * count;
            frames -= count;
            left_ -= count;
        }
    }

private:
    static constexpr std::size_t kKeys = 12;
    std::array<Key, kKeys> keys_;
    const FmPatch* patch_ = &fm_factory(0);
    std::size_t left_ = 0;
    std::uint32_t age_ = 0;
    Noise noise_;

    static void let_go(Key& key) {
        if (key.down) {
            key.down = false;
            key.pitch_stage = 3;
            for (Operator& each : key.operators) {
                each.shape.stop();
            }
        }
    }

    void start(int note, bool accent, bool by_hand, const Knobs& knobs) {
        const int chord = std::min<int>(knobs[7], 7);
        const int count = chord == 0 ? 1 : chord == 7 ? 2 : 4;
        const int octave = 12 * static_cast<int>(std::lround(2.0f * around(knobs[9])));
        for (int i = 0; i < count; ++i) {
            start_key(note + kChords[chord][i] + octave + patch_->values[kTranspose] - 24, note, accent, by_hand,
                      i * knobs[8] / 6, 1.0f / std::sqrt(static_cast<float>(count)));
        }
    }

    void start_key(int pitch, int number, bool accent, bool by_hand, int wait, float quieter) {
        // One that is silent, or the oldest; those that are let go come first.
        Key* best = &keys_[0];
        const auto worth = [&](const Key& key) {
            return !key.sounds ? 0u : (key.down ? 0x80000000u : 0x40000000u) - (age_ - key.age);
        };
        for (Key& key : keys_) {
            best = worth(key) < worth(*best) ? &key : best;
        }
        Key& key = *best;
        const bool fresh = !key.sounds;
        key.note = key.target = static_cast<float>(std::clamp(pitch, 0, 127));
        key.number = number;
        key.by_hand = by_hand;
        key.wait = wait;
        key.down = key.sounds = true;
        key.age = ++age_;
        key.since = 0.0f;
        key.pitch_stage = 0;
        key.pitch = pitch_octaves(patch_->values[kPitchLevel4]);
        key.lfo = patch_->values[kLfoSync] != 0 ? 0.0f : static_cast<float>(age_ * 0.37f - std::floor(age_ * 0.37f));
        for (std::size_t i = 0; i < key.operators.size(); ++i) {
            Operator& each = key.operators[i];
            const int name = static_cast<int>(i) + 1;
            each.shape.start(fresh || patch_->values[kKeySync] != 0);
            if (fresh || patch_->values[kKeySync] != 0) {
                each.at = 0.0f;
                each.gain = fresh ? 0.0f : each.gain;
            }
            const float touch = static_cast<float>(patch_->get(name, kVelocity)) * (accent ? 14.0f : -10.0f);
            const bool heard = (fm_algorithm(patch_->values[kAlgorithm]).heard >> i & 1) != 0;
            each.base = std::min(static_cast<float>(32 * fine_level(patch_->get(name, kOutput)))
                                     + key_level(name, pitch), 32.0f * 127.0f)
                + touch + (heard ? 256.0f * std::log2(quieter) + (accent ? 40.0f : 0.0f) : 0.0f);
            each.quicker = patch_->get(name, kRateScale) * std::clamp(pitch / 3 - 7, 0, 31) / 8;
        }
    }

    // Louder or quieter away from one key
    float key_level(int name, int pitch) const {
        const int away = pitch - patch_->get(name, kBreakPoint) - 17;
        const bool right = away >= 0;
        const int curve = patch_->get(name, right ? kRightCurve : kLeftCurve); // -LIN -EXP +EXP +LIN
        const float depth = static_cast<float>(patch_->get(name, right ? kRightDepth : kLeftDepth));
        const float groups = static_cast<float>(std::abs(away)) / 3.0f;
        const float amount = curve == 0 || curve == 3 ? groups * depth * 2.57f / 32.0f
            : std::min(3.0f * (power_of_two(groups / 4.6f) - 1.0f), 250.0f) * depth / 100.0f;
        return (curve < 2 ? -32.0f : 32.0f) * amount;
    }

    void slice(Key& key, const Knobs& knobs) {
        if (key.wait > 0) {
            --key.wait;
            return;
        }
        const auto value = [&](int place) { return static_cast<int>(patch_->values[static_cast<std::size_t>(place)]); };
        key.since += kSliceSeconds;
        // The slow wave
        key.lfo += lfo_hertz(value(kLfoSpeed)) * power_of_two(3.0f * around(knobs[5])) * kSliceSeconds;
        if (key.lfo >= 1.0f) {
            key.lfo -= std::floor(key.lfo);
            key.held_value = noise_.next();
        }
        float wave = 0.0f;
        switch (value(kLfoWave)) {
        case 0: wave = 1.0f - 4.0f * std::fabs(key.lfo - 0.5f); break;
        case 1: wave = 1.0f - 2.0f * key.lfo; break;
        case 2: wave = 2.0f * key.lfo - 1.0f; break;
        case 3: wave = key.lfo < 0.5f ? 1.0f : -1.0f; break;
        case 4: wave = sine(key.lfo); break;
        default: wave = key.held_value; break;
        }
        const float delay = 0.03f * static_cast<float>(value(kLfoDelay));
        const float fade = delay <= 0.0f ? 1.0f : std::clamp(key.since / delay - 0.5f, 0.0f, 1.0f);
        constexpr float kSense[8] = {0.0f, 0.08f, 0.16f, 0.27f, 0.43f, 0.75f, 1.2f, 2.4f}; // octaves / 2.4
        const float depth = fade * static_cast<float>(value(kLfoPitch)) / 99.0f * kSense[value(kPitchSense)] * 0.5f
            + 0.06f * part(knobs[6]) * part(knobs[6]);
        const float tremolo = fade * static_cast<float>(value(kLfoAmp)) / 99.0f * (0.5f - 0.5f * wave);
        // The pitch envelope
        const float goal = pitch_octaves(value(kPitchLevel1 + key.pitch_stage));
        const float reach = 0.05f * power_of_two(static_cast<float>(value(kPitchRate1 + key.pitch_stage)) / 7.5f) * kSliceSeconds;
        key.pitch = key.pitch < goal ? std::min(key.pitch + reach, goal) : std::max(key.pitch - reach, goal);
        key.pitch_stage += key.pitch == goal && key.pitch_stage < 2 ? 1 : 0;
        key.note += (1.0f - power_of_two(-kSliceSeconds / (0.004f + 0.25f * part(knobs[10])))) * (key.target - key.note);
        const float hertz = note_frequency(key.note + bend_) * power_of_two(key.pitch + depth * wave);

        // Knobs on top of the patch
        const float bright = 512.0f * around(knobs[0]);
        const int faster[4] = {static_cast<int>(-24.0f * around(knobs[2])), static_cast<int>(-20.0f * around(knobs[3])),
                               static_cast<int>(-20.0f * around(knobs[3])), static_cast<int>(-24.0f * around(knobs[4]))};
        const FmAlgorithm& algorithm = fm_algorithm(value(kAlgorithm));
        bool alive = false;
        for (std::size_t i = 0; i < key.operators.size(); ++i) {
            Operator& each = key.operators[i];
            const int name = static_cast<int>(i) + 1;
            const bool heard = (algorithm.heard >> i & 1) != 0;
            const int stage = each.shape.stage;
            const float target = std::max(32.0f * static_cast<float>(fine_level(patch_->get(name, kLevel1 + stage)))
                                              + each.base - 4256.0f, kSilent);
            const int rate = std::clamp(patch_->get(name, kRate1 + stage) * 41 / 64 + each.quicker + faster[stage], 0, 63);
            each.shape.move(std::min(target, kTop + 200.0f), rate);
            constexpr float kTremolo[4] = {0.0f, 350.0f, 750.0f, 1500.0f};
            const float level = each.shape.level + (heard ? 0.0f : bright) - tremolo * kTremolo[patch_->get(name, kAmpMod)];
            const float gain = level <= 200.0f ? 0.0f : power_of_two(std::min(level, kTop + 128.0f) / 256.0f - 14.0f);
            each.slope = (gain - each.gain) / static_cast<float>(kSlice);
            alive = alive || (heard && (gain > 0.0002f || each.gain > 0.0002f || key.since < 0.05f));
            const int coarse = patch_->get(name, kCoarse);
            const float fine = static_cast<float>(patch_->get(name, kFine)) / 100.0f;
            if (patch_->get(name, kFixed) != 0) {
                each.step = power_of_two(3.3219281f * (static_cast<float>(coarse & 3) + fine)) / kRate;
            } else {
                const float ratio = (coarse == 0 ? 0.5f : static_cast<float>(coarse)) * (1.0f + fine);
                each.step = hertz * ratio * (1.0f + 0.0009f * static_cast<float>(patch_->get(name, kDetune) - 7)) / kRate;
            }
            each.step = std::min(each.step, 0.49f);
        }
        key.sounds = alive || key.down;
        if (key.down && !alive && key.since > 1.0f) { // it died away while the key is down
            key.sounds = false;
        }
        const float feedback = static_cast<float>(value(kFmFeedback)) + 7.0f * around(knobs[1]);
        loop_ = feedback < 0.5f ? 0.0f : power_of_two(std::min(feedback, 8.0f) - 9.0f);
    }

    void render_key(Key& key, float* mono, std::size_t frames) {
        const FmAlgorithm& algorithm = fm_algorithm(patch_->values[kAlgorithm]);
        for (std::size_t i = 0; i < frames; ++i) {
            float out[kFmOperators];
            float sum = 0.0f;
            for (std::size_t each = kFmOperators; each-- > 0u;) {
                Operator& one = key.operators[each];
                float turn = one.at;
                for (unsigned from = algorithm.from[each], other = 0; from != 0u; from >>= 1u, ++other) {
                    turn += (from & 1u) != 0u ? out[other] : 0.0f;
                }
                if (each == algorithm.loop_to) {
                    turn += loop_ * (key.loop[0] + key.loop[1]);
                }
                one.gain += one.slope;
                out[each] = one.gain > 0.0f ? one.gain * sine(turn) : 0.0f;
                one.at += one.step;
                one.at -= one.at >= 1.0f ? 1.0f : 0.0f;
                sum += (algorithm.heard >> each & 1) != 0 ? out[each] : 0.0f;
            }
            key.loop[1] = key.loop[0];
            key.loop[0] = out[algorithm.loop_from];
            mono[i] += sum;
        }
    }
    float loop_ = 0.0f;
};

} // namespace

std::unique_ptr<Voice> make_fm_voice() { return std::make_unique<FmVoice>(); }

} // namespace chipisizer::synth
