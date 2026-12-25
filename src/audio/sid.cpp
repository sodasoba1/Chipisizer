#include "audio/sid.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace recca {
namespace {

constexpr std::uint16_t kIdle = 0x02A7;       // a place that tunes leave alone: it waits here
constexpr std::uint16_t kInitReturn = 0x02AA;
constexpr double kOutputRate = 48000.0;
constexpr int kFiner = 4; // times the chips are looked at for each sample

// Cycles for one step of the envelope
constexpr unsigned kRates[16] = {9, 32, 63, 95, 149, 220, 267, 313, 392, 977, 1954, 3126, 3907, 11720, 19532, 31251};

unsigned slower(std::uint8_t level) { // falls in a curve
    return level > 93u ? 1u : level > 54u ? 2u : level > 26u ? 4u : level > 14u ? 8u : level > 6u ? 16u : 30u;
}

unsigned big(const std::vector<std::uint8_t>& file, std::size_t at) { return file[at] * 256u + file[at + 1u]; }

constexpr unsigned kNoiseBits[] = {20, 18, 14, 11, 9, 5, 2, 0}; // those that can be heard
constexpr unsigned kNoiseFills = 50000; // cycles until it is all ones, while it is held

// Two or three waves at once pull at the same wires, so bits that are 0 bring down those beside
// them.  The model and its numbers, measured on real chips, are those of libresidfp:
// Copyright (C) 2023-2025 Leandro Nini, GNU General Public License, version 2 or later.
struct Pull {
    enum class Distance { kPower, kLine, kSquare } distance;
    float threshold;
    float top_bit;
    float pulse;
    float below; // how much the bits on each side matter with their distance
    float above;
};
constexpr Pull kPulls[2][4] = { // triangle + saw, pulse + triangle, pulse + saw, all three
    {{Pull::Distance::kPower, 0.79111582f, 1.06053483f, 0.0f, 1.97922957f, 2.67848182f}, // 6581
     {Pull::Distance::kLine, 0.941692829f, 1.0f, 1.80072665f, 0.033124879f, 0.232303441f},
     {Pull::Distance::kLine, 1.09394681f, 1.42332006f, 3.44251633f, 0.0797301158f, 0.102444135f},
     {Pull::Distance::kLine, 1.53609717f, 0.0391017497f, 1.67601228f, 1.44580793f, 1.42448807f}},
    {{Pull::Distance::kPower, 0.853578329f, 1.09615636f, 0.0f, 1.8819375f, 6.80794907f}, // 8580
     {Pull::Distance::kPower, 0.929835618f, 1.0f, 1.12836814f, 1.10453653f, 1.48065746f},
     {Pull::Distance::kSquare, 0.911938608f, 0.996440411f, 1.2278074f, 0.000117214302f, 0.18948476f},
     {Pull::Distance::kPower, 0.938004673f, 1.04827631f, 1.21178246f, 0.915959001f, 1.42698038f}},
};

using JoinedWave = std::array<std::uint16_t, 4096>;

void join(const Pull& pull, JoinedWave& to) {
    const auto weight = [&](float distance, int far) {
        const auto n = static_cast<float>(far);
        return pull.distance == Pull::Distance::kPower ? std::pow(distance, -n)
            : pull.distance == Pull::Distance::kLine ? 1.0f / (1.0f + n * distance) : 1.0f / (1.0f + n * n * distance);
    };
    float weights[12][12] = {};
    float sums[12] = {};
    for (int bit = 0; bit < 12; ++bit) {
        for (int other = 0; other < 12; ++other) {
            weights[bit][other] = other == bit ? 0.0f : other > bit ? weight(pull.below, other - bit) : weight(pull.above, bit - other);
            sums[bit] += weights[bit][other];
        }
    }
    for (unsigned value = 0; value < to.size(); ++value) {
        unsigned result = 0;
        for (int bit = 0; bit < 12; ++bit) {
            float down = -pull.pulse;
            for (int other = 0; other < 12; ++other) {
                const float level = (value >> other & 1u) == 0u ? 0.0f : other == 11 ? pull.top_bit : 1.0f;
                down += (1.0f - level) * weights[bit][other];
            }
            const bool set = (value >> bit & 1u) != 0u;
            result |= set && 1.0f - down / sums[bit] > pull.threshold ? 1u << bit : 0u;
        }
        to[value] = static_cast<std::uint16_t>(result);
    }
}

// The old chip's converters from bits to a voltage are uneven, since the resistors are not
// quite what they should be and the last one is missing.
template <std::size_t kSize> std::array<float, kSize> uneven(int bits) {
    constexpr double kTwo = 2.2; // 2R / R
    std::array<float, kSize> levels{};
    for (int bit = 0; bit < bits; ++bit) {
        double below = 0.0; // conductance of what is on the other side
        for (int i = 0; i < bit; ++i) {
            below = 1.0 / (1.0 + 1.0 / (below + 1.0 / kTwo));
        }
        double resistance = 1.0 / (below + 1.0 / kTwo);
        double volts = resistance / kTwo;
        for (int i = bit + 1; i < bits; ++i) {
            const double joined_up = 1.0 / (1.0 / (resistance + 1.0) + 1.0 / kTwo);
            volts *= joined_up / (resistance + 1.0);
            resistance = joined_up;
        }
        for (std::size_t value = 0; value < kSize; ++value) {
            levels[value] += (value >> static_cast<unsigned>(bit) & 1u) != 0u ? static_cast<float>(volts) : 0.0f;
        }
    }
    const float top = levels[kSize - 1u];
    for (float& level : levels) {
        level /= top;
    }
    return levels;
}
struct Uneven {
    std::array<float, 4096> wave = uneven<4096>(12);
    std::array<float, 256> level = uneven<256>(8);
};
const Uneven& old_chip() {
    static const Uneven kLevels;
    return kLevels;
}

using JoinedWaves = std::array<std::array<JoinedWave, 4>, 2>;
const JoinedWaves& joined() {
    static const std::unique_ptr<const JoinedWaves> kAll = [] {
        auto made = std::make_unique<JoinedWaves>();
        for (std::size_t model = 0; model < 2u; ++model) {
            for (std::size_t wave = 0; wave < 4u; ++wave) {
                join(kPulls[model][wave], (*made)[model][wave]);
            }
        }
        return made;
    }();
    return *kAll;
}

} // namespace

