#include "synth/chaos.hpp"

#include <algorithm>
#include <cmath>

namespace chipisizer::synth {
namespace {

struct EffectInfo {
    const char* name;
    const char* across;
    const char* up;
};
constexpr EffectInfo kEffects[] = {
    {"FILTER", "LOW PASS  -  HIGH PASS", "RESONANCE"},
    {"STUTTER", "SHORTER", "MIX WITH THE MUSIC"},
    {"ECHO", "TIME", "HOW OFTEN"},
    {"CRUSHER", "LOWER RATE", "FEWER BITS"},
    {"FLANGER", "SPEED", "DEPTH"},
    {"GATE", "FASTER", "HARDER"},
    {"VOWELS", "A  E  I  O  U", "STRENGTH"},
    {"RING", "FREQUENCY", "STRENGTH"},
    {"REVERSE", "LONGER", "MIX WITH THE MUSIC"},
    {"TAPE STOP", "FASTER", "DEPTH"},
    {"SPACE", "SIZE", "HOW MUCH"},
};
static_assert(sizeof(kEffects) / sizeof(kEffects[0]) == static_cast<std::size_t>(ChaosEffect::kCount),
              "one line for each effect");

// Parts of a beat, from long to short
constexpr float kParts[] = {1.0f, 0.75f, 0.5f, 0.375f, 0.25f, 0.1875f, 0.125f, 0.0625f, 0.03125f};

float part_of(float x) {
    return kParts[std::min(static_cast<int>(x * 9.0f), 8)];
}

} // namespace

const char* chaos_name(ChaosEffect effect) { return kEffects[static_cast<std::size_t>(effect)].name; }
const char* chaos_across(ChaosEffect effect) { return kEffects[static_cast<std::size_t>(effect)].across; }
const char* chaos_up(ChaosEffect effect) { return kEffects[static_cast<std::size_t>(effect)].up; }

Chaos::Chaos() : past_(2u * kFrames, 0.0f) {
    constexpr std::size_t kLengths[4] = {3119, 3697, 4481, 5209};
    for (std::size_t i = 0; i < 4u; ++i) {
        room_[i].assign(kLengths[i], 0.0f);
    }
}

void Chaos::set_effect(ChaosEffect effect) {
    effect_ = effect;
    on_ = false;
    mix_ = 0.0f;
}

void Chaos::touch(float x, float y) {
    x_ = std::clamp(x, 0.0f, 0.9999f);
    y_ = std::clamp(y, 0.0f, 1.0f);
    if (!on_) {
        on_ = true;
        soft_x_ = x_;
        soft_y_ = y_;
        if (mix_ < 0.05f) {
            touched_at_ = at_;
            since_ = 0.0;
            read_ = 0.0;
        }
    }
}

void Chaos::process(std::vector<float>& stereo, float tempo) {
    const float beat = kRate * 60.0f / std::clamp(tempo, 40.0f, 250.0f);
    // Echoes and rooms go on after the finger is gone.
    const bool tail = effect_ == ChaosEffect::kEcho || effect_ == ChaosEffect::kSpace;
    const float leave = tail ? 0.00004f : 0.004f;
    for (std::size_t i = 0; i + 1u < stereo.size(); i += 2u) {
        soft_x_ += 0.002f * (x_ - soft_x_);
        soft_y_ += 0.002f * (y_ - soft_y_);
        mix_ += (on_ ? 0.01f : leave) * ((on_ ? 1.0f : 0.0f) - mix_);
        const float in[2] = {stereo[i], stereo[i + 1u]};
        if (mix_ < 0.0005f && !on_) {
            if (effect_ != ChaosEffect::kEcho) {
                past_[2u * at_] = in[0];
                past_[2u * at_ + 1u] = in[1];
            } else {
                past_[2u * at_] = past_[2u * at_ + 1u] = 0.0f;
            }
            at_ = (at_ + 1u) % kFrames;
            continue;
        }
        float out[2] = {in[0], in[1]};
        next(in, out, beat);
        since_ += 1.0;
        at_ = (at_ + 1u) % kFrames;
        if (tail) { // comes on top
            stereo[i] = in[0] + mix_ * out[0];
            stereo[i + 1u] = in[1] + mix_ * out[1];
        } else {
            stereo[i] = in[0] + mix_ * (out[0] - in[0]);
            stereo[i + 1u] = in[1] + mix_ * (out[1] - in[1]);
        }
    }
}

void Chaos::next(const float* in, float* out, float beat) {
    const float x = soft_x_;
    const float y = soft_y_;
    const auto keep = [&] {
        past_[2u * at_] = in[0];
        past_[2u * at_ + 1u] = in[1];
    };
    const auto past = [&](double back, std::size_t side) { // frames ago
        const double place = static_cast<double>(at_) + 2.0 * static_cast<double>(kFrames) - back;
        const auto first = static_cast<std::size_t>(place) % kFrames;
        const auto part = static_cast<float>(place - std::floor(place));
        const float a = past_[2u * first + side];
        return a + part * (past_[2u * ((first + 1u) % kFrames) + side] - a);
    };
    switch (effect_) {
    case ChaosEffect::kFilter: {
        keep();
        const float resonance = 0.2f + 0.76f * y;
        for (std::size_t side = 0; side < 2u; ++side) {
            StateFilter& filter = filters_[side][0];
            StateFilter& again = filters_[side][1];
            if (x < 0.48f) {
                const float cutoff = 90.0f * std::pow(200.0f, x / 0.48f);
                filter.next(in[side], cutoff, resonance);
                again.next(filter.low, cutoff, 0.2f);
                out[side] = soft(again.low);
            } else if (x > 0.52f) {
                const float cutoff = 30.0f * std::pow(300.0f, (x - 0.52f) / 0.48f);
                filter.next(in[side], cutoff, resonance);
                again.next(filter.high, cutoff, 0.2f);
                out[side] = soft(again.high);
            }
        }
        break;
    }
    case ChaosEffect::kStutter: {
        // The last part of the beat before the finger came, or what comes now, over and over
        const double length = std::max(static_cast<double>(beat * part_of(x_)), 64.0);
        if (since_ < length) {
            keep();
            break;
        }
        keep();
        const double place = std::fmod(since_, length);
        const double back = since_ - place;
        const double edge = std::min(place, length - place);
        const float gate = static_cast<float>(std::min(edge / 60.0, 1.0));
        for (std::size_t side = 0; side < 2u; ++side) {
            const float again = back < static_cast<double>(kFrames - 8u) ? past(back, side) * gate : in[side];
            // Keep the piece alive for as long as the finger stays.
            past_[2u * at_ + side] = again;
            out[side] = again + (1.0f - y) * 0.7f * in[side];
        }
        break;
    }
    case ChaosEffect::kEcho: {
        const double back = static_cast<double>(beat * part_of(x_ * 0.7f));
        for (std::size_t side = 0; side < 2u; ++side) {
            const float echo = past(back, 1u - side);
            dull_[side] += 0.4f * (echo - dull_[side]);
            past_[2u * at_ + side] = soft((on_ ? in[side] : 0.0f) + (0.3f + 0.68f * y) * dull_[side]);
            out[side] = 0.8f * echo;
        }
        break;
    }
    case ChaosEffect::kCrusher: {
        keep();
        hold_ += std::pow(0.02f, x);
        if (hold_ >= 1.0f) {
            hold_ -= std::floor(hold_);
            const float steps = std::exp2(9.0f - 7.5f * y);
            for (std::size_t side = 0; side < 2u; ++side) {
                held_[side] = std::round(in[side] * steps) / steps;
            }
        }
        out[0] = held_[0];
        out[1] = held_[1];
        break;
    }
    case ChaosEffect::kFlanger: {
        turn_ += 0.05f * std::pow(120.0f, x) / kRate;
        turn_ -= std::floor(turn_);
        for (std::size_t side = 0; side < 2u; ++side) {
            const float wave = 0.5f + 0.5f * std::sin(2.0f * kPi * (turn_ + 0.25f * static_cast<float>(side)));
            const float back = past(20.0 + static_cast<double>(wave * (60.0f + 420.0f * y)), side);
            past_[2u * at_ + side] = soft(in[side] + 0.75f * back);
            out[side] = 0.6f * (in[side] + back);
        }
        break;
    }
    case ChaosEffect::kGate: {
        keep();
        const float length = beat * part_of(0.3f + 0.6f * x_);
        const float place = static_cast<float>(std::fmod(since_, static_cast<double>(length))) / length;
        const float open = place < 0.5f ? 1.0f : 0.0f;
        hold_ += 0.01f * (open - hold_);
        const float gain = 1.0f - (0.4f + 0.6f * y) * (1.0f - hold_);
        out[0] = gain * in[0];
        out[1] = gain * in[1];
        break;
    }
    case ChaosEffect::kVowel: {
        keep();
        constexpr float kVowels[5][3] = {{730.0f, 1090.0f, 2440.0f}, {530.0f, 1840.0f, 2480.0f},
                                         {270.0f, 2290.0f, 3010.0f}, {570.0f, 840.0f, 2410.0f},
                                         {300.0f, 870.0f, 2240.0f}};
        const float place = std::min(x * 4.0f, 3.999f);
        const int first = static_cast<int>(place);
        const float rest = place - static_cast<float>(first);
        for (std::size_t side = 0; side < 2u; ++side) {
            float sum = 0.0f;
            constexpr float kLoud[3] = {1.0f, 0.75f, 0.4f};
            for (std::size_t i = 0; i < 3u; ++i) {
                const float tone = kVowels[first][i] + rest * (kVowels[first + 1][i] - kVowels[first][i]);
                filters_[side][i].next(in[side], tone, 0.94f);
                sum += kLoud[i] * filters_[side][i].band;
            }
            out[side] = (1.0f - 0.95f * y) * in[side] + 1.5f * y * soft(sum);
        }
        break;
    }
    case ChaosEffect::kRing: {
        keep();
        turn_ += 20.0f * std::pow(200.0f, x) / kRate;
        turn_ -= std::floor(turn_);
        const float ring = std::sin(2.0f * kPi * turn_);
        for (std::size_t side = 0; side < 2u; ++side) {
            out[side] = in[side] * (1.0f - y + 1.4f * y * ring);
        }
        break;
    }
    case ChaosEffect::kReverse: {
        keep();
        const double length = static_cast<double>(beat * (x_ < 0.33f ? 0.5f : x_ < 0.66f ? 1.0f : 2.0f));
        const double place = std::fmod(since_, length);
        const double edge = std::min(place, length - place);
        const float gate = static_cast<float>(std::min(edge / 400.0, 1.0));
        for (std::size_t side = 0; side < 2u; ++side) {
            out[side] = gate * past(2.0 * place + 1.0, side) + (1.0f - y) * 0.7f * in[side];
        }
        break;
    }
    case ChaosEffect::kTapeStop: {
        keep();
        // The reading head gets slower, and stands still in the end.
        const double length = static_cast<double>(kRate * (1.6f - 1.4f * x_));
        const double speed = std::max(1.0 - since_ / length, 0.0);
        const double slower = 1.0 - (1.0 - speed) * static_cast<double>(0.3f + 0.7f * y_);
        read_ += 1.0 - slower;
        const float gone = static_cast<float>(std::min(slower * 4.0, 1.0));
        for (std::size_t side = 0; side < 2u; ++side) {
            out[side] = read_ < static_cast<double>(kFrames - 8u) ? gone * past(read_, side) : 0.0f;
        }
        break;
    }
    case ChaosEffect::kSpace: {
        keep();
        const float again = 0.6f + 0.385f * x;
        float values[4];
        float sum = 0.0f;
        for (std::size_t i = 0; i < 4u; ++i) {
            values[i] = room_[i][room_at_[i]];
            sum += values[i];
        }
        for (std::size_t i = 0; i < 4u; ++i) {
            const float feed = on_ ? 0.5f * in[i % 2u] : 0.0f;
            const float back = again * (values[i] - 0.5f * sum) + feed;
            held_[i % 2u] += 0.3f * (back - held_[i % 2u]);
            room_[i][room_at_[i]] = 0.7f * back + 0.3f * held_[i % 2u];
            room_at_[i] = (room_at_[i] + 1u) % room_[i].size();
        }
        out[0] = 1.3f * y * (values[0] + values[2]);
        out[1] = 1.3f * y * (values[1] + values[3]);
        break;
    }
    case ChaosEffect::kCount: break;
    }
}

} // namespace chipisizer::synth
