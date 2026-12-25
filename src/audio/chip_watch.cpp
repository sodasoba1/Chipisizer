#include "audio/chip_watch.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace recca {
namespace {

using Kind = VgmChipKind;
using u8 = std::uint8_t;

constexpr float kDrumTime = 0.12f;

float decibels(double fall) { return static_cast<float>(std::pow(10.0, -fall / 20.0)); }

// The rates of the YM2612 and its family: 0..31, or 0..15 for the release.  fast: from the key
double opn_speed(unsigned rate, unsigned most, unsigned fast, double samples) {
    if (rate == 0u) {
        return 0.0;
    }
    const unsigned all = std::min((most == 15u ? 4u * rate + 2u : 2u * rate) + fast, 63u);
    return 0.09375 * samples / 3.0 * (4.0 + (all & 3u)) / 8.0 * std::exp2(static_cast<double>(all >> 2u) - 11.0);
}

struct OpnPart {
    u8 detune_times, softer, attack, decay, later, sustain_release;
};

FmTone::Part opn_part(const OpnPart& from, double samples) {
    FmTone::Part part;
    const unsigned fast = 16u >> (3u - (from.attack >> 6u)); // for a key in the middle
    part.times = from.detune_times & 15u;
    const unsigned detune = from.detune_times >> 4u & 7u;
    part.detune = static_cast<std::int8_t>(detune < 4u ? static_cast<int>(detune) : 4 - static_cast<int>(detune));
    part.softer = from.softer & 127u;
    part.attack = FmTone::fall_speed(13.8 * opn_speed(from.attack & 31u, 31u, fast, samples));
    part.decay = FmTone::fall_speed(opn_speed(from.decay & 31u, 31u, fast, samples));
    part.later = FmTone::fall_speed(opn_speed(from.later & 31u, 31u, fast, samples));
    part.release = FmTone::fall_speed(opn_speed(from.sustain_release & 15u, 15u, fast, samples));
    const unsigned sustain = from.sustain_release >> 4u;
    part.sustain = static_cast<u8>(sustain == 15u ? 93u : 3u * sustain);
    return part;
}

// Drivers change the volume with the parts that are heard; the sound stays the same.
void take_volume(Tone& tone) {
    constexpr u8 kHeard[10] = {8, 8, 8, 8, 10, 14, 14, 15, 2, 3};
    const unsigned heard = kHeard[std::min<unsigned>(tone.fm.algorithm, 9u)];
    unsigned least = 127;
    for (std::size_t i = 0; i < 4u; ++i) {
        least = (heard >> i & 1u) != 0u ? std::min<unsigned>(least, tone.fm.parts[i].softer) : least;
    }
    for (std::size_t i = 0; i < 4u; ++i) {
        u8& softer = tone.fm.parts[i].softer;
        softer = static_cast<u8>((heard >> i & 1u) != 0u ? softer - least : softer);
    }
    tone.volume *= decibels(0.75 * least);
}

} // namespace

Tone game_boy_tone(const std::uint8_t* registers, int channel, float volume) {
    const std::uint8_t* const own = registers + 5 * channel;
    const std::uint8_t* const all = registers + 0x14;
    Tone tone;
    tone.chip = Tone::Chip::kGameBoy;
    const unsigned pitch = own[3] | (own[4] & 7u) << 8u;
    tone.volume = volume;
    const unsigned sides = all[1] >> channel & 0x11u;
    tone.pan = sides == 0x10u ? std::int8_t{-50} : sides == 0x01u ? std::int8_t{50} : std::int8_t{0};
    tone.volume = sides == 0u ? 0.0f : tone.volume;
    if (channel == 3) {
        tone.kind = Tone::Kind::kNoise;
        const unsigned divider = own[3] & 7u;
        tone.hertz = 524288.0 / (divider == 0u ? 0.5 : divider) / std::exp2((own[3] >> 4u) + 1.0);
        tone.shape = (own[3] & 8u) != 0u ? 1u : 0u;
        return tone;
    }
    if (channel == 2) {
        tone.kind = Tone::Kind::kWave;
        tone.hertz = 65536.0 / (2048.0 - pitch);
        constexpr float kLoud[4] = {0.0f, 1.0f, 0.5f, 0.25f};
        tone.volume *= (own[0] & 0x80u) != 0u ? kLoud[own[2] >> 5u & 3u] : 0.0f;
        std::array<std::uint8_t, 32> steps{};
        for (std::size_t i = 0; i < steps.size(); ++i) {
            steps[i] = registers[0x20u + i / 2u] >> (i % 2u == 0u ? 4u : 0u) & 15u;
        }
        set_wave(tone, steps.data(), steps.size());
        return tone;
    }
    tone.hertz = 131072.0 / (2048.0 - pitch);
    tone.shape = own[1] >> 6u;
    return tone;
}

