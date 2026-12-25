#ifndef RECCA_AUDIO_SID_HPP
#define RECCA_AUDIO_SID_HPP

#include "audio/apu.hpp"
#include "audio/cpu6502.hpp"
#include "audio/music_stream.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace recca {

// The sound chip of the C64.
class SidChip {
public:
    void set_model(bool newer) { // 8580, otherwise 6581
        newer_ = newer;
        set_filter();
    }
    void write(unsigned reg, std::uint8_t value);
    std::uint8_t read(unsigned reg) const;
    void set_muted(unsigned voices) { muted_ = voices; } // a bit for each
    void tones(double clock, std::vector<Tone>& to) const;
    // Goes on by so many cycles and returns the level then.
    float run(unsigned cycles, float seconds);

private:
    struct Voice {
        std::uint16_t frequency = 0;
        std::uint16_t width = 0;
        std::uint8_t control = 0;
        std::uint8_t attack_decay = 0;
        std::uint8_t sustain_release = 0;
        std::uint32_t phase = 0; // 24 bits
        std::uint32_t noise = 0x7FFFF8u;
        unsigned held = 0; // cycles with the test bit
        bool turned = false; // its top bit went up, for the next voice
        // The envelope
        enum class Stage { kAttack, kDecay, kRelease } stage = Stage::kRelease;
        std::uint8_t level = 0;
        unsigned count = 0;      // cycles until its next step
        unsigned slow_count = 0; // steps that are left out while it falls
        bool asleep = true;      // at zero
        unsigned wave = 0;       // the last value, 12 bits
    };
    std::array<Voice, 3> voices_{};
    unsigned cutoff_ = 0;
    std::uint8_t resonance_ = 0;
    std::uint8_t mode_ = 0;
    bool newer_ = false;
    unsigned muted_ = 0;
    float hertz_ = 230.0f; // the filter's cutoff
    float damp_ = 2.0f;
    float low_ = 0.0f;
    float band_ = 0.0f;

    void set_filter();
    static void run_envelope(Voice& voice, unsigned cycles);
    unsigned wave_of(const Voice& voice, const Voice& before) const;
};

// The first part of a file in the format of the High Voltage SID Collection
struct SidHeader {
    int songs = 0;
    int first_song = 1;
    std::uint16_t load = 0;
    std::uint16_t init = 0;
    std::uint16_t play = 0; // 0: the tune sets up interrupts
    std::uint32_t speed = 0; // a bit for each song: by the timer and not by the picture
    std::size_t data = 0;
    bool real = false;  // RSID, which needs a whole C64
    bool ntsc = false;
    bool newer = false;
    std::array<std::uint16_t, 2> more_chips{}; // addresses, 0 for none

    static bool parse(const std::vector<std::uint8_t>& file, SidHeader& header);
};

// A 6510 with memory, the timers that music uses and up to three chips.  There is no ROM of
// Commodore in here: only the few steps that tunes need from it.
class SidPlayer final : public MusicStream, private CpuBus {
public:
    static std::unique_ptr<SidPlayer> create(const std::vector<std::uint8_t>& file, int song);
    bool render(float* samples, std::size_t frames) override;
    void set_channel_options(const ChannelOptions& options) override;
    bool tones(std::vector<Tone>& to) const override;

private:
    SidHeader header_;
    std::vector<std::uint8_t> memory_ = std::vector<std::uint8_t>(0x10000u);
    std::vector<std::uint8_t> system_ = std::vector<std::uint8_t>(0x10000u, std::uint8_t{0x60}); // RTS
    std::array<std::uint8_t, 0x1000> registers_{}; // $D000-$DFFF
    std::array<SidChip, 3> chips_{};
    int chip_count_ = 1;
    int model_ = 0; // as in ChannelOptions
    Cpu6502 cpu_{*this};
    double clock_ = 985248.0;
    double cycles_due_ = 0.0;
    int ahead_ = 0;        // cycles that the CPU did too much
    unsigned frame_at_ = 0; // cycles since the top of the picture
    unsigned frame_ = 19656; // cycles of a picture
    struct Timer {
        std::uint16_t latch = 0x4025;
        int count = 0x4025;
        bool runs = false;
        bool interrupts = false;
        bool rang = false;
    };
    std::array<Timer, 2> timers_{}; // A of both CIAs; the second one makes an NMI
    bool raster_interrupts_ = false;
    bool raster_rang_ = false;
    int until_play_ = 0;
    std::uint8_t bank_ = 0x37;
    float steady_[2] = {};

    SidPlayer() = default;
    std::uint8_t read(std::uint16_t addr) override;
    void write(std::uint16_t addr, std::uint8_t value) override;
    void start(int song);
    void interrupt(std::uint16_t vector);
    void step(unsigned cycles);
    bool sees_system() const { return (bank_ & 2u) != 0u; }
    bool sees_chips() const { return (bank_ & 4u) != 0u && (bank_ & 3u) != 0u; }
};

} // namespace recca

#endif // RECCA_AUDIO_SID_HPP
