#include "platform/jukebox_page.hpp"

#include "platform/banner.hpp"
#include "platform/ui_parts.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace recca::platform {
namespace {

constexpr float kButton = 15.0f; // radius
constexpr float kButtonStep = 2.0f * kButton + 8.0f;
constexpr float kRow = 18.5f;     // of the list

constexpr float kStrip = 40.0f; // of the player, if there are pictures below it

bool has_pictures(const PageLayout& page) { return page.player > kStrip + 30.0f; }

Area player_area(const PageLayout& page) {
    return {page.left, page.first_row - 2.0f, page.right - page.left, has_pictures(page) ? kStrip : page.player};
}

Area pictures_area(const PageLayout& page) {
    const float top = page.first_row - 2.0f + kStrip + 4.0f;
    return {page.left, top, page.right - page.left, page.first_row + page.player - 2.0f - top};
}

float list_top(const PageLayout& page) {
    return page.first_row + page.player + 2.0f * kRow + 10.0f;
}

// Where the cursor is in the list, and what right does there.
std::string help(const Jukebox& jukebox) {
    if (jukebox.focus() == Jukebox::Focus::kSeek) {
        return "LEFT AND RIGHT: 5 SECONDS   A: TIME LEFT";
    }
    if (jukebox.focus() == Jukebox::Focus::kButtons) {
        return jukebox.button() == Jukebox::kSizeButton ? "SIZE OF THE PICTURES"
            : jukebox.button() == Jukebox::kPadButton ? "CHAOS PAD ON OR OFF"
            : jukebox.button() == Jukebox::kViewButton ? "THE WHOLE SCREEN" : "";
    }
    if (jukebox.focus() != Jukebox::Focus::kTracks || jukebox.rows().empty()) {
        return "LEFT AND RIGHT CHANGE IT";
    }
    const bool folder = jukebox.rows()[jukebox.cursor()].count > 0u;
    const std::string place =
        std::to_string(jukebox.cursor() + 1u) + " OF " + std::to_string(jukebox.rows().size());
    if (jukebox.picking() != Jukebox::Picking::kNo) {
        return place + "   RIGHT: LISTEN";
    }
    return place + (folder ? "   RIGHT: PLAY ALL" : "");
}

std::string minutes(float time) {
    const int seconds = static_cast<int>(time);
    const std::string rest = std::to_string(seconds % 60);
    return std::to_string(seconds / 60) + ":" + (rest.size() < 2u ? "0" : "") + rest;
}

// Low notes at the left, high ones at the right.
void draw_spectrum(Canvas& canvas, const Theme& theme, const SoundPicture& picture,
                   const Area& area) {
    const auto& bands = picture.bands();
    const float step = (area.width + 1.0f) / static_cast<float>(bands.size());
    const float bottom = area.y + area.height;
    const float space = area.height - 2.5f; // the mark of the highest level fits above
    for (std::size_t i = 0; i < bands.size(); ++i) {
        const float x = area.x + static_cast<float>(i) * step;
        const float height = std::max(bands[i].level * space, 1.0f);
        const float at = static_cast<float>(i) / static_cast<float>(bands.size() - 1u);
        canvas.box({x, bottom - height, step - 1.0f, height}, 0.0f,
                   mix(theme.main, theme.second, at));
        if (bands[i].peak > 0.0f) {
            canvas.box({x, bottom - bands[i].peak * space - 2.5f, step - 1.0f, 1.2f}, 0.0f,
                       with_opacity(theme.text, 0.7f));
        }
    }
}

// The last seconds from left to right, low notes at the bottom, as bright as they were loud.
void draw_spectrogram(Canvas& canvas, const Theme& theme, const SoundPicture& picture, const Area& area) {
    const float width = area.width / static_cast<float>(SoundPicture::kColumns);
    const float height = area.height / static_cast<float>(SoundPicture::kBands);
    std::array<Color, 17> colors{}; // from quiet to loud
    for (std::size_t i = 0; i < colors.size(); ++i) {
        const float level = static_cast<float>(i) / 16.0f;
        const Color tint = level < 0.45f ? Color{theme.main} : level < 0.8f ? mix(theme.main, theme.second, (level - 0.45f) / 0.35f)
                                                                 : mix(theme.second, kWhite, (level - 0.8f) / 0.2f);
        colors[i] = with_opacity(tint, std::min(1.9f * level * level, 1.0f));
    }
    for (std::size_t place = 0; place < SoundPicture::kColumns; ++place) {
        const SoundPicture::Column& column = picture.column(place);
        for (std::size_t band = 0; band < column.size();) {
            const std::size_t level = (column[band] + 8u) / 16u;
            std::size_t end = band + 1u; // the same ones become one piece
            while (end < column.size() && (column[end] + 8u) / 16u == level) {
                ++end;
            }
            if (level > 0u) {
                canvas.stroke({area.x + static_cast<float>(place) * width, area.y + area.height - static_cast<float>(end) * height,
                               width, static_cast<float>(end - band) * height}, colors[level]);
            }
            band = end;
        }
    }
}

// --- The large picture

constexpr float kLineHeight = 10.5f;

// From the first time that the wave goes up through the middle, so that it stands still.
void draw_wave(Canvas& canvas, const Theme& theme, const std::vector<float>& samples,
               const Area& area) {
    constexpr std::size_t kShown = 1024; // of 4096
    std::size_t start = (samples.size() - kShown) / 2u;
    for (std::size_t i = start; i > start - kShown; --i) {
        if (samples[i - 1u] < 0.0f && samples[i] >= 0.0f) {
            start = i;
            break;
        }
    }
    constexpr float kLoud = 2.2f; // music is far from the largest sample
    const float middle = area.y + area.height / 2.0f;
    canvas.box({area.x, middle - 0.4f, area.width, 0.8f}, 0.0f, with_opacity(theme.dim, 0.4f));
    constexpr int kPoints = 340;
    const auto at = [&](int point) {
        const std::size_t i = start + static_cast<std::size_t>(point) * kShown / kPoints;
        const float value = std::clamp(samples[std::min(i, samples.size() - 1u)] * kLoud, -1.0f, 1.0f);
        return Point{area.x + area.width * static_cast<float>(point) / kPoints,
                     middle - value * area.height * 0.48f};
    };
    for (int point = 1; point < kPoints; ++point) {
        const Point a = at(point - 1);
        const Point b = at(point);
        canvas.line(a, b, 1.4f, mix(theme.main, theme.second, static_cast<float>(point) / kPoints));
    }
}

} // namespace

