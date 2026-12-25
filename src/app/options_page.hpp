#ifndef CHIPISIZER_APP_OPTIONS_PAGE_HPP
#define CHIPISIZER_APP_OPTIONS_PAGE_HPP

#include "app/page.hpp"
#include "app/settings.hpp"

#include <functional>
#include <string>
#include <vector>

namespace chipisizer {

class OptionsPage : public Page {
public:
    OptionsPage(Session& session, PlayerSettings& settings) : Page(session), settings_(settings) {}

    // The music folders to choose from, and what happens then.
    void set_folders(std::vector<std::string> folders) { folders_ = std::move(folders); }
    std::function<void()> on_folder;
    std::function<void()> on_quit;

    void draw(Ui& ui, const Area& area) override;
    void act(int id, Act act) override;
    void change(int id, int amount) override;
    bool is_value(int id) const override;
    int first_focus() const override { return kFirst; }
    std::string help(int id) const override;

private:
    static constexpr int kFirst = 10; // + row
    PlayerSettings& settings_;
    std::vector<std::string> folders_;
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_OPTIONS_PAGE_HPP
