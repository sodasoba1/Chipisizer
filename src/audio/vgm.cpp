#include "audio/vgm.hpp"

#include "audio/chip_watch.hpp"
#include "audio/vgm_chips.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace recca {
namespace {

constexpr std::size_t kChips = static_cast<std::size_t>(VgmChipKind::kCount);

struct ChipInfo {
    std::uint8_t clock_at; // in the header
    std::uint16_t loudness; // 256 = as it is
    std::uint16_t weight;   // how loud that is with music, 256 = as loud as a YM2612
};
// The balance between the chips that VGM files expect
constexpr std::array<ChipInfo, kChips> kInfo = {{
    {0x0C, 0x80, 0x100}, {0x10, 0x200, 0x80}, {0x2C, 0x100, 0x100}, {0x30, 0x100, 0x100}, {0x38, 0x180, 0x100}, {0x40, 0xB0, 0x100},
    {0x44, 0x100, 0x100}, {0x48, 0x80, 0x100}, {0x4C, 0x80, 0x100}, {0x50, 0x100, 0x200}, {0x54, 0x100, 0x200}, {0x58, 0x100, 0x200},
    {0x5C, 0x80, 0x400}, {0x60, 0x48, 0x400}, {0x64, 0x100, 0x100}, {0x68, 0x98, 0x1AF}, {0x6C, 0x80, 0x200}, {0x70, 0xE0, 0x100},
    {0x74, 0x100, 0x200}, {0x80, 0xC0, 0x400}, {0x84, 0x100, 0x200}, {0x88, 0x40, 0x400}, {0x8C, 0x11E, 0x100}, {0x90, 0x1C0, 0x200},
    {0x98, 0x100, 0x200}, {0x9C, 0x100, 0x100}, {0xA0, 0x100, 0x100}, {0xA4, 0x100, 0x100}, {0xA8, 0xAB, 0x180}, {0xAC, 0x100, 0x100},
    {0xB0, 0x100, 0x100}, {0xB4, 0x100, 0x100}, {0xB8, 0x20, 0x800}, {0xC0, 0x100, 0x100}, {0xC4, 0x100, 0x100}, {0xC8, 0x100, 0x100},
    {0xCC, 0x40, 0x800}, {0xD0, 0x20, 0x1000}, {0xD8, 0x100, 0x100}, {0xDC, 0x40, 0x800}, {0xE0, 0x280, 0x100}, {0xE4, 0x100, 0x200},
    {0xE8, 0x100, 0x100},
}};

using File = std::vector<std::uint8_t>;

std::uint32_t little(const std::uint8_t* at, unsigned bytes) {
    std::uint32_t value = 0;
    for (unsigned i = 0; i < bytes; ++i) {
        value |= std::uint32_t{at[i]} << 8u * i;
    }
    return value;
}

struct Header {
    std::array<std::uint8_t, 256> bytes{}; // zeros where the file has none
    std::uint32_t version = 0;
    std::size_t music = 0x40;
    std::size_t repeat = 0; // 0: it does not
    std::size_t end = 0;