// The values of a formula as they are, with their steps, before the output rounds them.  Left
// and right have a color each if they are different.
void draw_beat_wave(Canvas& canvas, const Theme& theme, const recca::Bytebeat& beat, const Area& area) {
    constexpr std::size_t kShown = 400;
    constexpr std::size_t kSpare = 2048;
    std::size_t start = recca::Bytebeat::kHistory - kShown;
    for (std::size_t i = start; i > start - kSpare; --i) { // stands still where it starts to rise
        if (beat.past(i - 1u)[0] < 128u && beat.past(i)[0] >= 128u) {
            start = i;
            break;
        }
    }
    for (const float part : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) {
        canvas.quad({area.x, area.y + part * area.height - 0.3f, area.width, 0.6f}, with_opacity(theme.dim, part == 0.5f ? 0.4f : 0.15f));
    }
    const float step = area.width / static_cast<float>(kShown);
    const auto height = [&](std::uint8_t value) { return area.y + area.height * (1.0f - static_cast<float>(value) / 255.0f); };
    for (const std::size_t side : {std::size_t{1}, std::size_t{0}}) {
        std::size_t from = 0;
        for (std::size_t i = 1; i <= kShown; ++i) {
            const std::uint8_t before = beat.past(start + from)[side];
            if (i < kShown && beat.past(start + i)[side] == before) {
                continue;
            }
            const float at = static_cast<float>(from) / static_cast<float>(kShown);
            const Color color = side == 1u ? with_opacity(theme.text, 0.45f) : mix(theme.main, theme.second, at);
            const float y = height(before);
            canvas.quad({area.x + static_cast<float>(from) * step, y - 0.7f, static_cast<float>(i - from) * step + 0.4f, 1.4f}, color);
            if (i < kShown) { // the edge to the next one
                const float to = height(beat.past(start + i)[side]);
                canvas.quad({area.x + static_cast<float>(i) * step - 0.35f, std::min(y, to), 0.7f, std::fabs(to - y)}, with_opacity(color, 0.6f));
            }
            from = i;
        }
    }
}

// Each column is 256 values from top to bottom, as bright as they are high.  This shows the
// patterns that a formula makes.
void draw_beat_diagram(Canvas& canvas, const Theme& theme, const recca::Bytebeat& beat, const Area& area) {
    constexpr int kColumns = static_cast<int>(recca::Bytebeat::kHistory / 256u);
    constexpr int kRows = 64;
    const float width = area.width / kColumns;
    const float height = area.height / kRows;
    // Whole columns stay where they are while new ones come in.
    const auto part = static_cast<std::size_t>(std::fmod(beat.t(), 256.0));
    for (int column = 0; column < kColumns; ++column) {
        for (int row = 0; row < kRows; ++row) {
            const std::size_t place = static_cast<std::size_t>(column) * 256u
                + static_cast<std::size_t>(row) * 256u / kRows + part;
            if (place >= recca::Bytebeat::kHistory) {
                break;
            }
            const std::array<std::uint8_t, 2> value = beat.past(place);
            const float level = static_cast<float>(value[0] + value[1]) / 510.0f;
            const int apart = value[0] - value[1];
            if (level > 0.03f && (apart > 24 || apart < -24)) { // stereo: a color for each side
                const float whole = static_cast<float>(value[0] + value[1]);
                canvas.quad({area.x + static_cast<float>(column) * width,
                             area.y + static_cast<float>(row) * height, width, height},
                            with_opacity(mix(theme.main, theme.second, static_cast<float>(value[1]) / whole),
                                         static_cast<float>(std::max(value[0], value[1])) / 255.0f));
            } else if (level > 0.03f) {
                canvas.quad({area.x + static_cast<float>(column) * width,
                             area.y + static_cast<float>(row) * height, width, height},
                            with_opacity(mix(theme.main, theme.second, level), level));
            }
        }
    }
}

