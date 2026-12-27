#ifndef RECCA_PLATFORM_BANNER_HPP
#define RECCA_PLATFORM_BANNER_HPP

#include "platform/canvas.hpp"
#include "platform/theme.hpp"

#include <string>
#include <vector>

namespace recca::platform {

// Large letters made of characters, for the screen and for text files.
constexpr int kBannerStyles = 10;
constexpr int kFigletStyle = 9; // as the titles of programs for the terminal
const char* banner_style_name(int style);
// Rows of UTF-8, each with the same number of characters
std::vector<std::string> make_banner(const std::string& text, int style);
// Fits it into an area.  time moves its colors.
void draw_banner(Canvas& canvas, const Theme& theme, const std::vector<std::string>& rows, const Area& area, float time);
// The same with other colors.  left: not in the middle of the area.  Returns the right end.
float draw_banner(Canvas& canvas, Color from, Color to, const std::vector<std::string>& rows, const Area& area, float time, bool left);

} // namespace recca::platform

#endif // RECCA_PLATFORM_BANNER_HPP
