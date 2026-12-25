#ifndef RECCA_AUDIO_CHIP_WATCH_HPP
#define RECCA_AUDIO_CHIP_WATCH_HPP

#include "audio/sound_chips.hpp"
#include "audio/vgm_chips.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace recca {

// Reads along what is written to the chips of a VGM file and tells their notes.  It knows the
// chips that play waves, squares and FM; those that only play samples say nothing.
class ChipWatch {
public:
    void add(VgmChipKind kind, unsigned which, std::uint32_t clock);
    bool knows_any() const { return !chips_.empty(); }
    void write(VgmChipKind kind, unsigned which, unsigned port, unsigned reg, unsigned value);
    void sample_starts(std::uint32_t from); // on the channel for samples of the YM2612
    void advance(double seconds);
    void tones(std::vector<Tone>& to) const;

private:
    struct Chip {
        VgmChipKind kind;
        unsigned which;
        double clock;
        std::array<std::uint8_t, 512> registers{};
        std::array<std::uint8_t, 18> keys{};    // a bit for each part that is held
        std::array<std::uint8_t, 18> strikes{};
        unsigned latch = 0;
        std::array<std::array<std::uint8_t, 32>, 8> waves{};
        std::array<std::uint8_t, 8> wave_at{};
        std::uint16_t sega_pitch[3] = {};
        std::uint8_t sega_volume[4] = {15, 15, 15, 15};
        std::array<float, 4> envelope{}; // of the Game Boy, in its 15 steps
        std::array<float, 4> left{};     // seconds until its length is over
        std::uint8_t drums = 0;
        float drum_left[8] = {};
        std::uint32_t sample = 0;
        float sample_left = 0.0f;
    };
    std::vector<Chip> chips_;

    static void strike(Chip& chip, std::size_t channel, unsigned parts);
    static void hit(Chip& chip, unsigned drums);
    static void game_boy(Chip& chip, unsigned reg, unsigned value);
    static void fm_tones(const Chip& chip, unsigned channels, std::vector<Tone>& to);
    static void opm_tones(const Chip& chip, std::vector<Tone>& to);
    static void opl_tones(const Chip& chip, bool ymf262, std::vector<Tone>& to);
    static void drum_tones(const Chip& chip, std::vector<Tone>& to);
};

// The parts of a Game Boy, from its registers $FF10-$FF3F and what they are up to
Tone game_boy_tone(const std::uint8_t* registers, int channel, float volume);

} // namespace recca

#endif // RECCA_AUDIO_CHIP_WATCH_HPP
