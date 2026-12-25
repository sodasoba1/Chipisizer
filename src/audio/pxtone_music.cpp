#include "audio/pxtone_music.hpp"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wpedantic"
#endif
#include "third_party/pxtone/pxtnService.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace recca {
namespace {

class PxtonePlayer final : public MusicStream {
public:
    bool open(std::vector<std::uint8_t> file, bool loop) {
        constexpr int kRate = 48000;
        file_ = std::move(file);
        pxtnDescriptor source;
        if (file_.empty() || service_.init() != pxtnOK || !service_.set_destination_quality(2, kRate)
            || !source.set_memory_r(file_.data(), static_cast<int>(file_.size())) || service_.read(&source) != pxtnOK
            || service_.tones_ready() != pxtnOK) {
            return false;
        }
        loop_ = loop;
        return begin(0);
    }

    double length() const override { return service_.moo_get_total_sample() / 48000.0; }
    bool can_seek() const override { return length() > 0.0; }
    double seek(double seconds) override {
        const double to = std::clamp(seconds, 0.0, std::max(length() - 0.1, 0.0));
        over_ = !begin(static_cast<std::int32_t>(to * 48000.0));
        return over_ ? -1.0 : to;
    }

    bool render(float* samples, std::size_t frames) override {
        constexpr float kLevel = 0.6f / 32768.0f;
        for (std::size_t left = 2u * frames; left > 0u;) {
            const std::size_t count = std::min(left, buffer_.size());
            // At the end it fills up with silence and says so the next time.
            if (over_ || !service_.Moo(buffer_.data(), static_cast<std::int32_t>(count * sizeof(std::int16_t)))) {
                over_ = true;
                std::fill(samples, samples + left, 0.0f);
                return false;
            }
            for (std::size_t i = 0; i < count; ++i) {
                samples[i] = kLevel * static_cast<float>(buffer_[i]);
            }
            samples += count;
            left -= count;
        }
        over_ = service_.moo_is_end_vomit();
        return !over_;
    }

private:
    bool begin(std::int32_t sample) {
        pxtnVOMITPREPARATION start{};
        start.flags = loop_ ? pxtnVOMITPREPFLAG_loop : 0;
        start.start_pos_sample = sample;
        start.master_volume = 0.8f;
        return service_.moo_preparation(&start);
    }

    bool loop_ = false;
    std::vector<std::uint8_t> file_;
    pxtnService service_;
    std::array<std::int16_t, 2048> buffer_{};
    bool over_ = false;
};

} // namespace

std::unique_ptr<MusicStream> open_pxtone(std::vector<std::uint8_t> file, bool loop) {
    auto player = std::make_unique<PxtonePlayer>();
    return player->open(std::move(file), loop) ? std::move(player) : nullptr;
}

} // namespace recca
