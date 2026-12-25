// More sound chips to play: two real ones from Yamaha by way of ymfm, and the SNES, the SCC, the N163, the
// disk system of the Famicom, the AY, the Amiga and a chip that talks, from scratch.  No samples: what
// the SNES and the Amiga play is calculated first and then squeezed as theirs were.
#include "synth/dsp.hpp"
#include "synth/machines.hpp"
#include "synth/many_keys.hpp"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wpedantic"
#endif
#include "third_party/ymfm/ymfm_opl.h"
#include "third_party/ymfm/ymfm_opm.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace chipisizer::synth {
namespace {

// --- Chips that have their own channels --------------------------------------------------------

template <int kChannels>
class Channels : public Voice, public ymfm::ymfm_interface {
public:
    bool many_keys() const override { return true; }
    void play(const Step& step, bool glide, const Knobs& knobs) override {
        bool any = false;
        for (Channel& channel : channels_) {
            if (glide && channel.down && !channel.by_hand) {
                channel.target += static_cast<float>(step.note - channel.number);
                channel.number = step.note;
                any = true;
            }
        }
        if (!any) {
            release();
            start(step.note, step.accent, false, knobs);
        }
    }
    void release() override {
        for (int i = 0; i < kChannels; ++i) {
            if (channels_[at(i)].down && !channels_[at(i)].by_hand) {
                stop(i);
            }
        }
    }
    void press(int note, bool accent, const Knobs& knobs) override { start(note, accent, true, knobs); }
    void lift(int note) override {
        for (int i = 0; i < kChannels; ++i) {
            if (channels_[at(i)].down && channels_[at(i)].by_hand && channels_[at(i)].number == note) {
                stop(i);
            }
        }
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs) override {
        if (!ready_ || knobs_ != knobs) {
            knobs_ = knobs;
            for (int i = 0; i < kChannels; ++i) {
                sound(i, channels_[at(i)].accent);
            }
            ready_ = true;
        }
        for (int i = 0; i < kChannels; ++i) {
            Channel& channel = channels_[at(i)];
            channel.note += 0.35f * (channel.target - channel.note);
            const float note = channel.note + bend_;
            if (channel.age != 0u && std::fabs(note - channel.sent) > 0.004f) {
                channel.sent = note;
                pitch(i, note, channel.down);
            }
        }
        make(stereo, frames);
    }

protected:
    Knobs knobs_{};

    virtual int chord(const Knobs& knobs) const = 0;
    virtual void sound(int channel, bool accent) = 0; // sends the knobs to it
    virtual void pitch(int channel, float note, bool down) = 0;
    virtual void key(int channel, float note, bool down) = 0;
    virtual void make(float* stereo, std::size_t frames) = 0;

private:
    struct Channel {
        float note = 60.0f;
        float target = 60.0f;
        float sent = -1.0f;
        int number = -1;
        bool down = false;
        bool by_hand = false;
        bool accent = false;
        std::uint32_t age = 0; // 0: it was never used
    };
    std::array<Channel, static_cast<std::size_t>(kChannels)> channels_{};
    std::uint32_t age_ = 0;
    bool ready_ = false;

    static std::size_t at(int i) { return static_cast<std::size_t>(i); }

    void stop(int i) {
        channels_[at(i)].down = false;
        key(i, channels_[at(i)].sent, false);
    }
    void start(int note, bool accent, bool by_hand, const Knobs& knobs) {
        const int which = std::clamp(chord(knobs), 0, 7);
        const int count = which == 0 ? 1 : which == 7 ? 2 : 4;
        knobs_ = knobs;
        for (int each = 0; each < count; ++each) {
            int best = 0;
            const auto worth = [&](int i) { return (channels_[at(i)].down ? 0x80000000u : 0u) + channels_[at(i)].age; };
            for (int i = 1; i < kChannels; ++i) {
                best = worth(i) < worth(best) ? i : best;
            }
            Channel& channel = channels_[at(best)];
            channel.number = note;
            channel.note = channel.target = static_cast<float>(note + kChords[which][each]);
            channel.sent = channel.note + bend_;
            channel.accent = accent;
            channel.by_hand = by_hand;
            channel.down = true;
            channel.age = ++age_;
            sound(best, accent);
            key(best, channel.sent, true);
        }
    }
};

// Ratios that are in the knob's names: x 0.5, x 1, x 2 ...
constexpr int kLastRatio = 15;

// The YM2151 of the arcades.  It runs at 48 kHz, which is a little too slow, so the notes are higher.
class Opm final : public Channels<8> {
public:
    Opm() : core_(*this) {
        core_.reset();
        write(0x1B, 2); // the LFO is a triangle
        write(0x18, 0xC2);
        write(0x19, 0x80 | 14);
    }

private:
    ymfm::ym2151 core_;

