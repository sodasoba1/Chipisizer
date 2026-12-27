#ifndef RECCA_AUDIO_LOOP_FINDER_HPP
#define RECCA_AUDIO_LOOP_FINDER_HPP

#include <array>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace recca {

// Hears when music that never ends has said everything: when it plays the same again that it
// played some time ago, for longer than one round of it.  Twenty times a second it notes how
// strong each half tone is, and compares that with all the notes from before.
class LoopFinder {
public:
    LoopFinder();
    void begin(); // new music, or another place in it
    // Stereo, 48 kHz.  True as long as the music only repeats itself.
    bool listen(const float* samples, std::size_t frames);
    bool found() const { return round_ > 0.0; }
    double round() const { return round_; } // seconds; 0 until it is found

private:
    static constexpr std::size_t kSize = 2048; // of a piece at 12 kHz
    static constexpr std::size_t kHop = 600;   // 1/20 second of it
    static constexpr std::size_t kTones = 64;
    static constexpr std::size_t kMost = 12000; // notes: ten minutes
    using Note = std::array<std::int8_t, kTones>;

    std::array<float, kSize> piece_{}; // goes around
    std::size_t piece_at_ = 0;
    std::size_t fresh_ = 0;   // of it since the last note
    std::array<float, 2> sum_{}; // of the frames that become one, and of a second round of that
    int summed_ = 0;
    std::vector<Note> notes_;
    std::vector<std::uint16_t> same_; // for each distance back: how long it has been the same
    std::vector<std::uint8_t> strikes_; // and how much was different lately
    std::vector<std::complex<float>> work_;
    double round_ = 0.0;

    void take_note();
};

} // namespace recca

#endif // RECCA_AUDIO_LOOP_FINDER_HPP