    bool parse(const File& file) {
        if (file.size() < 0x40u || file[0] != 'V' || file[1] != 'g' || file[2] != 'm' || file[3] != ' ') {
            return false;
        }
        version = little(&file[8], 4);
        const std::uint32_t offset = version >= 0x150u ? little(&file[0x34], 4) : 0u;
        music = offset != 0u ? std::size_t{0x34} + offset : 0x40u;
        if (music < 0x38u || music >= file.size()) {
            return false;
        }
        std::size_t known = version <= 0x150u ? 0x40u : music; // a header ends where the music starts
        const std::uint32_t more = version >= 0x170u && music > 0xC0u ? little(&file[0xBC], 4) : 0u;
        if (more != 0u) {
            known = std::min(known, std::size_t{0xBC} + more);
        }
        std::copy_n(file.begin(), std::min({known, music, bytes.size(), file.size()}), bytes.begin());
        if (version <= 0x101u) { // one clock for all FM chips
            std::copy_n(bytes.begin() + 0x10, 4, bytes.begin() + 0x2C);
            std::copy_n(bytes.begin() + 0x10, 4, bytes.begin() + 0x30);
        }
        const std::uint32_t loop = little(&file[0x1C], 4);
        repeat = loop != 0u && std::size_t{0x1C} + loop < file.size() ? std::size_t{0x1C} + loop : 0u;
        const std::uint32_t last = little(&file[4], 4);
        end = last != 0u ? std::min(file.size(), std::size_t{4} + last) : file.size();
        end = end <= music ? file.size() : end;
        repeat = repeat < music || repeat >= end ? 0u : repeat;
        return true;
    }
    std::uint32_t clock(std::size_t chip) const { return little(&bytes[kInfo[chip].clock_at], 4); }
};

class VgmPlayer final : public MusicStream {
public:
    bool open(File file) {
        file_ = std::move(file);
        if (!header_.parse(file_)) {
            return false;
        }
        at_ = header_.music;
        float loud = 0.0f;
        for (std::size_t kind = 0; kind < kChips; ++kind) {
            const std::uint32_t clock = header_.clock(kind);
            const std::size_t count = (clock & 0x3FFFFFFFu) == 0u ? 0u : (clock & 0x40000000u) != 0u ? 2u : 1u;
            for (std::size_t i = 0; i < count; ++i) {
                chips_[kind][i] = make_vgm_chip(static_cast<VgmChipKind>(kind), {clock & 0x3FFFFFFFu, (clock & 0x80000000u) != 0u, header_.bytes.data()});
                if (chips_[kind][i] != nullptr) {
                    chips_[kind][i]->gain = static_cast<float>(kInfo[kind].loudness) / 256.0f / static_cast<float>(count);
                    loud += chips_[kind][i]->gain * static_cast<float>(kInfo[kind].weight) / 256.0f;
                    playing_.push_back(chips_[kind][i].get());
                    watch_.add(static_cast<VgmChipKind>(kind), static_cast<unsigned>(i), clock & 0x3FFFFFFFu);
                }
            }
        }
        level_ = loud <= 0.0f ? 0.0f : 0.8f / loud;
        return !playing_.empty();
    }

    // Only for those that do not go around for ever.
    double length() const override { return header_.repeat != 0u ? 0.0 : little(&header_.bytes[0x18], 4) / 44100.0; }
    double full_length() const override {
        return header_.repeat == 0u ? 0.0 : (static_cast<double>(little(&header_.bytes[0x18], 4)) + little(&header_.bytes[0x20], 4)) / 44100.0;
    }

    void set_channel_options(const ChannelOptions& options) override {
        if (options.muted == muted_) {
            return;
        }
        const unsigned before = muted_;
        muted_ = options.muted;
        if (gains_.empty()) {
            for (const VgmChip* const chip : playing_) {
                gains_.push_back(chip->gain);
            }
        }
        const Channels now = channels();
        for (std::size_t i = 0; i < playing_.size(); ++i) {
            const bool sega = playing_[i] == chip(VgmChipKind::kSn76489, 0);
            const bool off = now == Channels::kChips ? (muted_ >> std::min<std::size_t>(i, 31u) & 1u) != 0u : now == Channels::kMegaDrive && sega && (muted_ >> 7u & 1u) != 0u;
            playing_[i]->gain = off ? 0.0f : gains_[i];
        }
        for (unsigned channel = 0; channel < 6u; ++channel) {
            if (now == Channels::kMegaDrive && (muted_ & ~before & 1u << channel) != 0u) { // its key goes up
                chip(VgmChipKind::kYm2612, 0)->write(0, 0x28, channel < 3u ? channel : channel + 1u);
            } else if (now == Channels::kSega && channel < 4u) {
                chip(VgmChipKind::kSn76489, 0)->write(0, 0, (muted_ >> channel & 1u) != 0u ? sega_volume_[channel] | 15u : sega_volume_[channel]);
            }
        }
    }

    bool tones(std::vector<Tone>& to) const override {
        to.clear();
        watch_.tones(to);
        return watch_.knows_any();
    }

