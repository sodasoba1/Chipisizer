#ifndef CHIPISIZER_APP_SESSION_HPP
#define CHIPISIZER_APP_SESSION_HPP

#include "synth/chaos.hpp"
#include "synth/studio.hpp"
#include "synth/toys.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace chipisizer {

// One instrument with a sound of its own: its studio, what is being edited, and songs in files.
// The synths, ReBirth and the toys have one each, so none of them starts another one.
struct Session {
    Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    bool solo = false; // only the machine on track 1 counts, without patterns
    synth::Studio studio;
    synth::Arpeggiator arp; // between the keys and the machine
    synth::Toys toys;
    int toy_track = -1; // what the toys play on; -1 for the first that fits
    int toy_drums = -1;
    int toy_octave = 0;
    synth::Chaos chaos;
    int track = 1;   // that the pages show
    int pattern = 0;
    int root = 9;    // of the scale: A
    int scale = 0;   // in synth::kScales
    bool loops = false;  // the patterns of the song go around: notes by hand go to the nearest step and are held
    bool record = false; // what is played by hand goes into the pattern
    bool hold = false;   // the pad stays where the finger left it

    std::string folder; // of songs in files; empty -> none can be saved
    std::vector<std::string> files; // names of the songs there

    // Does slow work on another thread.
    std::function<void(std::function<void()>)> later;
    // Lets the user change a text, and calls done with it.
    std::function<void(const std::string& text, std::function<void(std::string)> done)> ask;

    synth::Song& song() { return studio.song(); }
    synth::Track& current() { return song().tracks[static_cast<std::size_t>(track)]; }
    synth::Pattern& steps() { return current().patterns[static_cast<std::size_t>(pattern)]; }
    int first_drums() const;  // the first track with a drum machine, or -1
    int first_melody() const; // the first one without

    void toggle_play(bool song);
    bool sounds_alone() const { return studio.playing() || toys.any() || (arp.on() && arp.plays()); }
    void silence(); // all that goes on by itself ends
    void run_toy(int toy); // or stops it
    void next_machine(int on_track, int direction); // of the same kind, or any if solo
    void next_preset(int direction);
    void show_pattern(int number); // and plays it next, unless the song plays
    void follow(); // once for each picture: shows what the song plays

    // Call before a change that UNDO can take back.
    void remember();
    void undo();
    bool can_undo() const { return !undo_.empty(); }

    void load(synth::Song song);
    void list_files();
    bool load_file(const std::string& name);
    void save_file();
    void save_sound(); // as a WAV file

    // By hand: heard at once, and written into the pattern while recording.
    void hit(int on_track, int drum, bool accent);
    void key(int on_track, int note, bool accent); // through the arpeggiator, if it is on
    void key_up(int on_track, int note);
    void tap(int on_track, int note, bool accent, float steps); // goes up by itself
    void keys_off(int on_track);
    int melody_for_toys();
    int drums_for_toys();

    // Sounds in files, for all machines
    struct Sound {
        std::string name;
        synth::Track track; // its machine, knobs and patch
    };
    std::vector<Sound> sounds;
    std::string bank_name; // of a SysEx file that was opened
    std::vector<synth::FmPatch> bank;
    std::string sounds_folder() const;
    void list_sounds();
    void save_sound_as(const std::string& name);
    bool open_sound_file(const std::string& path); // .patch or .syx
    void use_sound(const synth::Track& from);      // on the track that is shown

    // A line at the bottom for a moment
    void say(std::string text);
    std::string message;
    float message_left = 0.0f; // seconds

    std::uint32_t chance(); // another number each time

private:
    std::vector<synth::Song> undo_;
    std::uint32_t chance_ = 1u;
    int arp_track_ = 0;
    int held_note_ = 0; // that is being recorded, until its key goes up
    int held_track_ = 0;

    synth::Step* step_by_hand(int on_track); // where something played now is written
    void hold_on();

    void write_note(int on_track, int note, bool accent);
    void check_clock();
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_SESSION_HPP
