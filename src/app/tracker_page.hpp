#ifndef CHIPISIZER_APP_TRACKER_PAGE_HPP
#define CHIPISIZER_APP_TRACKER_PAGE_HPP

#include "app/page.hpp"

#include <array>

namespace chipisizer {

// All eight tracks side by side, time runs down.  Each step has a note and an effect.
class TrackerPage : public Page {
public:
    explicit TrackerPage(Session& session) : Page(session) {}

    void draw(Ui& ui, const Area& area) override;
    void act(int id, Act act) override;
    void change(int id, int amount) override;
    bool is_value(int id) const override;
    bool taps_change(int id) const override;
    bool grabs(int id) const override;
    float distance(int id) const override;
    bool down(std::int64_t finger, int id, Point at) override;
    void up(std::int64_t finger) override;
    int first_focus() const override;
    std::string help(int id) const override;
    bool play_key(SDL_Keycode key, bool pressed) override;

private:
    int track_ = 0; // the cursor, for fingers and the keyboard of a PC
    int step_ = 0;
    bool effect_ = false; // on the right half of a cell
    int jump_ = 1;        // steps that a new note moves the cursor
    int octave_ = 4;
    int last_note_ = 60;
    std::int64_t finger_ = -1; // on the keys below
    int sounding_ = -1;
    std::array<synth::Pattern, synth::kTracks> copied_{};
    bool has_copy_ = false;

    synth::Step& cell(int track, int step);
    void enter(int note);
    void enter_drum(int drum);
    void next();
    void go(int id);
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_TRACKER_PAGE_HPP
