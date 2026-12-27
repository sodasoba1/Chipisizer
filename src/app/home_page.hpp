#ifndef CHIPISIZER_APP_HOME_PAGE_HPP
#define CHIPISIZER_APP_HOME_PAGE_HPP

#include "app/page.hpp"

#include <array>
#include <functional>
#include <string>
#include <vector>

namespace chipisizer {

// The menu: a large card for each section, and what it does at the moment.
class HomePage : public Page {
public:
    static constexpr int kCards = 4;

    explicit HomePage(Session& session);

    void draw(Ui& ui, const Area& area) override;
    void act(int id, Act act) override;
    int first_focus() const override;
    std::string help(int id) const override;

    std::array<std::string, kCards> sounds; // what each plays; empty for nothing
    bool patching = false;
    std::function<void(int card)> on_open; // kCards for the options
    std::function<void()> on_patching;
    std::function<void()> on_exit;

private:
    std::array<std::vector<std::string>, kCards> titles_; // in large letters
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_HOME_PAGE_HPP
