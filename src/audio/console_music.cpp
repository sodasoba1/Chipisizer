#include "audio/console_music.hpp"

#include "audio/apu.hpp"
#include "audio/chip_watch.hpp"
#include "audio/vgm.hpp"
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wpedantic"
#endif
#ifndef BLARGG_LITTLE_ENDIAN // as when the rest of it is built
#define BLARGG_LITTLE_ENDIAN 1
#endif
#include "third_party/gme/Ay_Emu.h"
#include "third_party/gme/Gbs_Emu.h"
#include "third_party/gme/Hes_Emu.h"
#include "third_party/gme/Kss_Emu.h"
#include "third_party/gme/gme.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#include "video/picture_file.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string>

namespace recca {
namespace {

// A .vgz is a .vgm in the format of gzip.
bool unzip(std::vector<std::uint8_t>& file) {
    if (file.size() < 18u || file[0] != 0x1Fu || file[1] != 0x8Bu) {
        return true;
    }
    const unsigned flags = file[3];
    std::size_t at = 10;
    if ((flags & 4u) != 0u) {
        at += 2u + file[10] + 256u * file[11];
    }
    for (const unsigned text : {8u, 16u}) { // the name and a note
        if ((flags & text) != 0u) {
            while (at < file.size() && file[at] != 0u) {
                ++at;
            }
            ++at;
        }
    }
    at += (flags & 2u) != 0u ? 2u : 0u;
    if (at + 8u >= file.size()) {
        return false;
    }
    constexpr std::size_t kMost = 16u << 20u;
    std::string out;
    if (!inflate({file.begin() + static_cast<std::ptrdiff_t>(at), file.end() - 8}, out, kMost)) {
        return false;
    }
    file.assign(out.begin(), out.end());
    return true;
}

class ConsolePlayer final : public MusicStream {
public:
    explicit ConsolePlayer(Music_Emu* emulator) : emulator_(emulator) {
        // The plain chip: what a console adds is up to SoundStage.
        gme_equalizer_t flat{};
        flat.treble = 0.0;
        flat.bass = 16.0;
        gme_set_equalizer(emulator_, &flat);
        gme_enable_accuracy(emulator_, 0); // a Super NES's low-pass
    }
    ~ConsolePlayer() override { gme_delete(emulator_); }

