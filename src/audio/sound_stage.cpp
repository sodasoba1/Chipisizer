#include "audio/sound_stage.hpp"

#include <algorithm>
#include <cmath>

namespace recca {
namespace {

// The share that a one-pole low-pass at a frequency takes from each new sample.
float share(float frequency) {
    return 1.0f - std::exp(-2.0f * 3.14159265f * frequency / 48000.0f);
}

// The way out of a machine.  The first ones are the circuits behind the chips, with the numbers
// that others measured or read from the plans; the small speakers are made to sound like one.
struct Way {
    std::array<float, 3> thin; // Hz, high-passes of the first order; 0 for none
    std::array<float, 3> dull; // Hz, low-passes of the first order
    float dull2;     // Hz, a low-pass of the second order
    float edge;      // its Q
    float ring;      // Hz, a tone that the box adds
    float ringing;   // how much
    float push;      // into something that bends; 0 for clean
    bool one_side;   // left and right together
    float louder;
};
constexpr Way kWays[] = {
    {{}, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false, 1.0f},                                          // clean
    {{37.0f}, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false, 1.0f},                                     // Famicom, nesdev.org
    {{90.0f, 440.0f}, {14000.0f}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false, 1.15f},                    // NES, nesdev.org
    {{5.0f}, {3390.0f}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false, 1.15f},                              // Mega Drive 1 (VA2)
    {{20.0f}, {10300.0f}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false, 1.0f},                             // Super NES, near blargg's filter
    {{25.0f}, {9000.0f}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false, 1.05f},                             // PC Engine
    {{1.6f}, {15915.0f}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, true, 1.0f},                               // C64: 10 kOhm and 1 nF, 10 uF
    {{5.128f}, {4421.0f}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false, 1.1f},                             // Amiga 500: 360 Ohm and 0.1 uF
    {{5.128f}, {4421.0f}, 3090.5f, 0.6602f, 0.0f, 0.0f, 0.0f, false, 1.2f},                       // the same with its light on
    {{420.0f, 420.0f}, {6500.0f}, 0.0f, 0.0f, 1700.0f, 0.7f, 1.4f, true, 1.3f},                   // Game Boy
    {{28.0f}, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false, 1.0f},                                     // with headphones: its capacitor
    {{600.0f, 600.0f}, {5200.0f}, 0.0f, 0.0f, 2300.0f, 1.3f, 2.0f, true, 1.3f},                   // ZX Spectrum
    {{85.0f}, {7000.0f}, 0.0f, 0.0f, 140.0f, 0.5f, 1.8f, true, 0.95f},                            // arcade
    {{150.0f, 150.0f}, {6800.0f, 6800.0f}, 0.0f, 0.0f, 900.0f, 0.3f, 1.2f, true, 1.2f},           // television
    {{330.0f, 330.0f}, {3400.0f, 3400.0f}, 0.0f, 0.0f, 1300.0f, 0.8f, 2.4f, true, 1.2f},          // radio
    {{45.0f}, {8500.0f, 8500.0f}, 0.0f, 0.0f, 90.0f, 0.3f, 1.6f, false, 1.0f},                    // cassette
    {{380.0f, 380.0f, 380.0f}, {3000.0f, 3000.0f, 3000.0f}, 0.0f, 0.0f, 1800.0f, 0.6f, 2.8f, true, 1.5f}, // telephone
    {{5.0f}, {3789.0f}, 6725.0f, 0.7071f, 0.0f, 0.0f, 0.0f, false, 1.15f},                        // Mega Drive 2
};
static_assert(sizeof(kWays) / sizeof(kWays[0]) == static_cast<std::size_t>(OutputStage::kCount));

const Way& way_of(OutputStage output) {
    const auto number = static_cast<std::size_t>(output);
    return kWays[number < static_cast<std::size_t>(OutputStage::kCount) ? number : 0u];
}

constexpr double kTurn = 6.283185307179586;

} // namespace

const char* output_about(OutputStage output) {
    switch (output) {
    case OutputStage::kClean: return "STRAIGHT FROM THE CHIP";
    case OutputStage::kFamicom: return "THE FAMICOM'S AMPLIFIER: HIGH-PASS AT 37 HZ";
    case OutputStage::kNes: return "THE NES'S CIRCUIT: HIGH-PASSES AT 90 AND 440 HZ, LOW-PASS AT 14 KHZ";
    case OutputStage::kMegaDrive: return "MODEL 1'S CIRCUIT: LOW-PASS AT 3.39 KHZ";
    case OutputStage::kSuperNes: return "SUPER NES: A SOFT LOW-PASS, NEAR THAT OF BLARGG'S EMULATOR";
    case OutputStage::kPcEngine: return "PC ENGINE: A GUESS, NOT ITS CIRCUIT";
    case OutputStage::kC64: return "THE C64'S CIRCUIT: ONE CHANNEL, LOW-PASS AT 15.9 KHZ";
    case OutputStage::kAmiga: return "THE AMIGA 500'S CIRCUIT: LOW-PASS AT 4.4 KHZ";
    case OutputStage::kAmigaFilter: return "THE SAME WITH THE POWER LIGHT ON: A SECOND LOW-PASS AT 3.1 KHZ";
    case OutputStage::kGameBoy: return "THE LITTLE SPEAKER: NO BASS";
    case OutputStage::kGameBoyPhones: return "ITS OUTPUT CAPACITOR: HIGH-PASS AT 28 HZ";
    case OutputStage::kSpectrum: return "A BEEPER UNDER THE KEYS OF A ZX SPECTRUM";
    case OutputStage::kArcade: return "A WOODEN CABINET, TOO LOUD";
    case OutputStage::kTelevision: return "THE SPEAKER OF AN OLD TELEVISION";
    case OutputStage::kRadio: return "A RADIO IN A SHIRT POCKET";
    case OutputStage::kCassette: return "TAPED FROM THE TELEVISION";
    case OutputStage::kTelephone: return "HELD TO A TELEPHONE";
    case OutputStage::kMegaDrive2: return "MODEL 2'S CIRCUIT: LOW-PASSES AT 3.8 AND 6.7 KHZ";
    case OutputStage::kCount: break;
    }
    return "";
}

double output_response(OutputStage output, double hertz) {
    const Way& way = way_of(output);
    double power = 1.0;
    for (const float thin : way.thin) {
        power *= thin > 0.0f ? 1.0 / (1.0 + std::pow(static_cast<double>(thin) / hertz, 2.0)) : 1.0;
    }
    for (const float dull : way.dull) {
        power *= dull > 0.0f ? 1.0 / (1.0 + std::pow(hertz / static_cast<double>(dull), 2.0)) : 1.0;
    }
    if (way.dull2 > 0.0f) {
        const double x = hertz / static_cast<double>(way.dull2);
        power /= std::pow(1.0 - x * x, 2.0) + std::pow(x / static_cast<double>(way.edge), 2.0);
    }
    return 10.0 * std::log10(power * std::pow(static_cast<double>(way.louder), 2.0));
}

void SoundStage::make_filters(OutputStage output) {
    if (made_for_ == static_cast<int>(output)) {
        return;
    }
    made_for_ = static_cast<int>(output);
    const Way& way = way_of(output);
    filter_count_ = 0;
    for (Side& side : sides_) {
        side.past = {};
    }
    const auto add = [this](double b0, double b1, double a1, double a2) {
        filters_[filter_count_++] = {static_cast<float>(b0), static_cast<float>(b1), static_cast<float>(a1), static_cast<float>(a2)};
    };
    for (const float thin : way.thin) {
        if (thin > 0.0f) {
            const double pole = std::exp(-kTurn * static_cast<double>(thin) / 48000.0);
            add(0.5 * (1.0 + pole), -0.5 * (1.0 + pole), -pole, 0.0);
        }
    }
    before_push_ = filter_count_;
    // Those of the first order have the loudness of the circuit at 0 Hz, at 24 kHz and at one
    // frequency between them, those of the second its poles.
    for (const float dull : way.dull) {
        if (dull > 0.0f) {
            const auto power = [dull](double hertz) { return 1.0 / (1.0 + std::pow(hertz / static_cast<double>(dull), 2.0)); };
            const double middle = std::clamp(2.0 * static_cast<double>(dull), 13000.0, 15000.0);
            const double there = power(middle);
            const double bent = std::pow(std::tan(0.5 * kTurn * middle / 48000.0), 2.0);
            const double ratio = std::sqrt((1.0 - there) / (bent * (there - power(24000.0))));
            const double pole = (ratio - 1.0) / (ratio + 1.0);
            const double top = std::sqrt(power(24000.0));
            const double sum = 1.0 - pole;
            const double difference = top * (1.0 + pole);
            add(0.5 * (sum + difference), 0.5 * (sum - difference), -pole, 0.0);
        }
    }
    if (way.dull2 > 0.0f) { // Martin Vicanek's way, 2016
        const double w = kTurn * static_cast<double>(way.dull2) / 48000.0;
        const double q = 0.5 / static_cast<double>(way.edge);
        const double a1 = -2.0 * std::exp(-q * w) * std::cos(std::sqrt(std::max(1.0 - q * q, 0.0)) * w);
        const double a2 = std::exp(-2.0 * q * w);
        const double one = std::pow(std::sin(0.5 * w), 2.0);
        const double low = std::pow(1.0 + a1 + a2, 2.0);
        const double high = std::pow(1.0 - a1 + a2, 2.0);
        const double peak = (low * (1.0 - one) + high * one - 4.0 * a2 * 4.0 * one * (1.0 - one)) * std::pow(static_cast<double>(way.edge), 2.0);
        const double end = std::max((peak - low * (1.0 - one)) / one, 0.0);
        const double b0 = 0.5 * (std::sqrt(low) + std::sqrt(end));
        add(b0, std::sqrt(low) - b0, a1, a2);
    }
}

float SoundStage::run(const Filter& filter, std::array<float, 2>& past, float sample) {
    const float result = filter.b0 * sample + past[0];
    past[0] = filter.b1 * sample - filter.a1 * result + past[1];
    past[1] = -filter.a2 * result;
    return result;
}

void SoundStage::process(std::vector<float>& stereo, const StageOptions& options) {
    const float bass_share = share(120.0f);
    const float bass = 0.5f * static_cast<float>(options.bass);
    const float room = 0.10f * static_cast<float>(options.room);
    // Lengths without a common factor, a little different for each ear.
    static constexpr std::size_t kLengths[2][4] = {{1423, 1777, 2143, 2539},
                                                   {1487, 1721, 2203, 2477}};
    make_filters(options.output);
    if (options.output != OutputStage::kClean) {
        const Way& way = way_of(options.output);
        const float ring = 2.0f * std::sin(3.14159265f * way.ring / 48000.0f);
        const float bent = way.push > 0.0f ? std::tanh(way.push * 0.5f) * 2.0f : 1.0f; // as loud as before in the middle
        for (std::size_t i = 0; i + 1u < stereo.size(); i += 2u) {
            if (way.one_side) {
                stereo[i] = stereo[i + 1u] = 0.5f * (stereo[i] + stereo[i + 1u]);
            }
            for (std::size_t each = 0; each < 2u; ++each) {
                Side& side = sides_[each];
                float sample = stereo[i + each];
                for (std::size_t number = 0; number < before_push_; ++number) {
                    sample = run(filters_[number], side.past[number], sample);
                }
                if (way.ringing > 0.0f) {
                    side.ring_low += ring * side.ring_band;
                    side.ring_band += ring * (sample - side.ring_low - 0.7f * side.ring_band);
                    sample += way.ringing * 0.7f * side.ring_band;
                }
                if (way.push > 0.0f) {
                    sample = std::tanh(way.push * sample) / bent;
                }
                for (std::size_t number = before_push_; number < filter_count_; ++number) {
                    sample = run(filters_[number], side.past[number], sample);
                }
                stereo[i + each] = way.louder * sample;
            }
        }
    }
    for (std::size_t i = 0; i < stereo.size(); ++i) {
        Side& side = sides_[i % 2u];
        float sample = stereo[i];
        if (options.bass > 0) {
            side.bass_low += bass_share * (sample - side.bass_low);
            side.bass_lower += bass_share * (side.bass_low - side.bass_lower);
            sample += bass * side.bass_lower;
        }
        if (options.room > 0) {
            float heard = 0.0f;
            for (std::size_t index = 0; index < 4u; ++index) {
                Echo& echo = echoes_[i % 2u][index];
                if (echo.line.empty()) {
                    echo.line.assign(kLengths[i % 2u][index], 0.0f);
                }
                const float back = echo.line[echo.at];
                echo.soft += 0.35f * (back - echo.soft);
                echo.line[echo.at] = sample + 0.72f * echo.soft;
                echo.at = (echo.at + 1u) % echo.line.size();
                heard += (index % 2u == 0u ? 1.0f : -1.0f) * back;
            }
            sample += room * heard;
        }
        stereo[i] = sample;
    }
    if (options.room == 0) {
        for (auto& ear : echoes_) {
            for (Echo& echo : ear) {
                echo = Echo{};
            }
        }
    }
}

} // namespace recca
