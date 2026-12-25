#ifndef CHIPISIZER_APP_SOUNDS_PAGE_HPP
#define CHIPISIZER_APP_SOUNDS_PAGE_HPP

#include "app/page.hpp"

#include <functional>
#include <map>
#include <utility>

namespace chipisizer {

// One synth: which one, its sounds, all of its knobs and keys to play it.
class SoundsPage : public Page {
public:
    explicit SoundsPage(Session& session) : Page(session) {}

    void draw(Ui& ui, const Area& area) override;
    void act(int id, Act act) override;
    void change(int id, int amount) override;
    bool is_value(int id) const override;
    float distance(int id) const override;
    float row_height(int id) const override;
    void scroll(int id, int rows) override;
    int edge(int id, int down) override;
    int first_focus() const override;
    std::string help(int id) const override;
    void open() override;
    bool down(std::int64_t finger, int id, Point at) override;
    void drag(std::int64_t finger, int id, Point at) override;
    void up(std::int64_t finger) override;
    bool play_key(SDL_Keycode key, bool pressed) override;
    void hear();
    void show_machine(); // in the list, after it became another one

    // With patching its sound can go to ReBirth or to the toys.
    bool linked = false;
    std::function<void(bool toys)> on_send;

private:
    enum class From { kFactory, kMine, kBank };
    From from_ = From::kFactory;
    int first_machine_ = 0;
    int first_sound_ = 0;
    int shown_ = 1;

    int sound_count() const;
    void choose(int number);
    std::map<std::int64_t, int> keys_; // fingers and their notes
    std::pair<int, float> lit_{-1, 0.0f}; // the last drum, and when
    float time_ = 0.0f;
    int octave_ = 0;

    int note_of(int key) const;
    void press(std::int64_t finger, int key, bool accent);
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_SOUNDS_PAGE_HPP
