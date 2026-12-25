#ifndef CHIPISIZER_APP_SONG_PAGE_HPP
#define CHIPISIZER_APP_SONG_PAGE_HPP

#include "app/page.hpp"

#include <cstddef>
#include <functional>

namespace chipisizer {

// The order of the patterns, and songs in files.
class SongPage : public Page {
public:
    explicit SongPage(Session& session) : Page(session) {}

    void draw(Ui& ui, const Area& area) override;
    void act(int id, Act act) override;
    void change(int id, int amount) override;
    bool is_value(int id) const override;
    bool taps_change(int) const override { return false; }
    int first_focus() const override;
    std::string help(int id) const override;
    std::function<void()> on_import; // choose a module

private:
    int place_ = 0;  // in the order
    int block_ = 0;  // of 64 places that are shown
    int followed_ = -1;
    int first_ = 0;  // of the songs that are shown
    int shown_ = 1;

    int song_count() const;
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_SONG_PAGE_HPP
