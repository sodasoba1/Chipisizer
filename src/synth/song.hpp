#ifndef CHIPISIZER_SYNTH_SONG_HPP
#define CHIPISIZER_SYNTH_SONG_HPP

#include "synth/fm_patch.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// The music of the studio: patterns of 16 steps for eight machines, and their order.
namespace chipisizer::synth {

constexpr int kTracks = 8;
constexpr int kPatterns = 128;
constexpr int kSteps = 16;
constexpr int kDrums = 11;        // sounds of a drum machine
constexpr int kMachineKnobs = 11; // each machine names its own
constexpr int kKnobMax = 127;
constexpr int kLongestSong = 256; // patterns

// Saved by name, so the order may change.
enum class Machine : std::uint8_t {
    kBassline, kDrums909, kDrums808, kAnalog, kSuperSaw, kPluck, kFm, kNes, kGameBoy, kSid,
    kMegaDrive, kMasterSystem, kPcEngine, kPokey, kAdLib, kFm1, kWavetable, kPhase, kOrgan, kModal,
    kChoir, kGrains, kDrumsFm, kDrumsChip,
    kSub37, k2600, kCs80, kProphet, kJuno, kVirus, kVolca, kTape, kRompler, kPocket,
    kPolivoks, kAns, kPpg, kTrautonium, kDrumsUds,
    kSnes, kOpm, kOpl3, kScc, kN163, kDisk, kAy, kPaula, kTalk,
    kGabber, kHoover, kDrumsBase, kDrumsRave, kMs20, kM1, kAelita, kAltair, kRitm, kSubharchord,
    kWrecker, kCount
};

// What else can happen in a step, as in a tracker.  The value has two digits, x and y.
enum class StepEffect : std::uint8_t {
    kNone,
    kArpeggio, // the note, x and y halftones higher, again and again
    kUp, kDown, // the pitch slides on, 10 is a halftone in each step
    kVibrato,  // x: how fast, y: how far
    kLoud,     // 00 to 7F, until the next note
    kCut,      // silence after so many sixths of the step
    kAgain,    // the note starts again each so many sixths
    kWait,     // the note comes so many sixths later
    kChance,   // 00 to FF: how often the note comes
    kOff,      // the key goes up
    kCount
};
const char* effect_name(StepEffect effect);
char effect_letter(StepEffect effect); // in a file and in the tracker
constexpr int kTicks = 6; // of a step, for those

struct Step {
    std::uint8_t note = 0; // as in MIDI; 0 is none
    bool accent = false;
    bool slide = false; // goes on into the next note
    std::uint16_t hits = 0;    // of a drum machine, one bit for each sound
    std::uint16_t accents = 0;
    StepEffect effect = StepEffect::kNone;
    std::uint8_t value = 0; // of the effect

    bool empty() const { return note == 0 && hits == 0 && effect == StepEffect::kNone; }
};
using Pattern = std::array<Step, kSteps>;

// After the machine's own knobs, all have the same ones.
enum MixKnob { kVolume, kPan, kDrive, kDelay, kRoom, kMixKnobs };
constexpr int kKnobs = kMachineKnobs + kMixKnobs;

// A sine
constexpr std::array<std::int8_t, 32> kPlainWave{12, 37, 60, 81, 98, 112, 122, 126, 126, 122, 112, 98, 81, 60, 37, 12,
                                                 -12, -37, -60, -81, -98, -112, -122, -126, -126, -122, -112, -98, -81, -60, -37, -12};

// A wave that turns a knob by itself, in time with the music
struct Move {
    enum class Shape { kSine, kFall, kRise, kSquare, kChance, kCount };
    static constexpr int kSpeeds = 9;
    static constexpr int kMostDepth = 100;
    int knob = -1; // of the track, or -1 for none
    Shape shape = Shape::kSine;
    int speed = 5; // see speed_name()
    int depth = 40; // of the whole way of the knob, in hundredths, to both sides