    void write(unsigned reg, unsigned value) {
        core_.write_address(static_cast<std::uint8_t>(reg));
        core_.write_data(static_cast<std::uint8_t>(value));
    }
    int chord(const Knobs& knobs) const override { return knobs[10]; }
    void sound(int channel, bool accent) override {
        const auto c = static_cast<unsigned>(channel);
        const unsigned algorithm = std::min<unsigned>(knobs_[0], 7u);
        constexpr unsigned kHeard[8] = {8, 8, 8, 8, 12, 14, 14, 15}; // of the operators M1, M2, C1, C2
        const float bright = part(knobs_[5]);
        write(0x20 + c, 0xC0u | static_cast<unsigned>(part(knobs_[1]) * 7.0f + 0.5f) << 3u | algorithm);
        const unsigned heard_count = algorithm < 4u ? 1u : algorithm == 4u ? 2u : algorithm == 7u ? 4u : 3u;
        for (unsigned op = 0; op < 4u; ++op) {
            const unsigned slot = c + 8u * op;
            const bool heard = (kHeard[algorithm] >> op & 1u) != 0u;
            const unsigned ratio = op == 0u ? knobs_[2] : op == 3u ? 1u : knobs_[3];
            const float apart = part(knobs_[4]);
            const auto detune = static_cast<unsigned>(apart * 3.0f + 0.5f);
            write(0x40 + slot, (op == 1u ? detune : op == 2u ? (detune != 0u ? 4u + detune : 0u) : 0u) << 4u | std::min<unsigned>(ratio, kLastRatio));
            const float level = heard ? (accent ? 2.0f : 8.0f) + 4.0f * static_cast<float>(heard_count - 1u) : (accent ? 62.0f : 68.0f) - 58.0f * bright;
            write(0x60 + slot, static_cast<unsigned>(std::clamp(level, 0.0f, 127.0f)));
            const float attack = heard ? 31.0f - 24.0f * part(knobs_[7]) : 31.0f - 16.0f * part(knobs_[7]);
            write(0x80 + slot, 0x40u | static_cast<unsigned>(attack));
            const float decay = heard ? 18.0f - 17.0f * part(knobs_[8]) : 20.0f - 19.0f * part(knobs_[6]);
            write(0xA0 + slot, static_cast<unsigned>(decay));
            write(0xC0 + slot, (op == 2u && apart > 0.9f ? 0x40u : 0u) | static_cast<unsigned>(decay * 0.45f));
            write(0xE0 + slot, 0x30u | static_cast<unsigned>(13.0f - 10.0f * part(knobs_[9])));
        }
        write(0x38 + c, 0x20); // a little vibrato
    }
    void pitch(int channel, float note, bool) override {
        const float real = std::clamp(note + 2.647f, 13.0f, 108.0f) - 13.0f; // from C sharp
        const int whole = static_cast<int>(real);
        constexpr unsigned kCodes[12] = {0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14};
        const auto c = static_cast<unsigned>(channel);
        write(0x28 + c, static_cast<unsigned>(whole / 12) << 4u | kCodes[whole % 12]);
        write(0x30 + c, static_cast<unsigned>((real - static_cast<float>(whole)) * 64.0f) << 2u);
    }
    void key(int channel, float note, bool down) override {
        if (down) { // it only looks at its keys once a frame, so an old note needs one to end
            write(8, static_cast<unsigned>(channel));
            ymfm::ym2151::output_data lost;
            core_.generate(&lost);
            pitch(channel, note, true);
        }
        write(8, (down ? 0x78u : 0u) | static_cast<unsigned>(channel));
    }
    void make(float* stereo, std::size_t frames) override {
        for (std::size_t i = 0; i < frames; ++i) {
            ymfm::ym2151::output_data out;
            core_.generate(&out);
            stereo[2u * i] = 2.1f / 32768.0f * static_cast<float>(out.data[0]);
            stereo[2u * i + 1u] = 2.1f / 32768.0f * static_cast<float>(out.data[1]);
        }
    }
};

// The OPL3 with its six channels of four operators
class Opl3 final : public Channels<6> {
public:
    Opl3() : core_(*this) {
        core_.reset();
        write(0x105, 1);
        write(0x104, 0x3F);
    }

private:
    ymfm::ymf262 core_;
    std::array<unsigned, 6> high_{};

