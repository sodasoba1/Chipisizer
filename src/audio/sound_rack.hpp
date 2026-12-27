#ifndef RECCA_AUDIO_SOUND_RACK_HPP
#define RECCA_AUDIO_SOUND_RACK_HPP

#include "audio/effect_parts.hpp"

#include <array>
#include <cstddef>
#include <vector>

namespace recca {

// Effects one after the other, for all that is heard or for the player alone.
enum class RackKnob {
    kSpeed, kLow, kMiddle, kHigh, kDrive, kCrush, kWobble, kChorus, kWidth, kEcho, kHall, kSqueeze, kCount
};
constexpr std::size_t kRackKnobs = static_cast<std::size_t>(RackKnob::kCount);
constexpr int kRackMost = 20;
struct RackOptions {
    // 0..kRackMost each; speed, the three tones and the width do nothing in the middle
    std::array<int, kRackKnobs> knobs{10, 10, 10, 10, 0, 0, 0, 0, 10, 0, 0, 0};
    bool on = true;
    bool everything = false; // the synths, ReBirth and the toys, too

    int at(RackKnob knob) const { return knobs[static_cast<std::size_t>(knob)]; }
    bool operator==(const RackOptions& other) const { return knobs == other.knobs && on == other.on && everything == other.everything; }
};
const char* rack_knob_name(RackKnob knob);
const char* rack_knob_about(RackKnob knob);
bool rack_knob_centered(RackKnob knob);
// 0.5 .. 2, for the player's music
double rack_speed(const RackOptions& options);

// Whole settings with a name
struct RackPreset {
    const char* name;
    std::array<int, kRackKnobs> knobs;
};
const std::vector<RackPreset>& rack_presets();

// 48 kHz stereo.  All but the speed.
class SoundRack {
public:
    void process(std::vector<float>& stereo, const RackOptions& options);

private:
    struct Peak { // a filter of the second order
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        std::array<float, 2> x1{}, x2{}, y1{}, y2{};
        float next(float in, std::size_t side);
    };
    std::array<Peak, 3> tones_{};
    std::array<int, 3> tone_knobs_{-1, -1, -1};
    std::vector<float> moving_; // for wobble and chorus, pairs
    std::vector<float> echo_;
    std::array<std::vector<float>, 8> hall_;
    std::array<std::size_t, 8> hall_at_{};
    std::array<float, 8> hall_dull_{};
    Diffuser<347, 113> hall_first_;
    std::array<TwiceAsFast, 2> tube_{};
    std::size_t moving_at_ = 0;
    std::size_t echo_at_ = 0;
    std::size_t echo_left_ = 0; // frames until its line is silent
    std::array<float, 2> echo_dull_{};
    std::array<float, 2> held_{};
    float held_for_ = 0.0f;
    float turn_ = 0.0f; // 0..1, of the slow waves
    float flutter_ = 0.0f;
    float loud_ = 0.0f;
    std::array<float, kRackKnobs> now_{}; // follow the knobs, against clicks
    bool started_ = false;

    void set_tone(std::size_t band, int knob);
};

// Plays music faster or slower, and higher or lower with it.
class SpeedChanger {
public:
    // take(samples, frames) gives the next ones at the old speed.
    template <typename Take>
    void render(std::vector<float>& out, std::size_t frames, double speed, Take take) {
        if (speed > 0.999 && speed < 1.001 && at_ == 0.0 && !used_) {
            take(out, frames);
            return;
        }
        used_ = true;
        const auto wanted = static_cast<std::size_t>(at_ + static_cast<double>(frames) * speed);
        if (wanted > 0u) {
            take(fresh_, wanted);
            last_.insert(last_.end(), fresh_.begin(), fresh_.end());
        }
        out.resize(2u * frames);
        for (std::size_t i = 0; i < frames; ++i) {
            const double place = at_ + static_cast<double>(i) * speed;
            const auto whole = static_cast<std::size_t>(place);
            const auto part = static_cast<float>(place - static_cast<double>(whole));
            for (std::size_t side = 0; side < 2u; ++side) {
                const float* const p = &last_[2u * whole + side]; // a curve through four of them
                const float a = p[0], b = p[2], c = p[4], d = p[6];
                out[2u * i + side] = b + 0.5f * part * (c - a + part * (2.0f * a - 5.0f * b + 4.0f * c - d + part * (3.0f * (b - c) + d - a)));
            }
        }
        last_.erase(last_.begin(), last_.begin() + static_cast<std::ptrdiff_t>(2u * wanted));
        at_ += static_cast<double>(frames) * speed - static_cast<double>(wanted);
        if (speed > 0.999 && speed < 1.001) { // back to the plain way as soon as both are at the same place
            at_ = 0.0;
        }
    }

private:
    std::vector<float> last_ = std::vector<float>(8u, 0.0f);
    std::vector<float> fresh_;
    double at_ = 0.0;
    bool used_ = false;
};

} // namespace recca

#endif // RECCA_AUDIO_SOUND_RACK_HPP
