#include "platform/banner.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace recca::platform {
namespace {

constexpr int kHigh = 7;

// Five dots across and seven down for each letter, bit 4 is the left one.
struct Letter {
    char c;
    std::array<std::uint8_t, kHigh> rows;
};
constexpr Letter kLetters[] = {
    {'A', {14, 17, 17, 31, 17, 17, 17}}, {'B', {30, 17, 17, 30, 17, 17, 30}}, {'C', {14, 17, 16, 16, 16, 17, 14}},
    {'D', {30, 17, 17, 17, 17, 17, 30}}, {'E', {31, 16, 16, 30, 16, 16, 31}}, {'F', {31, 16, 16, 30, 16, 16, 16}},
    {'G', {14, 17, 16, 23, 17, 17, 14}}, {'H', {17, 17, 17, 31, 17, 17, 17}}, {'I', {31, 4, 4, 4, 4, 4, 31}},
    {'J', {7, 2, 2, 2, 2, 18, 12}},      {'K', {17, 18, 20, 24, 20, 18, 17}}, {'L', {16, 16, 16, 16, 16, 16, 31}},
    {'M', {17, 27, 21, 21, 17, 17, 17}}, {'N', {17, 25, 21, 21, 19, 17, 17}}, {'O', {14, 17, 17, 17, 17, 17, 14}},
    {'P', {30, 17, 17, 30, 16, 16, 16}}, {'Q', {14, 17, 17, 17, 21, 18, 13}}, {'R', {30, 17, 17, 30, 20, 18, 17}},
    {'S', {15, 16, 16, 14, 1, 1, 30}},   {'T', {31, 4, 4, 4, 4, 4, 4}},       {'U', {17, 17, 17, 17, 17, 17, 14}},
    {'V', {17, 17, 17, 17, 17, 10, 4}},  {'W', {17, 17, 17, 21, 21, 27, 17}}, {'X', {17, 17, 10, 4, 10, 17, 17}},
    {'Y', {17, 17, 10, 4, 4, 4, 4}},     {'Z', {31, 1, 2, 4, 8, 16, 31}},     {'0', {14, 17, 19, 21, 25, 17, 14}},
    {'1', {4, 12, 4, 4, 4, 4, 14}},      {'2', {14, 17, 1, 6, 8, 16, 31}},    {'3', {30, 1, 1, 14, 1, 1, 30}},
    {'4', {2, 6, 10, 18, 31, 2, 2}},     {'5', {31, 16, 30, 1, 1, 17, 14}},   {'6', {14, 16, 16, 30, 17, 17, 14}},
    {'7', {31, 1, 2, 4, 8, 8, 8}},       {'8', {14, 17, 17, 14, 17, 17, 14}}, {'9', {14, 17, 17, 15, 1, 1, 14}},
    {'.', {0, 0, 0, 0, 0, 12, 12}},      {',', {0, 0, 0, 0, 12, 4, 8}},       {'!', {4, 4, 4, 4, 4, 0, 4}},
    {'?', {14, 17, 1, 6, 4, 0, 4}},      {'-', {0, 0, 0, 31, 0, 0, 0}},       {'+', {0, 4, 4, 31, 4, 4, 0}},
    {'/', {1, 1, 2, 4, 8, 16, 16}},      {'\'', {4, 4, 8, 0, 0, 0, 0}},       {'"', {10, 10, 0, 0, 0, 0, 0}},
    {'(', {2, 4, 8, 8, 8, 4, 2}},        {')', {8, 4, 2, 2, 2, 4, 8}},        {'&', {12, 18, 20, 8, 21, 18, 13}},
    {':', {0, 12, 12, 0, 12, 12, 0}},    {'#', {10, 10, 31, 10, 31, 10, 10}}, {'*', {0, 21, 14, 31, 14, 21, 0}},
    {'_', {0, 0, 0, 0, 0, 0, 31}},       {'=', {0, 0, 31, 0, 31, 0, 0}},      {'%', {24, 25, 2, 4, 8, 19, 3}},
    {'[', {14, 8, 8, 8, 8, 8, 14}},      {']', {14, 2, 2, 2, 2, 2, 14}},      {'@', {14, 17, 23, 21, 23, 16, 14}},
};

using Dots = std::vector<std::vector<bool>>; // rows, then columns

Dots dots_of(const std::string& text) {
    Dots dots(kHigh);
    for (const char raw : text) {
        if ((static_cast<unsigned char>(raw) & 0xC0u) == 0x80u) {
            continue; // the rest of a letter that is not in here
        }
        const char c = raw >= 'a' && raw <= 'z' ? static_cast<char>(raw - 'a' + 'A') : raw;
        const auto* const found = std::find_if(std::begin(kLetters), std::end(kLetters), [c](const Letter& each) { return each.c == c; });
        for (int row = 0; row < kHigh; ++row) {
            auto& to = dots[static_cast<std::size_t>(row)];
            for (int column = 4; column >= 0; --column) {
                const bool on = found != std::end(kLetters) && (found->rows[static_cast<std::size_t>(row)] >> column & 1) != 0;
                if (c != ' ' || column < 3) {
                    to.push_back(on);
                }
            }
            to.push_back(false);
        }
    }
    return dots;
}

bool at(const Dots& dots, int row, int column) {
    return row >= 0 && column >= 0 && row < static_cast<int>(dots.size())
        && column < static_cast<int>(dots[static_cast<std::size_t>(row)].size())
        && dots[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)];
}

} // namespace