// --- The chip ------------------------------------------------------------------------------

void SidChip::write(unsigned reg, std::uint8_t value) {
    if (reg < 21u) {
        Voice& voice = voices_[reg / 7u];
        switch (reg % 7u) {
        case 0: voice.frequency = static_cast<std::uint16_t>((voice.frequency & 0xFF00u) | value); break;
        case 1: voice.frequency = static_cast<std::uint16_t>((voice.frequency & 0x00FFu) | value << 8u); break;
        case 2: voice.width = static_cast<std::uint16_t>((voice.width & 0x0F00u) | value); break;
        case 3: voice.width = static_cast<std::uint16_t>((voice.width & 0x00FFu) | (value & 15u) << 8u); break;
        case 4:
            if ((value & 1u) != 0u && (voice.control & 1u) == 0u) {
                voice.stage = Voice::Stage::kAttack;
                voice.asleep = false;
            } else if ((value & 1u) == 0u && (voice.control & 1u) != 0u) {
                voice.stage = Voice::Stage::kRelease;
            }
            if ((value & 8u) != 0u) { // held at the start
                voice.phase = 0;
            } else if ((voice.control & 8u) != 0u) { // let go: the noise moves on once
                voice.noise = (voice.noise << 1u | (~voice.noise >> 17u & 1u)) & 0x7FFFFFu;
                voice.held = 0;
            }
            voice.control = value;
            break;
        case 5: voice.attack_decay = value; break;
        default: voice.sustain_release = value; break;
        }
        return;
    }
    switch (reg) {
    case 21: cutoff_ = (cutoff_ & 0x7F8u) | (value & 7u); break;
    case 22: cutoff_ = (cutoff_ & 7u) | static_cast<unsigned>(value) << 3u; break;
    case 23: resonance_ = value; break;
    case 24: mode_ = value; break;
    default: break;
    }
    set_filter();
}

