// Chipisizer on the Switch.  Everything it reads and writes is next to the NRO.
#include "console.hpp"
#include "platform/paths.hpp"
#include "app/app.hpp"

#include <switch.h>

#include <string>

namespace {

using chipisizer::PlayerThread;

// Programs have three cores, the system keeps the fourth.  The picture stays on core 0, the
// sound is on core 2, and core 1 helps it with the machines.  Reading folders waits for both.
void choose_core(PlayerThread thread) {
    recca::switch_port::move_to_core(thread == PlayerThread::kScanner || thread == PlayerThread::kHelper ? 1 : 2);
    if (thread != PlayerThread::kScanner) { // lower numbers go first
        svcSetThreadPriority(CUR_THREAD_HANDLE, thread == PlayerThread::kOutput ? 0x20 : 0x2B);
    }
}

} // namespace

int main(int argc, char** argv) {
    using recca::platform::join_path;
    const std::string folder = recca::switch_port::nro_directory(argc > 0 ? argv[0] : nullptr);
    chipisizer::PlayerSetup setup;
    // Recca NX can share its music.
    setup.music_directories = {join_path(folder, "music"), "sdmc:/switch/ReccaNX/music",
                               "sdmc:/music"};
    setup.settings_path = join_path(folder, "chipisizer.cfg");
    setup.favorites_path = join_path(folder, "favorites.txt");
    setup.beats_path = join_path(folder, "bytebeats.txt");
    setup.log_path = join_path(folder, "chipisizer.log");
    setup.swapped_pad_names = true;
    setup.on_thread_start = choose_core;
    setup.ask_text = recca::switch_port::ask_text;
    setup.window_size = recca::switch_port::screen_size;
    setup.roots = {"sdmc:/"};
    setup.motion = [](bool sensors) {
        const recca::switch_port::Moves moves = recca::switch_port::read_moves(sensors);
        chipisizer::Motion motion;
        motion.there = moves.there;
        motion.tilt_x = moves.tilt_x;
        motion.tilt_y = moves.tilt_y;
        motion.shake = moves.shake;
        motion.left_sl = moves.left_sl;
        motion.left_sr = moves.left_sr;
        motion.right_sl = moves.right_sl;
        motion.right_sr = moves.right_sr;
        return motion;
    };
    setup.rumble = recca::switch_port::rumble;
    // The screen stays on while music plays, and the music goes on behind the HOME menu.
    setup.on_playing = [](bool plays) { appletSetMediaPlaybackState(plays); };
    appletSetFocusHandlingMode(AppletFocusHandlingMode_NoSuspend);
    const int result = chipisizer::run_player(setup);
    appletSetMediaPlaybackState(false);
    recca::switch_port::rumble(0.0f);
    recca::switch_port::stop_moves();
    return result;
}
