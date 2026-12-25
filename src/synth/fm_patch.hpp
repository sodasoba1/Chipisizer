#ifndef CHIPISIZER_SYNTH_FM_PATCH_HPP
#define CHIPISIZER_SYNTH_FM_PATCH_HPP

#include "audio/sound_chips.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Sounds for six sines that change each other, as in the pocket synthesizer FM-1 and in the
// big keyboards of 1983.  The numbers stand in the same order as in their SysEx files.
namespace chipisizer::synth {

constexpr int kFmOperators = 6;
constexpr int kFmAlgorithms = 40; // the last eight are those of the YM2612, for songs from chips; SysEx has 32
constexpr int kSysexAlgorithms = 32;

// The numbers of one operator
enum FmOperatorValue {
    kRate1, kRate2, kRate3, kRate4, kLevel1, kLevel2, kLevel3, kLevel4, kBreakPoint, kLeftDepth,
    kRightDepth, kLeftCurve, kRightCurve, kRateScale, kAmpMod, kVelocity, kOutput, kFixed, kCoarse,
    kFine, kDetune, kOperatorValues
};
// And those for all of them, after the operators
enum FmValue {
    kPitchRate1 = kFmOperators * kOperatorValues, kPitchRate2, kPitchRate3, kPitchRate4, kPitchLevel1,
    kPitchLevel2, kPitchLevel3, kPitchLevel4, kAlgorithm, kFmFeedback, kKeySync, kLfoSpeed, kLfoDelay,
    kLfoPitch, kLfoAmp, kLfoSync, kLfoWave, kPitchSense, kTranspose, kFmValues
};
constexpr std::size_t kFmName = 10;

struct FmPatch {
    std::array<std::uint8_t, kFmValues> values{};
    std::array<char, kFmName> letters{};

    FmPatch(); // one plain sine
    // number: 1..6, as they are named; the files have them from 6 to 1.
    static int place(int number, int value) { return (kFmOperators - number) * kOperatorValues + value; }
    int get(int number, int value) const { return values[static_cast<std::size_t>(place(number, value))]; }
    void set(int number, int value, int to);
    std::string name() const;
    void set_name(const std::string& text);
    bool operator==(const FmPatch& other) const {
        return values == other.values && letters == other.letters;
    }
};
int fm_most(int value_place); // the largest number that may stand there
const char* fm_operator_value_name(int value);

// Who changes whom: numbers count from 0 for operator 1.
struct FmAlgorithm {
    std::array<std::uint8_t, kFmOperators> from; // one bit for each operator that changes this one
    std::uint8_t heard;                          // one bit for each that is heard
    std::uint8_t loop_from; // its last values change loop_to
    std::uint8_t loop_to;
};
const FmAlgorithm& fm_algorithm(int number); // 0..31

constexpr int kFmFactory = 128;
const FmPatch& fm_factory(int number);
// The sound of an FM chip
// bright: what the knob BRIGHT has to add, in steps of 0.75 dB, because a part of a chip can bend
// others further than one of these
FmPatch fm_from_chip(const recca::FmTone& tone, const std::string& name, int& bright);
FmPatch fm_random(std::uint32_t seed);
// Each number moves a little.
FmPatch fm_mutate(const FmPatch& from, std::uint32_t seed);

// The patches in a SysEx file with one or 32 of them; without its frame, too.
std::vector<FmPatch> read_sysex(const std::vector<std::uint8_t>& data);
std::vector<std::uint8_t> write_sysex(const FmPatch& patch);
std::string fm_to_hex(const FmPatch& patch);
bool fm_from_hex(const std::string& text, FmPatch& patch);

} // namespace chipisizer::synth

#endif // CHIPISIZER_SYNTH_FM_PATCH_HPP