    static const char* shape_name(Shape shape);
    static const char* speed_name(int speed);
    static double speed_steps(int speed); // for one time around
    float at(double steps) const; // -1..1
    bool operator==(const Move& other) const {
        return knob == other.knob && shape == other.shape && speed == other.speed && depth == other.depth;
    }
};
constexpr std::size_t kMoves = 2;

struct Track {
    Machine machine = Machine::kBassline;
    std::array<std::uint8_t, kKnobs> knobs{};
    FmPatch fm; // of the FM-1
    std::array<std::int8_t, 32> wave = kPlainWave; // OWN WAVE of the machines with waves
    int length = kSteps; // steps until it starts again, so tracks can drift apart
    bool mute = false;
    std::array<Move, kMoves> moves{};
    std::array<Pattern, kPatterns> patterns{};
    // After a change between notes and drums: what the steps were, and what they became.  See carry_steps().
    std::vector<Pattern> were;
    std::vector<Pattern> became;

    // The knobs go where the machine has them at the start.
    void set_machine(Machine what);
    std::uint8_t mix(MixKnob knob) const {
        return knobs[static_cast<std::size_t>(kMachineKnobs + knob)];
    }
};

struct Song {
    std::string name = "NEW SONG";
    int tempo = 130;       // beats in a minute
    int swing = 0;         // 0..100; every second step comes later
    int delay_steps = 3;   // 1..8
    int delay_again = 50;  // 0..100
    int pump = 0;          // 0..100; the kick drum pushes the others down
    std::vector<std::uint8_t> order{0}; // patterns
    std::vector<Track> tracks = std::vector<Track>(kTracks); // not on the stack

    Song();
};

// Call it before a track gets another machine.  From drums to notes a beat becomes a riff with the same
// rhythm, and notes become a beat; back again, all steps that nobody changed are what they were.
// root: 0 is C, for patterns in which no other track has notes.
void carry_steps(Song& song, int track, Machine to, int root);

constexpr int kSlowest = 40;
constexpr int kFastest = 250;

struct KnobInfo {
    const char* name = nullptr; // nullptr: the machine has no such knob
    std::uint8_t start = 64;
    const char* const* choices = nullptr; // names, if it is no number
    int count = 0;                        // of those
};
const char* machine_name(Machine machine);
const char* machine_about(Machine machine); // a line of help
// The ones to choose from.  Others had the name of a real instrument and only a guess of its sound:
// they are in no list any more, but songs that were saved with them still play.
const std::vector<Machine>& offered_machines();
bool is_offered(Machine machine);
bool is_drums(Machine machine);
float machine_level(Machine machine); // a factor, so that all are about as loud
int low_note(Machine machine); // C of the octave where it is at home
const char* drum_name(Machine machine, int drum); // of two letters
const KnobInfo& knob_info(Machine machine, int knob);
std::string knob_text(Machine machine, int knob, int value);
int knob_most(Machine machine, int knob);
int tone_knob(Machine machine); // the one that a sound gets brighter with, or -1
std::string note_name(int note); // like C#3

// Settings of the knobs that come with a machine.
int preset_count(Machine machine);
const char* preset_name(Machine machine, int preset);
void apply_preset(Track& track, int preset);
int find_preset(const Track& track); // the one that its knobs are like, or -1
void random_sound(Track& track, std::uint32_t seed); // all new
void mutate_sound(Track& track, std::uint32_t seed); // a little different

// A sound of one machine in a file, without steps
std::string patch_to_text(const Track& track, const std::string& name);
// Changes the machine and its knobs, but not how loud it is.  False if text is no patch.
bool patch_from_text(const std::string& text, Track& track, std::string& name);

// A new pattern by chance that suits the machine.  scale: see kScales.
constexpr const char* kScales[] = {"MINOR", "MAJOR", "PENTATONIC", "PHRYGIAN", "BLUES", "ALL"};
// A step of the scale, from 0 on over all octaves, as a distance from its first note.
int scale_note(int scale, int degree);
void make_random(Track& track, int pattern, int root, int scale, std::uint32_t seed);

// As text in a file.
std::string to_text(const Song& song);
bool from_text(const std::string& text, Song& song);

// Songs that come with the program.
int demo_count();
Song demo_song(int number);
const std::string& demo_name(int number);

} // namespace chipisizer::synth

#endif // CHIPISIZER_SYNTH_SONG_HPP
