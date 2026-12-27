#ifndef RECCA_PLATFORM_JUKEBOX_PAGE_HPP
#define RECCA_PLATFORM_JUKEBOX_PAGE_HPP

#include "platform/canvas.hpp"
#include "platform/jukebox_player.hpp"
#include "platform/theme.hpp"
#include "platform/ui_parts.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace recca::platform {

// What the program has to do after a key on the page.
enum class PageAction {
    kNone,     // the key means nothing here
    kDone,
    kFind,     // ask for a text to look for
    kFavorite, // mark the track
    kEdit,     // let the user change the formula that plays
    kBeatChosen, // keep the player's beat_choices()
    kMenu,     // what can be done with the track
    kSize, kPad, kTime, // the next size of the player; the pad comes or goes; the other time
};

// The jukebox on the screen, on a sheet that the caller draws: the list, or a large picture
// of what plays, with its text if it is a formula.
class JukeboxPage {
public:
    // Its spots on the canvas, see kKeySpot
    static constexpr int kRowSpot = 1000000;   // + row of the list
    static constexpr int kButtonSpot = 200000; // + button
    static constexpr int kChoiceSpot = 210000; // + 2 * focus, and 1 more for the right half
    static constexpr int kPictureSpot = 220000;
    static constexpr int kCodeSpot = 220001;
    static constexpr int kBarSpot = 220002; // how far the track is
    static constexpr int kTimeSpot = 220003;

    enum class View { kSpectrum, kWave, kBanner, kDiagram, kCount };

    // While the formula is being typed
    struct Editing {
        std::string text;
        std::size_t cursor = 0;
        std::string error; // of the formula as it is now
    };

    // How the list is drawn.  The player is a strip with the time, the bar and the buttons.  Below it are
    // two pictures of the sound, then what the list shows and the list, and a pad beside them.
    struct Look {
        int size = 1;           // no pictures and a longer list; normal; large pictures
        bool time_left = false; // instead of the time that went by
        float side = 0.0f;      // kept free at the right of the list
    };
    static constexpr int kSizes = 3;
    void set_look(const Look& look) { look_ = look; }
    // The place for it on the whole screen, with room for a player of that size
    static PageLayout with_size(PageLayout page, int size);
    static Area side_area(const PageLayout& page, float side);
    // A finger on the bar: where the track would go on, 0..1; below 0 for no finger.
    void set_slide(float part) { slide_ = part; }
    float slide() const { return slide_; }

    void advance(float elapsed) { time_ += elapsed; }
    PageAction press(JukeboxPlayer& player, JukeboxOptions& options, UiKey key);
    // A tap on one of those.
    PageAction tap(JukeboxPlayer& player, JukeboxOptions& options, int spot);
    void scroll_code(int lines) { first_line_ = first_line_ + lines > 0 ? first_line_ + lines : 0; }
    bool shows_view() const { return view_open_; }
    void show_view(bool open) { view_open_ = open; }

    // How long the list is on the screen; tell the jukebox with set_page_rows().
    static std::size_t rows_shown(const PageLayout& page);
    // In the header: what plays, or another title.  left: where the space for it starts.
    void draw_title(Canvas& canvas, const Theme& theme, const PageLayout& page, const Jukebox& jukebox,
                    const std::string& otherwise, float left);
    // The player at the top, then what the list shows, then the list.
    void draw(Canvas& canvas, const Theme& theme, const PageLayout& page, const JukeboxPlayer& player,
              const JukeboxOptions& options, const Editing* editing = nullptr) const;
    // The buttons, with what B does while no folder is open.  message: instead of the help
    void draw_footer(Canvas& canvas, const Theme& theme, const PageLayout& page, const JukeboxPlayer& player,
                     const char* back, const std::string& message = "") const;

private:
    float time_ = 0.0f;
    float title_since_ = 0.0f;
    std::uint32_t starts_ = 0;
    bool view_open_ = false;
    View view_ = View::kSpectrum;
    int first_line_ = 0; // of the formula
    Look look_;
    float slide_ = -1.0f;

    PageAction press_view(JukeboxPlayer& player, UiKey key);
    void draw_list(Canvas& canvas, const Theme& theme, const PageLayout& page, const JukeboxPlayer& player,
                   const JukeboxOptions& options) const;
    void draw_player(Canvas& canvas, const Theme& theme, const PageLayout& page, const JukeboxPlayer& player,
                     const JukeboxOptions& options) const;
    void draw_pictures(Canvas& canvas, const Theme& theme, const Area& area, const JukeboxPlayer& player) const;
    void draw_picture(Canvas& canvas, const Theme& theme, const JukeboxPlayer& player, const Area& inside) const;
    void draw_bar(Canvas& canvas, const Theme& theme, const Area& area, const JukeboxPlayer& player,
                  const JukeboxOptions& options) const;
    void draw_view(Canvas& canvas, const Theme& theme, const PageLayout& page, const JukeboxPlayer& player,
                   const JukeboxOptions& options, const Editing* editing) const;
};

// Pictures of a formula: its values as steps, and columns of 256 values each
void draw_beat_wave(Canvas& canvas, const Theme& theme, const recca::Bytebeat& beat, const Area& area);
void draw_beat_diagram(Canvas& canvas, const Theme& theme, const recca::Bytebeat& beat, const Area& area);

} // namespace recca::platform

#endif // RECCA_PLATFORM_JUKEBOX_PAGE_HPP
