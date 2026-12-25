#ifndef CHIPISIZER_APP_PADS_PAGE_HPP
#define CHIPISIZER_APP_PADS_PAGE_HPP

#include "app/page.hpp"

#include <array>
#include <map>

namespace chipisizer {

// Drum pads and a keyboard, to play with fingers.
class PadsPage : public Page {
public:
    explicit PadsPage(Session& session) : Page(session) {}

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

private:
    static constexpr int kKeys = 32; // most of them on the screen
    static constexpr std::int64_t kController = -100; // its finger

    int drums_ = -1; // the tracks that they play
    int melody_ = -1;
    int octave_ = 3;
    bool in_scale_ = false; // pads with the notes of the scale instead of a piano
    struct Held {
        int key;
        int note;
    };
    std::map<std::int64_t, Held> fingers_;
    std::array<float, synth::kDrums> lit_{}; // times when they were hit
    float time_ = 0.0f;

    int note_of(int key) const;
    void check_tracks();
    void press(std::int64_t finger, int key, bool accent);
    void hit(int drum, bool accent);
    int next_track(int track, int direction, bool drums) const;
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_PADS_PAGE_HPP