// The old chip's numbers were found by comparing songs with libresidfp's version of it.
void SidChip::set_filter() {
    const auto at = static_cast<float>(cutoff_);
    const auto peak = static_cast<float>(resonance_ >> 4u);
    hertz_ = newer_ ? 30.0f + 5.8f * at : 230.0f + 10800.0f / (1.0f + std::exp(-(at - 824.0f) / 181.0f));
    damp_ = newer_ ? std::exp2((4.0f - peak) / 8.0f) : 2.03f - 0.089f * peak;
}

std::uint8_t SidChip::read(unsigned reg) const {
    return reg == 27u ? static_cast<std::uint8_t>(voices_[2].wave >> 4u) : reg == 28u ? voices_[2].level : std::uint8_t{0};
}

void SidChip::run_envelope(Voice& voice, unsigned cycles) {
    const auto rate = [&] {
        return kRates[voice.stage == Voice::Stage::kAttack ? voice.attack_decay >> 4u
                      : voice.stage == Voice::Stage::kDecay ? voice.attack_decay & 15u : voice.sustain_release & 15u];
    };
    while (cycles > 0u) {
        // The counter only stops when it is equal, so a quicker rate can have to wait for a round.
        const unsigned goal = rate();
        const unsigned left = voice.count < goal ? goal - voice.count : 0x8000u - voice.count + goal;
        if (cycles < left) {
            voice.count = (voice.count + cycles) & 0x7FFFu;
            return;
        }
        cycles -= left;
        voice.count = 0;
        if (voice.stage == Voice::Stage::kAttack) {
            voice.slow_count = 0;
            if (++voice.level == 0xFFu) {
                voice.stage = Voice::Stage::kDecay;
            }
            continue;
        }
        if (++voice.slow_count < slower(voice.level)) {
            continue;
        }
        voice.slow_count = 0;
        const unsigned sustain = (voice.sustain_release >> 4u) * 17u;
        if (!voice.asleep && (voice.stage == Voice::Stage::kRelease || voice.level != sustain)) {
            --voice.level;
            voice.asleep = voice.level == 0u;
        }
    }
}

unsigned SidChip::wave_of(const Voice& voice, const Voice& before) const {
    unsigned value = 0xFFFu;
    if ((voice.control & 0xF0u) == 0u) {
        return voice.wave; // it keeps the last one for a while
    }
    const bool ring = (voice.control & 4u) != 0u && (before.phase & 0x800000u) != 0u;
    const bool down = ((voice.phase & 0x800000u) != 0u) != ring;
    const unsigned triangle = ((down ? ~voice.phase : voice.phase) >> 11u) & 0xFFEu;
    const unsigned saw = voice.phase >> 12u;
    const auto& waves = joined()[newer_ ? 1u : 0u];
    const bool high = (voice.control & 8u) != 0u || saw >= voice.width;
    switch (voice.control >> 4u & 7u) {
    case 1: value = triangle; break;
    case 2: value = saw; break;
    case 3: value = waves[0][saw & saw << 1u & 0xFFFu]; break;
    case 4: value = high ? 0xFFFu : 0u; break;
    case 5: value = high ? waves[1][triangle] : 0u; break;
    case 6: value = high ? waves[2][saw] : 0u; break;
    case 7: value = high ? waves[3][saw & saw << 1u & 0xFFFu] : 0u; break;
    default: break;
    }
    if ((voice.control & 0x80u) != 0u) {
        unsigned noise = 0;
        for (const unsigned bit : kNoiseBits) {
            noise = noise << 1u | (voice.noise >> bit & 1u);
        }
        value &= noise << 4u;
    }
    return value;
}