    void write(unsigned reg, unsigned value) {
        core_.write(reg >= 0x100u ? 2u : 0u, static_cast<std::uint8_t>(reg));
        core_.write(1u, static_cast<std::uint8_t>(value));
    }
    static unsigned place(int channel) { return (channel >= 3 ? 0x100u : 0u) + static_cast<unsigned>(channel % 3); }
    int chord(const Knobs&) const override { return 0; }
    void sound(int channel, bool accent) override {
        const unsigned base = place(channel);
        const int mode = std::min<int>(knobs_[0], 3);
        constexpr unsigned kOperators[4] = {0, 3, 8, 11};
        constexpr unsigned kHeard[4] = {8, 9, 10, 13};
        const float bright = part(knobs_[6]);
        const unsigned feedback = static_cast<unsigned>(part(knobs_[1]) * 7.0f + 0.5f) << 1u;
        // Wide: the second half of the voices leans to the right.
        write(0xC0 + base, 0x30u | feedback | ((mode & 1) != 0 ? 1u : 0u));
        write(0xC3 + base, 0x30u | feedback | ((mode & 2) != 0 ? 1u : 0u));
        for (unsigned op = 0; op < 4u; ++op) {
            const unsigned slot = base + kOperators[op];
            const bool heard = (kHeard[mode] >> op & 1u) != 0u;
            const unsigned ratio = op == 3u ? 1u : op == 1u ? knobs_[5] : op == 0u ? knobs_[4] : 1u;
            write(0x20 + slot, 0x20u | (op == 3u ? 0x40u : 0u) | std::min<unsigned>(ratio, kLastRatio));
            const float level = heard ? (accent ? 0.0f : 5.0f) + (mode == 0 ? 0.0f : 5.0f) : (accent ? 38.0f : 42.0f) - 36.0f * bright;
            write(0x40 + slot, static_cast<unsigned>(std::clamp(level, 0.0f, 63.0f)));
            const float decay = heard ? 9.0f - 8.0f * part(knobs_[9]) : 10.0f - 9.0f * part(knobs_[7]);
            write(0x60 + slot, static_cast<unsigned>(15.0f - 11.0f * part(knobs_[8])) << 4u | static_cast<unsigned>(decay));
            write(0x80 + slot, 0x40u | static_cast<unsigned>(12.0f - 9.0f * part(knobs_[10])));
            write(0xE0 + slot, std::min<unsigned>((op & 1u) == 0u ? knobs_[2] : knobs_[3], 7u));
        }
    }
    void pitch(int channel, float note, bool down) override {
        const float hertz = std::clamp(note_frequency(note), 16.0f, 6000.0f);
        unsigned octave = 0;
        float number = hertz * 1048576.0f / kRate;
        while (number > 1023.0f && octave < 7u) {
            number *= 0.5f;
            ++octave;
        }
        const auto f = static_cast<unsigned>(std::min(number + 0.5f, 1023.0f));
        write(0xA0 + place(channel), f & 0xFFu);
        write(0xB0 + place(channel), (down ? 0x20u : 0u) | octave << 2u | f >> 8u);
    }
    void key(int channel, float note, bool down) override {
        if (down) {
            pitch(channel, note, false);
            ymfm::ymf262::output_data lost;
            core_.generate(&lost);
        }
        pitch(channel, note, down);
    }
    void make(float* stereo, std::size_t frames) override {
        for (std::size_t i = 0; i < frames; ++i) {
            ymfm::ymf262::output_data out;
            core_.generate(&out);
            stereo[2u * i] = 2.6f / 32768.0f * static_cast<float>(out.data[0]);
            stereo[2u * i + 1u] = 2.6f / 32768.0f * static_cast<float>(out.data[1]);
        }
    }
};

// --- Waves of a few steps: Konami's SCC, Namco's N163 and the disk system -----------------------------

constexpr std::size_t kSteps64 = 64;
using ShortWave = std::array<float, kSteps64>;

struct ShortWaves {
    std::array<ShortWave, 8> scc;  // 32 steps of 8 bits
    std::array<ShortWave, 8> n163; // 32 steps of 4 bits
    std::array<ShortWave, 8> disk; // 64 steps of 6 bits

    ShortWaves() {
        for (std::size_t kind = 0; kind < 8u; ++kind) {
            ShortWave plain{};
            float most = 0.0f;
            for (std::size_t i = 0; i < kSteps64; ++i) {
                plain[i] = shape(kind, (static_cast<float>(i) + 0.5f) / kSteps64);
                most = std::max(most, std::fabs(plain[i]));
            }
            float mean = 0.0f;
            for (std::size_t i = 0; i < kSteps64; ++i) {
                const float x = plain[i] / most;
                const float half = plain[i & ~std::size_t{1}] / most;
                scc[kind][i] = std::round(half * 127.0f) / 127.0f;
                n163[kind][i] = std::round((half + 1.0f) * 7.5f) / 7.5f - 1.0f;
                disk[kind][i] = std::round((x + 1.0f) * 31.5f) / 31.5f - 1.0f;
                mean += n163[kind][i] / kSteps64;
            }
            for (float& x : n163[kind]) {
                x -= mean;
            }
        }
    }
    static float shape(std::size_t kind, float at) {
        const auto s = [&](float times) { return sine(times * at); };
        switch (kind) {
        case 0: return s(1) + 0.5f * s(2) + 0.33f * s(3) + 0.25f * s(4) + 0.2f * s(5);  // brass
        case 1: return s(1) + 0.15f * s(3);                                             // flute
        case 2: return s(1) + 0.7f * s(2) + 0.1f * s(4);                                // round bass
        case 3: return s(1) + 0.8f * s(4) + 0.5f * s(8);                                // organ
        case 4: return s(1) + 0.6f * s(7) + 0.3f * s(11);                               // bell
        case 5: return (at < 0.25f ? 1.0f : -0.33f);                                    // pulse
        case 6: return 2.0f * at - 1.0f;                                                // saw
        default: return s(1) + 0.6f * s(5) + 0.6f * s(6) + 0.35f * s(13);               // a voice
        }
    }
};
const ShortWaves& short_waves() {
    static const ShortWaves kWaves;
    return kWaves;
}

enum class WaveChip { kScc, kN163, kDisk };

template <WaveChip kChip>
struct WaveKey : KeyState {
    float at = 0.0f;
    float other = 0.0f;
    float bent = 0.0f; // where the disk system's modulator is
    float time = 0.0f;
    float turn = 0.0f; // of the N163, which plays its voices one after the other
    float held = 0.0f;
    const ShortWave* own = nullptr; // of the track

