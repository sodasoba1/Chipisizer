#ifndef CHIPISIZER_APP_BEAT_PAGE_HPP
#define CHIPISIZER_APP_BEAT_PAGE_HPP

#include "app/page.hpp"
#include "audio/beat_maker.hpp"
#include "platform/jukebox_player.hpp"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace chipisizer {

// Makes bytebeats by chance and changes the one that plays: each number and sign in it can be
// turned like a knob.  Lessons show how formulas work.
class BeatPage : public Page {
public:
    static constexpr int kCodeSpot = 170010; // behind the formula, for scrolling

    BeatPage(Session& session, recca::platform::JukeboxPlayer& player) : Page(session), player_(player) {}

    void draw(Ui& ui, const Area& area) override;
    void act(int id, Act act) override;
    void change(int id, int amount) override;
    bool is_value(int id) const override;
    bool taps_change(int id) const override;
    bool grabs(int id) const override;
    float distance(int id) const override;
    float row_height(int id) const override;
    void scroll(int id, int rows) override;
    int edge(int id, int down) override;
    void drag(std::int64_t finger, int id, Point at) override;
    int take_focus() override { return std::exchange(focus_, -1); }
    int first_focus() const override;
    std::string help(int id) const override;

    // Shows what a random beat is made of.
    void show_made(recca::BeatKind kind, int seed) {
        kind_ = kind;
        seed_ = seed;
    }
    // Starts a formula in the player.
    std::function<void(recca::BeatKind kind, int seed)> on_make;
    std::function<void(const recca::BeatFile& file, const std::string& name)> on_play;
    std::function<void()> on_type;    // the whole text
    std::function<void()> on_chosen;  // another rate or mode, to be kept
    std::function<void(int sound)> on_sound;
    int sound = 0; // see BeatSound

private:
    struct Placed {
        int line;
        float x;
        float width;
    };

    recca::platform::JukeboxPlayer& player_;
    recca::BeatKind kind_ = recca::BeatKind::kBreaks;
    int seed_ = 0;
    int lesson_ = 0;
    bool lessons_ = true; // the sheet is open
    bool started_ = false; // one of them was heard
    void play_lesson(int number);
    int token_ = 0; // that was chosen
    std::vector<recca::BeatToken> tokens_;
    std::vector<Placed> placed_;
    std::string parsed_; // the code that they are from
    std::vector<std::string> undo_;
    int undo_token_ = -1; // the last change, so that turning one number is one step back
    std::uint32_t starts_ = 0;
    std::string error_;
    int first_line_ = 0;
    int lines_shown_ = 1;
    int line_count_ = 1;
    int focus_ = -1;

    recca::BeatFile now() const;
    bool apply(const std::string& code, int token);
    void turn(int amount);
    void draw_code(Ui& ui, const Area& area, const std::string& code);
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_BEAT_PAGE_HPP
