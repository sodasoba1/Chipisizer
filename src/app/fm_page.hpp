#ifndef CHIPISIZER_APP_FM_PAGE_HPP
#define CHIPISIZER_APP_FM_PAGE_HPP

#include "app/page.hpp"

#include <map>

namespace chipisizer {

// Everything in a patch of the FM-1, with keys to hear it.
class FmPage : public Page {
public:
    explicit FmPage(Session& session) : Page(session) {}

    void draw(Ui& ui, const Area& area) override;
    void act(int id, Act act) override;
    void change(int id, int amount) override;
    bool is_value(int id) const override;
    float distance(int id) const override;
    bool down(std::int64_t finger, int id, Point at) override;
    void drag(std::int64_t finger, int id, Point at) override;
    void up(std::int64_t finger) override;
    int first_focus() const override;
    std::string help(int id) const override;
    bool play_key(SDL_Keycode key, bool pressed) override;
    void open() override;

private:
    int operator_ = 1; // 1..6; 0 is what all of them share
    int octave_ = 4;
    std::map<std::int64_t, int> keys_; // fingers and their notes
    std::int64_t shaper_ = -1;         // the finger on the envelope, and the point that it holds
    int point_ = 0;

    bool ready() const;
    synth::FmPatch& patch() { return session_.current().fm; }
    void press(std::int64_t finger, int key, bool accent);
    void shape(Point at);
    void draw_algorithm(Ui& ui, const Area& area);
    void draw_envelope(Ui& ui, const Area& area);
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_FM_PAGE_HPP
