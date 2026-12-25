#ifndef CHIPISIZER_APP_SOUND_PAGE_HPP
#define CHIPISIZER_APP_SOUND_PAGE_HPP

#include "app/page.hpp"
#include "app/settings.hpp"

namespace chipisizer {

// What the sound passes on its way out: the machine that it comes from, a rack of effects, and
// what single chips can do.
class SoundPage : public Page {
public:
    SoundPage(Session& session, PlayerSettings& settings) : Page(session), settings_(settings) {}

    void draw(Ui& ui, const Area& area) override;
    void act(int id, Act act) override;
    void change(int id, int amount) override;
    bool is_value(int id) const override;
    float distance(int id) const override;
    int first_focus() const override;
    std::string help(int id) const override;

private:
    PlayerSettings& settings_;
    int preset() const; // that the knobs are like, or -1
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_SOUND_PAGE_HPP
