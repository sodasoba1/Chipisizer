#include "audio/vgm_chips.hpp"

#include "audio/apu.hpp"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wpedantic"
#endif
#include "third_party/mame_sound/shim.h"
#include "third_party/ymfm/ymfm_misc.h"
#include "third_party/ymfm/ymfm_opl.h"
#include "third_party/ymfm/ymfm_opm.h"
#include "third_party/ymfm/ymfm_opn.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <type_traits>
#include <vector>

namespace recca {

// --- From the chip's rate to 48 kHz ------------------------------------------------------------

void VgmChip::set_rate(double rate) {
    if (taps_ != 0u && rate == rate_) {
        return;
    }
    rate_ = rate;
    constexpr double kPi = 3.14159265358979323846;
    step_ = std::max(rate, 1000.0) / 48000.0;
    together_ = std::max<std::size_t>(static_cast<std::size_t>(step_ / 4.0), 1u);
    step_ /= static_cast<double>(together_);
    // Up to 20 kHz all is kept, or up to 0.42 of a slower chip's own rate.
    const double wide = std::max(step_, 1.0);
    const double cut = 0.455 / wide; // of the rate here; the middle of the slope
    taps_ = (static_cast<std::size_t>(std::ceil(28.0 * wide)) + 3u) / 4u * 4u;
    weights_.assign(taps_ * (kPhases + 1u), 0.0f);
    const auto bessel = [](double x) {
        double sum = 1.0;
        double part = 1.0;
        for (int i = 1; i < 30; ++i) {
            part *= (x / (2.0 * i)) * (x / (2.0 * i));
            sum += part;
        }
        return sum;
    };
    const double half = static_cast<double>(taps_) / 2.0;
    for (std::size_t phase = 0; phase <= kPhases; ++phase) {
        double sum = 0.0;
        for (std::size_t tap = 0; tap < taps_; ++tap) {
            // Where the frame is, seen from the one that is made
            const double at = static_cast<double>(tap) - half + 1.0 - static_cast<double>(phase) / kPhases;
            const double x = 2.0 * kPi * cut * at;
            const double edge = std::min(std::fabs(at) / half, 1.0);
            const double weight = (std::fabs(x) < 1e-9 ? 1.0 : std::sin(x) / x) * bessel(7.5 * std::sqrt(1.0 - edge * edge));
            weights_[phase * taps_ + tap] = static_cast<float>(weight);
            sum += weight;
        }
        for (std::size_t tap = 0; tap < taps_; ++tap) {
            weights_[phase * taps_ + tap] = static_cast<float>(weights_[phase * taps_ + tap] / sum);
        }
    }
    for (std::vector<float>& side : past_) {
        side.assign(2u * taps_, 0.0f);
    }
    past_at_ = 0;
}

void VgmChip::next_frame(std::size_t wanted) {
    float sum[2] = {};
    for (std::size_t i = 0; i < together_; ++i) {
        if (made_at_ >= made_count_) {
            made_count_ = std::clamp<std::size_t>(wanted * together_, 1u, kMost);
            made_at_ = 0;
            make(made_, made_count_);
        }
        sum[0] += made_[2u * made_at_];
        sum[1] += made_[2u * made_at_ + 1u];
        ++made_at_;
    }
    for (std::size_t side = 0; side < 2u; ++side) {
        past_[side][past_at_] = past_[side][past_at_ + taps_] = sum[side] / static_cast<float>(together_);
    }
    past_at_ = (past_at_ + 1u) % taps_;
}

void VgmChip::add(float* stereo, std::size_t frames) {
    if (taps_ == 0u) {
        set_rate(48000.0);
    }
    for (std::size_t i = 0; i < frames; ++i) {
        ahead_ += step_;
        while (ahead_ >= 1.0) {
            next_frame(static_cast<std::size_t>(static_cast<double>(frames - i - 1u) * step_ + ahead_));
            ahead_ -= 1.0;
        }
        const double phase = ahead_ * static_cast<double>(kPhases);
        const auto whole = std::min(static_cast<std::size_t>(phase), kPhases - 1u);
        const auto part = static_cast<float>(phase - static_cast<double>(whole));
        const float* const one = &weights_[whole * taps_];
        const float* const two = one + taps_;
        for (std::size_t side = 0; side < 2u; ++side) {
            const float* const past = &past_[side][past_at_];
            float a[4] = {}; // four at a time, which a processor can do at once
            float b[4] = {};
            for (std::size_t tap = 0; tap < taps_; tap += 4u) {
                for (std::size_t lane = 0; lane < 4u; ++lane) {
                    a[lane] += past[tap + lane] * one[tap + lane];
                    b[lane] += past[tap + lane] * two[tap + lane];
                }
            }
            const float first = a[0] + a[1] + a[2] + a[3];
            const float second = b[0] + b[1] + b[2] + b[3];
            stereo[2u * i + side] += gain * (first + part * (second - first));
        }
    }
}

namespace {

constexpr float kFull = 1.0f / 32768.0f;
constexpr std::uint32_t kLargestMemory = 64u << 20u;

// --- Yamaha ------------------------------------------------------------------------------------

// With the instruments of the real chip
class OpllChip : public ymfm::ym2413 {
public:
    explicit OpllChip(ymfm::ymfm_interface& to) : ymfm::ym2413(to, opll_instrument(1)) {}
};

template <class Core>
class YamahaChip final : public VgmChip, public ymfm::ymfm_interface {
public:
    explicit YamahaChip(std::uint32_t clock) : core_(*this) {
        if constexpr (kHasSsg) {
            core_.set_fidelity(ymfm::OPN_FIDELITY_MIN);
        }
        core_.reset();
        // What the YM2149 says about its rate is an eighth of what it does.
        set_rate(std::is_same_v<Core, ymfm::ym2149> ? clock / 8.0 : core_.sample_rate(clock));
    }

