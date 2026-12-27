#include "audio/sound_rack.hpp"

#include <algorithm>
#include <cmath>

namespace recca {
namespace {

constexpr float kRate = 48000.0f;
constexpr float kTurn = 6.28318531f;
constexpr std::size_t kMoving = 4096;   // frames, as powers of two
constexpr std::size_t kEcho = 32768;

float part_of(int knob) { return static_cast<float>(knob) / kRackMost; }

} // namespace

const char* rack_knob_name(RackKnob knob) {
    switch (knob) {
    case RackKnob::kSpeed: return "SPEED";
    case RackKnob::kLow: return "LOW";
    case RackKnob::kMiddle: return "MIDDLE";
    case RackKnob::kHigh: return "HIGH";
    case RackKnob::kDrive: return "TUBE";
    case RackKnob::kCrush: return "CRUSH";
    case RackKnob::kWobble: return "TAPE";
    case RackKnob::kChorus: return "CHORUS";
    case RackKnob::kWidth: return "WIDTH";
    case RackKnob::kEcho: return "ECHO";
    case RackKnob::kHall: return "HALL";
    case RackKnob::kSqueeze: return "PUNCH";
    case RackKnob::kCount: break;
    }
    return "?";
}

const char* rack_knob_about(RackKnob knob) {
    switch (knob) {
    case RackKnob::kSpeed: return "THE PLAYER'S MUSIC, HALF TO TWICE AS FAST, AND LOWER OR HIGHER WITH IT";
    case RackKnob::kLow: return "BASS, UP TO 12 DB MORE OR LESS";
    case RackKnob::kMiddle: return "THE MIDDLE, AROUND 1 KHZ";
    case RackKnob::kHigh: return "TREBLE, FROM 5 KHZ ON";
    case RackKnob::kDrive: return "WARM, THEN DIRTY";
    case RackKnob::kCrush: return "FEWER BITS AND SAMPLES";
    case RackKnob::kWobble: return "THE PITCH SWAYS AS ON AN OLD CASSETTE";
    case RackKnob::kChorus: return "MORE THAN ONE OF EVERYTHING";
    case RackKnob::kWidth: return "LEFT AND RIGHT: ONE POINT, AS IT IS, OR WIDER";
    case RackKnob::kEcho: return "COMES BACK FROM THE OTHER SIDE";
    case RackKnob::kHall: return "A LARGE ROOM";
    case RackKnob::kSqueeze: return "QUIET PARTS GET LOUDER, SO IT HITS HARDER";
    case RackKnob::kCount: break;
    }
    return "";
}

bool rack_knob_centered(RackKnob knob) {
    return knob == RackKnob::kSpeed || knob == RackKnob::kLow || knob == RackKnob::kMiddle || knob == RackKnob::kHigh || knob == RackKnob::kWidth;
}

double rack_speed(const RackOptions& options) {
    return options.on ? std::pow(2.0, (options.at(RackKnob::kSpeed) - 10) / 10.0) : 1.0;
}

const std::vector<RackPreset>& rack_presets() {
    //                                       speed low mid high tube crush tape chorus width echo hall punch
    static const std::vector<RackPreset> kPresets = {
        {"PLAIN", {10, 10, 10, 10, 0, 0, 0, 0, 10, 0, 0, 0}},
        {"CLUB", {10, 15, 9, 13, 4, 0, 0, 0, 13, 0, 2, 10}},
        {"HEADPHONES", {10, 12, 10, 11, 0, 0, 0, 3, 14, 0, 2, 3}},
        {"CATHEDRAL", {10, 9, 10, 9, 0, 0, 0, 2, 15, 3, 15, 2}},
        {"DUB", {10, 16, 9, 7, 3, 0, 1, 0, 12, 13, 4, 6}},
        {"OLD CASSETTE", {10, 11, 11, 6, 6, 0, 10, 0, 8, 0, 1, 6}},
        {"SLOWED", {6, 13, 9, 8, 2, 0, 3, 3, 14, 3, 11, 4}},
        {"NIGHTCORE", {13, 11, 10, 13, 1, 0, 0, 0, 12, 0, 2, 7}},
        {"DREAM", {10, 10, 9, 11, 0, 0, 4, 12, 16, 7, 10, 2}},
        {"CRUNCH", {10, 13, 12, 10, 11, 8, 0, 0, 10, 0, 0, 9}},
    };
    return kPresets;
}

float SoundRack::Peak::next(float in, std::size_t side) {
    const float out = b0 * in + b1 * x1[side] + b2 * x2[side] - a1 * y1[side] - a2 * y2[side];
    x2[side] = x1[side];
    x1[side] = in;
    y2[side] = y1[side];
    y1[side] = out;
    return out;
}

// Shelves for low and high, a bell for the middle; the usual formulas of R. Bristow-Johnson
void SoundRack::set_tone(std::size_t band, int knob) {
    Peak& tone = tones_[band];
    constexpr float kHertz[] = {140.0f, 1000.0f, 5000.0f};
    const float a = std::pow(10.0f, 1.2f * static_cast<float>(knob - 10) / 40.0f);
    const float w = kTurn * kHertz[band] / kRate;
    const float c = std::cos(w);
    const float s = std::sin(w);
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a0 = 1.0f, a1 = 0.0f, a2 = 0.0f;
    if (band == 1u) {
        const float alpha = s / (2.0f * 0.8f);
        b0 = 1.0f + alpha * a;
        b1 = a1 = -2.0f * c;
        b2 = 1.0f - alpha * a;
        a0 = 1.0f + alpha / a;
        a2 = 1.0f - alpha / a;
    } else {
        const float up = band == 0u ? 1.0f : -1.0f;
        const float root = 2.0f * std::sqrt(a) * s / 1.41421356f;
        b0 = a * ((a + 1.0f) - up * (a - 1.0f) * c + root);
        b1 = up * 2.0f * a * ((a - 1.0f) - up * (a + 1.0f) * c);
        b2 = a * ((a + 1.0f) - up * (a - 1.0f) * c - root);
        a0 = (a + 1.0f) + up * (a - 1.0f) * c + root;
        a1 = -up * 2.0f * ((a - 1.0f) + up * (a + 1.0f) * c);
        a2 = (a + 1.0f) + up * (a - 1.0f) * c - root;
    }
    tone.b0 = b0 / a0;
    tone.b1 = b1 / a0;
    tone.b2 = b2 / a0;
    tone.a1 = a1 / a0;
    tone.a2 = a2 / a0;
}

void SoundRack::process(std::vector<float>& stereo, const RackOptions& options) {
    const RackOptions plain;
    if (!options.on || (options.knobs == plain.knobs && !started_)) {
        started_ = false;
        return;
    }
    if (!started_) {
        started_ = true;
        for (std::size_t knob = 0; knob < kRackKnobs; ++knob) {
            now_[knob] = part_of(plain.knobs[knob]);
        }
        moving_.assign(2u * kMoving, 0.0f);
        echo_.assign(2u * kEcho, 0.0f);
        constexpr std::size_t kLengths[] = {2399, 2777, 3203, 3617, 4021, 4447, 4889, 5227}; // primes
        for (std::size_t line = 0; line < hall_.size(); ++line) {
            hall_[line].assign(kLengths[line], 0.0f);
            hall_at_[line] = 0u;
        }
        for (Peak& tone : tones_) {
            tone = {};
        }
        tone_knobs_ = {-1, -1, -1};
        hall_dull_ = {};
        hall_first_.clear();
        tube_ = {};
        echo_left_ = 0u;
        echo_dull_ = {};
        loud_ = 0.0f;
    }
    for (std::size_t band = 0; band < 3u; ++band) {
        const int knob = options.knobs[static_cast<std::size_t>(RackKnob::kLow) + band];
        if (knob != tone_knobs_[band]) {
            tone_knobs_[band] = knob;
            set_tone(band, knob);
        }
    }
    const auto now = [&](RackKnob knob) { return now_[static_cast<std::size_t>(knob)]; };
    for (std::size_t i = 0; i + 1u < stereo.size(); i += 2u) {
        if (i % 32u == 0u) {
            for (std::size_t knob = 0; knob < kRackKnobs; ++knob) {
                now_[knob] += 0.02f * (part_of(options.knobs[knob]) - now_[knob]);
            }
        }
        float sample[2] = {stereo[i], stereo[i + 1u]};
        for (std::size_t band = 0; band < 3u; ++band) {
            sample[0] = tones_[band].next(sample[0], 0u);
            sample[1] = tones_[band].next(sample[1], 1u);
        }
        if (const float drive = now(RackKnob::kDrive); drive > 0.002f) {
            const float into = 1.0f + 14.0f * drive * drive;
            const float out = (1.0f + 0.35f * drive) / std::pow(into, 0.62f);
            const float aside = 0.18f * drive; // a little more on one side, as in a tube
            const float rest = std::tanh(aside);
            for (std::size_t side = 0; side < 2u; ++side) {
                sample[side] = tube_[side].next(sample[side], [&](float each) { return out * (std::tanh(into * each + aside) - rest); });
            }
        }
        if (const float crush = now(RackKnob::kCrush); crush > 0.002f) {
            held_for_ -= 1.0f;
            if (held_for_ <= 0.0f) {
                held_for_ += 1.0f + 15.0f * crush * crush;
                const float steps = std::pow(2.0f, 12.0f - 9.0f * crush);
                for (std::size_t side = 0; side < 2u; ++side) {
                    held_[side] = std::round(sample[side] * steps) / steps;
                }
            }
            sample[0] = held_[0];
            sample[1] = held_[1];
        }
        // One line for both that read it at places which move
        turn_ += 0.55f / kRate;
        turn_ -= turn_ >= 1.0f ? 1.0f : 0.0f;
        flutter_ += 6.3f / kRate;
        flutter_ -= flutter_ >= 1.0f ? 1.0f : 0.0f;
        moving_[2u * moving_at_] = sample[0];
        moving_[2u * moving_at_ + 1u] = sample[1];
        const auto read = [&](float back, std::size_t side) {
            const auto whole = static_cast<std::size_t>(back);
            const float part = back - static_cast<float>(whole);
            const auto line = [&](std::size_t ago) { return moving_[2u * ((moving_at_ + kMoving - ago) % kMoving) + side]; };
            return between_four(line(whole > 0u ? whole - 1u : 0u), line(whole), line(whole + 1u), line(whole + 2u), part);
        };
        const float wobble = now(RackKnob::kWobble);
        const float chorus = now(RackKnob::kChorus);
        if (wobble > 0.002f) {
            const float back = wobble * (420.0f + 300.0f * std::sin(kTurn * turn_) + 16.0f * std::sin(kTurn * flutter_));
            sample[0] = read(back, 0u);
            sample[1] = read(back, 1u);
        }
        if (chorus > 0.002f) {
            for (std::size_t side = 0; side < 2u; ++side) {
                const float at = turn_ + 0.25f * static_cast<float>(side);
                const float more = read(900.0f + 190.0f * std::sin(kTurn * at), side) - 0.6f * read(1300.0f + 230.0f * std::cos(kTurn * at), side);
                sample[side] = (sample[side] + 0.8f * chorus * more) / (1.0f + 0.4f * chorus);
            }
        }
        moving_at_ = (moving_at_ + 1u) % kMoving;
        if (const float width = 2.0f * now(RackKnob::kWidth); std::fabs(width - 1.0f) > 0.004f) {
            const float middle = 0.5f * (sample[0] + sample[1]);
            const float side = 0.5f * (sample[0] - sample[1]) * width;
            sample[0] = middle + side;
            sample[1] = middle - side;
        }
        const float echo = now(RackKnob::kEcho);
        // Its line rests when the last echo is gone
        echo_left_ = echo > 0.002f ? kEcho : echo_left_;
        if (echo_left_ > 0u) {
            --echo_left_;
            constexpr std::size_t kBack = 17000; // 0.35 seconds
            const std::size_t from = (echo_at_ + kEcho - kBack) % kEcho;
            for (std::size_t side = 0; side < 2u; ++side) {
                echo_dull_[side] += 0.3f * (echo_[2u * from + 1u - side] - echo_dull_[side]);
                echo_[2u * echo_at_ + side] = echo > 0.002f ? sample[side] + (0.25f + 0.5f * echo) * echo_dull_[side] : 0.0f;
                sample[side] += 0.65f * echo * echo_dull_[side];
            }
            echo_at_ = (echo_at_ + 1u) % kEcho;
        }
        if (const float hall = now(RackKnob::kHall); hall > 0.002f) {
            float sum = 0.0f;
            std::array<float, 8> out{};
            for (std::size_t line = 0; line < 8u; ++line) {
                hall_dull_[line] += 0.32f * (hall_[line][hall_at_[line]] - hall_dull_[line]);
                out[line] = hall_dull_[line];
                sum += out[line];
            }
            const float in = hall_first_.next(0.16f * (sample[0] + sample[1]));
            const float again = 0.80f + 0.16f * hall;
            float wet[2] = {};
            for (std::size_t line = 0; line < 8u; ++line) {
                hall_[line][hall_at_[line]] = again * (out[line] - 0.25f * sum) + (line % 3u == 0u ? -in : in);
                hall_at_[line] = (hall_at_[line] + 1u) % hall_[line].size();
                wet[line % 2u] += out[line];
            }
            sample[0] = sample[0] * (1.0f - 0.35f * hall) + 0.9f * hall * wet[0];
            sample[1] = sample[1] * (1.0f - 0.35f * hall) + 0.9f * hall * wet[1];
        }
        if (const float squeeze = now(RackKnob::kSqueeze); squeeze > 0.002f) {
            const float top = std::max(std::fabs(sample[0]), std::fabs(sample[1]));
            loud_ += (top > loud_ ? 0.01f : 0.00012f) * (top - loud_);
            const float line = 0.32f - 0.2f * squeeze;
            const float down = loud_ > line ? std::pow(line / loud_, 0.75f * squeeze) : 1.0f;
            const float gain = down * (1.0f + 1.1f * squeeze);
            sample[0] *= gain;
            sample[1] *= gain;
        }
        stereo[i] = sample[0];
        stereo[i + 1u] = sample[1];
    }
}

} // namespace recca