void ChipWatch::add(Kind kind, unsigned which, std::uint32_t clock) {
    switch (kind) {
    case Kind::kSn76489: case Kind::kYm2413: case Kind::kYm2612: case Kind::kYm2151: case Kind::kYm2203: case Kind::kYm2608:
    case Kind::kYm2610: case Kind::kYm3812: case Kind::kYm3526: case Kind::kY8950: case Kind::kYmf262: case Kind::kAy8910:
    case Kind::kGameBoy: case Kind::kK051649: case Kind::kHuC6280: {
        Chip chip{};
        chip.kind = kind;
        chip.which = which;
        chip.clock = clock;
        std::fill(std::begin(chip.sega_volume), std::end(chip.sega_volume), std::uint8_t{15});
        chips_.push_back(chip);
        break;
    }
    default: break;
    }
}

void ChipWatch::strike(Chip& chip, std::size_t channel, unsigned parts) {
    if (parts != 0u && chip.keys[channel] == 0u) {
        ++chip.strikes[channel];
    }
    chip.keys[channel] = static_cast<u8>(parts);
}

void ChipWatch::hit(Chip& chip, unsigned drums) {
    for (std::size_t drum = 0; drum < 8u; ++drum) {
        if ((drums >> drum & 1u) != 0u) {
            chip.drum_left[drum] = kDrumTime;
            chip.drums = static_cast<u8>(chip.drums ^ 1u << drum); // turns with each one
        }
    }
}

void ChipWatch::game_boy(Chip& chip, unsigned reg, unsigned value) {
    chip.registers[reg] = static_cast<u8>(value);
    if (reg >= 0x14u || (reg % 5u != 4u && reg % 5u != 2u)) {
        return;
    }
    const std::size_t channel = reg / 5u;
    const u8* const own = &chip.registers[5u * channel];
    if (reg % 5u == 4u && (value & 0x80u) != 0u) {
        ++chip.strikes[channel];
        chip.envelope[channel] = channel == 2u ? 15.0f : static_cast<float>(own[2] >> 4u);
        const float whole = channel == 2u ? 256.0f - own[1] : 64.0f - static_cast<float>(own[1] & 63u);
        chip.left[channel] = (value & 0x40u) != 0u ? whole / 256.0f : 1e9f;
    } else if (reg % 5u == 2u && channel != 2u && (value & 0xF8u) == 0u) {
        chip.envelope[channel] = 0.0f; // its converter is off
    }
}