float SidChip::run(unsigned cycles, float seconds) {
    for (Voice& voice : voices_) {
        run_envelope(voice, cycles);
        voice.turned = false;
        if ((voice.control & 8u) != 0u) {
            voice.held += voice.held < kNoiseFills ? cycles : 0u;
            voice.noise = voice.held >= kNoiseFills ? 0x7FFFFFu : voice.noise;
            continue;
        }
        const std::uint32_t before = voice.phase;
        const std::uint32_t after = before + voice.frequency * cycles;
        voice.turned = ((after ^ before) & 0x800000u) != 0u && (after & 0x800000u) != 0u;
        // The noise moves on with bit 19.
        for (std::uint32_t steps = ((after + 0x80000u) >> 20u) - ((before + 0x80000u) >> 20u); steps > 0u; --steps) {
            const std::uint32_t bit = (voice.noise >> 22u ^ voice.noise >> 17u) & 1u;
            voice.noise = (voice.noise << 1u | bit) & 0x7FFFFFu;
        }
        voice.phase = after & 0xFFFFFFu;
    }
    for (std::size_t i = 0; i < voices_.size(); ++i) { // hard sync
        if ((voices_[i].control & 2u) != 0u && voices_[(i + 2u) % 3u].turned) {
            voices_[i].phase = 0;
        }
    }
    float straight = 0.0f;
    float filtered = 0.0f;
    for (std::size_t i = 0; i < voices_.size(); ++i) {
        Voice& voice = voices_[i];
        voice.wave = wave_of(voice, voices_[(i + 2u) % 3u]);
        if (!newer_ && (voice.control & 0x20u) != 0u && voice.wave < 0x800u) {
            voice.phase &= 0x7FFFFFu; // on the old chip the wires pull at the sawtooth itself, too
        }
        if (voice.control > 0x8Fu && (voice.control & 8u) == 0u) { // other waves wear the noise out
            for (std::size_t bit = 0; bit < std::size(kNoiseBits); ++bit) {
                voice.noise &= (voice.wave >> (11u - bit) & 1u) != 0u ? ~0u : ~(1u << kNoiseBits[bit]);
            }
        }
        const Uneven& old = old_chip(); // its voices are never quite around zero
        const float y = newer_ ? (static_cast<float>(voice.wave) - 2048.0f) / 2048.0f * static_cast<float>(voice.level) / 255.0f
            : (2.0f * old.wave[voice.wave] - 0.58f) * old.level[voice.level];
        if ((muted_ >> i & 1u) != 0u) {
            continue;
        }
        if ((resonance_ >> i & 1u) != 0u) {
            filtered += y;
        } else if (i != 2u || (mode_ & 0x80u) == 0u) {
            straight += y;
        }
    }
    // What goes through the old chip's filter also moves it.
    const float hertz = newer_ ? hertz_ : hertz_ * std::exp(-0.42f * std::clamp(low_, -3.0f, 3.0f));
    const float g = std::min(6.2831853f * hertz * seconds, 0.9f);
    const float high = filtered - low_ - damp_ * band_;
    band_ += g * high;
    low_ += g * band_;
    band_ = std::clamp(band_, -4.0f, 4.0f);
    low_ = std::clamp(low_, -4.0f, 4.0f);
    // The low and high ones come out upside down, so they can cancel what goes past the filter.
    const float mixed = straight - ((mode_ & 0x10u) != 0u ? low_ : 0.0f) + ((mode_ & 0x20u) != 0u ? band_ : 0.0f)
        - ((mode_ & 0x40u) != 0u ? high : 0.0f);
    // The steady part of the old chip makes its volume a way to play samples.
    return (mixed + (newer_ ? 0.06f : 0.7f)) * static_cast<float>(mode_ & 15u) / 15.0f;
}

// --- The file ---------------------------------------------------------------------------------

