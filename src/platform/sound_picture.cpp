#include "platform/sound_picture.hpp"

#include <algorithm>
#include <cmath>
#include <complex>

namespace recca::platform {
namespace {

constexpr float kRate = 48000.0f;
constexpr float kPi = 3.14159265358979f;
constexpr float kSilence = -120.0f;

// The turns of a circle in as many steps as the longest piece has
constexpr std::size_t kMostSteps = 4096;
const std::vector<std::complex<float>>& turns() {
    static const std::vector<std::complex<float>> all = [] {
        std::vector<std::complex<float>> made(kMostSteps);
        for (std::size_t i = 0; i < kMostSteps; ++i) {
            made[i] = std::polar(1.0f, -2.0f * kPi * static_cast<float>(i) / static_cast<float>(kMostSteps));
        }
        return made;
    }();
    return all;
}

std::complex<float> times(const std::complex<float>& a, const std::complex<float>& b) {
    return {a.real() * b.real() - a.imag() * b.imag(), a.real() * b.imag() + a.imag() * b.real()};
}

// In place; the number of values is a power of two.
void transform(std::vector<std::complex<float>>& values) {
    const std::size_t count = values.size();
    const auto& all = turns();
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
        const std::size_t half = size / 2u;
        const std::size_t stride = kMostSteps / size;
        for (std::size_t start = 0; start < count; start += size) {
            for (std::size_t i = 0; i < half; ++i) {
                const std::complex<float> a = values[start + i];
                const std::complex<float> turned = times(values[start + i + half], all[i * stride]);
                values[start + i] = a + turned;
                values[start + i + half] = a - turned;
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

SoundPicture::SoundPicture() : ring_(kRing, 0.0f), samples_(kLong, 0.0f) {
    static_assert(kLong <= kMostSteps);
    (void)turns();
}

void SoundPicture::add(const std::vector<float>& stereo) {
    for (std::size_t i = 0; i + 1u < stereo.size(); i += 2u) {
        ring_[static_cast<std::size_t>(written_++ % kRing)] = 0.5f * (stereo[i] + stereo[i + 1u]);
    }
}

float SoundPicture::frequency(float band) {
    return kLowest * std::pow(kHighest / kLowest, (band + 0.5f) / static_cast<float>(kBands));
}

void SoundPicture::measure(const float* samples, std::size_t count, std::vector<float>& levels) {
    // Two samples in each value: real ones need only half of the work.
    const std::size_t half = count / 2u;
    const std::size_t stride = kMostSteps / count;
    const auto& all = turns();
    std::vector<std::complex<float>>& values = work_;
    values.resize(half);
    const auto faded = [&](std::size_t i) { return samples[i] * (0.5f - 0.5f * all[i * stride].real()); }; // against false tones
    for (std::size_t i = 0; i < half; ++i) {
        values[i] = {faded(2u * i), faded(2u * i + 1u)};
    }
    transform(values);
    levels.resize(half);
    const float scale = 4.0f / static_cast<float>(count);
    for (std::size_t i = 0; i < half; ++i) {
        const std::complex<float> a = values[i];
        const std::complex<float> b = std::conj(values[(half - i) % half]);
        const std::complex<float> odd = times(std::complex<float>(0.0f, -0.5f), a - b);
        const float power = std::norm(0.5f * (a + b) + times(odd, all[i * stride])) * scale * scale;
        levels[i] = power > 1e-12f ? 10.0f * std::log10(power) : kSilence;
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
        loudest_[i] = std::max(loudest_[i], static_cast<std::uint8_t>(255.0f * now));
    }
    column_since_ += elapsed;
    if (column_since_ >= kColumnTime) {
        column_since_ = std::min(column_since_ - kColumnTime, kColumnTime);
        columns_[column_at_] = loudest_;
        column_at_ = (column_at_ + 1u) % kColumns;
        loudest_ = {};
    }
}

} // namespace recca::platform
