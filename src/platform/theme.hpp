#ifndef RECCA_PLATFORM_THEME_HPP
#define RECCA_PLATFORM_THEME_HPP

#include "platform/canvas.hpp"

namespace recca::platform {

// The colors to choose from, saved by number.  The first two are the logo's.
struct NamedColor {
    const char* name;
    Color color;
};
constexpr NamedColor kUiColors[] = {
    {"RED", {224, 78, 59}},     {"YELLOW", {243, 220, 21}}, {"ORANGE", {242, 135, 40}},
    {"GREEN", {78, 200, 104}},  {"TEAL", {44, 196, 180}},   {"BLUE", {74, 138, 240}},
    {"PURPLE", {156, 100, 236}}, {"PINK", {240, 98, 168}},   {"WHITE", {236, 238, 244}},
    {"GRAY", {128, 136, 152}}, {"CYAN", {54, 214, 255}},  {"HOT PINK", {255, 64, 176}},
    {"GOLD", {255, 190, 70}},   {"LIME", {176, 240, 60}},   {"SKY", {120, 206, 255}},
    {"VIOLET", {200, 160, 255}}, {"CREAM", {255, 240, 206}}, {"CORAL", {255, 127, 108}},
    {"MINT", {140, 255, 204}},  {"INDIGO", {98, 92, 255}},  {"AMBER", {255, 176, 0}},
    {"PEACH", {255, 200, 160}}, {"ROSE", {255, 120, 150}},  {"STEEL", {130, 160, 190}},
    {"PHOSPHOR", {92, 255, 120}}, {"BRICK", {190, 84, 60}},
};
constexpr int kUiColorCount = static_cast<int>(sizeof(kUiColors) / sizeof(kUiColors[0]));

// For the overlay, which can have colors that would not suit the menu.
constexpr NamedColor kOverlayColors[] = {
    {"RED", {224, 78, 59}},      {"YELLOW", {243, 220, 21}}, {"ORANGE", {242, 135, 40}},
    {"GREEN", {78, 200, 104}},   {"TEAL", {44, 196, 180}},   {"BLUE", {74, 138, 240}},
    {"PURPLE", {156, 100, 236}}, {"PINK", {240, 98, 168}},   {"WHITE", {236, 238, 244}},
    {"GRAY", {128, 136, 152}},   {"BLACK", {0, 0, 0}},       {"GOLD", {255, 190, 70}},
    {"LIME", {176, 240, 60}},    {"SKY", {120, 206, 255}},   {"VIOLET", {200, 160, 255}},
    {"CREAM", {255, 240, 206}},  {"NAVY", {14, 24, 72}},     {"MAROON", {80, 12, 24}},
    {"FOREST", {10, 56, 32}},
};
constexpr int kOverlayColorCount =
    static_cast<int>(sizeof(kOverlayColors) / sizeof(kOverlayColors[0]));

// Dark ones, to stand behind white text
constexpr NamedColor kBackColors[] = {
    {"NIGHT", {13, 11, 16}}, {"BLACK", {0, 0, 0}},      {"NAVY", {10, 18, 52}},   {"WINE", {52, 8, 26}},
    {"FOREST", {8, 40, 26}}, {"PLUM", {42, 14, 56}},    {"COFFEE", {40, 26, 18}}, {"SLATE", {28, 34, 44}},
    {"LAGOON", {6, 42, 52}}, {"INDIGO", {26, 18, 78}},  {"RUST", {60, 24, 10}},   {"MOSS", {34, 40, 14}},
    {"OLIVE", {28, 44, 20}}, {"ROYAL", {24, 34, 96}},   {"ASH", {44, 42, 46}},
};
constexpr int kBackColorCount = static_cast<int>(sizeof(kBackColors) / sizeof(kBackColors[0]));

struct NamedTheme { // saved by number
    const char* name;
    int main; // numbers in kUiColors
    int second;
    int back = -1; // numbers in kBackColors, the top and the bottom; -1: made from main
    int fade = -1;
};
constexpr NamedTheme kThemes[] = {
    {"CHIPISIZER", 11, 10}, {"RECCA", 0, 1}, {"OCEAN", 5, 4}, {"TOXIC", 3, 1},
    {"NEON", 6, 7},  {"EMBER", 2, 1}, {"MONO", 9, 8},
    {"FAMICOM", 0, 12, 3, 6},      {"DOT MATRIX", 13, 18, 12, 4}, {"BREADBOX", 15, 14, 13, 9}, {"WORKBENCH", 20, 14, 13, 2},
    {"16 BIT", 5, 0, 2, 1},        {"PURPLE PADS", 15, 9, 7, 5},  {"RUBBER KEYS", 10, 1, 1, 1}, {"PHOSPHOR", 24, 18, 1, 4},
    {"AMBER TUBE", 20, 12, 1, 6},  {"RED VISOR", 0, 17, 1, 3},    {"VAPOR", 11, 18, 9, 5},     {"SUNSET", 17, 12, 5, 10},
    {"AURORA", 18, 15, 8, 9},      {"ACID", 13, 1, 11, 1},        {"CANDY", 7, 14, 5, 3},      {"GLACIER", 14, 8, 8, 2},
    {"ARCADE", 1, 10, 9, 1},       {"ROSE GOLD", 22, 21, 3, 14},  {"COFFEE", 21, 16, 6, 0},    {"SUBMARINE", 4, 13, 8, 1},
    {"STEELWORKS", 23, 2, 7, 1},   {"BRICKS", 25, 16, 10, 6},
};
constexpr int kThemeCount = static_cast<int>(sizeof(kThemes) / sizeof(kThemes[0]));

// The colors that the menus and the overlay use, made from the two chosen ones.
struct Theme {
    static Color darkened(Color color) {
        const float light = 0.3f * static_cast<float>(color.r) + 0.59f * static_cast<float>(color.g)
            + 0.11f * static_cast<float>(color.b);
        return mix(Color{0, 0, 0}, color, light > 140.0f ? 105.0f / light : 0.75f);
    }

    Color main;
    Color second;
    Color highlight; // main, dark enough for white text on it
    Color panel;     // nearly black, with a hint of main
    Color back;      // of the top of the page; panel is the bottom
    Color edge;
    Color text{240, 240, 244};
    Color dim;

    Theme(int main_color, int second_color, int back_color = -1, int fade_color = -1)
        : main(kUiColors[main_color].color), second(kUiColors[second_color].color),
          highlight(darkened(main)),
          panel(fade_color >= 0 ? kBackColors[fade_color].color : mix(Color{13, 11, 16}, main, 0.05f)),
          back(back_color >= 0 ? kBackColors[back_color].color : mix(panel, main, 0.12f)), edge(mix(panel, main, 0.55f)),
          dim(mix(Color{166, 162, 174}, main, 0.12f)) {}
};

// number: in kThemes, or behind it for one's own colors
inline Theme make_theme(int number, int main, int second, int back, int fade) {
    if (number >= 0 && number < kThemeCount) {
        const NamedTheme& theme = kThemes[number];
        return Theme(theme.main, theme.second, theme.back, theme.fade);
    }
    return Theme(main, second, back, fade);
}

} // namespace recca::platform

#endif // RECCA_PLATFORM_THEME_HPP