    void start(const Knobs&) { time = at = other = bent = 0.0f; }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        const ShortWaves& waves = short_waves();
        const auto& bank = kChip == WaveChip::kScc ? waves.scc : kChip == WaveChip::kN163 ? waves.n163 : waves.disk;
        const auto pick = [&](std::size_t number) -> const ShortWave& { return number >= 8u && own != nullptr ? *own : bank[std::min<std::size_t>(number, 7u)]; };
        const ShortWave& first = pick(knobs[0]);
        const ShortWave& second = pick(knobs[1]);
        const Times times(part(knobs[6]), part(knobs[7]), part(knobs[8]), part(knobs[9]));
        note += 0.3f * (target - note);
        const float seconds = static_cast<float>(frames) / kRate;
        const float shake = 0.5f * part(knobs[5]) * std::min(3.0f * time, 1.0f) * sine(6.2f * time);
        time += seconds;
        const float hertz = note_frequency(note + bend + shake);
        const float step = std::min(hertz / kRate, 0.45f);
        const float apart = std::min(note_frequency(note + bend + shake + 0.3f * part(knobs[3])) / kRate, 0.45f);
        // From the first wave to the second in steps, as the games did it
        const float speed = between(0.03f, 3.0f, part(knobs[2]));
        const bool later = knobs[0] != knobs[1] && time > speed;
        const ShortWave& wave = later ? second : first;
        const float strength = accent ? 0.42f : 0.31f;
        const float depth = part(knobs[4]) * part(knobs[4]);
        // Eight voices of the N163 leave 15 kHz for each, which can be heard.
        const float voices = kChip == WaveChip::kN163 ? 1.0f + std::round(7.0f * part(knobs[4])) : 1.0f;
        const float rate = std::min(119318.0f / voices / kRate, 1.0f);
        const float modulator = kChip == WaveChip::kDisk ? step * static_cast<float>(1 + (knobs[3] >> 4u)) * 0.5f : 0.0f;
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            const float loudness = loud.next(times.rise, times.fall_a, times.level, times.fall_b);
            const float stepped = std::round(loudness * 15.0f) / 15.0f * strength;
            float y = 0.0f;
            if constexpr (kChip == WaveChip::kDisk) { // one wave bends the other
                bent += modulator;
                bent -= std::floor(bent);
                const float push = depth * 1.4f * std::round(sine(bent) * 4.0f) / 4.0f;
                at += step * std::max(1.0f + push, 0.0f);
                at -= std::floor(at);
                y = wave[static_cast<std::size_t>(at * 63.999f)];
                held += 0.22f * (y - held); // its output is dull
                y = 1.25f * held;
            } else {
                at += step;
                at -= std::floor(at);
                y = wave[static_cast<std::size_t>(at * 63.999f)];
                if (kChip == WaveChip::kScc && knobs[3] > 2u) { // a second channel beside it
                    other += apart;
                    other -= std::floor(other);
                    y = 0.6f * (y + wave[static_cast<std::size_t>(other * 63.999f)]);
                }
                if (kChip == WaveChip::kN163) {
                    turn += rate;
                    if (turn >= 1.0f) {
                        turn -= 1.0f;
                        held = y;
                        y *= 1.0f + 0.12f * (voices - 1.0f); // the others are silent, so there is a whine
                    } else {
                        y = held * (1.0f - 0.12f * (voices - 1.0f));
                    }
                }
            }
            stereo[2u * i] += stepped * y;
            stereo[2u * i + 1u] += stepped * y;
            lately = std::max(lately, stepped);
        }
    }
};
template <WaveChip kChip, std::size_t kCount>
class WaveMachine final : public ManyKeys<WaveKey<kChip>, kCount> {
public:
    void use(const std::array<std::int8_t, 32>& wave) override {
        if (known_ && wave == steps_) {
            return;
        }
        known_ = true;
        steps_ = wave;
        for (std::size_t i = 0; i < own_.size(); ++i) {
            own_[i] = static_cast<float>(wave[i / 2u]) / 127.0f;
        }
        for (WaveKey<kChip>& key : this->keys_) {
            key.own = &own_;
        }
    }
    using Voice::use;

private:
    std::array<std::int8_t, 32> steps_{};
    ShortWave own_{};
    bool known_ = false;
    int chord(const Knobs& knobs) const override { return knobs[10]; }
};

// --- The AY: squares, one noise, and an envelope quick enough to be a bass -------------------------------------

struct AyKey : KeyState {
    float at = 0.0f;
    float buzz = 0.0f;
    float sid = 0.0f;
    float time = 0.0f;
    std::uint32_t bits = 1;
    float noise_at = 0.0f;

    void start(const Knobs&) { time = 0.0f; }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        const Times times(0.0f, part(knobs[5]), part(knobs[6]), part(knobs[7]));
        note += 0.3f * (target - note);
        const int arp = knobs[1];
        const int notes = arp == 0 ? 1 : arp == 7 ? 2 : arp == 3 || arp == 4 ? 4 : 3;
        const int speed = 1 + (kKnobMax - knobs[2]) / 16;
        const int offset = kChords[std::min(arp, 7)][static_cast<int>(time * 50.0f) / speed % notes];
        const float shake = 0.4f * part(knobs[8]) * std::min(3.0f * time, 1.0f) * sine(6.0f * time);
        const float tone = note + bend + static_cast<float>(offset) + shake;
        // The chip counts, so high notes are a little out of tune.
        const auto count = [](float clock, float hertz) { return clock / std::max(std::round(clock / hertz), 1.0f); };
        const float step = std::min(count(125000.0f, std::min(note_frequency(tone), 12000.0f)) / kRate, 0.45f);
        const float envelope = std::min(count(7812.5f, std::min(note_frequency(tone - 12.0f + 0.12f * around(knobs[4])), 3000.0f)) / kRate, 0.4f);
        const float apart = step * power_of_two(around(knobs[4]) * 2.0f);
        const int wave = knobs[0];
        const float strength = accent ? 0.5f : 0.36f;
        const float hiss = between(0.02f, 0.65f, part(knobs[3]));
        time += static_cast<float>(frames) / kRate;
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            const float loudness = loud.next(times.rise, times.fall_a, times.level, times.fall_b);
            // Its 16 levels are 3 dB apart.
            const float level = loudness < 0.004f ? 0.0f : power_of_two(-0.5f * std::round(-2.0f * std::log2(loudness)));
            at += step;
            at -= std::floor(at);
            buzz += envelope;
            buzz -= std::floor(buzz);
            sid += apart;
            sid -= std::floor(sid);
            noise_at += hiss;
            if (noise_at >= 1.0f) {
                noise_at -= 1.0f;
                bits = bits >> 1u | ((bits ^ bits >> 3u) & 1u) << 16u;
            }
            const float square = at < 0.5f ? 1.0f : 0.0f;
            const float saw = power_of_two(-7.5f * (1.0f - buzz));
            const float both = power_of_two(-7.5f * (1.0f - std::fabs(2.0f * buzz - 1.0f)));
            const float rain = (bits & 1u) != 0u ? 1.0f : 0.0f;
            float y = 0.0f;
            float middle = 0.5f;
            switch (wave) {
            case 0: y = square; break;
            case 1: y = rain; break;
            case 2: y = square * rain; middle = 0.25f; break;
            case 3: y = 1.4f * saw; middle = 0.26f; break;            // the envelope alone
            case 4: y = 1.4f * both; middle = 0.26f; break;
            case 5: y = 2.4f * square * saw; middle = 0.22f; break;   // both at once
            default: y = square * (sid < 0.5f ? 1.0f : 0.25f); middle = 0.31f; break; // a timer turns it down and up
            }
            const float out = strength * level * (y - middle) * 1.4f;
            stereo[2u * i] += out;
            stereo[2u * i + 1u] += out;
            lately = std::max(lately, strength * level);
        }
    }
};
class Ay final : public ManyKeys<AyKey, 3> {};

