#ifndef RECCA_AUDIO_BYTEBEAT_HPP
#define RECCA_AUDIO_BYTEBEAT_HPP

#include "audio/formula.hpp"
#include "audio/music_stream.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace recca {

// What the value of a formula means.  Saved by number.
enum class BeatMode {
    kByte,   // 0..255, and larger ones start again at 0
    kSigned, // -128..127
    kFloat,  // -1..1
    // Of the composer EnBeat
    kBit,      // only the last bit
    k2048,     // 0..2047
    kLog,      // 32 times the logarithm
    kLogHack,  // the same, and negative ones go down
    kLogHack2, // from the middle up and down
    kCount
};
constexpr int kBeatRates[] = {4000, 8000, 11025, 16000, 22050, 32000, 44100, 48000};

// How the values become the sound of the output, which has other steps.
enum class BeatSound {
    kClean, // sharp edges without the wrong notes that a plain copy adds
    kRaw,   // a plain copy of the nearest value, as in a browser
    kSoft,  // clean, and duller, as from a small speaker
    kCount
};
const char* beat_sound_name(BeatSound sound);

struct BeatSettings {
    int rate = 8000; // samples in a second
    BeatMode mode = BeatMode::kByte;
};
const char* beat_mode_name(BeatMode mode);

// A formula as it is in a file: with notes around it, or as a link to a page that has it.
struct BeatFile {
    std::string code;
    BeatSettings settings; // written there, or a guess from the code and what it does
};
// Whether there is a link to a formula in a text: of dollchan.net, EnBeat or html5bytebeat, or
// of the Glitch Machine.
bool has_beat_link(const std::string& text);
// False if there is no formula in it that works; error says why.
bool read_bytebeat(const std::string& text, BeatFile& file, std::string& error);
// The text of a file for it.
std::string write_bytebeat(const BeatFile& file);

// Plays a formula.  If the computer is too slow for it, it leaves samples out.
class Bytebeat : public MusicStream {
public:
    // nullptr if it does not work
    static std::unique_ptr<Bytebeat> create(const BeatFile& file, std::string& error);

    bool render(float* samples, std::size_t frames) override;
    Bytebeat* bytebeat() override { return this; }
    void set_channel_options(const ChannelOptions& options) override;
    bool can_seek() const override { return true; }
    double seek(double seconds) override;

    const std::string& code() const { return code_; }
    // Another formula, which goes on at the same t.  If it does not work, the old one stays.
    bool set_code(const std::string& code, std::string& error);
    const BeatSettings& settings() const { return settings_; }
    void set_settings(const BeatSettings& settings);
    double t() const { return t_; }
    void restart() { t_ = 0.0; }
    // What went wrong in the last samples, or empty
    const std::string& error() const { return error_; }
    // 1, or it calculates only each second, third ... sample.
    int step() const { return step_; }

    // The last values, 0..255 for left and right, for pictures.  Place 0 is the oldest.
    static constexpr std::size_t kHistory = 16384;
    std::array<std::uint8_t, 2> past(std::size_t place) const {
        return history_[(history_at_ + place) % kHistory];
    }
    double past_t(std::size_t place) const { return t_ - static_cast<double>(kHistory - place); }

private:
    std::string code_;
    BeatSettings settings_;
    std::unique_ptr<Formula> formula_;
    std::string error_;
    double t_ = 0.0;
    double position_ = 1.0; // between two values
    std::array<float, 2> value_{};
    std::array<float, 2> steady_{}; // a part that does not move the speaker, taken out
    std::vector<std::array<std::uint8_t, 2>> history_{kHistory, {0, 0}};
    std::size_t history_at_ = 0;
    int step_ = 1;
    double load_ = 0.0;  // of the time that there is, averaged
    int seconds_calm_ = 0;
    std::size_t frames_since_ = 0;

    // An edge is spread over some samples, so that nothing above what the output can hold comes
    // back as another tone.
    static constexpr std::size_t kTaps = 16;
    BeatSound sound_ = BeatSound::kClean;
    std::array<std::array<float, 2>, kTaps> coming_{};
    std::size_t coming_at_ = 0;
    std::array<float, 2> edge_from_{};
    std::array<double, 2> level_{};
    std::array<float, 2> dull_{};

    Bytebeat() = default;
    void next_value();
    void add_edge(double ago);
    void watch_load(double seconds, std::size_t frames);
};

} // namespace recca

#endif // RECCA_AUDIO_BYTEBEAT_HPP