void ChipWatch::write(Kind kind, unsigned which, unsigned port, unsigned reg, unsigned value) {
    const auto found = std::find_if(chips_.begin(), chips_.end(), [&](const Chip& chip) { return chip.kind == kind && chip.which == which; });
    if (found == chips_.end()) {
        return;
    }
    Chip& chip = *found;
    const auto byte = static_cast<u8>(value);
    switch (kind) {
    case Kind::kSn76489: {
        if (reg != 0u) {
            break; // where its channels are
        }
        const bool first = (value & 0x80u) != 0u;
        chip.latch = first ? value >> 4u & 7u : chip.latch;
        const unsigned channel = chip.latch >> 1u;
        if ((chip.latch & 1u) != 0u) {
            chip.sega_volume[channel] = byte & 15u;
        } else if (channel < 3u) {
            std::uint16_t& pitch = chip.sega_pitch[channel];
            pitch = static_cast<std::uint16_t>(first ? (pitch & 0x3F0u) | (value & 15u) : (pitch & 15u) | (value & 63u) << 4u);
        } else {
            chip.registers[0] = byte;
        }
        break;
    }
    case Kind::kGameBoy:
        if (reg < 0x30u) {
            game_boy(chip, reg, value);
        }
        break;
    case Kind::kHuC6280: {
        const unsigned channel = std::min(chip.registers[0] & 7u, 5u);
        if (reg < 2u) {
            chip.registers[reg] = byte;
        } else if (reg == 6u) {
            u8& at = chip.wave_at[channel];
            if ((chip.registers[16u * (channel + 1u) + 4u] & 0xC0u) == 0u) {
                chip.waves[channel][at] = byte & 31u;
                at = (at + 1u) & 31u;
            }
        } else if (reg < 16u) {
            if (reg == 4u && (value & 0x40u) != 0u) {
                chip.wave_at[channel] = 0;
            }
            chip.registers[16u * (channel + 1u) + reg] = byte;
        }
        break;
    }
    case Kind::kK051649:
        switch (port) {
        case 0: chip.waves[std::min(reg >> 5u, 3u)][reg & 31u] = static_cast<u8>(value ^ 0x80u); break;
        case 1: chip.registers[reg & 15u] = byte; break;          // pitch
        case 2: chip.registers[16u + (reg & 7u)] = byte; break;   // volume
        case 3: chip.registers[24u] = byte; break;                // which ones sound
        case 4: chip.waves[std::min(reg >> 5u, 4u)][reg & 31u] = static_cast<u8>(value ^ 0x80u); break; // SCC+
        default: break;
        }
        if (port == 0u && (reg >> 5u) == 3u) { // the last two share one
            chip.waves[4][reg & 31u] = static_cast<u8>(value ^ 0x80u);
        }
        break;
    case Kind::kYm2413:
        reg &= 63u;
        if (reg >= 0x20u && reg < 0x29u) {
            strike(chip, reg - 0x20u, value >> 4u & 1u);
        } else if (reg == 0x0Eu) {
            const unsigned drums = (value & 0x20u) != 0u ? value & 31u : 0u;
            hit(chip, drums & ~static_cast<unsigned>(chip.registers[0x0E]));
        }
        chip.registers[reg] = byte;
        break;
    case Kind::kYm2151:
        reg &= 255u;
        if (reg == 8u) {
            strike(chip, value & 7u, value >> 3u & 15u);
        }
        chip.registers[reg] = byte;
        break;
    case Kind::kYm3812: case Kind::kYm3526: case Kind::kY8950: case Kind::kYmf262:
        if (reg == 0xBDu && port == 0u) {
            const unsigned drums = (value & 0x20u) != 0u ? value & 31u : 0u;
            hit(chip, drums & ~static_cast<unsigned>(chip.registers[0xBD]));
        }
        reg &= 255u;
        if (reg >= 0xB0u && reg < 0xB9u) {
            strike(chip, reg - 0xB0u + 9u * (port & 1u), value >> 5u & 1u);
        }
        chip.registers[reg + 256u * (port & 1u)] = byte;
        break;
    case Kind::kAy8910: chip.registers[reg & 15u] = byte; break;
    default: { // the YM2612, YM2203, YM2608 and YM2610
        reg &= 255u;
        if (port == 0u && reg == 0x28u) {
            const unsigned channel = value & 3u;
            if (channel < 3u) {
                strike(chip, channel + ((value & 4u) != 0u ? 3u : 0u), value >> 4u);
            }
        } else if (kind == Kind::kYm2608 && port == 0u && reg == 0x10u && (value & 0x80u) == 0u) {
            hit(chip, (value & 63u) << 0u); // its drums: kick, snare, cymbal, hat, tom, rim
        } else if (kind == Kind::kYm2610 && port == 1u && reg == 0u && (value & 0x80u) == 0u) {
            hit(chip, value & 63u);
        }
        chip.registers[reg + 256u * (port & 1u)] = byte;
        break;
    }
    }
}

void ChipWatch::sample_starts(std::uint32_t from) {
    for (Chip& chip : chips_) {
        if (chip.kind == Kind::kYm2612) {
            chip.sample = from;
            chip.sample_left = kDrumTime;
            ++chip.strikes[11];
        }
    }
}

void ChipWatch::advance(double seconds) {
    const auto by = static_cast<float>(seconds);
    for (Chip& chip : chips_) {
        for (float& left : chip.drum_left) {
            left = std::max(left - by, 0.0f);
        }
        chip.sample_left = std::max(chip.sample_left - by, 0.0f);
        if (chip.kind != Kind::kGameBoy) {
            continue;
        }
        for (std::size_t channel = 0; channel < 4u; ++channel) {
            const u8 own = chip.registers[5u * channel + 2u];
            const unsigned period = own & 7u;
            if (channel != 2u && period != 0u) {
                const float change = 64.0f / static_cast<float>(period) * by;
                chip.envelope[channel] = std::clamp(chip.envelope[channel] + ((own & 8u) != 0u ? change : -change), 0.0f, 15.0f);
            }
            chip.left[channel] -= by;
            chip.envelope[channel] = chip.left[channel] <= 0.0f ? 0.0f : chip.envelope[channel];
        }
    }
}

