#ifndef CHIPISIZER_APP_APP_HPP
#define CHIPISIZER_APP_APP_HPP

#include <functional>
#include <string>
#include <vector>

namespace chipisizer {


enum class PlayerThread { kSound, kOutput, kScanner, kHelper };

// What the Joy-Con know besides their buttons and sticks
struct Motion {
    bool there = false;
    float tilt_x = 0.0f; // -1..1, right is more
    float tilt_y = 0.0f; // the screen towards the player is more
    float shake = 0.0f;  // how hard it is moved, in g
    // The buttons on the rails, of each Joy-Con
    bool left_sl = false;
    bool left_sr = false;
    bool right_sl = false;
    bool right_sr = false;
};

struct PlayerSetup {
    std::string name = "CHIPISIZER";
    // The first of these folders that is there.  If none is, the first one is made.
    std::vector<std::string> music_directories;
    std::string settings_path;  // empty -> not saved
    std::string favorites_path; // empty -> not saved
    std::string beats_path;     // chosen rates of bytebeats; empty -> not saved
    std::string log_path;       // empty -> none
    bool swapped_pad_names = false; // see PlayerKeys
    bool fullscreen = false;
    // Runs on each helper thread as it starts, for example to choose a CPU core.
    std::function<void(PlayerThread)> on_thread_start;
    // Where a way up ends on the FILES page; empty -> /
    std::vector<std::string> roots;
    // sensors: they need power, so only when something uses them
    std::function<Motion(bool sensors)> motion;
    std::function<void(float strength)> rumble; // 0..1
    // Lets the user type; without this the player does it in its own window.
    std::function<bool(std::string& text, const char* guide, int most_letters)> ask_text;
    // Tells whether music plays, for example to keep the console awake.
    std::function<void(bool plays)> on_playing;
    // The size of the window at the start, when it has to fit a screen.
    std::function<void(int& width, int& height)> window_size;
};

// Returns the exit code of the program.
int run_player(const PlayerSetup& setup);

} // namespace chipisizer

#endif // CHIPISIZER_APP_APP_HPP