namespace {

bool is_name(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$'
        || static_cast<unsigned char>(c) >= 0x80u;
}

// The code in lines that fit, with the place where each starts.
std::vector<std::size_t> code_lines(const std::string& code, std::size_t letters) {
    std::vector<std::size_t> starts{0u};
    std::size_t used = 0;
    for (std::size_t i = 0; i < code.size(); ++i) {
        const auto byte = static_cast<unsigned char>(code[i]);
        if ((byte & 0xC0u) == 0x80u) {
            continue; // in the middle of a letter
        }
        if (used >= letters && code[i] != '\n') {
            starts.push_back(i);
            used = 0;
        }
        used += code[i] == '\t' ? 2u : byte >= 0xE0u ? 2u : 1u;
        if (code[i] == '\n') {
            starts.push_back(i + 1u);
            used = 0;
        }
    }
    return starts;
}

// Which letters are a note and no code, for the lines from..to
std::vector<bool> notes_in(const std::string& code, std::size_t from, std::size_t to) {
    std::vector<bool> notes(to - from, false);
    char quote = 0;
    for (std::size_t i = 0; i < to;) {
        const char c = code[i];
        const char next = i + 1u < code.size() ? code[i + 1u] : '\0';
        if (quote != 0) {
            quote = c == quote || (c == '\n' && quote != '`') ? '\0' : quote;
            i += c == '\\' ? 2u : 1u;
        } else if (c == '/' && (next == '/' || next == '*')) {
            const std::size_t end = code.find(next == '/' ? "\n" : "*/", i + 2u);
            const std::size_t after = end == std::string::npos ? code.size() : next == '/' ? end : end + 2u;
            for (std::size_t each = std::max(i, from); each < std::min(after, to); ++each) {
                notes[each - from] = true;
            }
            i = after;
        } else {
            quote = c == '"' || c == '\'' || c == '`' ? c : '\0';
            ++i;
        }
    }
    return notes;
}

float code_letter(const Canvas& canvas) {
    return canvas.text_width(Font::kOverlaySmall, "0");
}

void draw_code(Canvas& canvas, const Theme& theme, const std::string& code, int first_line,
               const JukeboxPage::Editing* editing, const Area& area) {
    const int lines = static_cast<int>(area.height / kLineHeight);
    canvas.box(area, 5.0f, with_opacity(Color{0, 0, 0}, 0.35f));
    const float letter = code_letter(canvas);
    const float left = area.x + 8.0f;
    const std::vector<std::size_t> starts =
        code_lines(code, static_cast<std::size_t>((area.width - 16.0f) / letter));
    const int count = static_cast<int>(starts.size());
    int first = std::clamp(first_line, 0, std::max(count - lines, 0));
    if (editing != nullptr) { // follow the cursor
        const auto after = std::upper_bound(starts.begin(), starts.end(), editing->cursor);
        const int line = static_cast<int>(after - starts.begin()) - 1;
        first = std::clamp(line - lines / 2, 0, std::max(count - lines, 0));
    }
    const std::size_t shown_from = starts[static_cast<std::size_t>(first)];
    const std::size_t shown_to = first + lines < count ? starts[static_cast<std::size_t>(first + lines)] : code.size();
    const std::vector<bool> notes = notes_in(code, shown_from, shown_to);
    for (int row = 0; row < lines && first + row < count; ++row) {
        const auto line = static_cast<std::size_t>(first + row);
        const std::size_t start = starts[line];
        const std::size_t end = line + 1u < starts.size() ? starts[line + 1u] : code.size();
        const float middle = area.y + 8.0f + static_cast<float>(row) * kLineHeight;
        float x = left;
        for (std::size_t i = start; i < end;) {
            if (editing != nullptr && editing->cursor == i) {
                canvas.box({x - 0.5f, middle - 5.0f, 1.2f, 10.0f}, 0.0f, theme.second);
            }
            const char c = code[i];
            std::size_t next = i + 1u;
            if (c == '\n' || c == '\r' || c == '\t' || c == ' ') {
                x += c == '\t' ? 2.0f * letter : c == ' ' ? letter : 0.0f;
                i = next;
                continue;
            }
            const bool digit = c >= '0' && c <= '9';
            const bool name = is_name(c);
            while (next < end && (static_cast<unsigned char>(code[next]) & 0xC0u) == 0x80u) {
                ++next;
            }
            while (editing == nullptr && (name || digit) && next < end
                   && (is_name(code[next]) || (code[next] >= '0' && code[next] <= '9'))) {
                ++next;
            }
            const std::string word = code.substr(i, next - i);
            const Color color = notes[i - shown_from] ? with_opacity(theme.dim, 0.75f) : word == "t" ? theme.second : digit ? mix(theme.text, theme.second, 0.6f)
                : name ? theme.text : mix(theme.main, theme.text, 0.45f);
            x = canvas.text(x, middle, Font::kOverlaySmall, word, color);
            i = next;
        }
        if (editing != nullptr && editing->cursor == code.size() && end == code.size()) {
            canvas.box({x - 0.5f, middle - 5.0f, 1.2f, 10.0f}, 0.0f, theme.second);
        }
    }
    if (count > lines) {
        const float height = std::max(area.height * static_cast<float>(lines) / static_cast<float>(count), 8.0f);
        const float place = static_cast<float>(first) / static_cast<float>(count - lines);
        canvas.box({area.x + area.width - 5.0f, area.y + place * (area.height - height), 3.0f, height},
                   1.5f, theme.second);
    }
}

void draw_view_footer(Canvas& canvas, const Theme& theme, const PageLayout& page,
                      const JukeboxPlayer& player, const std::string& message) {
    const Jukebox& jukebox = player.list();
    float hint = draw_hint(canvas, theme, page.right, "B", "LIST", page.footer);
    hint = draw_hint(canvas, theme, hint, "A", jukebox.paused() ? "PLAY" : "PAUSE", page.footer);
    hint = draw_hint(canvas, theme, hint, "< >", "PICTURE", page.footer);
    std::string about = jukebox.current() == nullptr ? "" : minutes(jukebox.seconds());
    if (const recca::Bytebeat* const beat = player.bytebeat()) {
        if (jukebox.can_find()) {
            hint = draw_hint(canvas, theme, hint, "X", "EDIT", page.footer);
        }
        hint = draw_hint(canvas, theme, hint, "ZL ZR", std::to_string(beat->settings().rate) + " HZ", page.footer);
        about = std::string(recca::beat_mode_name(beat->settings().mode)) + "   T " + std::to_string(static_cast<long long>(beat->t()));
        if (beat->step() > 1) {
            about += "   1 IN " + std::to_string(beat->step());
        }
    }
    hint = draw_hint(canvas, theme, hint, "Y", "MENU", page.footer);
    (void)canvas.text(page.left, page.footer, Font::kSmall,
                      canvas.fit(Font::kSmall, message.empty() ? about : message, hint - page.left, false),
                      message.empty() ? theme.dim : theme.second);
}

} // namespace