// --- Short recordings that never were: for the SNES and the Amiga ------------------------------------

constexpr std::size_t kSound = 8192;   // frames
constexpr std::size_t kRound = 4096;   // the last ones go round
constexpr float kCycle = 128.0f;       // frames of one wave
constexpr std::size_t kSounds = 8;

struct Recordings {
    std::vector<float> snes = std::vector<float>(kSounds * (kSound + 4u));
    std::vector<float> amiga = std::vector<float>(kSounds * (kSound + 4u));

    Recordings() {
        for (std::size_t kind = 0; kind < kSounds; ++kind) {
            std::vector<float> plain(kSound);
            Noise noise;
            float dull = 0.0f;
            float most = 0.01f;
            for (std::size_t i = 0; i < kSound; ++i) {
                // Everything goes round within the loop, so it has no click.
                const float t = static_cast<float>(i) / kCycle;
                const float early = std::exp(-static_cast<float>(i) / 900.0f);
                dull += 0.3f * (noise.next() - dull);
                plain[i] = shape(kind, t, early, dull);
                most = std::max(most, std::fabs(plain[i]));
            }
            float* const s = snes.data() + kind * (kSound + 4u);
            float* const a = amiga.data() + kind * (kSound + 4u);
            for (std::size_t i = 0; i < kSound; ++i) {
                plain[i] *= 0.9f / most;
                a[i] = std::round(plain[i] * 127.0f) / 127.0f;
            }
            squeeze(plain, s);
            for (std::size_t i = 0; i < 4u; ++i) {
                s[kSound + i] = s[kSound - kRound + i];
                a[kSound + i] = a[kSound - kRound + i];
            }
        }
    }

    // t: in waves.  Whole numbers of them, or 32nds, fit into the loop.
    static float shape(std::size_t kind, float t, float early, float hiss) {
        const auto many = [&](int count, float fade, float wide) { // harmonics
            float sum = 0.0f;
            for (int n = 1; n <= count; ++n) {
                const auto f = static_cast<float>(n);
                sum += std::pow(f, -fade) * sine(f * t + 0.13f * f * f + wide * sine(t / 32.0f + 0.37f * f));
            }
            return sum;
        };
        switch (kind) {
        case 0: return many(20, 1.1f, 0.12f) + many(12, 1.0f, -0.2f);                                       // strings
        case 1: return (0.35f + early) * many(8, 1.5f, 0.0f) + early * 0.4f * sine(11.0f * t) + 0.3f * early * hiss; // piano
        case 2: return many(4 + static_cast<int>(16.0f * (1.0f - early)), 0.9f, 0.0f);                       // brass
        case 3: return sine(t) + 0.2f * sine(2.0f * t) + (0.12f + 0.5f * early) * hiss;                     // flute
        case 4: return many(3 + static_cast<int>(14.0f * early), 0.9f, 0.0f) + early * 0.6f * sine(6.0f * t);  // slap bass
        case 5: return sine(t) + 0.7f * early * sine(5.0f * t) + (0.2f + 0.6f * early) * sine(8.96875f * t); // bell
        case 6: // choir: harmonics around two vowels
            return sine(t + 0.1f * sine(t / 32.0f)) + 0.8f * sine(2.0f * t) + 0.7f * sine(3.0f * t + 0.2f * sine(t / 16.0f))
                + 0.3f * sine(8.0f * t) + 0.25f * sine(9.0f * t + 0.2f * sine(t / 32.0f)) + 0.05f * hiss;
        default: return many(18, 0.7f, 0.0f) * (0.5f + early) + 0.8f * sine(1.5f * t) + 0.6f * sine(1.1875f * t); // a chord stab
        }
    }

