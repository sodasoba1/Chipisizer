#include "app/ui.hpp"

#include <algorithm>
#include <cmath>

namespace chipisizer {

using recca::platform::mix;
using recca::platform::with_opacity;

namespace {

constexpr Color kWhite{255, 255, 255};
constexpr Color kBlack{0, 0, 0};

} // namespace

Color track_color(int track) {
    constexpr Color kColors[] = {{255, 92, 92},  {255, 176, 46}, {240, 232, 70}, {96, 224, 110},
                                 {54, 214, 255}, {110, 140, 255}, {190, 110, 255}, {255, 84, 184}};
    return kColors[static_cast<std::size_t>(track) % 8u];
}

void Ui::place(const Area& area, int id, float radius) {
    canvas.spot(area, id);
    if (focused(id)) {
        const float beat = grabbed_ ? 0.6f + 0.4f * std::sin(time * 12.0f) : 1.0f;
        canvas.frame({area.x - 1.5f, area.y - 1.5f, area.width + 3.0f, area.height + 3.0f}, radius + 1.5f,
                     1.8f, with_opacity(grabbed_ ? theme.second : kWhite, beat));
    }
}

void Ui::label(const Area& area, Font font, const std::string& text, Color color) {
    const std::string fitting = canvas.fit(font, text, area.width - 3.0f, false);
    (void)canvas.text(area.x + (area.width - canvas.text_width(font, fitting)) / 2.0f,
                      area.y + area.height / 2.0f, font, fitting, color);
}

float Ui::paragraph(const Area& area, Font font, float line, const std::string& text, Color color) {
    float y = area.y + line / 2.0f;
    std::string now;
    const auto put = [&] {
        if (y < area.y + area.height) {
            (void)canvas.text(area.x, y, font, now, color);
        }
        y += line;
        now.clear();
    };
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t end = std::min(text.find_first_of(" \n", at), text.size());
        const std::string word = text.substr(at, end - at);
        if (!now.empty() && canvas.text_width(font, now + " " + word) > area.width) {
            put();
        }
        now += (now.empty() ? "" : " ") + word;
        if (end < text.size() && text[end] == '\n') {
            put();
            y += 0.25f * line;
        }
        at = end + 1u;
    }
    if (!now.empty()) {
        put();
    }
    return y - line / 2.0f;
}

void Ui::button(const Area& area, int id, const std::string& text, bool lit) {
    button(area, id, text, lit, theme.second);
}

void Ui::button(const Area& area, int id, const std::string& text, bool lit, Color color) {
    if (lit) {
        canvas.box(area, 4.0f, {color, mix(color, kBlack, 0.3f), true});
    } else {
        canvas.box(area, 4.0f, {with_opacity(theme.dim, 0.26f), with_opacity(theme.dim, 0.13f), true});
    }
    label(area, Font::kSmall, text, lit ? kBlack : theme.text);
    place(area, id);
}

void Ui::value(const Area& area, int id, const std::string& name, const std::string& text) {
    canvas.box(area, 4.0f, with_opacity(kBlack, 0.35f));
    const float middle = area.y + area.height / 2.0f;
    const float start = canvas.text(area.x + 5.0f, middle, Font::kTiny, name, theme.dim);
    canvas.text_right(area.x + area.width - 5.0f, middle, Font::kSmall,
                      canvas.fit(Font::kSmall, text, area.x + area.width - 9.0f - start, false), theme.second);
    place(area, id);
}

