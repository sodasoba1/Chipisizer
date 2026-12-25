#ifndef RECCA_AUDIO_VGM_CHIPS_HPP
#define RECCA_AUDIO_VGM_CHIPS_HPP

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace recca {

// The number of a chip in the header and the streams of VGM files
enum class VgmChipKind : std::uint8_t {
    kSn76489, kYm2413, kYm2612, kYm2151, kSegaPcm, kRf5c68, kYm2203, kYm2608, kYm2610, kYm3812, kYm3526, kY8950,
    kYmf262, kYmf278b, kYmf271, kYmz280b, kRf5c164, kPwm, kAy8910, kGameBoy, kNes, kMultiPcm, kUpd7759, kOkim6258,
    kOkim6295, kK051649, kK054539, kHuC6280, kC140, kK053260, kPokey, kQSound, kScsp, kWonderSwan, kVsu, kSaa1099,
    kEs5503, kEs5506, kX1010, kC352, kGa20, kMikey, kK007232, kCount
};

struct VgmChipSetup {
    std::uint32_t clock = 0;
    bool flag = false;       // the top bit of the clock, which means something else for each
    const std::uint8_t* header = nullptr; // 256 bytes of the file, with zeros where it is shorter
};

// A sound chip that is played by writing to its registers
class VgmChip {
public:
    virtual ~VgmChip() = default;
    // As the commands of a VGM file have it.  port: a second address; most ignore it.
    virtual void write(unsigned port, unsigned reg, unsigned value) = 0;
    // Its ROM or RAM.  type: the number of the data block.  size: of the whole, or 0
    virtual void load(unsigned /*type*/, std::uint32_t /*size*/, std::uint32_t /*at*/, const std::uint8_t* /*data*/, std::uint32_t /*count*/) {}
    virtual unsigned read(unsigned /*reg*/) { return 0; }

    // Adds the next frames at 48 kHz.
    void add(float* stereo, std::size_t frames);
    float gain = 1.0f;

protected:
    // The next frames at the chip's own rate; replaces what is there.  At most kMost.
    static constexpr std::size_t kMost = 256u;
    virtual void make(float* stereo, std::size_t frames) = 0;
    void set_rate(double rate);

private:
    // Each frame at 48 kHz is a weighted sum of the frames around it: a low-pass just below
    // 24 kHz, so that no tone of the chip comes back as another one.
    static constexpr std::size_t kPhases = 64;
    double rate_ = 0.0;
    double step_ = 1.0;        // frames of the chip, as they get here, for each at 48 kHz
    std::size_t together_ = 1; // so many are one at first, if the chip is very quick
    std::size_t taps_ = 0;     // a multiple of four
    std::vector<float> weights_; // taps for each phase, and one phase more
    std::vector<float> past_[2]; // the last taps, twice, so that they are always in a row
    std::size_t past_at_ = 0;
    double ahead_ = 0.0;
    float made_[2u * kMost] = {};
    std::size_t made_count_ = 0;
    std::size_t made_at_ = 0;
    void next_frame(std::size_t wanted);
};

// nullptr for those that do not work
std::unique_ptr<VgmChip> make_vgm_chip(VgmChipKind kind, const VgmChipSetup& setup);

} // namespace recca

#endif // RECCA_AUDIO_VGM_CHIPS_HPP