    // As the SNES keeps it: 16 frames share a size, and each is four bits of what a simple guess left over.
    static void squeeze(const std::vector<float>& from, float* to) {
        constexpr float kGuess[3][2] = {{0.0f, 0.0f}, {0.9375f, 0.0f}, {1.90625f, -0.9375f}};
        float before[2] = {};
        for (std::size_t block = 0; block + 16u <= kSound; block += 16u) {
            float best = 1e9f;
            float kept[16] = {};
            float after[2] = {};
            for (const auto& guess : kGuess) {
                for (int size = 0; size < 13; ++size) {
                    const float unit = std::ldexp(1.0f, size - 15);
                    float one = before[0];
                    float two = before[1];
                    float wrong = 0.0f;
                    float made[16];
                    for (std::size_t i = 0; i < 16u; ++i) {
                        const float expected = guess[0] * one + guess[1] * two;
                        const float x = expected + unit * std::clamp(std::round((from[block + i] - expected) / unit), -8.0f, 7.0f);
                        wrong += (x - from[block + i]) * (x - from[block + i]);
                        made[i] = x;
                        two = one;
                        one = x;
                    }
                    if (wrong < best) {
                        best = wrong;
                        std::copy(std::begin(made), std::end(made), std::begin(kept));
                        after[0] = one;
                        after[1] = two;
                    }
                }
            }
            before[0] = after[0];
            before[1] = after[1];
            std::copy(std::begin(kept), std::end(kept), to + block);
        }
    }
};
const Recordings& recordings() {
    static const Recordings kAll;
    return kAll;
}

struct SnesKey : KeyState {
    double at = 0.0;
    float time = 0.0f;

    void start(const Knobs&) {
        at = 0.0;
        time = 0.0f;
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        const float* const from = recordings().snes.data() + std::min<std::size_t>(knobs[0], kSounds - 1u) * (kSound + 4u);
        const Times times(part(knobs[1]), part(knobs[2]), part(knobs[3]), part(knobs[4]));
        note += 0.3f * (target - note);
        const float shake = 0.5f * part(knobs[5]) * std::min(2.0f * time, 1.0f) * sine(5.6f * time);
        time += static_cast<float>(frames) / kRate;
        const double step = std::min(static_cast<double>(note_frequency(note + bend + shake) * kCycle / kRate), 8.0);
        const float strength = accent ? 0.62f : 0.46f;
        const float pan = 0.5f + 0.35f * sine(static_cast<float>(number) * 0.19f); // each note has its place
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            at += step;
            at -= at >= static_cast<double>(kSound) ? static_cast<double>(kRound) : 0.0;
            const auto place = static_cast<std::size_t>(at);
            const auto t = static_cast<float>(at - static_cast<double>(place));
            const float* const x = from + place;
            // Its curve between four frames is a soft one, so all it plays is a little dull.
            const float u = 1.0f - t;
            const float y = (u * u * u * x[0] + (4.0f - 6.0f * t * t + 3.0f * t * t * t) * x[1]
                + (4.0f - 6.0f * u * u + 3.0f * u * u * u) * x[2] + t * t * t * x[3]) / 6.0f;
            const float gain = strength * loud.next(times.rise, times.fall_a, times.level, times.fall_b);
            stereo[2u * i] += gain * y * (1.0f - pan);
            stereo[2u * i + 1u] += gain * y * pan;
            lately = std::max(lately, gain);
        }
    }
};
class Snes final : public ManyKeys<SnesKey, 8> {
    int chord(const Knobs& knobs) const override { return knobs[9]; }
    void finish(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const float amount = part(knobs[6]);
        const std::size_t length = 768u * (1u + static_cast<std::size_t>(part(knobs[7]) * 14.99f)); // steps of 16 ms
        const float back = 0.9f * part(knobs[8]);
        for (std::size_t i = 0; i < frames; ++i) {
            for (std::size_t side = 0; side < 2u; ++side) {
                const std::size_t place = 2u * ((at_ + kRoom - length) % kRoom) + side;
                dull_[side] += 0.45f * (echo_[place] - dull_[side]); // its eight taps mostly make the echo dull
                const float dry = stereo[2u * i + side];
                stereo[2u * i + side] = dry + amount * dull_[side];
                echo_[2u * at_ + (side ^ 1u)] = std::round((dry + back * dull_[side]) * 16384.0f) / 16384.0f;
            }
            at_ = (at_ + 1u) % kRoom;
        }
    }
    static constexpr std::size_t kRoom = 768u * 16u;
    std::vector<float> echo_ = std::vector<float>(2u * kRoom);
    std::size_t at_ = 0;
    float dull_[2] = {};
};

struct PaulaKey : KeyState {
    double at = 0.0;
    float time = 0.0f;
    float held = 0.0f;
    float left_over = 0.0f;

