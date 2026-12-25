#ifndef CHIPISIZER_APP_MENU_PAGE_HPP
#define CHIPISIZER_APP_MENU_PAGE_HPP

#include "app/page.hpp"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace chipisizer {

// A sheet over another page with things to do, one below the other.  Whoever opens it says which.
class MenuPage : public Page {
public:
    struct Item {
        std::string name;
        std::string value;
        std::string help;
        std::function<void()> use;       // A, or a tap
        std::function<void(int)> change; // left and right
    };
    struct Sheet {
        std::string title;
        std::vector<Item> items;
    };
    static constexpr int kOutside = 170001; // a tap there closes it

    explicit MenuPage(Session& session) : Page(session) {}

    bool is_open() const { return static_cast<bool>(sheet_); }
    // sheet: called for each picture, so it always shows how things are.
    void show(std::function<Sheet()> sheet, std::function<void()> on_back = {});
    void close() { sheet_ = nullptr; }

    void draw(Ui& ui, const Area& area) override;
    void act(int id, Act act) override;
    void change(int id, int amount) override;
    bool is_value(int id) const override;
    bool grabs(int) const override { return false; }
    bool slides(int id) const override { return is_value(id); }
    float row_height(int id) const override;
    void scroll(int id, int rows) override;
    int edge(int id, int down) override;
    bool back() override;
    int take_focus() override { return std::exchange(focus_, -1); }
    int first_focus() const override;
    std::string help(int id) const override;

private:
    std::function<Sheet()> sheet_;
    std::function<void()> on_back_; // to the sheet before; without it B closes
    Sheet now_;
    int first_ = 0;
    int shown_ = 1;
    int focus_ = -1;

    const Item* item(int id) const;
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_MENU_PAGE_HPP