    void write(unsigned port, unsigned reg, unsigned value) override {
        // The chip only looks at its keys once a frame.  So a note that ends and starts again at
        // once needs one between both.
        if (is_key(port, reg)) {
            for (unsigned i = 0; key_written_ && i < kFramesForKeys && waiting_count_ < waiting_.size(); ++i) {
                make_one(waiting_[waiting_count_++]);
            }
            key_written_ = true;
        }
        const auto address = static_cast<std::uint32_t>(2u * port);
        core_.write(address, static_cast<std::uint8_t>(reg));
        core_.write(address + (std::is_same_v<Core, ymfm::ym2149> ? 2u : 1u), static_cast<std::uint8_t>(value));
    }

    void load(unsigned type, std::uint32_t size, std::uint32_t at, const std::uint8_t* data, std::uint32_t count) override {
        // Which one it is: the drums of the YM2610, or the samples of the OPL4, or the others
        std::vector<std::uint8_t>& memory = type == 0x82u ? drums_ : samples_;
        const std::uint32_t start = type == 0x87u ? rom_size_ : 0u; // RAM comes behind the ROM
        rom_size_ = type == 0x84u ? std::min(size, kLargestMemory) : rom_size_;
        if (at > kLargestMemory || count > kLargestMemory - at) {
            return;
        }
        const std::size_t end = std::size_t{start} + at + count;
        if (memory.size() < end) {
            memory.resize(end);
        }
        std::copy_n(data, count, memory.begin() + static_cast<std::ptrdiff_t>(start + at));
    }

    std::uint8_t ymfm_external_read(ymfm::access_class type, std::uint32_t address) override {
        const std::vector<std::uint8_t>& memory = type == ymfm::ACCESS_ADPCM_A ? drums_ : samples_;
        return address < memory.size() ? memory[address] : std::uint8_t{0};
    }
    void ymfm_external_write(ymfm::access_class type, std::uint32_t address, std::uint8_t data) override {
        if (type == ymfm::ACCESS_ADPCM_A || address >= (1u << 22u)) {
            return;
        }
        if (address >= samples_.size()) {
            samples_.resize(std::size_t{address} + 1u);
        }
        samples_[address] = data;
    }

private:
    static constexpr bool kHasSsg = std::is_same_v<Core, ymfm::ym2203> || std::is_same_v<Core, ymfm::ym2608>
        || std::is_same_v<Core, ymfm::ym2610> || std::is_same_v<Core, ymfm::ym2610b>;
    // The YM2203 and YM2608 give three frames, for their square waves, while the FM part makes one.
    static constexpr unsigned kFramesForKeys = std::is_same_v<Core, ymfm::ym2203> || std::is_same_v<Core, ymfm::ym2608> ? 3u : 1u;
    // The square waves of those with FM are loud here.  VGM files expect them like this.
    static constexpr float kSquares = std::is_same_v<Core, ymfm::ym2203> ? 0.24f : 0.36f;
    using Frame = std::array<float, 2>;
    Core core_;
    std::vector<std::uint8_t> samples_;
    std::vector<std::uint8_t> drums_;
    std::uint32_t rom_size_ = 0;
    std::array<Frame, 96> waiting_{};
    std::size_t waiting_count_ = 0;
    bool key_written_ = false;