    bool render(float* samples, std::size_t frames) override {
        constexpr float kLevel = 0.55f / 32768.0f;
        std::size_t left = 2u * frames;
        while (left > 0u) {
            const std::size_t count = std::min(left, buffer_.size());
            if (over_ || gme_play(emulator_, static_cast<int>(count), buffer_.data()) != nullptr) {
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
        over_ = gme_track_ended(emulator_) != 0;
        return !over_;
    }

    // What the file or its tags say about a song
    void read_length(int song) {
        gme_info_t* about = nullptr;
        if (gme_track_info(emulator_, &about, song) != nullptr || about == nullptr) {
            return;
        }
        const int all = about->length > 0 ? about->length
            : about->loop_length > 0 ? std::max(about->intro_length, 0) + 2 * about->loop_length : 0;
        full_length_ = all / 1000.0;
        gme_free_info(about);
    }
    double full_length() const override { return full_length_; }

    void set_channel_options(const ChannelOptions& options) override {
        if (options == options_ && set_) {
            return;
        }
        set_ = true;
        options_ = options;
        gme_mute_voices(emulator_, static_cast<int>(options.muted));
        // Only those that are in the middle by themselves listen to this.
        gme_set_stereo_depth(emulator_, options.stereo == StereoMix::kOff ? 0.0 : options.stereo == StereoMix::kSoft ? 0.3 : 0.75);
    }

    bool tones(std::vector<Tone>& to) const override {
        to.clear();
        const gme_type_t type = gme_type(emulator_);
        if (type == gme_gbs_type) {
            const Gb_Apu& chip = static_cast<const Gbs_Emu*>(emulator_)->watch();
            for (int channel = 0; channel < 4; ++channel) {
                const Gb_Osc& one = chip.watch(channel);
                to.push_back(game_boy_tone(chip.watch_regs(), channel,
                                           one.enabled == 0 ? 0.0f : channel == 2 ? 1.0f : static_cast<float>(one.volume) / 15.0f));
            }
        } else if (type == gme_ay_type) {
            const auto* const ay = static_cast<const Ay_Emu*>(emulator_);
            for (unsigned channel = 0; channel < 3u; ++channel) {
                to.push_back(ay_tone(ay->watch().watch_regs(), channel, static_cast<double>(ay->watch_clock()) / 32.0));
            }
        } else if (type == gme_kss_type) {
            const auto* const kss = static_cast<const Kss_Emu*>(emulator_);
            constexpr double kClock = 3579545.0;
            for (unsigned channel = 0; channel < 3u; ++channel) {
                to.push_back(ay_tone(kss->watch_ay().watch_regs(), channel, kClock / 32.0));
            }
            const unsigned char* const scc = kss->watch_scc().watch_regs();
            for (std::size_t channel = 0; channel < 5u; ++channel) {
                Tone tone;
                tone.kind = Tone::Kind::kWave;
                tone.chip = Tone::Chip::kScc;
                const unsigned pitch = scc[0x80u + 2u * channel] | (scc[0x81u + 2u * channel] & 15u) << 8u;
                tone.hertz = kClock / (32.0 * (pitch + 1.0));
                tone.volume = (scc[0x8F] >> channel & 1u) != 0u && pitch > 8u ? static_cast<float>(scc[0x8Au + channel] & 15u) / 15.0f : 0.0f;
                std::array<std::uint8_t, 32> steps{};
                for (std::size_t i = 0; i < steps.size(); ++i) {
                    steps[i] = static_cast<std::uint8_t>(scc[32u * std::min<std::size_t>(channel, 3u) + i] ^ 0x80u);
                }
                set_wave(tone, steps.data(), steps.size());
                to.push_back(tone);
            }
        } else if (type == gme_hes_type) {
            const Hes_Apu& chip = static_cast<const Hes_Emu*>(emulator_)->watch();
            for (int channel = 0; channel < Hes_Apu::osc_count; ++channel) {
                const Hes_Osc& one = chip.watch(channel);
                Tone tone;
                tone.kind = Tone::Kind::kWave;
                tone.chip = Tone::Chip::kPcEngine;
                tone.hertz = 7159091.0 / (64.0 * std::max(one.period, 1));
                const bool sounds = (one.control & 0xC0) == 0x80 && (one.control & 31) != 0 && one.balance != 0;
                tone.volume = sounds ? static_cast<float>(std::pow(10.0, -1.5 * (31 - (one.control & 31)) / 20.0)) : 0.0f;
                const int side = (one.balance & 15) - (one.balance >> 4);
                tone.pan = static_cast<std::int8_t>(std::clamp(6 * side, -50, 50));
                if (channel >= 4 && (one.noise & 0x80) != 0) {
                    tone.kind = Tone::Kind::kNoise;
                    tone.hertz = 7159091.0 / (64.0 * (32 - (one.noise & 31)));
                } else {
                    set_wave(tone, one.wave, sizeof(one.wave));
                }
                to.push_back(tone);
            }
        } else {
            return false;
        }
        return true;
    }

private:
    double full_length_ = 0.0;
    ChannelOptions options_;
    bool set_ = false;
    Music_Emu* emulator_;
    std::array<short, 2048> buffer_{};
    bool over_ = false;
};

} // namespace

std::unique_ptr<MusicStream> open_console_music(std::vector<std::uint8_t> file, int& songs, int (*pick)(int songs, int first, int wanted),
                                                int wanted) {
    Music_Emu* emulator = nullptr;
    if (!unzip(file)) {
        return nullptr;
    }
    if (is_vgm(file)) {
        songs = 1;
        return open_vgm(std::move(file));
    }
    if (gme_open_data(file.data(), static_cast<long>(file.size()), &emulator, 48000) != nullptr || emulator == nullptr) {
        return nullptr;
    }
    auto player = std::make_unique<ConsolePlayer>(emulator);
    songs = std::max(gme_track_count(emulator), 1);
    const int song = std::clamp(pick(songs, 1, wanted), 1, songs) - 1;
    if (gme_start_track(emulator, song) != nullptr) {
        return nullptr;
    }
    player->read_length(song);
    return player;
}

} // namespace recca
