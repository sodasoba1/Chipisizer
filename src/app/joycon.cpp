#include "app/joycon.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace chipisizer {

using namespace synth;

namespace {

// From left to right as they lie under the thumbs, by their places and not their names.
int button_number(int button) {
    switch (button) {
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return 0;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return 1;
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return 2;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return 3;
    case SDL_CONTROLLER_BUTTON_X: return 4; // the left one of the four
    case SDL_CONTROLLER_BUTTON_A: return 5; // below
    case SDL_CONTROLLER_BUTTON_Y: return 6; // above
    case SDL_CONTROLLER_BUTTON_B: return 7; // right
    default: return -1;
    }
}
constexpr int kDrumButtons[8] = {0, 1, 7, 8, 2, 4, 6, 9}; // kick, snare, hats, toms, clap, crash
constexpr float kDead = 0.18f;

float beyond(float x) { // the middle of a stick is never quite 0
    return std::fabs(x) < kDead ? 0.0f : (x - std::copysign(kDead, x)) / (1.0f - kDead);
}

} // namespace

void JoyPlayer::silence() {
    for (std::size_t button = 0; button < kButtons; ++button) {
        release(button);
    }
    bend(0.0f);
    brighten(0.0f);
}

void JoyPlayer::use(Session& session) {
    if (&session != session_) {
        silence();
        session_ = &session;
    }
}

void JoyPlayer::set_on(bool on) {
    silence();
    on_ = on;
    session_->say(on ? "THE JOY-CON PLAY NOW. PRESS THE LEFT STICK TO GO BACK" : "THE JOY-CON MOVE THE CURSOR AGAIN");
}

void JoyPlayer::press(std::size_t button) {
    release(button);
    down_[button] = true;
    track_ = session_->track;
    const Machine machine = session_->current().machine;
    if (is_drums(machine)) {
        session_->hit(track_, kDrumButtons[button], accent_);
        return;
    }
    const int low = low_note(machine) + session_->root + 12 * octave_;
    for (const int degree : chord_ ? std::vector<int>{0, 2, 4} : std::vector<int>{0}) {
        const int note = std::clamp(low + scale_note(session_->scale, static_cast<int>(button) + degree), 1, 127);
        session_->key(track_, note, accent_);
        notes_[button].push_back(note);
    }
}

void JoyPlayer::release(std::size_t button) {
    down_[button] = false;
    for (const int note : notes_[button]) {
        session_->key_up(track_, note);
    }
    notes_[button].clear();
}

void JoyPlayer::bend(float amount) {
    for (int track = 0; track < kTracks; ++track) {
        session_->studio.bend(track, track == session_->track ? 2.0f * amount : 0.0f);
    }
}

void JoyPlayer::brighten(float amount) {
    const auto knob_of = [&](int track) -> std::uint8_t* {
        Track& what = session_->song().tracks[static_cast<std::size_t>(track)];
        const int knob = tone_knob(what.machine);
        return knob < 0 ? nullptr : &what.knobs[static_cast<std::size_t>(knob)];
    };
    if (base_ >= 0 && (amount == 0.0f || base_track_ != session_->track)) { // as it was
        if (std::uint8_t* const knob = knob_of(base_track_)) {
            *knob = static_cast<std::uint8_t>(base_);
        }
        base_ = -1;
    }
    std::uint8_t* const knob = knob_of(session_->track);
    if (amount == 0.0f || knob == nullptr) {
        return;
    }
    if (base_ < 0) {
        base_ = *knob;
        base_track_ = session_->track;
    }
    *knob = static_cast<std::uint8_t>(std::clamp(base_ + static_cast<int>(amount * 64.0f), 0, kKnobMax));
}

bool JoyPlayer::event(const SDL_Event& event) {
    if (!on_) {
        return false;
    }
    if (event.type == SDL_CONTROLLERBUTTONDOWN || event.type == SDL_CONTROLLERBUTTONUP) {
        const bool pressed = event.type == SDL_CONTROLLERBUTTONDOWN;
        const int number = button_number(event.cbutton.button);
        if (number >= 0) {
            pressed ? press(static_cast<std::size_t>(number)) : release(static_cast<std::size_t>(number));
            return true;
        }
        const bool left = event.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER;
        if (left || event.cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) {
            octave_ = std::clamp(octave_ + (!pressed ? 0 : left ? -1 : 1), -3, 3);
            return true;
        }
        return false;
    }
    if (event.type != SDL_CONTROLLERAXISMOTION) {
        return false;
    }
    const float value = beyond(std::clamp(static_cast<float>(event.caxis.value) / 32767.0f, -1.0f, 1.0f));
    switch (event.caxis.axis) {
    case SDL_CONTROLLER_AXIS_LEFTX: bend(value); return true;
    case SDL_CONTROLLER_AXIS_LEFTY: brighten(-value); return true;
    case SDL_CONTROLLER_AXIS_TRIGGERLEFT: chord_ = value > 0.3f; return true;
    case SDL_CONTROLLER_AXIS_TRIGGERRIGHT: accent_ = value > 0.3f; return true;
    default: return false;
    }
}

std::string JoyPlayer::about() const {
    return std::string("PLAYING ") + machine_name(session_->studio.song().tracks[static_cast<std::size_t>(session_->track)].machine)
        + "   OCTAVE " + (octave_ > 0 ? "+" : "") + std::to_string(octave_) + (chord_ ? "   CHORD" : "") + (accent_ ? "   ACCENT" : "");
}

} // namespace chipisizer