    bool render(float* samples, std::size_t frames) override {
        std::fill(samples, samples + 2u * frames, 0.0f);
        for (std::size_t frame = 0; frame < frames && !over_;) {
            while (wait_ < 1.0 && !over_) {
                command();
            }
            if (over_) {
                break;
            }
            std::size_t count = std::min(frames - frame, static_cast<std::size_t>(wait_));
            for (Stream& stream : streams_) {
                if (stream.plays) {
                    while (stream.wait < 1.0 && stream.plays) {
                        send(stream);
                        stream.wait += stream.step;
                    }
                    count = std::min(count, static_cast<std::size_t>(std::max(stream.wait, 1.0)));
                }
            }
            for (VgmChip* const chip : playing_) {
                chip->add(samples + 2u * frame, count);
            }
            for (Stream& stream : streams_) {
                stream.wait -= stream.plays ? static_cast<double>(count) : 0.0;
            }
            wait_ -= static_cast<double>(count);
            watch_.advance(static_cast<double>(count) / 48000.0);
            frame += count;
        }
        for (std::size_t i = 0; i < 2u * frames; ++i) {
            float& steady = steady_[i & 1u];
            const float x = level_ * samples[i];
            steady += 0.0007f * (x - steady);
            const float y = x - steady;
            // Straight up to 0.7 and then softly towards 1
            samples[i] = std::fabs(y) < 0.7f ? y : std::copysign(0.7f + 0.3f * std::tanh((std::fabs(y) - 0.7f) / 0.3f), y);
        }
        return !over_;
    }

private:
    struct Stream { // samples that the file plays on its own at some rate
        std::size_t kind = kChips;
        std::size_t which = 0;
        unsigned port = 0;
        unsigned reg = 0;
        std::size_t bank = 0;
        std::uint32_t every = 1;
        std::uint32_t first = 0;
        std::uint32_t start = 0;
        std::uint32_t left = 0;
        std::uint32_t length = 0;
        std::uint32_t place = 0;
        double step = 0.0; // frames between two
        double wait = 0.0;
        bool plays = false;
        bool loops = false;
        bool backwards = false;
    };
    struct Block {
        std::uint32_t start;
        std::uint32_t size;
    };
    struct Bank {
        std::vector<std::uint8_t> data;
        std::vector<Block> blocks;
    };

    File file_;
    Header header_;
    ChipWatch watch_;
    unsigned muted_ = 0; // as in ChannelOptions
    std::array<unsigned, 4> sega_volume_{0x9F, 0xBF, 0xDF, 0xFF};
    std::vector<float> gains_;
    std::array<std::array<std::unique_ptr<VgmChip>, 2>, kChips> chips_;
    std::vector<VgmChip*> playing_;
    std::array<Bank, 64> banks_;
    std::vector<Stream> streams_;
    std::array<std::int16_t, 256> stream_at_ = [] {
        std::array<std::int16_t, 256> none{};
        none.fill(-1);
        return none;
    }();
    std::vector<std::uint8_t> table_; // for packed samples
    std::size_t at_ = 0;
    std::size_t pcm_at_ = 0;
    double wait_ = 0.0; // in frames of 48 kHz
    double waited_ = 0.0; // since it began again
    unsigned commands_ = 0; // since it last waited
    float level_ = 1.0f;
    float steady_[2] = {};
    bool repeated_ = false;
    bool over_ = false;

    VgmChip* chip(VgmChipKind kind, unsigned which) const { return chips_[static_cast<std::size_t>(kind)][which & 1u].get(); }
    // With a YM2612 the channels are its six, its samples, and the SN76489; a SN76489 alone has its
    // four.  With other chips each one is a channel.
    enum class Channels { kMegaDrive, kSega, kChips };
    Channels channels() const {
        return chip(VgmChipKind::kYm2612, 0) != nullptr && (header_.clock(static_cast<std::size_t>(VgmChipKind::kYm2612)) & 0x3FFFFFFFu) != 0u && playing_.size() <= 2u
            ? Channels::kMegaDrive : playing_.size() == 1u && chip(VgmChipKind::kSn76489, 0) != nullptr ? Channels::kSega : Channels::kChips;
    }
    // False for something that a muted channel would play
    bool passes(VgmChipKind kind, unsigned reg, unsigned& value) {
        if (kind == VgmChipKind::kSn76489 && reg == 0u && (value & 0x90u) == 0x90u) {
            const unsigned channel = value >> 5u & 3u;
            sega_volume_[channel] = value;
            value = channels() == Channels::kSega && (muted_ >> channel & 1u) != 0u ? value | 15u : value;
        } else if (kind == VgmChipKind::kYm2612 && muted_ != 0u && channels() == Channels::kMegaDrive) {
            const unsigned channel = (value & 3u) + ((value & 4u) != 0u ? 3u : 0u);
            if (reg == 0x28u && (muted_ >> channel & 1u) != 0u) {
                value &= 7u;
            }
            return reg != 0x2Au || (muted_ >> 6u & 1u) == 0u;
        }
        return true;
    }
    void write(VgmChipKind kind, unsigned which, unsigned port, unsigned reg, unsigned value) {
        watch_.write(kind, which & 1u, port, reg, value);
        if (muted_ != 0u || kind == VgmChipKind::kSn76489) {
            if (!passes(kind, port == 0u ? reg : 0x100u, value)) {
                return;
            }
        }
        if (VgmChip* const to = chip(kind, which); to != nullptr) {
            to->write(port, reg, value);
        }
    }
    void pause(unsigned ticks) {
        wait_ += static_cast<double>(ticks) * (48000.0 / 44100.0);
        waited_ += static_cast<double>(ticks);
        commands_ = ticks == 0u ? commands_ : 0u;
    }