bool SidHeader::parse(const std::vector<std::uint8_t>& file, SidHeader& header) {
    if (file.size() < 0x7Cu || (file[0] != 'P' && file[0] != 'R') || file[1] != 'S' || file[2] != 'I' || file[3] != 'D') {
        return false;
    }
    header = {};
    header.real = file[0] == 'R';
    const unsigned version = big(file, 4);
    header.data = big(file, 6);
    header.load = static_cast<std::uint16_t>(big(file, 8));
    header.init = static_cast<std::uint16_t>(big(file, 10));
    header.play = static_cast<std::uint16_t>(big(file, 12));
    header.songs = static_cast<int>(big(file, 14));
    header.first_song = static_cast<int>(big(file, 16));
    header.speed = static_cast<std::uint32_t>(big(file, 18) << 16u | big(file, 20));
    if (version >= 2u) {
        const unsigned flags = big(file, 0x76);
        header.ntsc = (flags >> 2u & 3u) == 2u;
        header.newer = (flags >> 4u & 3u) == 2u;
        for (std::size_t i = 0; i < 2u && version >= 3u + i; ++i) {
            const unsigned address = file[0x7Au + i];
            header.more_chips[i] = static_cast<std::uint16_t>(address >= 0x42u ? 0xD000u + address * 16u : 0u);
        }
    }
    if (header.data + 3u > file.size() || header.songs < 1 || header.songs > 256) {
        return false;
    }
    if (header.load == 0u) { // it stands before the data
        header.load = static_cast<std::uint16_t>(file[header.data] + 256u * file[header.data + 1u]);
        header.data += 2u;
    }
    header.init = header.init == 0u ? header.load : header.init;
    header.first_song = std::clamp(header.first_song, 1, header.songs);
    return true;
}

std::unique_ptr<SidPlayer> SidPlayer::create(const std::vector<std::uint8_t>& file, int song) {
    (void)old_chip();
    (void)joined(); // on the thread that opens files, not on the one that plays
    std::unique_ptr<SidPlayer> made(new SidPlayer());
    SidPlayer& self = *made;
    if (!SidHeader::parse(file, self.header_)) {
        return nullptr;
    }
    const std::size_t room = 0x10000u - self.header_.load;
    const std::size_t size = std::min(file.size() - self.header_.data, room);
    std::copy_n(file.begin() + static_cast<std::ptrdiff_t>(self.header_.data), size, self.memory_.begin() + self.header_.load);
    self.start(song);
    return made;
}