void ChipWatch::drum_tones(const Chip& chip, std::vector<Tone>& to) {
    // Which bit is which drum of the studio
    constexpr u8 kOpl[5] = {7, 9, 2, 1, 0};
    constexpr u8 kRhythm[6] = {0, 1, 9, 7, 3, 5};
    const bool opl = chip.kind == Kind::kYm2413 || chip.kind == Kind::kYm3812 || chip.kind == Kind::kYm3526 || chip.kind == Kind::kY8950
        || chip.kind == Kind::kYmf262;
    const bool rhythm = chip.kind == Kind::kYm2608 || chip.kind == Kind::kYm2610;
    for (std::size_t drum = 0; drum < (opl ? 5u : rhythm ? 6u : 0u); ++drum) {
        Tone tone;
        tone.kind = Tone::Kind::kDrum;
        tone.hertz = opl ? kOpl[drum] : kRhythm[drum];
        tone.volume = chip.drum_left[drum] > 0.0f ? 1.0f : 0.0f;
        tone.strikes = chip.drums >> drum & 1u;
        to.push_back(tone);
    }
}

void ChipWatch::fm_tones(const Chip& chip, unsigned channels, std::vector<Tone>& to) {
    const double samples = chip.clock / (chip.kind == Kind::kYm2203 ? 72.0 : 144.0);
    for (unsigned number = 0; number < channels; ++number) {
        // The YM2203 has three; the YM2610 leaves out the first of each three.
        const std::size_t in = number % 3u;
        const u8* const registers = &chip.registers[number < 3u ? 0u : 256u];
        Tone tone;
        tone.kind = Tone::Kind::kFm;
        tone.chip = Tone::Chip::kFm;
        const unsigned high = registers[0xA4u + in];
        const double pitch = registers[0xA0u + in] | (high & 7u) << 8u;
        tone.hertz = pitch * std::exp2(static_cast<double>(high >> 3u & 7u) - 1.0) * samples / 1048576.0;
        tone.fm.algorithm = registers[0xB0u + in] & 7u;
        tone.fm.feedback = registers[0xB0u + in] >> 3u & 7u;
        constexpr std::size_t kPlace[4] = {0, 8, 4, 12}; // the registers have the third part before the second
        for (std::size_t part = 0; part < 4u; ++part) {
            const u8* const at = registers + 0x30u + in + kPlace[part];
            tone.fm.parts[part] = opn_part({at[0], at[0x10], at[0x20], at[0x30], at[0x40], at[0x50]}, samples);
        }
        const unsigned sides = chip.kind == Kind::kYm2203 ? 3u : registers[0xB4u + in] >> 6u;
        tone.pan = sides == 2u ? std::int8_t{-50} : sides == 1u ? std::int8_t{50} : std::int8_t{0};
        const bool samples_there = chip.kind == Kind::kYm2612 && number == 5u && (chip.registers[0x2B] & 0x80u) != 0u;
        tone.volume = chip.keys[number] != 0u && !samples_there && sides != 0u ? 1.0f : 0.0f;
        tone.strikes = chip.strikes[number];
        take_volume(tone);
        to.push_back(tone);
    }
}

void ChipWatch::opm_tones(const Chip& chip, std::vector<Tone>& to) {
    const double samples = chip.clock / 64.0;
    for (unsigned in = 0; in < 8u; ++in) {
        const u8* const registers = chip.registers.data();
        Tone tone;
        tone.kind = Tone::Kind::kFm;
        tone.chip = Tone::Chip::kFm;
        const unsigned code = registers[0x28u + in];
        constexpr u8 kHalftone[16] = {1, 2, 3, 3, 4, 5, 6, 6, 7, 8, 9, 9, 10, 11, 12, 12};
        // At 3.58 MHz the code $4A is the A of 440 Hz.
        const double note = 12.0 * (code >> 4u & 7u) + kHalftone[code & 15u] + (registers[0x30u + in] >> 2u) / 64.0;
        tone.hertz = 440.0 * std::exp2((note - 57.0) / 12.0) * chip.clock / 3579545.0;
        tone.fm.algorithm = registers[0x20u + in] & 7u;
        tone.fm.feedback = registers[0x20u + in] >> 3u & 7u;
        constexpr std::size_t kPlace[4] = {0, 16, 8, 24};
        for (std::size_t part = 0; part < 4u; ++part) {
            const u8* const at = registers + in + kPlace[part];
            tone.fm.parts[part] = opn_part({at[0x40], at[0x60], at[0x80], at[0xA0], at[0xC0], at[0xE0]}, samples);
        }
        const unsigned sides = registers[0x20u + in] >> 6u;
        tone.pan = sides == 1u ? std::int8_t{-50} : sides == 2u ? std::int8_t{50} : std::int8_t{0};
        tone.volume = chip.keys[in] != 0u && sides != 0u ? 1.0f : 0.0f;
        tone.strikes = chip.strikes[in];
        take_volume(tone);
        to.push_back(tone);
    }
}