    static unsigned length_of(unsigned code) {
        if (code >= 0x90u && code <= 0x95u) {
            constexpr unsigned kStream[] = {5, 5, 6, 11, 2, 5};
            return kStream[code - 0x90u];
        }
        return code == 0x61u ? 3u : code == 0x68u ? 12u : code >= 0x60u && code <= 0x66u ? 1u : code >= 0x70u && code < 0x90u ? 1u
            : code == 0x31u || (code >= 0x30u && code < 0x40u) || code == 0x4Fu || code == 0x50u ? 2u
            : (code >= 0x40u && code < 0x60u) || (code >= 0xA0u && code < 0xC0u) ? 3u
            : code >= 0xC0u && code < 0xE0u ? 4u : code >= 0xE0u ? 5u : 0u;
    }

    void ended() {
        // A file that repeats without any pause in it would never come back.
        if (header_.repeat == 0u || waited_ < 1.0) {
            over_ = true;
            return;
        }
        waited_ = 0.0;
        repeated_ = true;
        at_ = header_.repeat;
    }

    void command() {
        if (at_ >= header_.end || ++commands_ > 2000000u) {
            commands_ = 0;
            ended();
            return;
        }
        const unsigned code = file_[at_];
        if (code == 0x67u) {
            block();
            return;
        }
        const unsigned length = length_of(code);
        if (length == 0u || length > header_.end - at_) {
            over_ = true; // damaged
            return;
        }
        const std::uint8_t* const p = &file_[at_];
        at_ += length;
        const unsigned a = length > 1u ? p[1] : 0u;
        const unsigned b = length > 2u ? p[2] : 0u;
        const unsigned c = length > 3u ? p[3] : 0u;
        using Kind = VgmChipKind;
        if (code >= 0x70u && code < 0x80u) {
            pause(code - 0x6Fu);
            return;
        }
        if (code >= 0x80u && code < 0x90u) {
            if (pcm_at_ < banks_[0].data.size()) {
                write(Kind::kYm2612, 0, 0, 0x2A, banks_[0].data[pcm_at_++]);
            }
            pause(code - 0x80u);
            return;
        }
        const bool second = code >= 0xA1u && code <= 0xAFu; // the same for a second chip
        const unsigned plain = second ? code - 0x50u : code;
        const unsigned which = second ? 1u : 0u;
        const unsigned other = a >> 7u; // where the top bit of the register says so
        const unsigned reg = a & 0x7Fu;
        switch (plain) {
        case 0x30: write(Kind::kSn76489, 1, 0, 0, a); break;
        case 0x3F: write(Kind::kSn76489, 1, 0, 1, a); break;
        case 0x41: write(Kind::kK007232, other, 0, reg, b); break;
        case 0x4F: write(Kind::kSn76489, 0, 0, 1, a); break;
        case 0x50: write(Kind::kSn76489, 0, 0, 0, a); break;
        case 0x51: write(Kind::kYm2413, which, 0, a, b); break;
        case 0x52: case 0x53: write(Kind::kYm2612, which, plain & 1u, a, b); break;
        case 0x54: write(Kind::kYm2151, which, 0, a, b); break;
        case 0x55: write(Kind::kYm2203, which, 0, a, b); break;
        case 0x56: case 0x57: write(Kind::kYm2608, which, plain & 1u, a, b); break;
        case 0x58: case 0x59: write(Kind::kYm2610, which, plain & 1u, a, b); break;
        case 0x5A: write(Kind::kYm3812, which, 0, a, b); break;
        case 0x5B: write(Kind::kYm3526, which, 0, a, b); break;
        case 0x5C: write(Kind::kY8950, which, 0, a, b); break;
        case 0x5D: write(Kind::kYmz280b, which, 0, a, b); break;
        case 0x5E: case 0x5F: write(Kind::kYmf262, which, plain & 1u, a, b); break;
        case 0x61: pause(a | b << 8u); break;
        case 0x62: pause(735); break;
        case 0x63: pause(882); break;
        case 0x66: ended(); break;
        case 0x68: copy_samples(p); break;
        case 0x90: case 0x91: case 0x92: case 0x93: case 0x94: case 0x95: stream_command(code, p); break;
        case 0xA0: write(Kind::kAy8910, other, 0, reg, b); break;
        case 0xB0: write(Kind::kRf5c68, other, 0, reg, b); break;
        case 0xB1: write(Kind::kRf5c164, other, 0, reg, b); break;
        case 0xB2: write(Kind::kPwm, 0, 0, a >> 4u, (a & 15u) << 8u | b); break;
        case 0xB3: write(Kind::kGameBoy, other, 0, reg, b); break;
        case 0xB4: write(Kind::kNes, other, 0, reg, b); break;
        case 0xB5: write(Kind::kMultiPcm, other, 0, reg, b); break;
        case 0xB6: write(Kind::kUpd7759, other, 0, reg, b); break;
        case 0xB7: write(Kind::kOkim6258, other, 0, reg, b); break;
        case 0xB8: write(Kind::kOkim6295, other, 0, reg, reg == 0x0Bu ? b & 0x7Fu : b); break;
        case 0xB9: write(Kind::kHuC6280, other, 0, reg, b); break;
        case 0xBA: write(Kind::kK053260, other, 0, reg, b); break;
        case 0xBB: write(Kind::kPokey, other, 0, reg, b); break;
        case 0xBD: write(Kind::kSaa1099, other, 0, reg, b); break;
        case 0xBF: write(Kind::kGa20, other, 0, reg, b); break;
        case 0xC0: write(Kind::kSegaPcm, b >> 7u, 0, a | (b & 0x7Fu) << 8u, c); break;
        case 0xC1: write(Kind::kRf5c68, 0, 1, a | b << 8u, c); break;
        case 0xC2: write(Kind::kRf5c164, 0, 1, a | b << 8u, c); break;
        case 0xC3:
            if ((a & 3u) == 3u && (b & 8u) == 0u) {
                write(Kind::kMultiPcm, other, 0, 0x10, b / 16u);
            } else {
                if ((a & 2u) != 0u) {
                    write(Kind::kMultiPcm, other, 0, 0x11, b / 8u);
                }
                if ((a & 1u) != 0u) {
                    write(Kind::kMultiPcm, other, 0, 0x12, b / 8u);
                }
            }
            break;
        case 0xC4: write(Kind::kQSound, 0, 0, c, a << 8u | b); break;
        case 0xC8: write(Kind::kX1010, other, 0, reg << 8u | b, c); break;
        case 0xD0: write(Kind::kYmf278b, other, reg & 3u, b, c); break;
        case 0xD2: write(Kind::kK051649, other, reg, b, c); break;
        case 0xD3: write(Kind::kK054539, other, 0, reg << 8u | b, c); break;
        case 0xD4: write(Kind::kC140, other, 0, reg << 8u | b, c); break;
        case 0xD5: write(Kind::kEs5503, other, 0, b, c); break;
        case 0xE0:
            pcm_at_ = little(p + 1, 4);
            watch_.sample_starts(static_cast<std::uint32_t>(pcm_at_));
            break;
        case 0xE1: write(Kind::kC352, other, 0, reg << 8u | b, c << 8u | p[4]); break;
        default: break; // for a chip that is not here
        }
    }

