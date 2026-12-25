#ifndef CHIPISIZER_APP_JOYCON_HPP
#define CHIPISIZER_APP_JOYCON_HPP

#include "app/session.hpp"

#include <SDL.h>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace chipisizer {

// The buttons as an instrument: eight of them are notes of the scale or drums, the left
// stick bends and brightens, the shoulders change the octave and make chords and accents.
class JoyPlayer {
public:
    explicit JoyPlayer(Session& session) : session_(&session) {}
    void use(Session& session); // plays another one from now on

    bool on() const { return on_; }
    void set_on(bool on);
    // True if the event was for the instrument.
    bool event(const SDL_Event& event);
    // Tilting, if it is set to one of these.  -1..1
    void bend(float amount);
    void brighten(float amount);
    void silence();
    std::string about() const;
    // Which of the eight are down, for a picture
    bool down(std::size_t button) const { return down_[button]; }

private:
    static constexpr std::size_t kButtons = 8;
    Session* session_;
    bool on_ = false;
    int octave_ = 0;
    bool chord_ = false;  // ZL
    bool accent_ = false; // ZR
    std::array<bool, kButtons> down_{};
    std::array<std::vector<int>, kButtons> notes_; // that each of them holds
    int track_ = 0;       // where those are
    int base_ = -1;       // of the knob, before the stick turned it
    int base_track_ = 0;

    void press(std::size_t button);
    void release(std::size_t button);
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_JOYCON_HPP