void JukeboxPage::draw_title(Canvas& canvas, const Theme& theme, const PageLayout& page, const Jukebox& jukebox,
                             const std::string& otherwise, float left) {
    if (starts_ != jukebox.starts()) {
        starts_ = jukebox.starts();
        title_since_ = time_;
    }
    if (const Jukebox::Track* const current = jukebox.current()) {
        draw_moving_title(canvas, theme, current->name, left, page.right, time_ - title_since_,
                          page.header);
    } else {
        const float width = canvas.text_width(Font::kTitle, otherwise);
        draw_moving_title(canvas, theme, otherwise, std::max(left, page.right - width), page.right, time_,
                          page.header);
    }
}

void JukeboxPage::draw_footer(Canvas& canvas, const Theme& theme, const PageLayout& page, const JukeboxPlayer& player,
                              const char* back, const std::string& message) const {
    const Jukebox& jukebox = player.list();
    if (view_open_) {
        draw_view_footer(canvas, theme, page, player, message);
        return;
    }
    const bool picking = jukebox.picking() != Jukebox::Picking::kNo;
    float hint = draw_hint(canvas, theme, page.right, "B", jukebox.in_folder() ? "UP" : back, page.footer);
    hint = draw_hint(canvas, theme, hint, "A", picking ? "CHOOSE" : "SELECT", page.footer);
    if (message.empty()) { // that one needs the space
        hint = draw_hint(canvas, theme, hint, "ZL ZR", "PAGE", page.footer);
    }
    hint = draw_hint(canvas, theme, hint, "-", jukebox.current() == nullptr || jukebox.paused() ? "PLAY" : "PAUSE", page.footer);
    if (message.empty()) {
        hint = draw_hint(canvas, theme, hint, "X", "LETTER", page.footer);
    }
    hint = draw_hint(canvas, theme, hint, "Y", "MENU", page.footer);
    (void)canvas.text(page.left, page.footer, Font::kSmall,
                      canvas.fit(Font::kSmall, message.empty() ? help(jukebox) : message, hint - page.left, false),
                      message.empty() ? theme.dim : theme.second);
}

PageLayout JukeboxPage::with_size(PageLayout page, int size) {
    page.player = size == 0 ? 35.0f : size == 1 ? 104.0f : 183.0f; // 11, 7 and 3 rows
    return page;
}

Area JukeboxPage::side_area(const PageLayout& page, float side) {
    const float top = page.first_row + page.player + 4.0f; // as high as the lines above the list
    return {page.right - side + 8.0f, top, side - 8.0f, page.footer - 14.0f - top};
}

void JukeboxPage::draw_picture(Canvas& canvas, const Theme& theme, const JukeboxPlayer& player, const Area& inside) const {
    const recca::Bytebeat* const beat = player.bytebeat();
    if (view_ == View::kWave && beat != nullptr) {
        draw_beat_wave(canvas, theme, *beat, inside);
    } else if (view_ == View::kWave) {
        draw_wave(canvas, theme, player.picture().samples(), inside);
    } else if (view_ == View::kBanner && player.list().current() != nullptr) {
        // Two lines, if there is a place to part them.  Each track has a style of its own.
        const std::string& name = player.list().current()->name;
        const std::string text = name.substr(0, 40);
        std::size_t space = text.size() > 12u ? text.find(' ', text.size() / 2u) : std::string::npos;
        space = space == std::string::npos && text.size() > 12u ? text.rfind(' ') : space;
        const int style = static_cast<int>(player.list().starts() % static_cast<std::uint32_t>(kBannerStyles));
        const bool two = space != std::string::npos;
        const float half = inside.height * 0.78f / (two ? 2.0f : 1.0f);
        draw_banner(canvas, theme, make_banner(text.substr(0, space), style), {inside.x, inside.y, inside.width, half - 4.0f}, time_);
        if (two) {
            draw_banner(canvas, theme, make_banner(text.substr(space + 1u), style),
                        {inside.x, inside.y + half, inside.width, half - 4.0f}, time_);
        }
        draw_spectrum(canvas, theme, player.picture(),
                      {inside.x, inside.y + inside.height * 0.82f, inside.width, inside.height * 0.18f});
    } else if (view_ == View::kDiagram && beat != nullptr) {
        draw_beat_diagram(canvas, theme, *beat, inside);
    } else {
        draw_spectrum(canvas, theme, player.picture(), inside);
    }
}

// How far the track is, and how long it is at the right end.
void JukeboxPage::draw_bar(Canvas& canvas, const Theme& theme, const Area& area, const JukeboxPlayer& player,
                           const JukeboxOptions& options) const {
    const Jukebox& jukebox = player.list();
    const bool plays = jukebox.current() != nullptr;
    const float length = player.length(options);
    const float middle = area.y + area.height / 2.0f;
    const bool chosen = !view_open_ && jukebox.focus() == Jukebox::Focus::kSeek;
    const std::string total = !plays ? "" : player.knows_length(options) ? minutes(length)
        : options.endless || options.order == JukeboxOrder::kRepeatOne ? "NO END" : "?:??";
    const float width = area.width - (plays ? canvas.text_width(Font::kSmall, total) + 9.0f : 0.0f);
    const float part = slide_ >= 0.0f ? slide_ : length > 0.0f ? std::clamp(jukebox.seconds() / length, 0.0f, 1.0f) : 0.0f;
    canvas.text_right(area.x + area.width, middle, Font::kSmall, total, chosen ? theme.text : theme.dim);
    canvas.box({area.x, middle - 2.0f, width, 4.0f}, 2.0f, with_opacity(theme.dim, 0.3f));
    if (part > 0.004f) {
        canvas.box({area.x, middle - 2.0f, width * part, 4.0f}, 2.0f, {theme.main, theme.second});
    }
    if (player.can_seek() && length > 0.0f) { // a knob, because it can be moved
        const float radius = chosen || slide_ >= 0.0f ? 6.0f : 4.0f;
        const float x = area.x + width * part;
        canvas.box({x - radius, middle - radius, 2.0f * radius, 2.0f * radius}, radius, kWhite);
        if (slide_ >= 0.0f) {
            const std::string text = minutes(slide_ * length);
            const float half = canvas.text_width(Font::kSmall, text) / 2.0f + 5.0f;
            const float at = std::clamp(x, area.x + half, area.x + area.width - half);
            canvas.box({at - half, middle - 24.0f, 2.0f * half, 15.0f}, 4.0f, theme.second);
            (void)canvas.text(at - half + 5.0f, middle - 16.5f, Font::kSmall, text, theme.panel);
        }
    } else if (chosen) {
        canvas.frame({area.x - 3.0f, middle - 5.0f, width + 6.0f, 10.0f}, 5.0f, 1.2f, theme.second);
    }
    canvas.spot({area.x, middle - 9.0f, width, 18.0f}, kBarSpot);
}