void ChipWatch::opl_tones(const Chip& chip, bool ymf262, std::vector<Tone>& to) {
    const bool drums = (chip.registers[0xBD] & 0x20u) != 0u;
    const double samples = chip.clock / (ymf262 ? 288.0 : 72.0);
    for (unsigned number = 0; number < (ymf262 ? 18u : 9u); ++number) {
        const unsigned in = number % 9u;
        const u8* const registers = &chip.registers[number < 9u ? 0u : 256u];
        Tone tone;
        tone.kind = Tone::Kind::kFm;
        tone.chip = Tone::Chip::kFm;
        const unsigned high = registers[0xB0u + in];
        tone.hertz = static_cast<double>(registers[0xA0u + in] | (high & 3u) << 8u) * std::exp2(high >> 2u & 7u) * samples / 1048576.0;
        const unsigned first = in % 3u + 8u * (in / 3u);
        std::array<u8, 8> bytes{};
        for (unsigned part = 0; part < 2u; ++part) {
            const unsigned at = first + 3u * part;
            bytes[part] = registers[0x20u + at];
            bytes[4u + part] = registers[0x60u + at];
            bytes[6u + part] = registers[0x80u + at];
        }
        bytes[2] = registers[0x40u + first] & 63u;
        bytes[3] = registers[0xC0u + in] >> 1u & 7u;
        tone.fm = opl_patch(bytes.data());
        tone.fm.parts[1].softer = registers[0x43u + first] & 63u;
        tone.fm.algorithm = (registers[0xC0u + in] & 1u) != 0u ? 9u : 8u;
        tone.volume = (high & 0x20u) != 0u && !(drums && number >= 6u && number < 9u) ? 1.0f : 0.0f;
        tone.strikes = chip.strikes[number];
        take_volume(tone);
        to.push_back(tone);
    }
}

