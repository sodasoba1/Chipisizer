#ifndef CHIPISIZER_APP_KEYS_HPP
#define CHIPISIZER_APP_KEYS_HPP

#include "platform/ui_key.hpp"

#include <SDL.h>

#include <vector>

namespace chipisizer {

namespace platform = recca::platform;

using platform::UiKey;

// What a key or a button means to the player.  L and R are kPreviousMusic and kNextMusic,
// + is kMenu and - is kJoin.
class PlayerKeys {
public:
    PlayerKeys() = default;
    ~PlayerKeys();
    PlayerKeys(const PlayerKeys&) = delete;
    PlayerKeys& operator=(const PlayerKeys&) = delete;

    // SDL calls the lower face button A, a Switch calls it B.
    void set_swapped_names(bool swapped) { swapped_names_ = swapped; }
    UiKey handle_event(const SDL_Event& event);
    // Repeats a held direction or page button.  Call once per frame.
    UiKey repeat(Uint32 now_ms);

private:
    std::vector<SDL_GameController*> pads_;
    bool swapped_names_ = false;
    UiKey stick_ = UiKey::kNone;
    UiKey trigger_ = UiKey::kNone;
    UiKey held_ = UiKey::kNone; // on a controller; SDL repeats those of the keyboard
    int repeats_ = 0;
    Uint32 repeat_at_ = 0;

    UiKey hold(UiKey key);
    UiKey release(UiKey key);
    UiKey axis(const SDL_ControllerAxisEvent& event);
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_KEYS_HPP