const char* banner_style_name(int style) {
    constexpr const char* kNames[kBannerStyles] = {"BLOCKS", "SHADOW", "DOUBLE LINES", "SMALL", "SLANT", "HASHES", "DEEP", "SHADES", "BUBBLES", "FIGLET"};
    return kNames[std::clamp(style, 0, kBannerStyles - 1)];
}

std::vector<std::string> make_banner(const std::string& text, int style) {
    const Dots dots = dots_of(text);
    const int width = static_cast<int>(dots.front().size());
    std::vector<std::string> rows;
    const auto each_row = [&](int extra_rows, int extra_columns, const auto& cell) {
        for (int row = 0; row < kHigh + extra_rows; ++row) {
            std::string line;
            for (int column = 0; column < width + extra_columns; ++column) {
                line += cell(row, column);
            }
            rows.push_back(line);
        }
    };
    using Text = std::string;
    switch (style) {
    case 1: // every dot throws one
        each_row(1, 1, [&](int row, int column) {
            return Text(at(dots, row, column) ? "██" : at(dots, row - 1, column - 1) ? "░░" : "  ");
        });
        break;
    case 2: // the edge of the shape in double lines
        each_row(1, 1, [&](int row, int column) {
            // A corner between four dots; bits: up, right, down, left
            const bool a = at(dots, row - 1, column - 1);
            const bool b = at(dots, row - 1, column);
            const bool c = at(dots, row, column - 1);
            const bool d = at(dots, row, column);
            constexpr const char* kLines[16] = {" ", "║", "═", "╚", "║", "║", "╔", "╠", "═", "╝", "═", "╩", "╗", "╣", "╦", "╬"};
            const unsigned lines = (a != b ? 1u : 0u) | (b != d ? 2u : 0u) | (c != d ? 4u : 0u) | (a != c ? 8u : 0u);
            return Text(kLines[lines]) + (b != d ? "═" : " ");
        });
        break;
    case 3: // two rows in one
        for (int row = 0; row < kHigh; row += 2) {
            std::string line;
            for (int column = 0; column < width; ++column) {
                const bool above = at(dots, row, column);
                const bool below = at(dots, row + 1, column);
                line += above && below ? "█" : above ? "▀" : below ? "▄" : " ";
            }
            rows.push_back(line);
        }
        break;
    case 4:
        for (int row = 0; row < kHigh; ++row) {
            std::string line(static_cast<std::size_t>(kHigh - 1 - row), ' ');
            for (int column = 0; column < width; ++column) {
                line += at(dots, row, column) ? "//" : "  ";
            }
            line.append(static_cast<std::size_t>(row), ' ');
            rows.push_back(line);
        }
        break;
    case 5: each_row(0, 0, [&](int row, int column) { return Text(at(dots, row, column) ? "##" : "  "); }); break;
    case 6: // with sides
        each_row(2, 2, [&](int row, int column) {
            return Text(at(dots, row, column) ? "██" : at(dots, row - 1, column - 1) ? "▒▒" : at(dots, row - 2, column - 2) ? "░░" : "  ");
        });
        break;
    case 7: // from light to dark
        each_row(0, 0, [&](int row, int column) {
            constexpr const char* kShades[kHigh] = {"░░", "░░", "▒▒", "▒▒", "▓▓", "▓▓", "██"};
            return Text(at(dots, row, column) ? kShades[row] : "  ");
        });
        break;
    case kFigletStyle: { // solid, with a shadow in double lines to the right and below
        const auto full = [&](int row, int column) { return column >= 0 && at(dots, row, column / 2); };
        for (int row = 0; row <= kHigh; ++row) {
            std::string line;
            for (int column = 0; column <= 2 * width; ++column) {
                const bool beside = full(row, column - 1);
                const bool above = full(row - 1, column);
                const bool both = full(row - 1, column - 1);
                line += full(row, column) ? "█" : beside && above ? "╔" : beside ? (both ? "║" : "╗") : above ? (both ? "═" : "╚") : both ? "╝" : " ";
            }
            rows.push_back(line);
        }
        break;
    }
    case 8: each_row(0, 0, [&](int row, int column) { return Text(at(dots, row, column) ? "()" : "  "); }); break;
    default: each_row(0, 0, [&](int row, int column) { return Text(at(dots, row, column) ? "██" : "  "); }); break;
    }
    return rows;
}