void ChipWatch::tones(std::vector<Tone>& to) const {
    for (const Chip& chip : chips_) {
        const u8* const registers = chip.registers.data();
        switch (chip.kind) {
        case Kind::kSn76489:
            for (std::size_t channel = 0; channel < 4u; ++channel) {
                Tone tone;
                tone.chip = Tone::Chip::kSega;
                tone.shape = 2;
                const unsigned pitch = channel < 3u ? chip.sega_pitch[channel] : 0u;
                tone.hertz = chip.clock / (32.0 * std::max(pitch, 1u));
                tone.volume = chip.sega_volume[channel] >= 15u || (channel < 3u && pitch < 6u) ? 0.0f : decibels(2.0 * chip.sega_volume[channel]);
                if (channel == 3u) {
                    const unsigned rate = registers[0] & 3u;
                    const double changes = rate == 3u ? chip.clock / (16.0 * std::max<unsigned>(chip.sega_pitch[2], 1u)) : chip.clock / (512.0 * (1u << rate)) * 2.0;
                    const bool buzz = (registers[0] & 4u) == 0u;
                    tone.kind = buzz ? Tone::Kind::kPulse : Tone::Kind::kNoise;
                    tone.shape = buzz ? 0u : 1u;
                    tone.hertz = buzz ? changes / 32.0 : changes;
                }
                to.push_back(tone);
            }
            break;
        case Kind::kAy8910:
            for (unsigned channel = 0; channel < 3u; ++channel) {
                to.push_back(ay_tone(registers, channel, chip.clock / 16.0));
            }
            break;
        case Kind::kGameBoy:
            for (std::size_t channel = 0; channel < 4u; ++channel) {
                Tone tone = game_boy_tone(registers, static_cast<int>(channel), chip.envelope[channel] / 15.0f);
                tone.strikes = chip.strikes[channel];
                to.push_back(tone);
            }
            break;
        case Kind::kHuC6280:
            for (std::size_t channel = 0; channel < 6u; ++channel) {
                const u8* const own = registers + 16u * (channel + 1u);
                Tone tone;
                tone.kind = Tone::Kind::kWave;
                tone.chip = Tone::Chip::kPcEngine;
                const unsigned pitch = own[2] | (own[3] & 15u) << 8u;
                tone.hertz = chip.clock / (32.0 * std::max(pitch, 1u));
                const unsigned volume = own[4] & 31u;
                const unsigned left = own[5] >> 4u;
                const unsigned right = own[5] & 15u;
                const bool sounds = (own[4] & 0xC0u) == 0x80u && volume != 0u;
                tone.volume = sounds ? decibels(1.5 * (31u - volume) + 3.0 * (15u - std::max(left, right))) : 0.0f;
                tone.pan = static_cast<std::int8_t>(std::clamp(6 * (static_cast<int>(right) - static_cast<int>(left)), -50, 50));
                if (channel >= 4u && (own[7] & 0x80u) != 0u) {
                    tone.kind = Tone::Kind::kNoise;
                    tone.hertz = chip.clock / (64.0 * std::max((own[7] & 31u) ^ 31u, 1u));
                } else {
                    set_wave(tone, chip.waves[channel].data(), 32u);
                }
                to.push_back(tone);
            }
            break;
        case Kind::kK051649:
            for (std::size_t channel = 0; channel < 5u; ++channel) {
                Tone tone;
                tone.kind = Tone::Kind::kWave;
                tone.chip = Tone::Chip::kScc;
                const unsigned pitch = registers[2u * channel] | (registers[2u * channel + 1u] & 15u) << 8u;
                tone.hertz = chip.clock / (16.0 * (pitch + 1.0)); // the files have half of its clock
                tone.volume = (registers[24] >> channel & 1u) != 0u && pitch > 8u ? static_cast<float>(registers[16u + channel] & 15u) / 15.0f : 0.0f;
                set_wave(tone, chip.waves[channel].data(), 32u);
                to.push_back(tone);
            }
            break;
        case Kind::kYm2413:
            for (unsigned channel = 0; channel < 9u; ++channel) {
                const bool drum = (registers[0x0E] & 0x20u) != 0u && channel >= 6u;
                Tone tone;
                tone.kind = Tone::Kind::kFm;
                tone.chip = Tone::Chip::kFm;
                const unsigned high = registers[0x20u + channel];
                tone.hertz = static_cast<double>(registers[0x10u + channel] | (high & 1u) << 8u) * std::exp2(high >> 1u & 7u) * chip.clock / 72.0 / 524288.0;
                tone.volume = !drum && chip.keys[channel] != 0u ? decibels(3.0 * (registers[0x30u + channel] & 15u)) : 0.0f;
                tone.strikes = chip.strikes[channel];
                const unsigned instrument = registers[0x30u + channel] >> 4u;
                tone.fm = opl_patch(instrument == 0u ? registers : opll_instrument(instrument));
                to.push_back(tone);
            }
            drum_tones(chip, to);
            break;
        case Kind::kYm2151: opm_tones(chip, to); break;
        case Kind::kYm3812: case Kind::kYm3526: case Kind::kY8950:
            opl_tones(chip, false, to);
            drum_tones(chip, to);
            break;
        case Kind::kYmf262:
            opl_tones(chip, true, to);
            drum_tones(chip, to);
            break;
        default:
            fm_tones(chip, chip.kind == Kind::kYm2203 ? 3u : 6u, to);
            if (chip.kind != Kind::kYm2612) { // squares, too
                for (unsigned channel = 0; channel < 3u; ++channel) {
                    to.push_back(ay_tone(registers, channel, chip.clock / (chip.kind == Kind::kYm2203 ? 32.0 : 64.0)));
                }
                drum_tones(chip, to);
            } else {
                Tone tone;
                tone.kind = Tone::Kind::kSample;
                tone.hertz = chip.sample;
                tone.volume = chip.sample_left > 0.0f ? 1.0f : 0.0f;
                tone.strikes = chip.strikes[11];
                to.push_back(tone);
            }
            break;
        }
    }
}

} // namespace recca