    static bool is_key(unsigned port, unsigned reg) {
        if constexpr (std::is_same_v<Core, ymfm::ym2151>) {
            return reg == 0x08u;
        } else if constexpr (std::is_same_v<Core, ymfm::ym2413>) {
            return reg == 0x0Eu || (reg >= 0x20u && reg <= 0x28u);
        } else if constexpr (kHasSsg || std::is_same_v<Core, ymfm::ym2612>) {
            return port == 0u && reg == 0x28u;
        } else if constexpr (std::is_same_v<Core, ymfm::ym2149>) {
            return false;
        } else {
            return port < 2u && ((reg >= 0xB0u && reg <= 0xB8u) || reg == 0xBDu);
        }
    }

    void make_one(Frame& frame) {
        typename Core::output_data out;
        core_.generate(&out);
        const auto at = [&](std::uint32_t i) { return static_cast<float>(out.data[i % Core::OUTPUTS]); };
        if constexpr (std::is_same_v<Core, ymfm::ym2149>) {
            frame[0] = frame[1] = kFull * (at(0) + at(1) + at(2));
        } else if constexpr (std::is_same_v<Core, ymfm::ym2203>) {
            frame[0] = frame[1] = kFull * (at(0) + kSquares * (at(1) + at(2) + at(3)));
        } else if constexpr (kHasSsg) {
            frame[0] = kFull * (at(0) + kSquares * at(2));
            frame[1] = kFull * (at(1) + kSquares * at(2));
        } else if constexpr (std::is_same_v<Core, ymfm::ymf278b>) {
            frame[0] = kFull * at(4);
            frame[1] = kFull * at(5);
        } else if constexpr (std::is_same_v<Core, ymfm::ym2413>) {
            frame[0] = frame[1] = kFull * (at(0) + at(1)); // the drums are apart
        } else {
            frame[0] = kFull * at(0);
            frame[1] = kFull * at(1);
        }
    }

    void make(float* stereo, std::size_t frames) override {
        std::size_t from = 0;
        for (std::size_t i = 0; i < frames; ++i) {
            Frame frame;
            if (from < waiting_count_) {
                frame = waiting_[from++];
            } else {
                make_one(frame);
                key_written_ = false;
            }
            stereo[2u * i] = frame[0];
            stereo[2u * i + 1u] = frame[1];
        }
        std::move(waiting_.begin() + static_cast<std::ptrdiff_t>(from), waiting_.begin() + static_cast<std::ptrdiff_t>(waiting_count_), waiting_.begin());
        waiting_count_ -= from;
    }
};

// --- From MAME ---------------------------------------------------------------------------------

class MameChip final : public VgmChip {
public:
    MameChip(const DEV_DEF& core, const DEV_GEN_CFG& setup, VgmChipKind kind) : core_(core), kind_(kind) {
        if (core_.Start(&setup, &info_) != 0u || info_.dataPtr == nullptr) {
            info_.dataPtr = nullptr;
            return;
        }
        for (const DEVDEF_RWFUNC* way = core_.rwFuncs; way != nullptr && way->funcPtr != nullptr; ++way) {
            const unsigned what = way->funcType;
            const unsigned size = way->rwType;
            void* const f = way->funcPtr;
            if (what == (RWF_REGISTER | RWF_WRITE) || what == (RWF_REGISTER | RWF_QUICKWRITE)) {
                if (size == DEVRW_A8D8 && what == (RWF_REGISTER | RWF_WRITE)) {
                    write8_ = reinterpret_cast<Write8>(f);
                } else if (size == DEVRW_A8D16) {
                    write8_16_ = reinterpret_cast<Write8x16>(f);
                } else if (size == DEVRW_A16D8) {
                    write16_ = reinterpret_cast<Write16>(f);
                } else if (size == DEVRW_A16D16) {
                    write16_16_ = reinterpret_cast<Write16x16>(f);
                }
            } else if (what == (RWF_REGISTER | RWF_READ) && size == DEVRW_A8D8) {
                read8_ = reinterpret_cast<Read8>(f);
            } else if (what == (RWF_MEMORY | RWF_WRITE) && size == DEVRW_A16D8) {
                memory16_ = reinterpret_cast<Write16>(f);
            } else if (what == (RWF_MEMORY | RWF_WRITE) && size == DEVRW_BLOCK) {
                block_ = reinterpret_cast<Block>(f);
            } else if (what == (RWF_MEMORY | RWF_WRITE) && size == DEVRW_MEMSIZE) {
                size_ = reinterpret_cast<Size>(f);
            }
        }
        if (core_.SetSRateChgCB != nullptr) {
            core_.SetSRateChgCB(info_.dataPtr, [](void* self, UINT32 rate) { static_cast<MameChip*>(self)->set_own_rate(rate); }, this);
        }
        core_.Reset(info_.dataPtr);
        set_own_rate(info_.sampleRate);
    }
    ~MameChip() override {
        if (info_.dataPtr != nullptr) {
            core_.Stop(info_.dataPtr);
        }
    }
    MameChip(const MameChip&) = delete;
    MameChip& operator=(const MameChip&) = delete;
    bool works() const { return info_.dataPtr != nullptr; }

