#ifndef CHIPISIZER_APP_STUDIO_PAGE_HPP
#define CHIPISIZER_APP_STUDIO_PAGE_HPP

#include "app/page.hpp"

#include <array>

namespace chipisizer {

// The tracks, the knobs of one of them and its steps.
class StudioPage : public Page {
public:
    explicit StudioPage(Session& session);

    void draw(Ui& ui, const Area& area) override;
    void act(int id, Act act) override;
    void change(int id, int amount) override;
    bool is_value(int id) const override;
    float distance(int id) const override;
    bool down(std::int64_t finger, int id, Point at) override;
    void drag(std::int64_t finger, int id, Point at) override;
    void up(std::int64_t finger) override;
    bool back() override;
    int first_focus() const override;
    std::string help(int id) const override;

    // Past the last row of notes there are others.
    int edge(int id, int down) override;
    void next_track(int direction);

private:
    std::array<int, synth::kTracks> lowest_{}; // note that each track's rows start with
    bool choosing_ = false;                    // the machine
    int brush_ = 0;                            // what a finger does to a step
    synth::Pattern copied_{};
    bool has_copy_ = false;
    std::int64_t painter_ = -1; // the finger that draws steps, and what it does
    bool paints_ = false;       // or wipes
    int painted_ = -1;

    int rows() const;
    int note_of(int row) const;
    bool is_set(int row, int step);
    void set(int row, int step, bool on);
    void draw_top(Ui& ui, const Area& area);
    void draw_tracks(Ui& ui, const Area& area);
    void draw_machine(Ui& ui, const Area& area);
    void draw_steps(Ui& ui, const Area& area);
    void draw_choice(Ui& ui, const Area& area);
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_STUDIO_PAGE_HPP