    void start(const Knobs&) {
        at = 0.0;
        time = left_over = 0.0f;
    }
    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        const float* const from = recordings().amiga.data() + std::min<std::size_t>(knobs[0], kSounds - 1u) * (kSound + 4u);
        const Times times(part(knobs[5]), part(knobs[6]), part(knobs[7]), part(knobs[8]));
        note += 0.3f * (target - note);
        const int arp = knobs[1];
        const int notes = arp == 0 ? 1 : arp == 7 ? 2 : arp == 3 || arp == 4 ? 4 : 3;
        const int speed = 1 + (kKnobMax - knobs[2]) / 16;
        const int offset = kChords[std::min(arp, 7)][static_cast<int>(time * 50.0f) / speed % notes];
        // Recorded at some rate and played at another: a whole number of ticks for each frame.
        const float apart = std::round(between(8.0f, 1.0f, part(knobs[3]))); // frames that are left out
        const float hertz = note_frequency(note + bend + static_cast<float>(offset)) * kCycle / apart;
        const float real = 3546895.0f / std::max(std::round(3546895.0f / hertz), 60.0f);
        const float step = real / kRate;
        const float strength = accent ? 0.62f : 0.46f;
        // The four voices are at the left or right side and nowhere else.
        const float wide = part(knobs[4]);
        const float pan = (age & 3u) == 1u || (age & 3u) == 2u ? 0.5f + 0.5f * wide : 0.5f - 0.5f * wide;
        time += static_cast<float>(frames) / kRate;
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            // It holds each frame until the next.  Here is what it did on the way.
            float sum = 0.0f;
            float left = step;
            while (left_over < left) {
                sum += left_over * held;
                left -= left_over;
                left_over = 1.0f;
                at += static_cast<double>(apart);
                at -= at >= static_cast<double>(kSound) ? static_cast<double>(kRound) : 0.0;
                held = from[static_cast<std::size_t>(at)];
            }
            sum += left * held;
            left_over -= left;
            const float loudness = std::round(64.0f * loud.next(times.rise, times.fall_a, times.level, times.fall_b)) / 64.0f;
            const float y = strength * loudness * sum / step;
            stereo[2u * i] += y * (1.0f - pan);
            stereo[2u * i + 1u] += y * pan;
            lately = std::max(lately, strength * loudness);
        }
    }
};
class Paula final : public ManyKeys<PaulaKey, 4> {
    int chord(const Knobs&) const override { return 0; }
    void finish(float* stereo, std::size_t frames, const Knobs& knobs) override {
        const float cutoff = between(1500.0f, 15000.0f, part(knobs[9])); // the light of the power switch
        for (std::size_t i = 0; i < 2u * frames; ++i) {
            StateFilter& filter = filters_[i & 1u];
            filter.next(stereo[i], cutoff, 0.35f);
            stereo[i] = filter.low;
        }
    }
    StateFilter filters_[2];
};

// --- The chip that talks ------------------------------------------------------------------------------------

struct Sound {
    char letter;
    float low, middle, high; // Hz of the three resonances
    float voice;             // how much of the throat and of the breath
    float breath;
    float length; // seconds
};
constexpr Sound kSpoken[] = {
    {' ', 500, 1500, 2500, 0.0f, 0.0f, 0.07f},
    {'A', 730, 1090, 2440, 1.0f, 0.0f, 0.16f}, {'a', 660, 1720, 2410, 1.0f, 0.0f, 0.14f},
    {'E', 530, 1840, 2480, 1.0f, 0.0f, 0.12f}, {'e', 500, 1350, 2400, 0.9f, 0.0f, 0.09f},
    {'I', 270, 2290, 3010, 1.0f, 0.0f, 0.14f}, {'i', 390, 1990, 2550, 1.0f, 0.0f, 0.09f},
    {'O', 570, 840, 2410, 1.0f, 0.0f, 0.15f}, {'o', 440, 1020, 2240, 1.0f, 0.0f, 0.12f},
    {'U', 300, 870, 2240, 1.0f, 0.0f, 0.15f}, {'u', 640, 1190, 2390, 1.0f, 0.0f, 0.10f},
    {'L', 360, 1300, 2700, 0.7f, 0.0f, 0.07f}, {'R', 310, 1060, 1380, 0.8f, 0.0f, 0.08f},
    {'M', 280, 900, 2200, 0.5f, 0.0f, 0.08f}, {'N', 280, 1700, 2600, 0.5f, 0.0f, 0.08f},
    {'W', 290, 610, 2150, 0.8f, 0.0f, 0.07f}, {'Y', 260, 2070, 3020, 0.8f, 0.0f, 0.06f},
    {'S', 1200, 2600, 3600, 0.0f, 0.55f, 0.11f}, {'Z', 260, 2200, 3500, 0.5f, 0.35f, 0.09f},
    {'H', 600, 1500, 2500, 0.0f, 0.35f, 0.06f}, {'F', 900, 1900, 3300, 0.0f, 0.25f, 0.09f},
    {'V', 250, 1100, 2100, 0.6f, 0.1f, 0.06f}, {'C', 1000, 2000, 2900, 0.0f, 0.7f, 0.09f}, // ch, sh
    {'B', 200, 800, 2100, 0.5f, 0.0f, 0.05f}, {'D', 250, 1700, 2600, 0.5f, 0.1f, 0.05f},
    {'G', 250, 1900, 2500, 0.5f, 0.1f, 0.05f}, {'P', 500, 900, 2300, 0.0f, 0.5f, 0.03f},
    {'T', 700, 2300, 3500, 0.0f, 0.8f, 0.03f}, {'K', 600, 1800, 2400, 0.0f, 0.7f, 0.04f},
    {'-', 400, 1400, 2400, 0.0f, 0.0f, 0.04f}, // the pause before a P, T or K
};
constexpr const char* kSaid[] = {
    "CI-PiSAiZeR", "HeLOU", "KeM-PYU-TeR", "Da NS", "RO-BA-T", "MYUZiK", "WuN", "-TU", "ORI", "FOR",
    "SIS-TeM", "eRO R", "PLEI", "GEIM OUVeR", "INSER- KOiN", "Ei I O U",
};
constexpr int kWords = 16;

struct TalkKey : KeyState {
    static constexpr float kSlow = 10000.0f; // how many frames a second it makes
    const char* said = kSaid[0];
    std::size_t at = 0;      // the letter
    float along = 0.0f;      // in it
    float held = 0.0f;
    float turn = 1.0f;       // until its next frame
    float phase = 0.0f;
    float time = 0.0f;
    float now[5] = {500, 1500, 2500, 0, 0};
    float memory[3][2] = {};
    Noise noise;