void SidPlayer::start(int song) {
    // What the system does at an interrupt, written anew: keep the registers and go where
    // $0314 or $0318 says; and at the end bring them back.
    const auto put = [&](std::size_t at, std::initializer_list<std::uint8_t> bytes) {
        std::copy(bytes.begin(), bytes.end(), system_.begin() + static_cast<std::ptrdiff_t>(at));
    };
    put(0xFF48, {0x48, 0x8A, 0x48, 0x98, 0x48, 0x6C, 0x14, 0x03});
    put(0xFE43, {0x6C, 0x18, 0x03});
    put(0xEA31, {0x4C, 0x7E, 0xEA});
    put(0xEA7E, {0xAD, 0x0D, 0xDC, 0x68, 0xA8, 0x68, 0xAA, 0x68, 0x40});
    put(0xFE47, {0x40});
    put(0xFFFA, {0x43, 0xFE, 0xE2, 0xFC, 0x48, 0xFF});
    const auto keep = [&](std::size_t at, unsigned value) {
        memory_[at] = static_cast<std::uint8_t>(value & 0xFFu);
        memory_[at + 1u] = static_cast<std::uint8_t>(value >> 8u);
    };
    keep(0x0314, 0xEA31);
    keep(0x0318, 0xFE47);
    keep(0xFFFE, 0xFF48);
    keep(0xFFFA, 0xFE43);
    memory_[0x02A6] = header_.ntsc ? 0 : 1;
    for (const std::uint16_t place : {kIdle, kInitReturn}) { // JMP to itself
        memory_[place] = 0x4C;
        keep(place + 1u, place);
    }
    cpu_.allow_decimal();
    clock_ = header_.ntsc ? 1022727.0 : 985248.0;
    frame_ = header_.ntsc ? 17095u : 19656u;
    for (SidChip& chip : chips_) {
        chip.set_model(header_.newer);
        chip.write(24, 15);
    }
    chip_count_ = 1 + (header_.more_chips[0] != 0u ? 1 : 0) + (header_.more_chips[1] != 0u ? 1 : 0);
    const int number = std::clamp(song, 1, header_.songs) - 1;
    const bool by_timer = (header_.speed >> std::min(number, 31) & 1u) != 0u;
    timers_[0].runs = by_timer || header_.real;
    timers_[0].interrupts = header_.real || (header_.play == 0u && by_timer);
    raster_interrupts_ = header_.play == 0u && !by_timer && !header_.real;
    // The memory that a tune sees while it is called
    const auto bank_for = [&](std::uint16_t addr) {
        return static_cast<std::uint8_t>(header_.real || addr < 0xA000u ? 0x37u : addr < 0xD000u ? 0x36u : addr >= 0xE000u ? 0x35u : 0x34u);
    };
    bank_ = bank_for(header_.init);
    cpu_.a = static_cast<std::uint8_t>(number);
    cpu_.x = cpu_.y = 0;
    cpu_.s = 0xFF;
    cpu_.call(header_.init, kInitReturn);
    // Some take a while to unpack themselves.  A real one can stay in there for ever.
    const unsigned most = header_.real ? 3000000u : 8000000u;
    for (unsigned used = 0; cpu_.pc != kInitReturn && used < most;) {
        const unsigned cycles = cpu_.step();
        if (cycles == 0u) {
            cpu_.pc = kInitReturn;
            break;
        }
        used += cycles;
        frame_at_ = (frame_at_ + cycles) % frame_;
        if (header_.real && used > 200000u && (cpu_.registers().flags & 4u) == 0u && raster_interrupts_) {
            break; // it waits for its interrupts
        }
    }
    if (cpu_.pc == kInitReturn) {
        cpu_.pc = kIdle;
        Cpu6502::Registers now = cpu_.registers();
        now.flags = static_cast<std::uint8_t>(now.flags & ~4u); // interrupts may come
        cpu_.set_registers(now);
    }
    if (header_.play != 0u) {
        bank_ = bank_for(header_.play);
    }
}

std::uint8_t SidPlayer::read(std::uint16_t addr) {
    if (addr >= 0xD000u && addr < 0xE000u && sees_chips()) {
        if (addr == 0xD011u || addr == 0xD012u) {
            const unsigned line = frame_at_ / (header_.ntsc ? 65u : 63u);
            return static_cast<std::uint8_t>(addr == 0xD012u ? line & 0xFFu : (registers_[0x11] & 0x7Fu) | (line >> 8u) << 7u);
        }
        if (addr == 0xD019u) {
            return raster_rang_ ? 0x81u : 0x00u;
        }
        if (addr >= 0xD400u && addr < 0xD800u) {
            for (std::size_t i = 0; i < 2u; ++i) {
                if (header_.more_chips[i] != 0u && (addr & 0xFFE0u) == header_.more_chips[i]) {
                    return chips_[i + 1u].read(addr & 31u);
                }
            }
            return chips_[0].read(addr & 31u);
        }
        if (addr >= 0xDC00u && addr < 0xDE00u) {
            Timer& timer = timers_[addr >= 0xDD00u ? 1u : 0u];
            switch (addr & 15u) {
            case 4: return static_cast<std::uint8_t>(timer.count & 0xFF);
            case 5: return static_cast<std::uint8_t>(timer.count >> 8 & 0xFF);
            case 13: return std::exchange(timer.rang, false) ? 0x81u : 0x00u;
            case 0: case 1: return 0xFFu; // no key and no stick
            default: break;
            }
        }
        return registers_[addr - 0xD000u];
    }
    if (addr == 1u) {
        return bank_;
    }
    const bool basic = addr >= 0xA000u && addr < 0xC000u && (bank_ & 3u) == 3u;
    return basic || (addr >= 0xE000u && sees_system()) ? system_[addr] : memory_[addr];
}

