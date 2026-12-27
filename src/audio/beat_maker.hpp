#ifndef RECCA_AUDIO_BEAT_MAKER_HPP
#define RECCA_AUDIO_BEAT_MAKER_HPP

#include "audio/bytebeat.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace recca {

// New formulas by a number: the same kind and number always make the same one.
enum class BeatKind {
    // Whole beats: drums, bass and what goes with them, with parts that come and go
    kHouse, kAcid, kBreaks, kJungle, kHipHop, kElectro, kSynthwave, kChipSong, kDrums,
    // Formulas, from simple ideas
    kClassic, kSierpinski, kMelody, kChip, kChords, kEuclid, kAutomaton, kChaos, kFractal, kWild,
    kCount
};
constexpr int kBeatSeeds = 10000;
const char* beat_kind_name(BeatKind kind);
const char* beat_kind_about(BeatKind kind);
BeatFile make_beat(BeatKind kind, int seed);

// The parts of a formula that can be turned like knobs: its numbers and the signs between them.
struct BeatToken {
    std::size_t at;
    std::size_t length;
    bool number; // or a sign
};
std::vector<BeatToken> beat_tokens(const std::string& code);
// The formula with another number or sign there.  amount: up or down
std::string turn_token(const std::string& code, const BeatToken& token, int amount);
std::string scale_token(const std::string& code, const BeatToken& token, bool twice);
// What it does, for a line of help
std::string about_token(const std::string& code, const BeatToken& token);
// One or two of them by chance.  Empty if nothing works.
std::string mutate_beat(const BeatFile& file, std::uint32_t chance);

// Formulas to learn from, from easy to hard.
struct BeatLesson {
    const char* name;
    const char* about;
    const char* code;
};
const std::vector<BeatLesson>& beat_lessons();

// Something to put on top of any formula.
enum class BeatLayer { kKick, kSnare, kHat, kBass, kEcho, kCrush, kCount };
const char* beat_layer_name(BeatLayer layer);
// Empty if it does not fit this formula.
std::string add_layer(const BeatFile& file, BeatLayer layer);

// Whether it makes sound at some moments of its first minute.
bool is_lively(const BeatFile& file);

} // namespace recca

#endif // RECCA_AUDIO_BEAT_MAKER_HPP
