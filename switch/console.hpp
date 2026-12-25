#ifndef RECCA_SWITCH_CONSOLE_HPP
#define RECCA_SWITCH_CONSOLE_HPP

#include <string>

namespace recca::switch_port {

// Returns the NRO folder without a trailing slash ("sdmc:/switch"), or
// "sdmc:/" for the card root and when argv[0] has no usable device path.
std::string nro_directory(const char* argv0);

// Moves the calling thread, if the program may use that core.
void move_to_core(int core);

// As many pixels as the screen has.  SDL changes the size of the window when the console
// is put into the dock or taken out.
void screen_size(int& width, int& height);

// The system's keyboard, over the picture.  It takes at most 500 letters.
bool ask_text(std::string& text, const char* guide, int most_letters);

// What the Joy-Con or a Pro Controller know besides their sticks and large buttons.  Tilting
// counts from how they were held when sensors was first true.
struct Moves {
    bool there = false;
    float tilt_x = 0.0f; // -1..1
    float tilt_y = 0.0f;
    float shake = 0.0f;  // in g, without the weight
    bool left_sl = false;
    bool left_sr = false;
    bool right_sl = false;
    bool right_sr = false;
};
Moves read_moves(bool sensors);
void stop_moves(); // before the program ends
void rumble(float strength); // 0..1

} // namespace recca::switch_port

#endif // RECCA_SWITCH_CONSOLE_HPP