    // --- Samples in the file ---

    static VgmChipKind chip_of_block(unsigned type) {
        using Kind = VgmChipKind;
        switch (type) {
        case 0x80: return Kind::kSegaPcm;
        case 0x81: return Kind::kYm2608;
        case 0x82: case 0x83: return Kind::kYm2610;
        case 0x84: case 0x87: return Kind::kYmf278b;
        case 0x86: return Kind::kYmz280b;
        case 0x88: return Kind::kY8950;
        case 0x89: return Kind::kMultiPcm;
        case 0x8A: return Kind::kUpd7759;
        case 0x8B: return Kind::kOkim6295;
        case 0x8C: return Kind::kK054539;
        case 0x8D: return Kind::kC140;
        case 0x8E: return Kind::kK053260;
        case 0x8F: return Kind::kQSound;
        case 0x91: return Kind::kX1010;
        case 0x92: return Kind::kC352;
        case 0x93: return Kind::kGa20;
        case 0x94: return Kind::kK007232;
        case 0xC0: return Kind::kRf5c68;
        case 0xC1: return Kind::kRf5c164;
        case 0xC2: return Kind::kNes;
        case 0xE1: return Kind::kEs5503;
        default: return Kind::kCount;
        }
    }

    void block() {
        if (header_.end - at_ < 7u) {
            over_ = true;
            return;
        }
        const unsigned type = file_[at_ + 2u];
        const std::uint32_t about = little(&file_[at_ + 3u], 4);
        const unsigned which = about >> 31u;
        at_ += 7u;
        const std::uint32_t size = about & 0x7FFFFFFFu;
        if (size > header_.end - at_) {
            over_ = true;
            return;
        }
        const std::uint8_t* const p = file_.data() + at_;
        at_ += size;
        if (type == 0x7Fu) {
            table_.assign(p, p + size);
            return;
        }
        if (type < 0x80u) {
            if (!repeated_) { // it has them already
                Bank& bank = banks_[type & 0x3Fu];
                const std::size_t start = bank.data.size();
                if (start + size > (64u << 20u)) {
                    return;
                }
                if (type < 0x40u) {
                    bank.data.insert(bank.data.end(), p, p + size);
                } else {
                    unpack(p, size, bank.data);
                }
                bank.blocks.push_back({static_cast<std::uint32_t>(start), static_cast<std::uint32_t>(bank.data.size() - start)});
            }
            return;
        }
        const VgmChipKind kind = chip_of_block(type);
        VgmChip* const to = kind == VgmChipKind::kCount ? nullptr : chip(kind, which);
        const unsigned about_size = type < 0xC0u ? 8u : type < 0xE0u ? 2u : 4u;
        if (to == nullptr || size < about_size) {
            return;
        }
        if (type >= 0xC0u) {
            to->load(type, 0, little(p, about_size), p + about_size, size - about_size);
        } else if (kind == VgmChipKind::kC140 && header_.bytes[0x96] == 2u) { // the C219 has its bytes the other way round
            std::vector<std::uint8_t> turned(p + 8, p + 8 + ((size - 8u) & ~1u));
            for (std::size_t i = 0; i + 1u < turned.size(); i += 2u) {
                std::swap(turned[i], turned[i + 1u]);
            }
            to->load(type, little(p, 4), little(p + 4, 4), turned.data(), static_cast<std::uint32_t>(turned.size()));
        } else {
            to->load(type, little(p, 4), little(p + 4, 4), p + 8, size - 8u);
        }
    }