    static const Sound& sound(char letter) {
        for (const Sound& each : kSpoken) {
            if (each.letter == letter) {
                return each;
            }
        }
        return kSpoken[0];
    }
    void start(const Knobs& knobs) {
        // NEXT WORD: a new one with each key
        const std::size_t word = knobs[0] + (knobs[1] != 0 ? age - 1u : 0u);
        said = kSaid[word % static_cast<std::size_t>(kWords)];
        at = 0;
        along = time = 0.0f;
        now[3] = now[4] = 0.0f;
    }
    static bool vowel(char letter) { return letter != ' ' && letter != '\0' && std::char_traits<char>::find("AaEeIiOoUu", 10, letter) != nullptr; }

    void render(float* stereo, std::size_t frames, const Knobs& knobs, float bend) {
        const float speed = between(0.35f, 3.0f, part(knobs[2]));
        const float throat = between(0.6f, 1.7f, part(knobs[3]));
        const float whisper = part(knobs[4]);
        const float robot = part(knobs[5]);
        const bool stays = knobs[6] != 0;
        note += 0.2f * (target - note);
        const float strength = accent ? 0.75f : 0.55f;
        const float ending = fall(between(0.02f, 1.5f, part(knobs[8])));
        const float bits = between(6.0f, 200.0f, 1.0f - part(knobs[7]));
        lately *= 0.99f;
        for (std::size_t i = 0; i < frames; ++i) {
            turn += kSlow / kRate;
            if (turn >= 1.0f) {
                turn -= 1.0f;
                const char letter = said[at];
                const Sound& goal = sound(letter);
                const bool last_vowel = vowel(letter) && !later_vowel();
                if (letter != '\0' && !(stays && last_vowel && down)) {
                    along += speed / kSlow;
                    if (along > goal.length) {
                        along = 0.0f;
                        ++at;
                    }
                }
                time += 1.0f / kSlow;
                const bool sharp = letter == 'P' || letter == 'T' || letter == 'K' || letter == 'B' || letter == 'D' || letter == 'G';
                const float quick = std::min((sharp ? 0.03f : 0.006f) * std::max(speed, 0.7f), 0.2f);
                const float to[5] = {goal.low * throat, goal.middle * throat, goal.high * throat, letter == '\0' ? 0.0f : goal.voice, letter == '\0' ? 0.0f : goal.breath};
                for (std::size_t each = 0; each < 5u; ++each) {
                    now[each] += (each > 2u ? 1.6f * quick : quick) * (to[each] - now[each]);
                }
                // The voice sinks a little, as it does when one talks.  The robot's does not.
                const float sinks = (1.0f - robot) * (0.8f * sine(4.7f * time) * 0.3f - 1.2f * std::min(time, 1.0f));
                const float step = std::min(note_frequency(note + bend + sinks) / kSlow, 0.45f);
                phase += step;
                float pulse = -step * 2.0f;
                if (phase >= 1.0f) {
                    phase -= std::floor(phase);
                    pulse += 2.0f;
                }
                const float air = noise.next();
                const float x = now[3] * ((1.0f - whisper) * 0.55f * pulse + whisper * 0.35f * air) + 0.4f * now[4] * air;
                // Three resonances beside each other
                constexpr float kWidths[3] = {70.0f, 100.0f, 160.0f};
                constexpr float kLevels[3] = {1.0f, -0.6f, 0.35f};
                float sum = 0.0f;
                for (std::size_t each = 0; each < 3u; ++each) {
                    const float r = 1.0f - kPi * kWidths[each] / kSlow;
                    const float turns = std::min(now[each] / kSlow, 0.47f);
                    const float y = x + 2.0f * r * sine(turns + 0.25f) * memory[each][0] - r * r * memory[each][1];
                    memory[each][1] = memory[each][0];
                    memory[each][0] = y;
                    sum += kLevels[each] * (each == 0u || now[4] < 0.2f ? 1.0f : 1.5f) * y * (0.25f + 0.75f * sine(0.5f * turns));
                }
                held = std::round(soft(0.55f * sum) * bits) / bits;
            }
            if (!down) {
                loud.value *= ending;
            } else {
                loud.value = std::min(loud.value + 0.01f, 1.0f);
            }
            const float gain = strength * loud.value;
            stereo[2u * i] += gain * held;
            stereo[2u * i + 1u] += gain * held;
            lately = std::max(lately, said[at] == '\0' ? 0.5f * std::fabs(gain * held) : gain);
        }
        loud.rising = false;
    }
    bool later_vowel() const {
        for (std::size_t i = at + 1u; said[i] != '\0'; ++i) {
            if (vowel(said[i])) {
                return true;
            }
        }
        return false;
    }
};
class Talk final : public ManyKeys<TalkKey, 4> {
    int chord(const Knobs& knobs) const override { return knobs[9]; }
};

} // namespace

void prepare_chips() {
    (void)short_waves();
    (void)recordings();
    prepare_rave();
}

std::unique_ptr<Voice> make_chip_voice(Machine machine) {
    switch (machine) {
    case Machine::kSnes: return std::make_unique<Snes>();
    case Machine::kOpm: return std::make_unique<Opm>();
    case Machine::kOpl3: return std::make_unique<Opl3>();
    case Machine::kScc: return std::make_unique<WaveMachine<WaveChip::kScc, 5>>();
    case Machine::kN163: return std::make_unique<WaveMachine<WaveChip::kN163, 8>>();
    case Machine::kDisk: return std::make_unique<WaveMachine<WaveChip::kDisk, 4>>();
    case Machine::kAy: return std::make_unique<Ay>();
    case Machine::kPaula: return std::make_unique<Paula>();
    case Machine::kTalk: return std::make_unique<Talk>();
    default: return make_rave_voice(machine);
    }
}

} // namespace chipisizer::synth
