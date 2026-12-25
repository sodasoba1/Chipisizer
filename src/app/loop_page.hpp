#ifndef CHIPISIZER_APP_LOOP_PAGE_HPP
#define CHIPISIZER_APP_LOOP_PAGE_HPP

#include "app/page.hpp"

#include <functional>
#include <map>

namespace chipisizer {

// Builds a piece out of synths by hand: a loop of one to eight bars with eight layers.  Each has
// a synth of its own, which the other pages of the section change while the loop goes on.
class LoopPage : public Page {
public:
    explicit LoopPage(Session& session) : Page(session) {}

    static void prepare(Session& session); // the synths that it starts with

    void draw(Ui& ui, const Area& area) override;
    void act(int id, Act act) override;
    void change(int id, int amount) override;
    bool is_value(int id) const override;
    float distance(int id) const override;
    int first_focus() const override;
    std::string help(int id) const override;
    bool down(std::int64_t finger, int id, Point at) override;
    void drag(std::int64_t finger, int id, Point at) override;
    void up(std::int64_t finger) override;
    bool play_key(SDL_Keycode key, bool pressed) override;
    void toggle();
    bool has_notes() const;

    std::function<void()> on_send; // all of it to ReBirth

private:
    static constexpr int kPads = 16;
    int octave_ = 0;
    int beat_ = 0;
    bool in_scale_ = true;
    std::map<std::int64_t, int> keys_; // fingers and their notes
    std::pair<int, float> lit_{-1, 0.0f};
    float time_ = 0.0f;

    int bars() const { return static_cast<int>(session_.studio.song().order.size()); }
    void set_bars(int bars);
    void choose_beat(int beat);
    int note_of(int key) const;
    void press(std::int64_t finger, int key, bool accent);
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_LOOP_PAGE_HPP
