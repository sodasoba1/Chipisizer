#ifndef CHIPISIZER_APP_UI_HPP
#define CHIPISIZER_APP_UI_HPP

#include "platform/canvas.hpp"
#include "platform/theme.hpp"

#include <functional>
#include <string>
#include <vector>

namespace chipisizer {

using recca::platform::Area;
using recca::platform::Canvas;
using recca::platform::Color;
using recca::platform::Font;
using recca::platform::Point;
using recca::platform::Theme;

// What can happen to a thing on a page.  Fingers, the mouse, the keyboard and a controller
// all end up here, so a page handles each of its things once.
enum class Act {
    kUse,    // A, or a tap
    kSecond, // Y
    kThird,  // X
};

// Draws the things of the instrument pages and tells the canvas where they are.  A thing has
// a number that its page chooses, below kPageSpots.
class Ui {
public:
    static constexpr int kPageSpots = 100000;

    Ui(Canvas& canvas_, const Theme& theme_, int focus, bool shows_focus, bool grabbed, float time_)
        : canvas(canvas_), theme(theme_), time(time_), focus_(focus), shows_focus_(shows_focus),
          grabbed_(grabbed) {}

    Canvas& canvas;
    const Theme& theme;
    float time; // seconds, for things that move

    bool focused(int id) const { return shows_focus_ && id == focus_; }
    // The place, and a frame around it if a controller is on it.  Call after drawing it.
    void place(const Area& area, int id, float radius = 4.0f);

    void button(const Area& area, int id, const std::string& text, bool lit);
    void button(const Area& area, int id, const std::string& text, bool lit, Color color);
    // A name and a value that change() moves up and down
    void value(const Area& area, int id, const std::string& name, const std::string& text);
    // The same as a round knob; amount 0..1
    void knob(const Area& area, int id, const std::string& name, const std::string& text, float amount,
              Color color);
    // Two octaves of keys and the next C; spot + key is where each is
    static constexpr int kPianoKeys = 25;
    void piano(const Area& area, int spot, const std::function<bool(int)>& held, Color color);
    // Words in lines that fit; returns where the next line would be.
    float paragraph(const Area& area, Font font, float line, const std::string& text, Color color);
    void label(const Area& area, Font font, const std::string& text, Color color); // in its middle

private:
    int focus_;
    bool shows_focus_;
    bool grabbed_;
};

// A color for each track of the studio.
Color track_color(int track);

// The nearest thing in a direction, for a controller; id itself if there is none.
int next_spot(const std::vector<Canvas::Spot>& spots, int id, int right, int down);
// What is under a point, the last one drawn first; nullptr for nothing.
const Canvas::Spot* spot_at(const std::vector<Canvas::Spot>& spots, Point point);
const Canvas::Spot* find_spot(const std::vector<Canvas::Spot>& spots, int id);

} // namespace chipisizer

#endif // CHIPISIZER_APP_UI_HPP
