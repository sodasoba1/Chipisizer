#ifndef CHIPISIZER_SYNTH_TOYS_HPP
#define CHIPISIZER_SYNTH_TOYS_HPP

#include "synth/dsp.hpp"
#include "synth/song.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

// Things that make music by themselves or from very little.  They follow the clock of the
// studio: tick() is called six times in each step, by the thread that makes the sound.
namespace chipisizer::synth {

// Plays the keys that are held one after the other.
class Arpeggiator {
public:
    enum class Mode { kOff, kUp, kDown, kUpDown, kRandom, kAsPlayed, kChord, kCount };
    static const char* mode_name(Mode mode);
    static constexpr int kRates = 6;
    static const char* rate_name(int rate);

    Mode mode = Mode::kOff;
    int rate = 3;    // see rate_name()
    int octaves = 1; // 1..4
    int gate = 60;   // how much of its time a note sounds, 5..100
    bool latch = false; // goes on when the keys are up

    bool on() const { return mode != Mode::kOff; }
    void down(int note, bool accent);
    void up(int note);
    void clear();
    bool plays() const { return !keys_.empty(); }
    // play gets a note, its accent and how many steps it sounds.
    void tick(int step, int tick, const std::function<void(int, bool, float)>& play);

private:
    struct Key {
        int note;
        bool accent;
        bool held;
    };
    std::vector<Key> keys_; // as they were pressed
    std::size_t at_ = 0;
    Noise dice_;
};

enum class Toy { kHarp, kGrid, kBounce, kOrbits, kEuclid, kShapes, kCount };
const char* toy_name(Toy toy);
const char* toy_about(Toy toy);

class Toys {
public:
    Toys() { use_beat(0); }

    // What the toys play on: a degree of the scale from the lowest one on, and drums
    std::function<void(int degree, bool accent, float steps)> play;
    std::function<void(int drum, bool accent)> hit;

    // Each can run while another one is shown.
    std::array<bool, static_cast<std::size_t>(Toy::kCount)> runs{};
    bool any() const;
    void tick(int step, int tick);

    // Cells: columns are steps, rows are notes.  With life, they live and die once in a while.
    static constexpr int kColumns = 16;
    static constexpr int kRows = 12; // 0 is the lowest note
    std::array<std::array<bool, kRows>, kColumns> cells{};
    int life = 0;       // bars until the next generation; 0 is never
    int column() const { return column_; }
    void next_generation();
    void scatter(std::uint32_t seed);

    // Balls between walls that sound
    struct Ball {
        float x, y;   // 0..1
        float vx, vy; // in a step
        float light = 0.0f;
    };
    std::vector<Ball> balls;
    int gravity = 0;                                  // -10..10
    float tilt_x = 0.0f;                              // of the console, -1..1
    float tilt_y = 0.0f;
    void throw_ball(float x, float y, std::uint32_t seed);

    // Planets that sound when they pass the line at the top
    static constexpr int kPlanets = 6;
    struct Planet {
        int steps;     // for one round
        int degree;
        bool on;
        float at = 0.0f; // 0..1
        float light = 0.0f;
    };
    std::array<Planet, kPlanets> planets{{{16, 0, true}, {12, 4, true}, {10, 7, true}, {7, 9, false},
                                          {5, 11, false}, {3, 14, false}}};

    // So many hits as evenly as possible in so many steps
    static constexpr int kRings = 4;
    struct Ring {
        int drum;
        int hits;
        int steps;
        int turned;
    };
    std::array<Ring, kRings> rings{{{0, 4, 16, 0}, {1, 2, 16, 4}, {7, 7, 12, 0}, {10, 5, 13, 2}}};
    static bool euclid(const Ring& ring, long step);
    long steps() const { return steps_; }

    // Drums on a dial of two bars: the hits of each one are the corners of a shape
    static constexpr int kLanes = 4;
    static constexpr int kDial = 32;
    struct Lane {
        int drum;
        std::uint32_t hits;    // a bit for each step
        std::uint32_t accents; // of the hits
        bool on;
        int lit = -1;          // the step that sounded last
        float light = 0.0f;
    };
    std::array<Lane, kLanes> lanes{};
    static constexpr int kBeats = 6;
    static const char* beat_name(int beat);
    int beat() const { return beat_; }
    void use_beat(int beat);
    void mix_beat(std::uint32_t seed);
    static void turn(Lane& lane); // one step later
    float dial() const { return dial_; } // where the hand is, in steps; below 0 before the first

private:
    int column_ = -1;
    long steps_ = -1;
    int bars_ = 0;
    int beat_ = 0;
    int dial_step_ = -1;
    float dial_ = -1.0f;
};

} // namespace chipisizer::synth

#endif // CHIPISIZER_SYNTH_TOYS_HPP