void SidPlayer::write(std::uint16_t addr, std::uint8_t value) {
    if (addr == 1u) {
        bank_ = value;
    }
    if (addr < 0xD000u || addr >= 0xE000u || !sees_chips()) {
        memory_[addr] = value;
        return;
    }
    registers_[addr - 0xD000u] = value;
    if (addr == 0xD019u) {
        raster_rang_ = raster_rang_ && (value & 1u) == 0u;
    } else if (addr == 0xD01Au) {
        raster_interrupts_ = (value & 1u) != 0u;
    } else if (addr >= 0xD400u && addr < 0xD800u) {
        for (std::size_t i = 0; i < 2u; ++i) {
            if (header_.more_chips[i] != 0u && (addr & 0xFFE0u) == header_.more_chips[i]) {
                chips_[i + 1u].write(addr & 31u, value);
                return;
            }
        }
        chips_[0].write(addr & 31u, value);
    } else if (addr >= 0xDC00u && addr < 0xDE00u) {
        Timer& timer = timers_[addr >= 0xDD00u ? 1u : 0u];
        switch (addr & 15u) {
        case 4: timer.latch = static_cast<std::uint16_t>((timer.latch & 0xFF00u) | value); break;
        case 5:
            timer.latch = static_cast<std::uint16_t>((timer.latch & 0x00FFu) | value << 8u);
            timer.count = timer.runs ? timer.count : timer.latch;
            break;
        case 13:
            if ((value & 1u) != 0u) {
                timer.interrupts = (value & 0x80u) != 0u;
            }
            break;
        case 14:
            timer.runs = (value & 1u) != 0u;
            timer.count = (value & 0x10u) != 0u ? timer.latch : timer.count;
            break;
        default: break;
        }
    } else if (addr >= 0xDE00u && header_.more_chips[0] >= 0xDE00u && (addr & 0xFFE0u) == header_.more_chips[0]) {
        chips_[1].write(addr & 31u, value);
    }
}

void SidPlayer::interrupt(std::uint16_t vector) {
    Cpu6502::Registers now = cpu_.registers();
    const auto push = [&](unsigned value) { memory_[0x0100u + now.s--] = static_cast<std::uint8_t>(value); };
    push(now.pc >> 8u);
    push(now.pc & 0xFFu);
    push(now.flags & ~0x10u);
    now.flags = static_cast<std::uint8_t>(now.flags | 4u);
    now.pc = static_cast<std::uint16_t>(read(vector) + 256u * read(static_cast<std::uint16_t>(vector + 1u)));
    cpu_.set_registers(now);
}

// The time goes on for all that is not the CPU.
void SidPlayer::step(unsigned cycles) {
    const unsigned before = frame_at_;
    frame_at_ += cycles;
    const unsigned line = registers_[0x12] + (registers_[0x11] >> 7u) * 256u;
    const unsigned wanted = std::min(line * (header_.ntsc ? 65u : 63u), frame_ - 1u);
    if (raster_interrupts_ && ((before <= wanted && frame_at_ > wanted) || frame_at_ > frame_ + wanted)) {
        raster_rang_ = true;
    }
    frame_at_ -= frame_at_ >= frame_ ? frame_ : 0u;
    for (std::size_t i = 0; i < timers_.size(); ++i) {
        Timer& timer = timers_[i];
        if (timer.runs && (timer.count -= static_cast<int>(cycles)) < 0) {
            timer.count += timer.latch + 1;
            timer.count = std::max(timer.count, 0);
            timer.rang = true;
            if (i == 1u && timer.interrupts) {
                interrupt(0xFFFAu);
            }
        }
    }
}

