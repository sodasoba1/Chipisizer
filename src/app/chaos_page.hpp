#ifndef CHIPISIZER_APP_CHAOS_PAGE_HPP
#define CHIPISIZER_APP_CHAOS_PAGE_HPP

#include "app/page.hpp"

#include <vector>

namespace chipisizer {

// A pad with two directions: effects on the toys or on all that sounds, or notes of a machine.
class ChaosPage : public Page {
public:
    // studio: next to the pad are the tracks and patterns of ReBirth instead of the toys.
    explicit ChaosPage(Session& session, bool studio = false) : Page(session), studio_(studio) {}

    void draw(Ui& ui, const Area& area) override;
    void act(int id, Act act) override;
    void change(int id, int amount) override;
    bool is_value(int id) const override;
    bool down(std::int64_t finger, int id, Point at) override;
    void drag(std::int64_t finger, int id, Point at) override;
    void up(std::int64_t finger) override;
    int first_focus() const override;
    std::string help(int id) const override;

    static constexpr int kPad = 10; // for down()
    void toggle_hold() { act(11, Act::kUse); }
    // Only the pad, for a page that has it next to other things
    void draw_pad(Ui& ui, const Area& pad, int spot);
    void next_effect(int direction);
    std::string effect() const;
    bool linked = false; // it bends all sections, for the help
    // A stick of a controller, -1..1, moves on the pad as long as it is not in its middle.
    void stick(float x, float y);
    bool held() const { return session_.hold; }
    Session& session() { return session_; }

private:
    struct Dot {
        Point at;
        float time;
    };

    bool studio_;
    bool notes_ = false; // instead of effects
    int player_ = -1;    // the track that plays them
    int degree_ = -1;    // that sounds
    int note_ = 60;      // and its note
    std::int64_t finger_ = -1;
    bool by_stick_ = false;
    std::vector<Dot> trail_;
    float time_ = 0.0f;

    void touch(Point at); // y goes down
    void leave();
    void check_player();
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_CHAOS_PAGE_HPP
