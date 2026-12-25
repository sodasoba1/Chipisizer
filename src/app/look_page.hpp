#ifndef CHIPISIZER_APP_LOOK_PAGE_HPP
#define CHIPISIZER_APP_LOOK_PAGE_HPP

#include "app/page.hpp"
#include "app/settings.hpp"

namespace chipisizer {

// Themes, colors of one's own, and the letters
class LookPage : public Page {
public:
    LookPage(Session& session, PlayerSettings& settings) : Page(session), settings_(settings) {}

    void draw(Ui& ui, const Area& area) override;
    void act(int id, Act act) override;
    void change(int id, int amount) override;
    bool is_value(int id) const override;
    int first_focus() const override;
    std::string help(int id) const override;

private:
    PlayerSettings& settings_;
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_LOOK_PAGE_HPP
