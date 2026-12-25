#include "audio/retro_music.hpp"

extern "C" {
#include "third_party/hively/hvl_replay.h"
}
#include "third_party/stsound/StSoundLibrary.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <vector>

namespace recca {
namespace {

class HivelyPlayer final : public MusicStream {
public:
    explicit HivelyPlayer(hvl_tune* tune) : tune_(tune) {}
    ~HivelyPlayer() override { hvl_FreeTune(tune_); }
    HivelyPlayer(const HivelyPlayer&) = delete;
    HivelyPlayer& operator=(const HivelyPlayer&) = delete;

    bool render(float* samples, std::size_t frames) override {
        constexpr float kLevel = 0.6f / 32768.0f;
        for (std::size_t i = 0; i < frames; ++i) {
            if (at_ == kFrame) { // the next fiftieth of a second
                hvl_DecodeFrame(tune_, reinterpret_cast<int8*>(buffer_.data()), reinterpret_cast<int8*>(buffer_.data() + 1), 4);
                at_ = 0;
            }
            samples[2u * i] = kLevel * static_cast<float>(buffer_[2u * at_]);
            samples[2u * i + 1u] = kLevel * static_cast<float>(buffer_[2u * at_ + 1u]);
            ++at_;
        }
        return true;
    }

private:
    static constexpr std::size_t kFrame = 48000u / 50u;
    hvl_tune* tune_;
    std::array<std::int16_t, 2u * kFrame> buffer_{};
    std::size_t at_ = kFrame;
};

class YmPlayer final : public MusicStream {
public:
    YmPlayer() : music_(ymMusicCreateWithRate(48000)) {}
    ~YmPlayer() override { ymMusicDestroy(music_); }
    YmPlayer(const YmPlayer&) = delete;
    YmPlayer& operator=(const YmPlayer&) = delete;

    bool open(std::vector<std::uint8_t> file, bool loop) {
        if (ymMusicLoadMemory(music_, file.data(), static_cast<ymu32>(file.size())) == YMFALSE) {
            return false;
        }
        ymMusicSetLoopMode(music_, loop ? YMTRUE : YMFALSE);
        ymMusicPlay(music_);
        ymMusicInfo_t about{};
        ymMusicGetInfo(music_, &about);
        length_ = std::max<yms32>(about.musicTimeInMs, 0) / 1000.0;
        return true;
    }
    double length() const override { return length_; }
    bool can_seek() const override { return length_ > 0.0 && ymMusicIsSeekable(music_) != YMFALSE; }
    double seek(double seconds) override {
        if (!can_seek()) {
            return -1.0;
        }
        const double to = std::clamp(seconds, 0.0, length_);
        ymMusicSeek(music_, static_cast<ymu32>(to * 1000.0));
        return to;
    }
    bool render(float* samples, std::size_t frames) override {
        constexpr float kLevel = 0.5f / 32768.0f;
        for (std::size_t done = 0; done < frames;) {
            const std::size_t count = std::min(frames - done, buffer_.size());
            (void)ymMusicCompute(music_, buffer_.data(), static_cast<ymint>(count));
            for (std::size_t i = 0; i < count; ++i) {
                const float x = static_cast<float>(buffer_[i]);
                steady_ += 0.001f * (x - steady_);
                samples[2u * (done + i)] = samples[2u * (done + i) + 1u] = kLevel * (x - steady_);
            }
            done += count;
        }
        return ymMusicIsOver(music_) == YMFALSE;
    }

private:
    YMMUSIC* music_;
    std::array<ymsample, 1024> buffer_{};
    double length_ = 0.0;
    float steady_ = 0.0f;
};

hvl_tune* load_hively(const std::vector<std::uint8_t>& file) {
    static const bool kReady = [] {
        hvl_InitReplayer(); // calculates its waves
        return true;
    }();
    // The loader believes everything that the file says.  So look at that first, and let it find
    // zeros behind the end.
    if (!kReady || file.size() < 32u || file.size() > (4u << 20u)) {
        return nullptr;
    }
    const bool hvl = file[0] == 'H';
    const int positions = (file[6] & 15) << 8 | file[7];
    if (positions < 1 || positions > 1000 || file[10] < 1u || file[10] > 64u || file[12] > 64u
        || (hvl && ((file[8] >> 2u) + 4 > MAX_CHANNELS || file[15] > 4u))) {
        return nullptr;
    }
    std::vector<std::uint8_t> padded(file.size() + (1u << 20u));
    std::copy(file.begin(), file.end(), padded.begin());
    hvl_tune* const tune = hvl_ParseTune(padded.data(), static_cast<uint32>(file.size()), 48000, 2);
    if (tune == nullptr) {
        return nullptr;
    }
    for (int i = 0; i < tune->ht_SubsongNr; ++i) {
        tune->ht_Subsongs[i] = tune->ht_Subsongs[i] < tune->ht_PositionNr ? tune->ht_Subsongs[i] : uint16{0};
    }
    for (auto& track : tune->ht_Tracks) {
        for (hvl_step& step : track) {
            step.stp_Instrument = step.stp_Instrument <= tune->ht_InstrumentNr ? step.stp_Instrument : uint8{0};
            step.stp_Note = std::min<uint8>(step.stp_Note, 60);
        }
    }
    for (int i = 1; i <= tune->ht_InstrumentNr; ++i) {
        hvl_instrument& instrument = tune->ht_Instruments[i];
        instrument.ins_WaveLength = std::min<uint8>(instrument.ins_WaveLength, 5);
        for (int e = 0; e < instrument.ins_PList.pls_Length; ++e) {
            hvl_plsentry& entry = instrument.ins_PList.pls_Entries[e];
            entry.ple_Waveform = std::min<uint8>(entry.ple_Waveform, 4);
            entry.ple_Note = std::min<uint8>(entry.ple_Note, 60);
        }
    }
    return tune;
}

} // namespace

int hively_songs(const std::vector<std::uint8_t>& file) {
    // Byte 13 is the number of songs besides the first.
    return file.size() > 16u ? 1 + file[13] : 1;
}

std::unique_ptr<MusicStream> open_hively(const std::vector<std::uint8_t>& file, int song) {
    hvl_tune* const tune = load_hively(file);
    if (tune == nullptr) {
        return nullptr;
    }
    auto player = std::make_unique<HivelyPlayer>(tune);
    if (hvl_InitSubsong(tune, static_cast<uint32>(std::max(song, 1) - 1)) == 0) {
        return nullptr;
    }
    return player;
}

std::unique_ptr<MusicStream> open_ym(const std::vector<std::uint8_t>& file, bool loop) {
    auto player = std::make_unique<YmPlayer>();
    return player->open(file, loop) ? std::move(player) : nullptr;
}

} // namespace recca
