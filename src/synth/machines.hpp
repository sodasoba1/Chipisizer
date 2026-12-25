#ifndef CHIPISIZER_SYNTH_MACHINES_HPP
#define CHIPISIZER_SYNTH_MACHINES_HPP

#include "synth/song.hpp"

#include <cstddef>
#include <memory>

namespace chipisizer::synth {

using Knobs = std::array<std::uint8_t, kKnobs>;

// The sound of one track.
class Voice {
public:
    virtual ~Voice() = default;
    // A step of the pattern begins.  glide: the last note goes over into this one.
    virtual void play(const Step& step, bool glide, const Knobs& knobs) = 0;
    virtual void release() {}
    // How much of a step a note is held.
    virtual float held() const { return 0.8f; }
    // The next frames, stereo.
    virtual void render(float* stereo, std::size_t frames, const Knobs& knobs) = 0;

    // Machines that sound more than one key at once.  Keys played by hand stay until lift().
    virtual bool many_keys() const { return false; }
    virtual void press(int /*note*/, bool /*accent*/, const Knobs&) {}
    virtual void lift(int /*note*/) {}
    // The patch of the FM-1.  It has to stay where it is during the next calls.
    virtual void use(const FmPatch&) {}
    virtual void use(const std::array<std::int8_t, 32>&) {} // OWN WAVE
    // Moves all notes, in halftones.
    void bend(float halftones) { bend_ = halftones; }

protected:
    float bend_ = 0.0f;
};

std::unique_ptr<Voice> make_voice(Machine machine);
std::unique_ptr<Voice> make_fm_voice(); // see fm_voice.cpp
// The ones in more_machines.cpp; nullptr for the others
std::unique_ptr<Voice> make_other_voice(Machine machine);
// and in classic_machines.cpp
std::unique_ptr<Voice> make_classic_voice(Machine machine);
void prepare_classics();
std::unique_ptr<Voice> make_eastern_voice(Machine machine);
std::unique_ptr<Voice> make_chip_voice(Machine machine);
void prepare_chips();
std::unique_ptr<Voice> make_rave_voice(Machine machine);
void prepare_rave();
// Calculates the waves that some of them need.  Later calls do nothing.
void prepare_machines();

} // namespace chipisizer::synth

#endif // CHIPISIZER_SYNTH_MACHINES_HPP
