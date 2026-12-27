#include "audio/loop_finder.hpp"

#include <algorithm>
#include <cmath>
#include <complex>

namespace recca {
namespace {

constexpr float kTurn = 6.28318531f;
constexpr double kPerSecond = 20.0;
constexpr std::size_t kShortest = 40; // notes: a round of two seconds
constexpr std::size_t kSure = 1000;   // a round has to go on for so many at least
constexpr std::size_t kVerySure = 1500; // and one of a few bars, which can be a part of the music, for these
constexpr std::size_t kFewBars = 300;
constexpr std::size_t kMore = 160;    // a long one for so many more than a round
constexpr int kLoud = 100;            // the length of a note, as a list of numbers
constexpr int kAlike = 90 * kLoud * kLoud / 100;
constexpr int kNearly = 70 * kLoud * kLoud / 100;
constexpr int kStrikesOut = 24;

// The half length is enough, because the input is real.
void transform(std::vector<std::complex<float>>& data, const std::vector<std::complex<float>>& turns) {
    const std::size_t size = data.size();
    for (std::size_t i = 1, j = 0; i < size; ++i) {
        std::size_t bit = size >> 1u;
        for (; (j & bit) != 0u; bit >>= 1u) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(data[i], data[j]);
        }
    }
    for (std::size_t length = 2; length <= size; length *= 2u) {
        const std::size_t half = length / 2u;
        const std::size_t stride = size / length;
        for (std::size_t start = 0; start < size; start += length) {
            for (std::size_t i = 0; i < half; ++i) {
                const std::complex<float> turn = turns[i * stride];
                const std::complex<float> b = data[start + i + half];
                const std::complex<float> moved{b.real() * turn.real() - b.imag() * turn.imag(), b.real() * turn.imag() + b.imag() * turn.real()};
                data[start + i + half] = data[start + i] - moved;
                data[start + i] += moved;
            }
        }
    }
}

constexpr std::size_t kPiece = 2048;
constexpr std::size_t kTonesOf = 64;
constexpr std::size_t kHalf = kPiece / 2u;

struct Tables {
    std::vector<float> window = std::vector<float>(kPiece);
    std::vector<std::complex<float>> turns = std::vector<std::complex<float>>(kHalf / 2u);
    std::vector<std::complex<float>> last = std::vector<std::complex<float>>(kHalf);
    std::array<std::size_t, kTonesOf + 1u> edges{};
    Tables() {
        for (std::size_t i = 0; i < kPiece; ++i) {
            window[i] = 0.5f - 0.5f * std::cos(kTurn * static_cast<float>(i) / kPiece);
        }
        for (std::size_t i = 0; i < turns.size(); ++i) {
            turns[i] = std::polar(1.0f, -kTurn * static_cast<float>(i) / kHalf);
        }
        for (std::size_t i = 0; i < kHalf; ++i) {
            last[i] = std::polar(1.0f, -kTurn * static_cast<float>(i) / kPiece);
        }
        // From 60 Hz to 5 kHz, half tones where the pieces are long enough for them
        std::size_t before = 9;
        for (std::size_t tone = 0; tone <= kTonesOf; ++tone) {
            const float hertz = 60.0f * std::pow(5000.0f / 60.0f, static_cast<float>(tone) / kTonesOf);
            before = std::max(before + 1u, static_cast<std::size_t>(hertz * kPiece / 12000.0f));
            edges[tone] = std::min(before, kHalf - 1u);
        }
    }
};

const Tables& all_tables() {
    static const Tables tables;
    return tables;
}

} // namespace

// Everything that takes time or memory happens here and not while the music plays.
LoopFinder::LoopFinder() {
    static_assert(kSize == kPiece && kTones == kTonesOf);
    (void)all_tables();
    notes_.reserve(kMost);
    same_.reserve(kMost + 1u);
    strikes_.reserve(kMost + 1u);
}