    void write(unsigned port, unsigned reg, unsigned value) override {
        void* const chip = info_.dataPtr;
        const auto r = static_cast<UINT8>(reg);
        const auto v = static_cast<UINT8>(value);
        switch (kind_) {
        case VgmChipKind::kK051649: // an address and then the value
            write8_(chip, static_cast<UINT8>(2u * port), r);
            write8_(chip, static_cast<UINT8>(2u * port + 1u), v);
            return;
        case VgmChipKind::kYmz280b:
            write8_(chip, 0, r);
            write8_(chip, 1, v);
            return;
        case VgmChipKind::kSaa1099:
            write8_(chip, 1, r);
            write8_(chip, 0, v);
            return;
        case VgmChipKind::kQSound: write8_16_(chip, r, static_cast<UINT16>(value)); return;
        case VgmChipKind::kC352: write16_16_(chip, static_cast<UINT16>(reg), static_cast<UINT16>(value)); return;
        case VgmChipKind::kRf5c68:
        case VgmChipKind::kRf5c164:
            if (port == 1u) {
                memory16_(chip, static_cast<UINT16>(reg), v);
                return;
            }
            if (reg == 7u && (value & 0x40u) == 0u) {
                bank_ = (value & 15u) << 12u;
            }
            break;
        case VgmChipKind::kK007232:
            if (reg == 0x1Fu) { // reading does something
                (void)read8_(chip, v);
                return;
            }
            break;
        default: break;
        }
        if (write16_ != nullptr) {
            write16_(chip, static_cast<UINT16>(reg), v);
        } else if (write8_ != nullptr) {
            write8_(chip, r, v);
        }
    }

    unsigned read(unsigned reg) override {
        return read8_ != nullptr ? read8_(info_.dataPtr, static_cast<UINT8>(reg)) : 0u;
    }

    void load(unsigned type, std::uint32_t size, std::uint32_t at, const std::uint8_t* data, std::uint32_t count) override {
        if (size > kLargestMemory || at > kLargestMemory || count > kLargestMemory) {
            return;
        }
        if (type < 0xC0u && size_ != nullptr && size != 0u && size != had_size_) {
            size_(info_.dataPtr, ceil_pow2(size)); // they only look at as many bits as it has
            had_size_ = size;
        }
        const bool banks = kind_ == VgmChipKind::kRf5c68 || kind_ == VgmChipKind::kRf5c164;
        if (block_ != nullptr && count > 0u && (size_ == nullptr || had_size_ != 0u)) {
            block_(info_.dataPtr, banks ? at | bank_ : at, count, data);
        }
    }

private:
    using Write8 = void (*)(void*, UINT8, UINT8);
    using Write8x16 = void (*)(void*, UINT8, UINT16);
    using Write16 = void (*)(void*, UINT16, UINT8);
    using Write16x16 = void (*)(void*, UINT16, UINT16);
    using Read8 = UINT8 (*)(void*, UINT8);
    using Block = void (*)(void*, UINT32, UINT32, const UINT8*);
    using Size = void (*)(void*, UINT32);
    const DEV_DEF& core_;
    VgmChipKind kind_;
    DEV_INFO info_{};
    Write8 write8_ = nullptr;
    Write8x16 write8_16_ = nullptr;
    Write16 write16_ = nullptr;
    Write16x16 write16_16_ = nullptr;
    Write16 memory16_ = nullptr;
    Read8 read8_ = nullptr;
    Block block_ = nullptr;
    Size size_ = nullptr;
    std::uint32_t had_size_ = 0;
    unsigned bank_ = 0;

