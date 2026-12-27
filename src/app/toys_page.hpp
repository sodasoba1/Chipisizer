#ifndef CHIPISIZER_APP_TOYS_PAGE_HPP
#define CHIPISIZER_APP_TOYS_PAGE_HPP

#include "app/chaos_page.hpp"

#include <array>
#include <map>
#include <string>
#include <vector>

namespace chipisizer {

// A harp, cells that live, balls, planets, rings and shapes of drums, and large letters.
class ToysPage : public Page {
public:
    // pad: drawn next to the toys
    ToysPage(Session& session, ChaosPage& pad) : Page(session), pad_(pad) {}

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

    // A tilted console moves the balls.  -1..1
    void tilt(float x, float y);
    bool wants_tilt() const;
    void next_toy(int direction);
    void toggle(); // all of them stop, or the one that is shown runs

private:
    static constexpr int kStrings = 18;
    static constexpr int kBanner = static_cast<int>(synth::Toy::kCount); // comes after the toys
    ChaosPage& pad_;
    int toy_ = static_cast<int>(synth::Toy::kGrid);
    int chord_ = 0;      // 0..6 in the scale
    int kind_ = 0;       // of the chord
    std::array<float, kStrings> lit_{};
    std::map<std::int64_t, int> strokes_; // fingers on the harp and the string they passed
    std::int64_t painter_ = -1;
    bool paints_ = false;
    float time_ = 0.0f;
    std::string text_ = "CHIPISIZER";
    int style_ = 0;
    int lane_ = 0; // of the shapes: the one that the dial changes

    std::vector<int> degrees() const; // of the chord
    void pluck(int string, bool accent);
    void draw_harp(Ui& ui, const Area& area);
    void draw_grid(Ui& ui, const Area& area);
    void draw_bounce(Ui& ui, const Area& area);
    void draw_orbits(Ui& ui, const Area& area);
    void draw_euclid(Ui& ui, const Area& area);
    void draw_shapes(Ui& ui, const Area& area);
    void draw_letters(Ui& ui, const Area& area);
};

} // namespace chipisizer

#endif // CHIPISIZER_APP_TOYS_PAGE_HPP