// How loud each part of the range is now, or another view of that, and what was heard lately
void JukeboxPage::draw_pictures(Canvas& canvas, const Theme& theme, const Area& area, const JukeboxPlayer& player) const {
    constexpr float kGap = 6.0f;
    const float half = (area.width - kGap) / 2.0f;
    for (const bool first : {true, false}) {
        const Area picture{area.x + (first ? 0.0f : half + kGap), area.y, half, area.height};
        const Area inside{picture.x + 5.0f, picture.y + 4.0f, picture.width - 10.0f, picture.height - 8.0f};
        canvas.box(picture, 4.0f, with_opacity(Color{0, 0, 0}, 0.42f));
        if (first && player.list().current() == nullptr) {
            const std::string text = "PICK A TRACK";
            (void)canvas.text(inside.x + (inside.width - canvas.text_width(Font::kBody, text)) / 2.0f, inside.y + inside.height / 2.0f, Font::kBody, text, theme.dim);
        } else if (first) {
            draw_picture(canvas, theme, player, inside);
            canvas.spot(picture, kPictureSpot);
        } else {
            draw_spectrogram(canvas, theme, player.picture(), inside);
        }
    }
}

void JukeboxPage::draw_player(Canvas& canvas, const Theme& theme, const PageLayout& page, const JukeboxPlayer& player,
                              const JukeboxOptions& options) const {
    const Area area = player_area(page);
    const bool small = look_.size == 0;
    const bool large = look_.size == 2;
    const bool pictures = has_pictures(page);
    const float buttons_left = page.right - static_cast<float>(Jukebox::kButtonCount) * kButtonStep - 2.0f;
    const Jukebox& jukebox = player.list();
    const Jukebox::Track* const current = jukebox.current();
    const bool sounds = current != nullptr && !jukebox.paused();
    // The row with the time, the bar and the buttons
    const float middle = area.y + area.height / 2.0f;

    canvas.box(area, 6.0f, {with_opacity(theme.main, 0.35f), with_opacity(theme.main, 0.10f)});
    std::string big = std::to_string(jukebox.track_count());
    std::string below = jukebox.ready() ? "TRACKS" : "READING FILES";
    if (current != nullptr) {
        const float length = player.length(options);
        big = look_.time_left && player.knows_length(options) ? "-" + minutes(std::max(length - jukebox.seconds(), 0.0f)) : minutes(jukebox.seconds());
        below = jukebox.paused() ? "PAUSED"
            : current->number.songs > 1 ? "SONG " + std::to_string(current->number.song) + " OF "
                  + std::to_string(current->number.songs)
            : jukebox.format();
    }
    (void)canvas.text(area.x + 12.0f, middle - (pictures ? 7.0f : 6.0f), pictures ? Font::kLarge : Font::kBody, big, theme.text);
    (void)canvas.text(area.x + 12.0f, middle + (pictures ? 10.0f : 7.0f), Font::kSmall, below, theme.dim);
    canvas.spot({area.x, middle - 18.0f, 98.0f, 36.0f}, kTimeSpot);

    const float bar_left = area.x + 104.0f;
    const float bar_width = buttons_left - 14.0f - bar_left;
    if (pictures) {
        draw_bar(canvas, theme, {bar_left, middle - 6.0f, bar_width, 12.0f}, player, options);
        draw_pictures(canvas, theme, pictures_area(page), player);
    } else {
        const Area above{bar_left, area.y + 3.0f, bar_width, area.height - 18.0f};
        if (current != nullptr) {
            draw_spectrum(canvas, theme, player.picture(), above);
        } else {
            const std::string text = "PICK A TRACK";
            (void)canvas.text(above.x + (above.width - canvas.text_width(Font::kBody, text)) / 2.0f, above.y + above.height / 2.0f, Font::kBody, text, theme.dim);
        }
        draw_bar(canvas, theme, {bar_left, area.y + area.height - 14.0f, bar_width, 12.0f}, player, options);
    }

    for (int button = 0; button < Jukebox::kButtonCount; ++button) {
        const float x = buttons_left + kButton + static_cast<float>(button) * kButtonStep;
        const bool chosen = jukebox.focus() == Jukebox::Focus::kButtons && jukebox.button() == button;
        const bool on = button == Jukebox::kPadButton && look_.side > 0.0f;
        const Area circle{x - kButton, middle - kButton, 2.0f * kButton, 2.0f * kButton};
        canvas.spot({circle.x - 4.0f, middle - 19.0f, circle.width + 8.0f, 38.0f}, kButtonSpot + button);
        canvas.box(circle, kButton, chosen ? Color{theme.second} : on ? with_opacity(theme.main, 0.8f) : with_opacity(theme.dim, 0.25f));
        const Color ink = chosen ? theme.panel : theme.text;
        switch (button) {
        case Jukebox::kPlayButton:
            if (sounds) {
                canvas.box({x - 5.5f, middle - 6.0f, 4.0f, 12.0f}, 0.5f, ink);
                canvas.box({x + 1.5f, middle - 6.0f, 4.0f, 12.0f}, 0.5f, ink);
            } else {
                canvas.polygon({{x - 4.0f, middle - 7.0f}, {x + 7.0f, middle}, {x - 4.0f, middle + 7.0f}}, ink);
            }
            break;
        case Jukebox::kSizeButton: // a player over a list
            canvas.box({x - 7.0f, middle - 6.0f, 14.0f, small ? 2.0f : large ? 9.0f : 5.0f}, 1.0f, ink);
            for (float y = middle + (small ? -2.0f : large ? 5.0f : 1.0f); y < middle + 7.0f; y += 3.0f) {
                canvas.box({x - 7.0f, y, 14.0f, 1.3f}, 0.0f, with_opacity(ink, 0.75f));
            }
            break;
        case Jukebox::kPadButton: // a pad with a finger on it
            canvas.frame({x - 6.5f, middle - 6.5f, 13.0f, 13.0f}, 2.5f, 1.6f, ink);
            canvas.box({x - 0.5f, middle - 4.0f, 4.5f, 4.5f}, 2.2f, ink);
            break;
        case Jukebox::kViewButton: // corners of a screen
            for (const float side : {-1.0f, 1.0f}) {
                canvas.box({x + side * 6.0f - 1.0f, middle - 5.0f, 2.0f, 4.0f}, 0.0f, ink);
                canvas.box({x + side * 6.0f - 1.0f, middle + 1.0f, 2.0f, 4.0f}, 0.0f, ink);
                canvas.box({x + side * 4.5f - 2.5f, middle - 6.0f, 5.0f, 2.0f}, 0.0f, ink);
                canvas.box({x + side * 4.5f - 2.5f, middle + 4.0f, 5.0f, 2.0f}, 0.0f, ink);
            }
            break;
        default: {
            const float side = button == Jukebox::kBackButton ? -1.0f : 1.0f;
            std::vector<Point> arrow{{x - 5.0f * side, middle - 5.5f}, {x + 3.5f * side, middle}, {x - 5.0f * side, middle + 5.5f}};
            if (side < 0.0f) {
                std::reverse(arrow.begin(), arrow.end()); // the same way around
            }
            canvas.polygon(arrow, ink);
            canvas.box({x + (side > 0.0f ? 4.0f : -6.0f), middle - 5.5f, 2.0f, 11.0f}, 0.0f, ink);
            break;
        }
        }
    }
}