    void set_own_rate(UINT32 rate) { set_rate(std::clamp(static_cast<double>(rate), 100.0, 4000000.0)); }

    void make(float* stereo, std::size_t frames) override {
        DEV_SMPL left[kMost] = {};
        DEV_SMPL right[kMost] = {};
        DEV_SMPL* sides[] = {left, right};
        core_.Update(info_.dataPtr, static_cast<UINT32>(frames), sides);
        for (std::size_t i = 0; i < frames; ++i) {
            stereo[2u * i] = kFull * static_cast<float>(left[i]);
            stereo[2u * i + 1u] = kFull * static_cast<float>(right[i]);
        }
    }
};

// --- The two that are simple enough ------------------------------------------------------------

// The NES, with the sound chip of the jukebox.  It makes 48 kHz by itself.
class NesChip final : public VgmChip {
public:
    explicit NesChip(std::uint32_t clock, bool disk) {
        pal_ = clock != 0u && clock < 1700000u;
        apu_.set_pal(pal_);
        apu_.set_prg_reader([this](std::uint16_t addr) { return memory_[addr]; });
        apu_.power_on();
        if (disk) {
            extra_ = make_sound_chips(kChipDiskSystem);
            std::vector<SoundChip*> chips;
            for (const auto& chip : extra_) {
                chips.push_back(chip.get());
            }
            apu_.set_extra_chips(chips);
        }
        set_rate(48000.0);
    }
    void write(unsigned, unsigned reg, unsigned value) override {
        const auto v = static_cast<std::uint8_t>(value);
        if (reg < 0x20u) {
            apu_.write(static_cast<std::uint16_t>(0x4000u + reg), v);
            return;
        }
        // $4080 to $409E are at $20, $4023 is at $3F, and the wave has its own place.
        const unsigned addr = reg == 0x3Fu ? 0x4023u : reg < 0x40u ? 0x4080u + (reg & 0x1Fu) : 0x4000u + reg;
        for (const auto& chip : extra_) {
            chip->write(static_cast<std::uint16_t>(addr), v);
        }
    }
    void load(unsigned type, std::uint32_t, std::uint32_t at, const std::uint8_t* data, std::uint32_t count) override {
        if (type == 0xC2u || type == 7u) {
            for (std::uint32_t i = 0; i < count && at + i < memory_.size(); ++i) {
                memory_[at + i] = data[i];
            }
        }
    }

private:
    Apu apu_;
    std::vector<std::unique_ptr<SoundChip>> extra_;
    std::vector<std::uint8_t> memory_ = std::vector<std::uint8_t>(0x10000u);
    std::vector<float> ready_;
    std::size_t used_ = 0;
    bool pal_ = false;

    void make(float* stereo, std::size_t frames) override {
        for (std::size_t i = 0; i < frames;) {
            if (used_ + 1u >= ready_.size()) {
                apu_.clock_cpu(static_cast<unsigned>(frames - i) * (pal_ ? 35u : 38u));
                ready_ = apu_.take_stereo();
                used_ = 0;
                continue;
            }
            stereo[2u * i] = ready_[used_];
            stereo[2u * i + 1u] = ready_[used_ + 1u];
            used_ += 2u;
            ++i;
        }
    }
};

// The two outputs of the 32X, which only play samples
class PwmChip final : public VgmChip {
public:
    PwmChip() { set_rate(48000.0); }
    void write(unsigned, unsigned reg, unsigned value) override {
        if (reg == 1u) {
            cycle_ = static_cast<float>(value == 0u ? 0x1000u : value & 0xFFFu);
        }
        if (reg == 2u || reg == 4u) {
            left_ = static_cast<float>(value & 0xFFFu);
        }
        if (reg == 3u || reg == 4u) {
            right_ = static_cast<float>(value & 0xFFFu);
        }
        started_ = started_ || reg >= 2u;
    }

private:
    float cycle_ = 1047.0f;
    float left_ = 0.0f;
    float right_ = 0.0f;
    bool started_ = false;

