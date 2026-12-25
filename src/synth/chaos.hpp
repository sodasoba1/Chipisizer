#ifndef CHIPISIZER_SYNTH_CHAOS_HPP
#define CHIPISIZER_SYNTH_CHAOS_HPP

#include "synth/dsp.hpp"

#include <cstddef>
#include <vector>

namespace chipisizer::synth {

// What the pad does with the sound while it is touched.
enum class ChaosEffect {
    kFilter, kStutter, kEcho, kCrusher, kFlanger, kGate, kVowel, kRing, kReverse, kTapeStop, kSpace,
    kCount
};
const char* chaos_name(ChaosEffect effect);
const char* chaos_across(ChaosEffect effect); // what left and right change
const char* chaos_up(ChaosEffect effect);     // what up and down change

// A pad with two directions for all that is heard.
class Chaos {
public:
    Chaos();

    void set_effect(ChaosEffect effect);
    ChaosEffect effect() const { return effect_; }
    // 0..1 from left to right and from bottom to top
    void touch(float x, float y);
    void let_go() { on_ = false; }
    bool on() const { return on_; }
    float x() const { return x_; }
    float y() const { return y_; }

    // tempo: for effects that follow the beat
    void process(std::vector<float>& stereo, float tempo);

private:
    static constexpr std::size_t kFrames = 192000; // four seconds

    ChaosEffect effect_ = ChaosEffect::kFilter;
    bool on_ = false;
    float x_ = 0.5f;
    float y_ = 0.5f;
    float soft_x_ = 0.5f; // follow the finger
    float soft_y_ = 0.5f;
    float mix_ = 0.0f;
    std::vector<float> past_; // of what came in, or of the echo
    std::size_t at_ = 0;
    std::size_t touched_at_ = 0;
    double since_ = 0.0; // frames since the touch
    double read_ = 0.0;
    float turn_ = 0.0f;
    float held_[2] = {};
    float hold_ = 0.0f;
    float dull_[2] = {};
    StateFilter filters_[2][3];
    std::vector<float> room_[4];
    std::size_t room_at_[4] = {};

    void next(const float* in, float* out, float beat);
};

} // namespace chipisizer::synth

#endif // CHIPISIZER_SYNTH_CHAOS_HPP
