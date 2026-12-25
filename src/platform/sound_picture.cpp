#include "platform/sound_picture.hpp"

#include <algorithm>
#include <cmath>
#include <complex>

namespace recca::platform {
namespace {

constexpr float kRate = 48000.0f;
constexpr float kPi = 3.14159265358979f;
constexpr float kSilence = -120.0f;

// In place; the number of values is a power of two.
void transform(std::vector<std::complex<float>>& values) {
    const std::size_t count = values.size();
    for (std::size_t i = 1, j = 0; i < count; ++i) {
        std::size_t bit = count >> 1u;
        for (; (j & bit) != 0u; bit >>= 1u) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(values[i], values[j]);
        }
    }
    for (std::size_t size = 2; size <= count; size *= 2u) {
        const float angle = -2.0f * kPi / static_cast<float>(size);
        const std::complex<float> turn(std::cos(angle), std::sin(angle));
        for (std::size_t start = 0; start < count; start += size) {
            std::complex<float> factor(1.0f, 0.0f);
            for (std::size_t i = start; i < start + size / 2u; ++i) {
                const std::complex<float> a = values[i];
                const std::complex<float> b = values[i + size / 2u];
                const std::complex<float> turned(b.real() * factor.real() - b.imag() * factor.imag(),
                                                 b.real() * factor.imag() + b.imag() * factor.real());
                values[i] = a + turned;
                values[i + size / 2u] = a - turned;
                factor = {factor.real() * turn.real() - factor.imag() * turn.imag(),
                          factor.real() * turn.imag() + factor.imag() * turn.real()};
            }
        }
    }
}

// The loudest step from one frequency to another, or what lies between two steps.
float loudest(const std::vector<float>& levels, std::size_t count, float from, float to) {
    const float step = kRate / static_cast<float>(count);
    const auto first = static_cast<std::size_t>(std::ceil(from / step));
    const auto last = std::min(static_cast<std::size_t>(to / step), levels.size() - 1u);
    if (first <= last) {
        return *std::max_element(levels.begin() + static_cast<std::ptrdiff_t>(first),
                                 levels.begin() + static_cast<std::ptrdiff_t>(last) + 1);
    }
    const float at = 0.5f * (from + to) / step;
    const auto below = std::min(static_cast<std::size_t>(at), levels.size() - 2u);
    const float part = at - static_cast<float>(below);
    return levels[below] + part * (levels[below + 1u] - levels[below]);
}

} // namespace

SoundPicture::SoundPicture() : ring_(kRing, 0.0f), samples_(kLong, 0.0f) {}

void SoundPicture::add(const std::vector<float>& stereo) {
    for (std::size_t i = 0; i + 1u < stereo.size(); i += 2u) {
        ring_[static_cast<std::size_t>(written_++ % kRing)] = 0.5f * (stereo[i] + stereo[i + 1u]);
    }
}

float SoundPicture::frequency(float band) {
    return kLowest * std::pow(kHighest / kLowest, (band + 0.5f) / static_cast<float>(kBands));
}

void SoundPicture::measure(const float* samples, std::size_t count, std::vector<float>& levels) {
    std::vector<std::complex<float>> values(count);
    for (std::size_t i = 0; i < count; ++i) { // fades in and out, against false tones
        const float window =
            0.5f - 0.5f * std::cos(2.0f * kPi * static_cast<float>(i) / static_cast<float>(count));
        values[i] = {samples[i] * window, 0.0f};
    }
    transform(values);
    levels.resize(count / 2u);
    for (std::size_t i = 0; i < levels.size(); ++i) {
        const float height = std::abs(values[i]) * 4.0f / static_cast<float>(count);
        levels[i] = height > 1e-6f ? 20.0f * std::log10(height) : kSilence;
    }
}

void SoundPicture::look(std::size_t behind, float elapsed) {
    // The middle of the samples is what is heard now, as far as there are any after it.
    const std::uint64_t later = std::min<std::uint64_t>(behind, kRing - kLong);
    const std::uint64_t heard = written_ > later ? written_ - later : 0u;
    const std::uint64_t end = std::min(written_, heard + kLong / 2u);
    for (std::size_t i = 0; i < kLong; ++i) {
        const std::uint64_t back = kLong - i;
        samples_[i] = end >= back ? ring_[static_cast<std::size_t>((end - back) % kRing)] : 0.0f;
    }
    measure(samples_.data(), kLong, long_levels_);
    measure(samples_.data() + (kLong - kShort) / 2u, kShort, short_levels_);
    constexpr float kFall = 2.4f; // of the whole height in a second
    constexpr float kPeakFall = 0.35f;
    constexpr float kBetween = 500.0f; // Hz, where the short ones are fine enough
    for (std::size_t i = 0; i < kBands; ++i) {
        const float from = frequency(static_cast<float>(i) - 0.5f);
        const float to = frequency(static_cast<float>(i) + 0.5f);
        const float level = from < kBetween ? loudest(long_levels_, kLong, from, to)
                                            : loudest(short_levels_, kShort, from, to);
        const float now = std::clamp((level - kQuietest) / (kLoudest - kQuietest), 0.0f, 1.0f);
        Band& band = bands_[i];
        band.level = std::max(now, band.level - kFall * elapsed);
        band.peak = std::max(band.level, band.peak - kPeakFall * elapsed);
    }
}

} // namespace recca::platform