void Ui::knob(const Area& area, int id, const std::string& name, const std::string& text, float amount,
              Color color) {
    constexpr float kTurn = 6.2831853f;
    const float radius = std::min(area.height * 0.34f, 11.0f);
    const Point center{area.x + radius + 4.0f, area.y + area.height / 2.0f};
    const auto at = [&](float part, float reach) { // around from the lower left to the lower right
        const float angle = kTurn * (0.375f + 0.75f * part);
        return Point{center.x + std::cos(angle) * reach, center.y + std::sin(angle) * reach};
    };
    canvas.box(area, 4.0f, with_opacity(kBlack, 0.28f));
    canvas.box({center.x - radius, center.y - radius, 2.0f * radius, 2.0f * radius}, radius,
               {mix(theme.panel, kWhite, 0.24f), mix(theme.panel, kWhite, 0.07f), true});
    constexpr int kDots = 14;
    for (int dot = 0; dot < kDots; ++dot) {
        const float part = static_cast<float>(dot) / (kDots - 1);
        canvas.line(at(part, radius + 1.5f), at(part + 0.045f, radius + 1.5f), 1.7f,
                    part <= amount + 0.001f ? color : with_opacity(theme.dim, 0.25f));
    }
    canvas.line(at(amount, radius * 0.25f), at(amount, radius * 0.85f), 1.8f, kWhite);
    const float left = area.x + 2.0f * radius + 10.0f;
    const float width = area.x + area.width - left - 1.0f;
    (void)canvas.text(left, area.y + area.height * 0.32f, Font::kTiny,
                      canvas.fit(Font::kTiny, name, width, false), theme.dim);
    (void)canvas.text(left, area.y + area.height * 0.7f, Font::kTiny,
                      canvas.fit(Font::kTiny, text, width, false), theme.text);
    place(area, id);
}

void Ui::piano(const Area& area, int spot, const std::function<bool(int)>& held, Color color) {
    const float each = area.width / 15.0f;
    for (const bool black : {false, true}) { // those on top of the others
        int white = 0;
        for (int key = 0; key < kPianoKeys; ++key) {
            const int note = key % 12;
            if (note != 1 && note != 3 && note != 6 && note != 8 && note != 10) {
                if (!black) {
                    const Area at{area.x + static_cast<float>(white) * each, area.y, each - 1.5f, area.height};
                    canvas.box(at, 3.0f, held(key) ? color : Color{232, 232, 240});
                    place(at, spot + key, 3.0f);
                }
                ++white;
            } else if (black) {
                const Area at{area.x + (static_cast<float>(white) - 0.32f) * each, area.y, each * 0.62f, area.height * 0.58f};
                canvas.box(at, 3.0f, held(key) ? color : Color{22, 20, 30});
                place(at, spot + key, 3.0f);
            }
        }
    }
}

const Canvas::Spot* find_spot(const std::vector<Canvas::Spot>& spots, int id) {
    const auto found = std::find_if(spots.begin(), spots.end(),
                                    [id](const Canvas::Spot& spot) { return spot.what == id; });
    return found == spots.end() ? nullptr : &*found;
}

const Canvas::Spot* spot_at(const std::vector<Canvas::Spot>& spots, Point point) {
    for (auto spot = spots.rbegin(); spot != spots.rend(); ++spot) {
        const Area& area = spot->area;
        if (point.x >= area.x && point.y >= area.y && point.x < area.x + area.width
            && point.y < area.y + area.height) {
            return &*spot;
        }
    }
    return nullptr;
}

int next_spot(const std::vector<Canvas::Spot>& spots, int id, int right, int down) {
    const Canvas::Spot* const now = find_spot(spots, id);
    if (now == nullptr) {
        for (const Canvas::Spot& spot : spots) {
            if (spot.what < Ui::kPageSpots) {
                return spot.what;
            }
        }
        return id;
    }
    const auto middle = [](const Area& area) {
        return Point{area.x + area.width / 2.0f, area.y + area.height / 2.0f};
    };
    const Point from = middle(now->area);
    int best = id;
    float least = 1e9f;
    for (const Canvas::Spot& spot : spots) {
        if (spot.what >= Ui::kPageSpots || spot.what == id) {
            continue;
        }
        const Point to = middle(spot.area);
        const float ahead = right != 0 ? (to.x - from.x) * static_cast<float>(right)
                                       : (to.y - from.y) * static_cast<float>(down);
        // How far it is to the side, where nothing of it is straight ahead.
        const Area& a = now->area;
        const Area& b = spot.area;
        const float aside = right != 0
            ? std::max({b.y - (a.y + a.height), a.y - (b.y + b.height), 0.0f})
            : std::max({b.x - (a.x + a.width), a.x - (b.x + b.width), 0.0f});
        const float off = right != 0 ? std::fabs(to.y - from.y) : std::fabs(to.x - from.x);
        if (ahead < 2.0f || (right != 0 && aside > 0.0f)) {
            continue; // left and right stay in the row
        }
        const float distance = ahead + 3.0f * aside + 0.3f * off;
        if (distance < least) {
            least = distance;
            best = spot.what;
        }
    }
    return best;
}

} // namespace chipisizer