    // Values of a few bits each, or how much each differs from the one before
    void unpack(const std::uint8_t* p, std::uint32_t size, std::vector<std::uint8_t>& to) const {
        if (size < 10u) {
            return;
        }
        const std::uint32_t wanted = little(p + 1, 4);
        const unsigned bits = p[5];
        const unsigned packed = p[6];
        const unsigned way = p[7];
        const bool differences = p[0] == 1u;
        if (p[0] > 1u || bits == 0u || bits > 16u || packed == 0u || packed > 16u || packed > bits || wanted > (64u << 20u) - to.size()) {
            return;
        }
        const unsigned bytes = (bits + 7u) / 8u;
        const unsigned mask = (1u << bits) - 1u;
        const auto from_table = [&](unsigned at) {
            const std::size_t place = 6u + std::size_t{at} * bytes;
            return table_.size() >= place + bytes ? little(&table_[place], bytes) : 0u;
        };
        unsigned value = little(p + 8, 2);
        const unsigned plus = value;
        std::uint64_t bit = 80u;
        for (std::uint32_t made = 0; made + bytes <= wanted; made += bytes) {
            unsigned read = 0;
            for (unsigned i = 0; i < packed; ++i, ++bit) {
                const std::uint64_t place = bit >> 3u;
                read = read << 1u | (place < size ? p[place] >> (7u - (bit & 7u)) & 1u : 0u);
            }
            if (differences) {
                value = (value + from_table(read)) & mask;
            } else {
                value = way == 0u ? read + plus : way == 1u ? (read << (bits - packed)) + plus : from_table(read);
            }
            to.push_back(static_cast<std::uint8_t>(value));
            if (bytes == 2u) {
                to.push_back(static_cast<std::uint8_t>(value >> 8u));
            }
        }
    }