void JukeboxPage::draw_list(Canvas& canvas, const Theme& theme, const PageLayout& page, const JukeboxPlayer& player,
                            const JukeboxOptions& options) const {
    using Focus = Jukebox::Focus;
    const float options_top = page.first_row + page.player + 4.0f;
    const float top_of_list = list_top(page);
    const std::size_t list_rows = rows_shown(page);
    const Jukebox& jukebox = player.list();
    draw_player(canvas, theme, page, player, options);
    const float list_right = page.right - look_.side;
    const float list_width = list_right - (look_.side > 0.0f ? 8.0f : 0.0f) - page.left;

    // Two in a row.
    const auto option = [&](Focus focus, const char* label, const std::string& text) {
        const int place = static_cast<int>(focus) - static_cast<int>(Focus::kShow);
        const float top = options_top + (place >= 2 ? kRow : 0.0f);
        const float half = list_width * (look_.side > 0.0f && look_.side < 300.0f ? 0.55f : 0.5f); // the names on the left are longer
        const float left = place % 2 == 0 ? page.left : page.left + half + 8.0f;
        const float right = place % 2 == 0 ? page.left + half - 8.0f : page.left + list_width;
        const float whole = right - left - kValuePadding - 2.0f * kChevronSpace - 6.0f;
        const bool narrow = look_.side > 300.0f; // beside a large pad the value says enough
        const float space = narrow ? whole + 8.0f : whole - canvas.text_width(Font::kBody, label);
        const std::string value = canvas.fit(Font::kBody, text, space, false);
        const float row_middle = top + (kRow - 1.0f) / 2.0f;
        const bool chosen = jukebox.focus() == focus;
        if (chosen) {
            draw_highlight(canvas, theme, top, right, kRow, left);
            draw_chevron(canvas, right - kValuePadding - 3.0f, row_middle, 1.0f, kWhite);
            draw_chevron(canvas, right - kValuePadding - kChevronSpace - 9.0f
                                     - canvas.text_width(Font::kBody, value),
                         row_middle, -1.0f, kWhite);
        }
        if (!narrow) {
            (void)canvas.text(left + 2.0f, row_middle, Font::kBody, label, chosen ? kWhite : theme.text);
        }
        canvas.text_right(right - kValuePadding - kChevronSpace, row_middle, Font::kBody, value, theme.second);
        const float part = (right - left) / 2.0f;
        canvas.spot({left, top, part, kRow}, kChoiceSpot + 2 * static_cast<int>(focus));
        canvas.spot({left + part, top, part, kRow}, kChoiceSpot + 2 * static_cast<int>(focus) + 1);
    };
    option(Focus::kShow, "SHOW", jukebox.show_name(options.show));
    option(Focus::kView, "VIEW", jukebox_view_name(options.view));
    option(Focus::kOrder, "ORDER", jukebox_order_name(options.order));
    if (jukebox.can_find()) {
        option(Focus::kFind, "FIND",
               jukebox.found_text().empty() ? "PRESS A" : jukebox.found_text());
    }
    canvas.box({page.left, top_of_list - 4.0f, list_width, 1.0f}, 0.0f,
               with_opacity(theme.dim, 0.4f));

    const std::vector<Jukebox::Row>& rows = jukebox.rows();
    if (rows.empty()) {
        (void)canvas.text(page.left + 2.0f, top_of_list + kRow, Font::kBody,
                          !jukebox.found_text().empty() ? "NOTHING FOUND"
                              : options.show == JukeboxShow::kFavorites
                              ? "HOLD A TRACK, OR PRESS Y ON IT, TO MARK IT AS A FAVORITE"
                              : options.show == JukeboxShow::kPlaylists
                              ? (jukebox.in_folder() ? "THIS PLAYLIST IS EMPTY" : "PRESS Y ON A TRACK TO MAKE A PLAYLIST")
                              : "PUT MUSIC FILES IN THE MUSIC FOLDER", theme.dim);
        return;
    }
    const std::size_t last_first = rows.size() > list_rows ? rows.size() - list_rows : 0u;
    const std::size_t first = std::min(
        jukebox.cursor() > list_rows / 2u ? jukebox.cursor() - list_rows / 2u : 0u, last_first);
    for (std::size_t row = first; row < std::min(first + list_rows, rows.size()); ++row) {
        const Jukebox::Row& entry = rows[row];
        using Type = Jukebox::Row::Type;
        const float top = top_of_list + static_cast<float>(row - first) * kRow;
        const float row_middle = top + (kRow - 1.0f) / 2.0f;
        canvas.spot({page.left, top, list_right - page.left, kRow}, kRowSpot + static_cast<int>(row));
        const bool chosen = jukebox.focus() == Focus::kTracks && row == jukebox.cursor();
        if (chosen) {
            draw_highlight(canvas, theme, top, list_right - 8.0f, kRow, page.left);
        }
        const bool playing = jukebox.is_current(rows[row]);
        if (playing) {
            canvas.polygon({{page.left + 3.0f, row_middle - 4.0f}, {page.left + 9.5f, row_middle},
                            {page.left + 3.0f, row_middle + 4.0f}}, theme.second);
        }
        const bool choice = entry.type == Type::kOriginal || entry.type == Type::kAnyFavorite
            || entry.type == Type::kAnyFile;
        if (choice) {
            draw_star(canvas, page.left + 6.0f, row_middle, 5.0f, theme.second);
        } else if (entry.type != Type::kTrack) { // a folder, or an arrow out of it
            if (entry.type == Type::kPlaylist || entry.type == Type::kGameFolder) { // lines of a list
                for (const float line : {-4.0f, 0.0f, 4.0f}) {
                    canvas.box({page.left + 1.0f, row_middle + line - 0.9f, line > 0.0f ? 7.0f : 11.0f, 1.8f}, 0.5f, theme.second);
                }
            } else if (entry.type == Type::kUp) {
                draw_chevron(canvas, page.left + 6.0f, row_middle, -1.0f, theme.second);
            } else {
                canvas.box({page.left + 1.0f, row_middle - 5.0f, 5.0f, 3.0f}, 1.0f, theme.second);
                canvas.box({page.left + 1.0f, row_middle - 3.5f, 11.0f, 8.0f}, 1.0f, theme.second);
            }
        }
        const std::string kind = entry.type == Type::kUp ? "BACK"
            : entry.type == Type::kOriginal ? ""
            : entry.type == Type::kAnyFavorite ? std::to_string(jukebox.favorites().size())
            : entry.type != Type::kTrack ? std::to_string(entry.count)
            : jukebox.row_format(entry);
        if (jukebox.is_favorite(entry)) {
            draw_star(canvas, list_right - 82.0f, row_middle, 5.0f, theme.second);
        }
        (void)canvas.text(page.left + 16.0f, row_middle, Font::kBody,
                          canvas.fit(Font::kBody, jukebox.row_name(entry),
                                     list_right - page.left - 122.0f, false),
                          chosen ? kWhite : playing ? theme.second : theme.text);
        canvas.text_right(list_right - 18.0f, row_middle, Font::kSmall, kind, theme.dim);
    }
    if (last_first > 0u) {
        const float list_height = static_cast<float>(list_rows) * kRow;
        const float part = static_cast<float>(list_rows) / static_cast<float>(rows.size());
        const float height = std::max(list_height * part, 10.0f);
        const float place = static_cast<float>(first) / static_cast<float>(last_first);
        canvas.box({list_right - 4.0f, top_of_list + place * (list_height - height), 3.0f, height},
                   1.5f, theme.second);
    }
}