void draw_banner(Canvas& canvas, const Theme& theme, const std::vector<std::string>& rows, const Area& area, float time) {
    (void)draw_banner(canvas, theme.main, theme.second, rows, area, time, false);
}

float draw_banner(Canvas& canvas, Color from, Color to, const std::vector<std::string>& rows, const Area& area, float time, bool at_left) {
    std::size_t columns = 0;
    for (const std::string& row : rows) {
        columns = std::max(columns, static_cast<std::size_t>(std::count_if(row.begin(), row.end(), [](char c) {
            return (static_cast<unsigned char>(c) & 0xC0u) != 0x80u;
        })));
    }
    if (columns == 0u || rows.empty()) {
        return area.x;
    }
    // A character is twice as high as wide.
    const float size = std::min(area.width / static_cast<float>(columns), area.height / (2.0f * static_cast<float>(rows.size())));
    const float left = area.x + (at_left ? 0.0f : (area.width - size * static_cast<float>(columns)) / 2.0f);
    const float top = area.y + (area.height - 2.0f * size * static_cast<float>(rows.size())) / 2.0f;
    for (std::size_t row = 0; row < rows.size(); ++row) {
        const std::string& line = rows[row];
        float x = left;
        const float y = top + 2.0f * size * static_cast<float>(row);
        for (std::size_t i = 0; i < line.size(); x += size) {
            std::size_t next = i + 1u;
            while (next < line.size() && (static_cast<unsigned char>(line[next]) & 0xC0u) == 0x80u) {
                ++next;
            }
            const std::string c = line.substr(i, next - i);
            i = next;
            if (c == " ") {
                continue;
            }
            const float along = 0.5f + 0.5f * std::sin((x - left) * 0.02f + static_cast<float>(row) * 0.35f - time * 2.0f);
            const Color color = mix(from, to, along);
            const float middle_x = x + size / 2.0f;
            const float middle_y = y + size;
            const auto line_to = [&](float dx, float dy) { // double
                const float thick = std::max(size * 0.14f, 0.5f);
                for (const float side : {-0.16f, 0.16f}) {
                    if (dx != 0.0f) {
                        canvas.stroke({middle_x + (dx < 0.0f ? -size / 2.0f : 0.0f), middle_y + side * size - thick / 2.0f, size / 2.0f, thick}, color);
                    } else {
                        canvas.stroke({middle_x + side * size - thick / 2.0f, middle_y + (dy < 0.0f ? -size : 0.0f), thick, size}, color);
                    }
                }
            };
            if (c == "█" || c == "▓" || c == "▒" || c == "░") {
                const float over = c == "█" ? 0.4f : 0.0f; // so that no lines show between them
                canvas.quad({x, y, size + over, 2.0f * size + over}, with_opacity(color, c == "█" ? 1.0f : c == "▓" ? 0.72f : c == "▒" ? 0.45f : 0.22f));
            } else if (c == "▀" || c == "▄") {
                canvas.quad({x, c == "▀" ? y : y + size, size, size}, color);
            } else if (c == "/") {
                canvas.line({x, y + 2.0f * size}, {x + size, y}, std::max(size * 0.35f, 0.7f), color);
            } else if (c == "(" || c == ")") {
                const float side = c == "(" ? 1.0f : -1.0f;
                canvas.line({middle_x + side * size * 0.4f, y + size * 0.1f}, {middle_x - side * size * 0.25f, middle_y}, size * 0.3f, color);
                canvas.line({middle_x - side * size * 0.25f, middle_y}, {middle_x + side * size * 0.4f, y + size * 1.9f}, size * 0.3f, color);
            } else if (c == "#") {
                for (const float part : {0.3f, 0.7f}) {
                    canvas.quad({x + part * size - size * 0.09f, y + size * 0.2f, size * 0.18f, size * 1.6f}, color);
                    canvas.quad({x, y + 2.0f * part * size - size * 0.09f, size, size * 0.18f}, color);
                }
            } else {
                const auto any = [&](const std::string& all) { return all.find(c) != std::string::npos; };
                if (any("║╚╠╝╩╣╬")) {
                    line_to(0.0f, -1.0f);
                }
                if (any("═╚╔╠╩╦╬")) {
                    line_to(1.0f, 0.0f);
                }
                if (any("║╔╠╗╣╦╬")) {
                    line_to(0.0f, 1.0f);
                }
                if (any("═╝╩╗╣╦╬")) {
                    line_to(-1.0f, 0.0f);
                }
            }
        }
    }
    return left + size * static_cast<float>(columns);
}

} // namespace recca::platform
