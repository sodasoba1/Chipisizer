#include "app/keys.hpp"

#include <algorithm>
#include <cstdlib>

namespace chipisizer {
namespace {

UiKey keyboard_key(SDL_Keycode key) {
    switch (key) {
    case SDLK_UP: return UiKey::kUp;
    case SDLK_DOWN: return UiKey::kDown;
    case SDLK_LEFT: return UiKey::kLeft;
    case SDLK_RIGHT: return UiKey::kRight;
    case SDLK_RETURN: case SDLK_KP_ENTER: return UiKey::kAccept;
    case SDLK_BACKSPACE: case SDLK_ESCAPE: return UiKey::kBack;
    case SDLK_MINUS: return UiKey::kSmaller;
    case SDLK_EQUALS: case SDLK_e: return UiKey::kLarger;
    case SDLK_SPACE: case SDLK_AUDIOPLAY: case SDLK_F5: return UiKey::kJoin;
    case SDLK_f: return UiKey::kFavorite;
    case SDLK_q: return UiKey::kLetterBefore;
    case SDLK_PAGEUP: return UiKey::kPageUp;
    case SDLK_PAGEDOWN: return UiKey::kPageDown;
    case SDLK_COMMA: case SDLK_AUDIOPREV: return UiKey::kPreviousMusic;
    case SDLK_PERIOD: case SDLK_AUDIONEXT: return UiKey::kNextMusic;
    case SDLK_TAB: case SDLK_F1: return UiKey::kMenu;
    default: return UiKey::kNone;
    }
}

UiKey button_key(Uint8 button, bool swapped) {
    switch (button) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return UiKey::kUp;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return UiKey::kDown;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return UiKey::kLeft;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return UiKey::kRight;
    case SDL_CONTROLLER_BUTTON_A: return swapped ? UiKey::kBack : UiKey::kAccept;
    case SDL_CONTROLLER_BUTTON_B: return swapped ? UiKey::kAccept : UiKey::kBack;
    case SDL_CONTROLLER_BUTTON_X: return swapped ? UiKey::kSmaller : UiKey::kLarger;
    case SDL_CONTROLLER_BUTTON_Y: return swapped ? UiKey::kLarger : UiKey::kSmaller;
    case SDL_CONTROLLER_BUTTON_BACK: return UiKey::kJoin;
    case SDL_CONTROLLER_BUTTON_START: return UiKey::kMenu;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return UiKey::kPreviousMusic;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return UiKey::kNextMusic;
    default: return UiKey::kNone;
    }
}

bool repeats(UiKey key) {
    return key == UiKey::kUp || key == UiKey::kDown || key == UiKey::kLeft
        || key == UiKey::kRight || key == UiKey::kPageUp || key == UiKey::kPageDown;
}

} // namespace

PlayerKeys::~PlayerKeys() {
    for (SDL_GameController* const pad : pads_) {
        SDL_GameControllerClose(pad);
    }
}

UiKey PlayerKeys::hold(UiKey key) {
    if (repeats(key)) {
        held_ = key;
        repeats_ = 0;
        repeat_at_ = SDL_GetTicks() + 350u;
    }
    return key;
}

UiKey PlayerKeys::release(UiKey key) {
    held_ = held_ == key ? UiKey::kNone : held_;
    return UiKey::kNone;
}

UiKey PlayerKeys::axis(const SDL_ControllerAxisEvent& event) {
    constexpr int kPressed = 20000;
    constexpr int kReleased = 12000;
    UiKey* held = &stick_;
    UiKey low = UiKey::kUp;
    UiKey high = UiKey::kDown;
    switch (event.axis) {
    case SDL_CONTROLLER_AXIS_LEFTY: break;
    case SDL_CONTROLLER_AXIS_LEFTX: low = UiKey::kLeft; high = UiKey::kRight; break;
    case SDL_CONTROLLER_AXIS_TRIGGERLEFT: held = &trigger_; high = UiKey::kPageUp; break;
    case SDL_CONTROLLER_AXIS_TRIGGERRIGHT: held = &trigger_; high = UiKey::kPageDown; break;
    default: return UiKey::kNone;
    }
    if (*held == UiKey::kNone && std::abs(static_cast<int>(event.value)) > kPressed) {
        *held = event.value < 0 ? low : high;
        return hold(*held);
    }
    if ((*held == low || *held == high) && std::abs(static_cast<int>(event.value)) < kReleased) {
        (void)release(*held);
        *held = UiKey::kNone;
    }
    return UiKey::kNone;
}

UiKey PlayerKeys::handle_event(const SDL_Event& event) {
    switch (event.type) {
    case SDL_CONTROLLERDEVICEADDED:
        if (SDL_GameController* const pad = SDL_GameControllerOpen(event.cdevice.which)) {
            pads_.push_back(pad);
        }
        return UiKey::kNone;
    case SDL_CONTROLLERDEVICEREMOVED: {
        SDL_GameController* const pad = SDL_GameControllerFromInstanceID(event.cdevice.which);
        const auto found = std::find(pads_.begin(), pads_.end(), pad);
        if (pad != nullptr && found != pads_.end()) {
            pads_.erase(found);
            SDL_GameControllerClose(pad);
        }
        stick_ = trigger_ = held_ = UiKey::kNone;
        return UiKey::kNone;
    }
    case SDL_CONTROLLERBUTTONDOWN: return hold(button_key(event.cbutton.button, swapped_names_));
    case SDL_CONTROLLERBUTTONUP: return release(button_key(event.cbutton.button, swapped_names_));
    case SDL_CONTROLLERAXISMOTION: return axis(event.caxis);
    case SDL_KEYDOWN: {
        const UiKey key = keyboard_key(event.key.keysym.sym);
        return event.key.repeat == 0 || repeats(key) ? key : UiKey::kNone;
    }
    default: return UiKey::kNone;
    }
}

UiKey PlayerKeys::repeat(Uint32 now_ms) {
    if (held_ == UiKey::kNone || static_cast<Sint32>(now_ms - repeat_at_) < 0) {
        return UiKey::kNone;
    }
    repeat_at_ = now_ms + (++repeats_ > 12 ? 40u : 90u);
    return held_;
}

} // namespace chipisizer