    void copy_samples(const std::uint8_t* p) const {
        const unsigned type = p[2] & 0x7Fu;
        const VgmChipKind kind = type == 1u ? VgmChipKind::kRf5c68 : type == 2u ? VgmChipKind::kRf5c164 : type == 7u ? VgmChipKind::kNes : VgmChipKind::kCount;
        VgmChip* const to = kind == VgmChipKind::kCount ? nullptr : chip(kind, p[2] >> 7u);
        const std::size_t from = little(p + 3, 3);
        const std::uint32_t size = little(p + 9, 3) == 0u ? 0x1000000u : little(p + 9, 3);
        if (to == nullptr || from >= banks_[type].data.size() || size > banks_[type].data.size() - from) {
            return;
        }
        to->load(kind == VgmChipKind::kNes ? 0xC2u : 0xC0u, 0, little(p + 6, 3), &banks_[type].data[from], size);
    }

    // --- Streams ---

    unsigned bytes_of(const Stream& stream) const {
        return stream.kind == static_cast<std::size_t>(VgmChipKind::kPwm) || stream.kind == static_cast<std::size_t>(VgmChipKind::kQSound)
                || (stream.kind == static_cast<std::size_t>(VgmChipKind::kSn76489) && (stream.reg & 0x10u) == 0u) ? 2u : 1u;
    }

    void begin(Stream& stream, std::uint32_t start, std::uint32_t count, bool loops, bool backwards) const {
        stream.start = start;
        stream.length = stream.left = count;
        stream.loops = loops;
        stream.backwards = backwards;
        stream.place = backwards && count > 0u ? count - 1u : 0u;
        stream.wait = 0.0;
        stream.plays = count > 0u && stream.step > 0.0 && stream.kind < kChips;
    }

    void stream_command(unsigned code, const std::uint8_t* p) {
        if (code == 0x94u && p[1] == 0xFFu) {
            for (Stream& stream : streams_) {
                stream.plays = false;
            }
            return;
        }
        if (code == 0x90u && stream_at_[p[1]] < 0 && p[1] != 0xFFu) {
            stream_at_[p[1]] = static_cast<std::int16_t>(streams_.size());
            streams_.emplace_back();
        }
        if (stream_at_[p[1]] < 0) {
            return;
        }
        Stream& stream = streams_[static_cast<std::size_t>(stream_at_[p[1]])];
        const Bank& bank = banks_[stream.bank];
        const std::uint32_t one = bytes_of(stream) * stream.every;
        switch (code) {
        case 0x90:
            stream.kind = std::min<std::size_t>(p[2] & 0x7Fu, kChips);
            stream.which = p[2] >> 7u;
            stream.port = p[3];
            stream.reg = p[4];
            stream.plays = stream.plays && stream.kind < kChips;
            break;
        case 0x91:
            stream.bank = p[2] & 0x3Fu;
            stream.every = std::max<std::uint32_t>(p[3], 1u);
            stream.first = p[4];
            break;
        case 0x92: {
            const std::uint32_t rate = little(p + 2, 4);
            stream.step = rate == 0u ? 0.0 : std::max(48000.0 / static_cast<double>(rate), 1.0 / 32.0);
            stream.plays = stream.plays && rate != 0u;
            break;
        }
        case 0x93: {
            const std::uint32_t from = little(p + 2, 4);
            const std::uint32_t size = little(p + 7, 4);
            const unsigned mode = p[6] & 15u;
            const std::uint32_t start = from == 0xFFFFFFFFu ? stream.start : from;
            const auto rest = static_cast<std::uint32_t>(bank.data.size() - std::min<std::size_t>(bank.data.size(), start));
            const std::uint32_t count = mode == 0u ? stream.length : mode == 1u ? size
                : mode == 2u ? static_cast<std::uint32_t>(static_cast<double>(size) * 48.0 / std::max(stream.step, 1e-3)) : rest / one;
            begin(stream, start, count, (p[6] & 0x80u) != 0u, (p[6] & 0x10u) != 0u);
            watch_.sample_starts(start);
            break;
        }
        case 0x94: stream.plays = false; break;
        default: {
            const std::size_t number = little(p + 2, 2);
            if (number < bank.blocks.size()) {
                begin(stream, bank.blocks[number].start, bank.blocks[number].size / one, (p[4] & 1u) != 0u, (p[4] & 0x10u) != 0u);
                watch_.sample_starts(bank.blocks[number].start);
            }
            break;
        }
        }
    }