void SidChip::tones(double clock, std::vector<Tone>& to) const {
    for (const Voice& voice : voices_) {
        const unsigned wave = voice.control >> 4u;
        const Tone::Kind kind = (wave & 8u) != 0u ? Tone::Kind::kNoise : (wave & 4u) != 0u ? Tone::Kind::kPulse
            : (wave & 2u) != 0u ? Tone::Kind::kSaw : Tone::Kind::kTriangle;
        const bool sounds = wave != 0u && (voice.control & 8u) == 0u;
        // The envelope falls for a long time after the key went up; that is an echo and no note.
        const float level = static_cast<float>(voice.level) / 255.0f * ((voice.control & 1u) != 0u ? 1.0f : 0.4f);
        Tone tone;
        tone.kind = kind;
        tone.hertz = voice.frequency * clock / 16777216.0 * (kind == Tone::Kind::kNoise ? 16.0 : 1.0);
        tone.volume = sounds ? level : 0.0f;
        tone.shape = static_cast<std::uint8_t>(voice.width >> 5u); // 0..127
        to.push_back(tone);
    }
}

bool SidPlayer::tones(std::vector<Tone>& to) const {
    to.clear();
    for (int chip = 0; chip < chip_count_; ++chip) {
        chips_[static_cast<std::size_t>(chip)].tones(clock_, to);
    }
    return true;
}

void SidPlayer::set_channel_options(const ChannelOptions& options) {
    for (std::size_t chip = 0; chip < chips_.size(); ++chip) {
        chips_[chip].set_muted(options.muted >> (3u * chip) & 7u);
    }
    if (model_ != options.sid_model) {
        model_ = options.sid_model;
        for (SidChip& chip : chips_) {
            chip.set_model(model_ == 0 ? header_.newer : model_ == 2);
        }
    }
}

bool SidPlayer::render(float* samples, std::size_t frames) {
    constexpr float kLevel = 0.22f;
    const double part = clock_ / kOutputRate / kFiner;
    const float seconds = static_cast<float>(1.0 / (kOutputRate * kFiner));
    for (std::size_t frame = 0; frame < frames; ++frame) {
        float sums[3] = {};
        for (int finer = 0; finer < kFiner; ++finer) {
            cycles_due_ += part;
            const auto cycles = static_cast<unsigned>(cycles_due_);
            cycles_due_ -= cycles;
            ahead_ -= static_cast<int>(cycles);
            while (ahead_ < 0) {
                const bool may = (cpu_.registers().flags & 4u) == 0u;
                if (header_.play == 0u && may && ((timers_[0].rang && timers_[0].interrupts) || raster_rang_)) {
                    timers_[0].rang = timers_[0].rang && !timers_[0].interrupts;
                    raster_rang_ = false; // not every tune says that it has seen it
                    interrupt(0xFFFEu);
                } else if (header_.play != 0u && until_play_ <= 0 && cpu_.pc == kIdle) {
                    const bool by_timer = timers_[0].runs;
                    until_play_ += by_timer ? std::max<int>(timers_[0].latch, 500) : static_cast<int>(frame_);
                    until_play_ = std::max(until_play_, 1);
                    cpu_.s = 0xFF;
                    cpu_.call(header_.play, kIdle);
                }
                unsigned used = cpu_.pc == kIdle ? 3u : cpu_.step();
                if (used == 0u) { // it has stopped
                    cpu_.pc = kIdle;
                    used = 3u;
                }
                ahead_ += static_cast<int>(used);
                until_play_ -= static_cast<int>(used);
                step(used);
            }
            for (int chip = 0; chip < chip_count_; ++chip) {
                sums[chip] += chips_[static_cast<std::size_t>(chip)].run(cycles, seconds) / kFiner;
            }
        }
        const float sides[2] = {chip_count_ == 1 ? sums[0] : 0.8f * sums[0] + 0.35f * sums[1] + 0.55f * sums[2],
                                chip_count_ == 1 ? sums[0] : 0.35f * sums[0] + 0.8f * sums[1] + 0.55f * sums[2]};
        for (std::size_t side = 0; side < 2u; ++side) {
            steady_[side] += 0.0012f * (sides[side] - steady_[side]);
            samples[2u * frame + side] = kLevel * (sides[side] - steady_[side]);
        }
    }
    return true;
}

} // namespace recca