void LoopFinder::begin() {
    piece_ = {};
    piece_at_ = fresh_ = 0;
    sum_ = {};
    summed_ = 0;
    notes_.clear();
    same_.clear();
    strikes_.clear();
    round_ = 0.0;
}

bool LoopFinder::listen(const float* samples, std::size_t frames) {
    for (std::size_t i = 0; i < frames; ++i) {
        sum_[0] += samples[2u * i] + samples[2u * i + 1u];
        if (++summed_ < 4) {
            continue;
        }
        // Two averages after each other keep most of what is above 6 kHz out.
        const float now = 0.125f * sum_[0];
        piece_[piece_at_] = 0.5f * (now + sum_[1]);
        sum_ = {0.0f, now};
        summed_ = 0;
        piece_at_ = (piece_at_ + 1u) % kSize;
        if (++fresh_ >= kHop) {
            fresh_ = 0;
            take_note();
        }
    }
    return found();
}

void LoopFinder::take_note() {
    const Tables& tables = all_tables();
    std::array<float, kTones> strong{};
    {
        std::vector<std::complex<float>>& data = work_;
        data.resize(kHalf);
        for (std::size_t i = 0; i < kHalf; ++i) {
            data[i] = {piece_[(piece_at_ + 2u * i) % kSize] * tables.window[2u * i],
                       piece_[(piece_at_ + 2u * i + 1u) % kSize] * tables.window[2u * i + 1u]};
        }
        transform(data, tables.turns);
        for (std::size_t tone = 0; tone < kTones; ++tone) {
            float power = 0.0f;
            for (std::size_t bin = tables.edges[tone]; bin < tables.edges[tone + 1u]; ++bin) {
                const std::complex<float> a = data[bin];
                const std::complex<float> b = std::conj(data[kHalf - bin]);
                const std::complex<float> value = 0.5f * (a + b) + std::complex<float>(0.0f, -0.5f) * (a - b) * tables.last[bin];
                power += std::norm(value);
            }
            strong[tone] = std::sqrt(std::sqrt(power)); // so that quiet tones count, too
        }
    }
    float length = 0.0f;
    for (const float each : strong) {
        length += each * each;
    }
    length = std::sqrt(length);
    Note note{};
    if (length > 0.5f) { // silence stays 0
        for (std::size_t tone = 0; tone < kTones; ++tone) {
            note[tone] = static_cast<std::int8_t>(std::lround(kLoud * strong[tone] / length));
        }
    }
    if (notes_.size() >= kMost) {
        return;
    }
    const bool silent = length <= 0.5f;
    round_ = 0.0;
    const std::size_t count = notes_.size();
    for (std::size_t back = kShortest; back <= count; ++back) {
        const Note& old = notes_[count - back];
        int alike = 0;
        for (std::size_t tone = 0; tone < kTones; ++tone) {
            alike += static_cast<int>(note[tone]) * static_cast<int>(old[tone]);
        }
        if (silent) { // the same as another silence
            alike = std::all_of(old.begin(), old.end(), [](std::int8_t each) { return each == 0; }) ? kLoud * kLoud : 0;
        }
        std::uint16_t& same = same_[back];
        std::uint8_t& strikes = strikes_[back];
        // Noise and free oscillators never sound exactly the same, so a few differences are fine.
        const int worse = alike >= kAlike ? -1 : alike >= kNearly ? 3 : 9;
        strikes = static_cast<std::uint8_t>(std::clamp(strikes + worse, 0, kStrikesOut));
        same = strikes >= kStrikesOut ? std::uint16_t{0} : static_cast<std::uint16_t>(same + 1u);
        if (round_ == 0.0 && same >= std::max(back + kMore, back < kFewBars ? kVerySure : kSure)) {
            round_ = static_cast<double>(back) / kPerSecond;
        }
    }
    notes_.push_back(note);
    same_.resize(notes_.size() + 1u, 0u);
    strikes_.resize(notes_.size() + 1u, 0u);
}

} // namespace recca