    void send(Stream& stream) const {
        const std::vector<std::uint8_t>& data = banks_[stream.bank].data;
        const unsigned bytes = bytes_of(stream);
        const std::size_t place = std::size_t{stream.start} + std::size_t{stream.place} * bytes * stream.every + std::size_t{stream.first} * bytes;
        VgmChip* const to = chips_[stream.kind][stream.which & 1u].get();
        const bool silent = static_cast<VgmChipKind>(stream.kind) == VgmChipKind::kYm2612 && (muted_ >> 6u & 1u) != 0u && channels() == Channels::kMegaDrive;
        if (to != nullptr && !silent && place + bytes <= data.size()) {
            const unsigned value = little(&data[place], bytes);
            switch (static_cast<VgmChipKind>(stream.kind)) {
            case VgmChipKind::kPwm: to->write(0, stream.reg & 15u, value & 0xFFFu); break;
            case VgmChipKind::kQSound: to->write(0, stream.reg, data[place] << 8u | data[place + 1u]); break;
            case VgmChipKind::kSn76489:
                to->write(0, 0, (stream.reg & 0xF0u) | (value & 15u));
                if (bytes == 2u) {
                    to->write(0, 0, value >> 4u & 0x3Fu);
                }
                break;
            case VgmChipKind::kOkim6295:
                if (stream.reg != 0u) {
                    to->write(0, stream.reg, value);
                } else if ((value & 0x80u) != 0u) {
                    to->write(0, 0, value);
                    to->write(0, 0, (stream.port & 15u) << 4u);
                } else {
                    to->write(0, 0, (stream.port & 15u) << 3u);
                }
                break;
            case VgmChipKind::kHuC6280:
            case VgmChipKind::kRf5c68:
            case VgmChipKind::kRf5c164:
                if (stream.port == 0xFFu) {
                    to->write(0, stream.reg & 15u, value);
                } else { // of one of its voices, which has to be chosen first
                    const unsigned before = static_cast<VgmChipKind>(stream.kind) == VgmChipKind::kHuC6280 ? to->read(0) : stream.port;
                    to->write(0, stream.reg >> 4u, stream.port);
                    to->write(0, stream.reg & 15u, value);
                    if (before != stream.port) {
                        to->write(0, stream.reg >> 4u, before);
                    }
                }
                break;
            case VgmChipKind::kK054539:
            case VgmChipKind::kC140:
            case VgmChipKind::kX1010:
            case VgmChipKind::kC352: to->write(0, stream.port << 8u | stream.reg, value); break;
            default: to->write(stream.port, stream.reg, value); break;
            }
        }
        stream.place = stream.backwards ? stream.place - 1u : stream.place + 1u;
        if (--stream.left == 0u) {
            stream.left = stream.length;
            stream.place = stream.backwards ? stream.length - 1u : 0u;
            stream.plays = stream.loops;
        }
    }
};

} // namespace

bool is_vgm(const File& file) {
    Header header;
    return header.parse(file);
}

std::unique_ptr<MusicStream> open_vgm(File file) {
    auto player = std::make_unique<VgmPlayer>();
    return player->open(std::move(file)) ? std::move(player) : nullptr;
}

} // namespace recca