void JukeboxPage::draw_view(Canvas& canvas, const Theme& theme, const PageLayout& page, const JukeboxPlayer& player,
                            const JukeboxOptions& options, const Editing* editing) const {
    const recca::Bytebeat* const beat = player.bytebeat();
    const float bottom = page.footer - 30.0f;
    const Area picture{page.left, page.first_row, page.right - page.left,
                       bottom - page.first_row - (beat == nullptr ? 0.0f : page.code + 6.0f)};
    canvas.box(picture, 5.0f, with_opacity(Color{0, 0, 0}, 0.35f));
    canvas.spot(picture, kPictureSpot);
    const Area inside{picture.x + 6.0f, picture.y + 6.0f, picture.width - 12.0f,
                      picture.height - 12.0f};
    draw_picture(canvas, theme, player, inside);
    draw_bar(canvas, theme, {page.left, page.footer - 27.0f, page.right - page.left, 12.0f}, player, options);
    if (beat == nullptr) {
        return;
    }
    const std::string& error = editing != nullptr ? editing->error : beat->error();
    if (!error.empty()) {
        (void)canvas.text(inside.x + 2.0f, inside.y + 6.0f, Font::kSmall,
                          canvas.fit(Font::kSmall, error, inside.width, false), theme.second);
    }
    canvas.spot({picture.x, bottom - page.code, picture.width, page.code}, kCodeSpot);
    draw_code(canvas, theme, editing != nullptr ? editing->text : beat->code(), first_line_, editing,
              {picture.x, bottom - page.code, picture.width, page.code});
}

