#ifndef RECCA_PLATFORM_SOUND_PICTURE_HPP
#define RECCA_PLATFORM_SOUND_PICTURE_HPP

#include <array>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace recca::platform {

// What the sound that can be heard right now looks like: how loud each part of the range
// from low to high is.  For one thread at a time.
class SoundPicture {
public:
    static constexpr std::size_t kBands = 56; // the same distance in pitch between any two
    static constexpr float kLowest = 32.0f;   // Hz
    static constexpr float kHighest = 16000.0f;
    static constexpr float kQuietest = -72.0f; // dB below a sine wave of full height
    static constexpr float kLoudest = -12.0f;

    struct Band {
        float level = 0.0f; // 0..1 from kQuietest to kLoudest
        float peak = 0.0f;  // the highest one lately
    };

    SoundPicture();

    // The next stereo samples that go to the output, at 48 kHz.
    void add(const std::vector<float>& stereo);
    // behind: how many of the frames are not heard yet.  elapsed: seconds since the last
    // look, for bars that fall slowly.
    void look(std::size_t behind, float elapsed);
    const std::array<Band, kBands>& bands() const { return bands_; }
    // What is heard now, mono; the middle one is the moment itself.
    const std::vector<float>& samples() const { return samples_; }
    // What was heard lately, from the oldest column on: how loud each band was, 0..255
    static constexpr std::size_t kColumns = 96;
    static constexpr float kColumnTime = 0.05f; // seconds
    using Column = std::array<std::uint8_t, kBands>;
    const Column& column(std::size_t place) const { return columns_[(column_at_ + place) % kColumns]; }
    // The frequency in the middle of a band.
    static float frequency(float band);

private:
    static constexpr std::size_t kRing = 16384;
    static constexpr std::size_t kLong = 4096;  // for low notes
    static constexpr std::size_t kShort = 1024; // for high ones, which change quickly

    std::vector<float> ring_; // mono
    std::uint64_t written_ = 0;
    std::vector<float> samples_;
    std::vector<float> long_levels_; // in dB, one for each step of the frequency
    std::vector<float> short_levels_;
    std::array<Band, kBands> bands_{};
    std::array<Column, kColumns> columns_{};
    std::size_t column_at_ = 0; // the oldest one
    Column loudest_{};          // since the last one
    float column_since_ = 0.0f;
    std::vector<std::complex<float>> work_;

    void measure(const float* samples, std::size_t count, std::vector<float>& levels);
};

} // namespace recca::platform

#endif // RECCA_PLATFORM_SOUND_PICTURE_HPP
