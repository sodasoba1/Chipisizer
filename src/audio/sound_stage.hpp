#ifndef RECCA_AUDIO_SOUND_STAGE_HPP
#define RECCA_AUDIO_SOUND_STAGE_HPP

#include <array>
#include <cstddef>
#include <vector>

namespace recca {

// What the finished sound passes on its way out of the console.
enum class OutputStage {
    kClean,   // straight from the chip, as with a Pro Sound mod
    kFamicom, // the amplifier's high-pass
    kNes,     // a stronger high-pass and a low-pass: less bass, softer
    // From here on: what other machines do to all that is played, more or less.  New ones go at the
    // end, because settings are saved by number.
    kMegaDrive, kSuperNes, kPcEngine, kC64, kAmiga, kAmigaFilter, kGameBoy, kGameBoyPhones,
    kSpectrum, kArcade, kTelevision, kRadio, kCassette, kTelephone,
    kMegaDrive2,
    kCount
};
const char* output_about(OutputStage output);

struct StageOptions {
    OutputStage output = OutputStage::kClean;
    int bass = 0; // 0..kStageMax
    int room = 0;

    bool operator==(const StageOptions& other) const {
        return output == other.output && bass == other.bass && room == other.room;
    }
};
constexpr int kStageMax = 3;

// How loud a tone is on its way out, in dB: what the circuit does, for the tests
double output_response(OutputStage output, double hertz);

// Works on everything that is heard, 48 kHz stereo.
class SoundStage {
public:
    void process(std::vector<float>& stereo, const StageOptions& options);

private:
    // A filter of an analog circuit, of the first or second order.  Its loudness at each
    // frequency is that of the circuit up to 20 kHz, not only far below 24 kHz.
    struct Filter {
        float b0 = 1.0f, b1 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    };
    static constexpr std::size_t kFilters = 6;
    // One speaker's
    struct Side {
        float bass_low = 0.0f;
        float bass_lower = 0.0f;
        std::array<std::array<float, 2>, kFilters> past{}; // of each filter
        float ring_low = 0.0f; // a tone that rings
        float ring_band = 0.0f;
    };
    std::array<Filter, kFilters> filters_{};
    std::size_t filter_count_ = 0;
    std::size_t before_push_ = 0; // so many of them come first
    int made_for_ = -1;
    void make_filters(OutputStage output);
    static float run(const Filter& filter, std::array<float, 2>& past, float sample);
    // An echo that gets duller each time around.
    struct Echo {
        std::vector<float> line;
        std::size_t at = 0;
        float soft = 0.0f;
    };
    std::array<Side, 2> sides_{};
    std::array<std::array<Echo, 4>, 2> echoes_;
};

} // namespace recca

#endif // RECCA_AUDIO_SOUND_STAGE_HPP