void JukeboxPage::draw(Canvas& canvas, const Theme& theme, const PageLayout& page, const JukeboxPlayer& player,
                       const JukeboxOptions& options, const Editing* editing) const {
    if (view_open_) {
        draw_view(canvas, theme, page, player, options, editing);
    } else {
        draw_list(canvas, theme, page, player, options);
    }
}

PageAction JukeboxPage::press_view(JukeboxPlayer& player, UiKey key) {
    recca::Bytebeat* const beat = player.bytebeat();
    const int views = static_cast<int>(View::kCount) - (beat == nullptr ? 1 : 0);
    const auto turn = [&](int direction) {
        view_ = static_cast<View>((static_cast<int>(view_) + direction + views) % views);
        return PageAction::kDone;
    };
    switch (key) {
    case UiKey::kLeft: return turn(-1);
    case UiKey::kRight: return turn(1);
    case UiKey::kBack: view_open_ = false; return PageAction::kDone;
    case UiKey::kSmaller: return PageAction::kMenu;
    case UiKey::kFavorite: return PageAction::kFavorite;
    default: break;
    }
    if (beat == nullptr) {
        return PageAction::kDone;
    }
    recca::BeatSettings settings = beat->settings();
    switch (key) {
    case UiKey::kUp: first_line_ = std::max(first_line_ - 1, 0); return PageAction::kDone;
    case UiKey::kDown:
        first_line_ = std::min(first_line_ + 1,
                               static_cast<int>(beat->code().size() / 8u)); // drawing knows the end
        return PageAction::kDone;
    case UiKey::kLarger: return PageAction::kEdit;
    case UiKey::kPageUp:
        for (const int rate : recca::kBeatRates) {
            settings.rate = rate < beat->settings().rate ? rate : settings.rate;
        }
        break;
    case UiKey::kPageDown:
        for (const int rate : recca::kBeatRates) {
            if (rate > beat->settings().rate) {
                settings.rate = rate;
                break;
            }
        }
        break;
    default: return PageAction::kNone;
    }
    player.choose_beat_settings(settings);
    return PageAction::kBeatChosen;
}

PageAction JukeboxPage::press(JukeboxPlayer& player, JukeboxOptions& options, UiKey key) {
    Jukebox& list = player.list();
    const bool playing = list.current() != nullptr;
    if (view_open_) {
        if (key == UiKey::kAccept || key == UiKey::kJoin) {
            list.toggle(options);
            return PageAction::kDone;
        }
        return press_view(player, key);
    }
    if (key == UiKey::kAccept && list.focus() == Jukebox::Focus::kFind) {
        return PageAction::kFind;
    }
    if (key == UiKey::kAccept && list.focus() == Jukebox::Focus::kButtons
        && list.button() == Jukebox::kViewButton) {
        view_open_ = playing;
        first_line_ = 0;
        return PageAction::kDone;
    }
    if (list.focus() == Jukebox::Focus::kButtons && key == UiKey::kAccept
        && (list.button() == Jukebox::kSizeButton || list.button() == Jukebox::kPadButton)) {
        return list.button() == Jukebox::kSizeButton ? PageAction::kSize : PageAction::kPad;
    }
    if (list.focus() == Jukebox::Focus::kSeek) {
        if (key == UiKey::kAccept) {
            return PageAction::kTime;
        }
        if (key == UiKey::kLeft || key == UiKey::kRight) {
            const float length = player.length(options);
            const float to = list.seconds() + (key == UiKey::kLeft ? -5.0f : 5.0f);
            (void)player.seek(length > 0.0f ? std::min(to, length - 1.0f) : to);
            return PageAction::kDone;
        }
    }
    switch (key) {
    case UiKey::kJoin: list.toggle(options); return PageAction::kDone;
    case UiKey::kSmaller: return PageAction::kMenu;
    case UiKey::kFavorite: return PageAction::kFavorite;
    case UiKey::kLetterBefore: list.jump(-1); return PageAction::kDone;
    default: break;
    }
    return jukebox_key(list, options, key) ? PageAction::kDone : PageAction::kNone;
}

PageAction JukeboxPage::tap(JukeboxPlayer& player, JukeboxOptions& options, int spot) {
    using Focus = Jukebox::Focus;
    Jukebox& list = player.list();
    if (spot >= kRowSpot) {
        list.point(Focus::kTracks, static_cast<std::size_t>(spot - kRowSpot));
        return press(player, options, UiKey::kAccept);
    }
    if (spot == kTimeSpot) {
        return PageAction::kTime;
    }
    if (spot == kPictureSpot && !view_open_) { // the next picture
        const int views = static_cast<int>(View::kCount) - (player.bytebeat() == nullptr ? 1 : 0);
        view_ = static_cast<View>((static_cast<int>(view_) + 1) % views);
        return PageAction::kDone;
    }
    if (spot == kPictureSpot) {
        return press(player, options, UiKey::kRight);
    }
    if (spot >= kChoiceSpot && spot < kPictureSpot) {
        const auto focus = static_cast<Focus>((spot - kChoiceSpot) / 2);
        list.point(focus);
        return press(player, options, focus == Focus::kFind ? UiKey::kAccept
                         : (spot - kChoiceSpot) % 2 == 0 ? UiKey::kLeft : UiKey::kRight);
    }
    if (spot >= kButtonSpot && spot < kChoiceSpot) {
        list.point(Focus::kButtons, static_cast<std::size_t>(spot - kButtonSpot));
        return press(player, options, UiKey::kAccept);
    }
    return PageAction::kNone;
}

std::size_t JukeboxPage::rows_shown(const PageLayout& page) {
    return static_cast<std::size_t>((page.footer - 9.0f - list_top(page)) / kRow);
}

} // namespace recca::platform