    void make(float* stereo, std::size_t frames) override {
        const float scale = started_ ? 1.0f / std::max(cycle_, 1.0f) : 0.0f;
        const float middle = started_ ? 0.5f : 0.0f;
        for (std::size_t i = 0; i < frames; ++i) {
            stereo[2u * i] = std::clamp(left_ * scale - middle, -1.0f, 1.0f);
            stereo[2u * i + 1u] = std::clamp(right_ * scale - middle, -1.0f, 1.0f);
        }
    }
};

template <class Setup>
std::unique_ptr<VgmChip> from_mame(const DEV_DEF& core, const Setup& setup, VgmChipKind kind) {
    auto chip = std::make_unique<MameChip>(core, reinterpret_cast<const DEV_GEN_CFG&>(setup), kind);
    return chip->works() ? std::unique_ptr<VgmChip>(std::move(chip)) : nullptr;
}

} // namespace

std::unique_ptr<VgmChip> make_vgm_chip(VgmChipKind kind, const VgmChipSetup& setup) {
    const std::uint8_t* const header = setup.header;
    const std::uint32_t clock = setup.clock;
    if (clock < 1000u || clock > 100000000u) {
        return nullptr;
    }
    DEV_GEN_CFG cfg{};
    cfg.clock = clock;
    cfg.flags = setup.flag ? 1 : 0;
    cfg.srMode = DEVRI_SRMODE_NATIVE;
    cfg.smplRate = 48000;
    switch (kind) {
    case VgmChipKind::kYm2413: return std::make_unique<YamahaChip<OpllChip>>(clock);
    case VgmChipKind::kYm2612: return std::make_unique<YamahaChip<ymfm::ym2612>>(clock);
    case VgmChipKind::kYm2151: return std::make_unique<YamahaChip<ymfm::ym2151>>(clock);
    case VgmChipKind::kYm2203: return std::make_unique<YamahaChip<ymfm::ym2203>>(clock);
    case VgmChipKind::kYm2608: return std::make_unique<YamahaChip<ymfm::ym2608>>(clock);
    case VgmChipKind::kYm2610:
        if (setup.flag) {
            return std::make_unique<YamahaChip<ymfm::ym2610b>>(clock);
        }
        return std::make_unique<YamahaChip<ymfm::ym2610>>(clock);
    case VgmChipKind::kYm3812: return std::make_unique<YamahaChip<ymfm::ym3812>>(clock);
    case VgmChipKind::kYm3526: return std::make_unique<YamahaChip<ymfm::ym3526>>(clock);
    case VgmChipKind::kY8950: return std::make_unique<YamahaChip<ymfm::y8950>>(clock);
    case VgmChipKind::kYmf262: return std::make_unique<YamahaChip<ymfm::ymf262>>(clock);
    case VgmChipKind::kYmf278b: return std::make_unique<YamahaChip<ymfm::ymf278b>>(clock);
    case VgmChipKind::kAy8910: return std::make_unique<YamahaChip<ymfm::ym2149>>(clock);
    case VgmChipKind::kNes: return std::make_unique<NesChip>(clock, setup.flag);
    case VgmChipKind::kPwm: return std::make_unique<PwmChip>();
    case VgmChipKind::kSn76489: {
        SN76496_CFG sn{};
        sn._genCfg = cfg;
        const unsigned flags = header[0x2B];
        sn.noiseTaps = static_cast<UINT16>(header[0x28] | header[0x29] << 8u);
        sn.noiseTaps = sn.noiseTaps == 0u ? UINT16{9} : sn.noiseTaps;
        sn.shiftRegWidth = header[0x2A] == 0u ? UINT8{16} : header[0x2A];
        sn.segaPSG = (flags & 1u) == 0u;
        sn.negate = (flags & 2u) != 0u;
        sn.stereo = (flags & 4u) == 0u;
        sn.clkDiv = (flags & 8u) != 0u ? 1 : 8;
        sn.ncrPSG = (flags & 16u) != 0u;
        return from_mame(devDef_SN76496_MAME, sn, kind);
    }
    case VgmChipKind::kSegaPcm: {
        SEGAPCM_CFG sega{};
        sega._genCfg = cfg;
        sega.bnkshift = header[0x3C];
        sega.bnkmask = header[0x3E];
        return from_mame(*sndDev_SegaPCM.cores[0], sega, kind);
    }
    case VgmChipKind::kOkim6258: {
        MSM6258_CFG oki{};
        oki._genCfg = cfg;
        oki.divider = header[0x94] & 3u;
        oki.adpcmBits = (header[0x94] & 4u) != 0u ? MSM6258_ADPCM_4B : MSM6258_ADPCM_3B;
        oki.outputBits = (header[0x94] & 8u) != 0u ? MSM6258_OUT_12B : MSM6258_OUT_10B;
        return from_mame(*sndDev_MSM6258.cores[0], oki, kind);
    }
    case VgmChipKind::kRf5c68: cfg.flags = 0; return from_mame(devDef_RF5C68_MAME, cfg, kind);
    case VgmChipKind::kRf5c164: cfg.flags = 1; return from_mame(devDef_RF5C68_MAME, cfg, kind);
    case VgmChipKind::kYmz280b: return from_mame(*sndDev_YMZ280B.cores[0], cfg, kind);
    case VgmChipKind::kGameBoy: return from_mame(devDef_GB_MAME, cfg, kind);
    case VgmChipKind::kMultiPcm: cfg.clock = static_cast<UINT32>(std::uint64_t{clock} * 224u / 180u); return from_mame(*sndDev_YMW258.cores[0], cfg, kind);
    case VgmChipKind::kUpd7759: return from_mame(*sndDev_uPD7759.cores[0], cfg, kind);
    case VgmChipKind::kOkim6295: return from_mame(*sndDev_MSM6295.cores[0], cfg, kind);
    case VgmChipKind::kK051649: return from_mame(*sndDev_K051649.cores[0], cfg, kind);
    case VgmChipKind::kK054539: // old files have the rate instead of the clock
        cfg.clock = clock < 1000000u ? clock * 384u : clock;
        cfg.flags = header[0x95];
        return from_mame(*sndDev_K054539.cores[0], cfg, kind);
    case VgmChipKind::kHuC6280: return from_mame(devDef_C6280_MAME, cfg, kind);
    case VgmChipKind::kC140:
        cfg.flags = header[0x96];
        if (header[0x96] == 2u) {
            cfg.clock = clock == 44100u ? 25056500u : clock < 1000000u ? clock * 576u : clock;
            return from_mame(*sndDev_C219.cores[0], cfg, kind);
        }
        cfg.clock = clock == 21390u ? 12288000u : clock < 1000000u ? clock * 576u : clock;
        return from_mame(*sndDev_C140.cores[0], cfg, kind);
    case VgmChipKind::kK053260: return from_mame(*sndDev_K053260.cores[0], cfg, kind);
    case VgmChipKind::kPokey: return from_mame(*sndDev_Pokey.cores[0], cfg, kind);
    case VgmChipKind::kQSound: cfg.clock = clock < 5000000u ? clock * 15u : clock; return from_mame(devDef_QSound_MAME, cfg, kind);
    case VgmChipKind::kSaa1099: return from_mame(devDef_SAA1099_MAME, cfg, kind);
    case VgmChipKind::kEs5503: cfg.flags = header[0xD4]; return from_mame(*sndDev_ES5503.cores[0], cfg, kind);
    case VgmChipKind::kX1010: return from_mame(*sndDev_X1_010.cores[0], cfg, kind);
    case VgmChipKind::kC352: {
        const unsigned divider = header[0xD6] == 0u ? 72u : header[0xD6];
        cfg.clock = static_cast<UINT32>(std::min<std::uint64_t>(std::uint64_t{clock} * 72u / divider, 200000000u));
        return from_mame(*sndDev_C352.cores[0], cfg, kind);
    }
    case VgmChipKind::kGa20: return from_mame(*sndDev_GA20.cores[0], cfg, kind);
    case VgmChipKind::kK007232: return from_mame(*sndDev_K007232.cores[0], cfg, kind);
    default: return nullptr;
    }
}

} // namespace recca
