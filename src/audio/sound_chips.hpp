#ifndef RECCA_AUDIO_SOUND_CHIPS_HPP
#define RECCA_AUDIO_SOUND_CHIPS_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace recca {

// A sound of an FM chip, without its loudness.  The four parts are in the order in which they
// change each other.
struct FmTone {
    struct Part {
        std::uint8_t times = 1;  // the frequency; 0 for a half
        std::uint8_t softer = 0; // 0.75 dB each
        std::uint8_t attack = 0; // how quick, as in fall_speed()
        std::uint8_t decay = 0;
        std::uint8_t sustain = 0; // dB below the top
        std::uint8_t later = 0;   // after the sustain level
        std::uint8_t release = 0;
        std::int8_t detune = 0;   // -3..3
        bool operator==(const Part& other) const {
            return times == other.times && softer == other.softer && attack == other.attack && decay == other.decay && sustain == other.sustain
                && later == other.later && release == other.release && detune == other.detune;
        }
    };
    // 0..7 as on the YM2612; 8: the first part bends the second, 9: both are heard
    std::uint8_t algorithm = 0;
    std::uint8_t feedback = 0; // of the first part, 0..7
    std::array<Part, 4> parts{};
    bool operator==(const FmTone& other) const {
        return algorithm == other.algorithm && feedback == other.feedback && parts == other.parts;
    }
    // Eight steps for twice as many dB in a second; 0 stands still.
    static std::uint8_t fall_speed(double decibels);
    static double decibels(std::uint8_t speed);
};

struct Tone { // of one channel of a sound chip
    enum class Kind { kPulse, kTriangle, kSaw, kNoise, kSample, kWave, kFm, kDrum } kind = Kind::kPulse;
    double hertz = 0.0; // of noise: how often it changes; of a sample: a number for which one; of a drum: which, as in the studio
    float volume = 0.0f; // 0..1
    enum class Chip : std::uint8_t { kNone, kNes, kVrc6, kN163, kDisk, kAy, kSega, kGameBoy, kScc, kPcEngine, kFm } chip = Chip::kNone;
    std::uint8_t shape = 0;    // of a pulse: 0..3 for 12, 25, 50 and 75 %; of the AY: 1 noise, 2 both, 3 its envelope
    std::uint8_t strikes = 0;  // counts on with each new note, if the chip knows
    std::int8_t pan = 0;       // -64..63
    std::array<std::int8_t, 32> wave{}; // of kWave
    FmTone fm;                          // of kFm
};
// One wave of a table: 32 steps around zero, as loud as they can be.  If there are more in it,
// hertz grows.
void set_wave(Tone& tone, const std::uint8_t* steps, std::size_t count);

// From the registers of an AY-3-8910; clock: of a tone with the period 1
Tone ay_tone(const std::uint8_t* registers, unsigned channel, double clock);
// From the eight bytes of an instrument of the OPLL
FmTone opl_patch(const std::uint8_t* bytes);
const std::uint8_t* opll_instrument(unsigned number); // of the YM2413, 1..15; three more for its drums

// A sound chip that some Famicom cartridges and the Disk System added to the five
// channels of the console.  Time is counted in cycles of the console's CPU.
class SoundChip {
public:
    virtual ~SoundChip() = default;

    // Every write from $4020 up; a chip ignores addresses that are not its own.
    virtual void write(std::uint16_t addr, std::uint8_t value) = 0;
    // False when nothing of this chip is at the address.
    virtual bool read(std::uint16_t addr, std::uint8_t& value);

    // Cycles until the output can change next, at least 1.
    virtual unsigned cycles_to_next_event() const = 0;
    // Move on, never past the next event.
    virtual void advance(unsigned cycles) = 0;
    // On the scale of the console's own mix, where one pulse channel at full volume
    // is 0.149.
    virtual double level() const = 0;
    // Adds what its channels play now.  clock: cycles in a second
    virtual void tones(double /*clock*/, std::vector<Tone>& /*to*/) const {}
};

// The bits of byte $7B in an NSF file.
enum SoundChipBit : unsigned {
    kChipVrc6 = 0x01u,
    kChipVrc7 = 0x02u,
    kChipDiskSystem = 0x04u,
    kChipMmc5 = 0x08u,
    kChipNamco163 = 0x10u,
    kChipSunsoft5B = 0x20u,
};

std::vector<std::unique_ptr<SoundChip>> make_sound_chips(unsigned bits);

} // namespace recca

#endif // RECCA_AUDIO_SOUND_CHIPS_HPP
