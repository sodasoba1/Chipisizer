#include "platform/canvas.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace recca::platform {
namespace {

std::uint8_t to_byte(float value) {
    return static_cast<std::uint8_t>(std::clamp(value, 0.0f, 255.0f) + 0.5f);
}

// Which way each point of a closed outline goes, so that all sides move outward by one pixel.
// Boxes are drawn by the thousand, so nothing here makes a new list each time.
void find_ways(const std::vector<Point>& outline, std::vector<Point>& ways) {
    const std::size_t count = outline.size();
    ways.resize(count);
    const auto normal = [](Point from, Point to) {
        const float x = to.x - from.x;
        const float y = to.y - from.y;
        const float length = std::max(std::sqrt(x * x + y * y), 0.0001f);
        return Point{y / length, -x / length}; // outward for clockwise outlines
    };
    Point before = normal(outline[count - 1u], outline[0]);
    for (std::size_t i = 0; i < count; ++i) {
        const Point after = normal(outline[i], outline[i + 1u < count ? i + 1u : 0u]);
        const float x = before.x + after.x;
        const float y = before.y + after.y;
        // Longer at a corner, so that both edges move by the same distance.
        const float reach = 2.0f / std::max(x * x + y * y, 0.5f);
        ways[i] = {x * reach, y * reach};
        before = after;
    }
}

Point moved(Point point, Point way, float distance) { return {point.x + distance * way.x, point.y + distance * way.y}; }

} // namespace

Color with_opacity(Color color, float opacity) {
    color.a = to_byte(static_cast<float>(color.a) * opacity);
    return color;
}

Color mix(Color from, Color to, float amount) {
    const auto channel = [amount](std::uint8_t a, std::uint8_t b) {
        return to_byte(static_cast<float>(a)
                       + (static_cast<float>(b) - static_cast<float>(a)) * amount);
    };
    return {channel(from.r, to.r), channel(from.g, to.g), channel(from.b, to.b),
            channel(from.a, to.a)};
}

float approach(float value, float target, float seconds) {
    constexpr float kSpeed = 20.0f;
    const float next = target + (value - target) * std::exp(-kSpeed * seconds);
    return std::fabs(target - next) < 0.05f ? target : next;
}

void Canvas::begin(int screen_width, int screen_height) {
    const float w = static_cast<float>(std::max(screen_width, 1));
    const float h = static_cast<float>(std::max(screen_height, 1));
    const float scale = std::min(w / kLayoutWidth, h / kLayoutHeight);
    atlas_.begin_picture();
    atlas_.build(scale, face_, overlay_face_);
    width_ = w / scale;
    height_ = h / scale;
    vertices_.clear();
    spots_.clear();
    set_layer(0.0f, 0.0f, 1.0f);
}

void Canvas::set_layer(float x, float y, float opacity) {
    offset_x_ = x;
    offset_y_ = y;
    opacity_ = opacity;
}

void Canvas::set_centered_layer(float x, float y, float opacity) {
    set_layer(x + (width_ - kLayoutWidth) / 2.0f, y + (height_ - kLayoutHeight) / 2.0f, opacity);
}

void Canvas::spot(const Area& area, int what) {
    spots_.push_back({{area.x + offset_x_, area.y + offset_y_, area.width, area.height}, what});
}

Area Canvas::to_screen(const Area& area) const {
    const float scale = atlas_.scale();
    const float left = std::round((area.x + offset_x_) * scale);
    const float top = std::round((area.y + offset_y_) * scale);
    return {left, top, std::round(area.width * scale), std::round(area.height * scale)};
}

// The inside is solid, and a border one pixel wide fades out around it.
void Canvas::fill_outline(const std::vector<Point>& outline, const Paint& paint) {
    if (outline.size() < 3u) {
        return;
    }
    const auto along = [&](Point point) { return paint.downward ? point.y : point.x; };
    float low = along(outline.front());
    float high = low;
    for (const Point& point : outline) {
        low = std::min(low, along(point));
        high = std::max(high, along(point));
    }
    const Color from = faded(paint.from);
    const Color to = faded(paint.to);
    const TextureArea solid = atlas_.solid();
    const bool plain = from.r == to.r && from.g == to.g && from.b == to.b && from.a == to.a;
    const auto vertex = [&](Point point, bool edge) {
        const float amount =
            !plain && high > low ? std::clamp((along(point) - low) / (high - low), 0.0f, 1.0f) : 0.0f;
        Color color = plain ? from : mix(from, to, amount);
        color.a = edge ? std::uint8_t{0} : color.a;
        return Vertex{point.x, point.y, color, solid.u0, solid.v0};
    };
    find_ways(outline, ways_);
    const std::size_t count = outline.size();
    const std::size_t start = vertices_.size();
    vertices_.resize(start + 3u * (count - 2u) + 6u * count);
    Vertex* to_here = vertices_.data() + start;
    const Vertex first = vertex(moved(outline[0], ways_[0], -0.5f), false);
    const Vertex first_out = vertex(moved(outline[0], ways_[0], 0.5f), true);
    Vertex in = first;
    Vertex out = first_out;
    for (std::size_t i = 1; i <= count; ++i) {
        const Vertex next_in = i < count ? vertex(moved(outline[i], ways_[i], -0.5f), false) : first;
        const Vertex next_out = i < count ? vertex(moved(outline[i], ways_[i], 0.5f), true) : first_out;
        if (i > 1u && i < count) {
            *to_here++ = first;
            *to_here++ = in;
            *to_here++ = next_in;
        }
        for (const Vertex& corner : {in, out, next_out, in, next_out, next_in}) {
            *to_here++ = corner;
        }
        in = next_in;
        out = next_out;
    }
}

void Canvas::polygon(const std::vector<Point>& points, const Paint& paint) {
    const float scale = atlas_.scale();
    std::vector<Point>& outline = outline_;
    outline.clear();
    float turn = 0.0f;
    for (std::size_t i = 0; i < points.size(); ++i) {
        const Point& next = points[(i + 1u) % points.size()];
        turn += points[i].x * next.y - next.x * points[i].y;
        outline.push_back({(points[i].x + offset_x_) * scale, (points[i].y + offset_y_) * scale});
    }
    if (turn < 0.0f) {
        std::reverse(outline.begin(), outline.end());
    }
    fill_outline(outline, paint);
}

const std::vector<Point>& Canvas::rounded(const Area& area, float radius) {
    const int steps = corner_steps_;
    const Area pixels = to_screen(area);
    const float r = std::min({radius * atlas_.scale(), pixels.width / 2.0f, pixels.height / 2.0f});
    std::vector<Point>& outline = outline_;
    outline.clear();
    if (r < 1.0f) {
        outline.push_back({pixels.x, pixels.y});
        outline.push_back({pixels.x + pixels.width, pixels.y});
        outline.push_back({pixels.x + pixels.width, pixels.y + pixels.height});
        outline.push_back({pixels.x, pixels.y + pixels.height});
        return outline;
    }
    // A whole turn from the left on, for round corners; those that are cut use only the quarters.
    static const std::array<Point, 4u * kRoundSteps + 1u> kTurn = [] {
        std::array<Point, 4u * kRoundSteps + 1u> made{};
        for (std::size_t i = 0; i < made.size(); ++i) {
            const float angle = 1.57079633f * (2.0f + static_cast<float>(i) / kRoundSteps);
            made[i] = {std::cos(angle), std::sin(angle)};
        }
        return made;
    }();
    const int stride = kRoundSteps / steps;
    const Point centers[] = {{pixels.x + r, pixels.y + r},
                             {pixels.x + pixels.width - r, pixels.y + r},
                             {pixels.x + pixels.width - r, pixels.y + pixels.height - r},
                             {pixels.x + r, pixels.y + pixels.height - r}};
    for (int corner = 0; corner < 4; ++corner) {
        for (int step = 0; step <= steps; ++step) {
            const Point way = kTurn[static_cast<std::size_t>(corner * kRoundSteps + step * stride)];
            const Point point{centers[corner].x + r * way.x, centers[corner].y + r * way.y};
            // Two corners of a pill meet in one point.
            if (outline.empty() || std::fabs(outline.back().x - point.x)
                    + std::fabs(outline.back().y - point.y) > 0.01f) {
                outline.push_back(point);
            }
        }
    }
    const Point& first = outline.front();
    if (std::fabs(outline.back().x - first.x) + std::fabs(outline.back().y - first.y) < 0.01f) {
        outline.pop_back();
    }
    return outline;
}

void Canvas::box(const Area& area, float radius, const Paint& paint) {
    if (area.width > 0.0f && area.height > 0.0f) {
        fill_outline(rounded(area, radius), paint);
    }
}

void Canvas::frame(const Area& area, float radius, float thickness, const Paint& paint) {
    const std::vector<Point>& outline = rounded(area, radius);
    const float width = std::max(thickness * atlas_.scale(), 1.0f);
    const TextureArea solid = atlas_.solid();
    const Area pixels = to_screen(area);
    const Color only = faded(paint.from);
    const bool plain = paint.from.r == paint.to.r && paint.from.g == paint.to.g && paint.from.b == paint.to.b && paint.from.a == paint.to.a;
    const auto vertex = [&](Point point, bool edge) {
        const float amount = plain ? 0.0f : paint.downward ? (point.y - pixels.y) / std::max(pixels.height, 1.0f)
                                            : (point.x - pixels.x) / std::max(pixels.width, 1.0f);
        Color color = plain ? only : faded(mix(paint.from, paint.to, std::clamp(amount, 0.0f, 1.0f)));
        color.a = edge ? std::uint8_t{0} : color.a;
        return Vertex{point.x, point.y, color, solid.u0, solid.v0};
    };
    find_ways(outline, ways_);
    const std::size_t count = outline.size();
    const float reach[] = {0.5f, -0.5f, 0.5f - width, -0.5f - width};
    const std::size_t start = vertices_.size();
    vertices_.resize(start + 18u * count);
    Vertex* to_here = vertices_.data() + start;
    for (std::size_t ring = 0; ring < 3u; ++ring) {
        const auto pair = [&](std::size_t i) {
            return std::array<Vertex, 2>{vertex(moved(outline[i], ways_[i], reach[ring]), ring == 0u),
                                         vertex(moved(outline[i], ways_[i], reach[ring + 1u]), ring == 2u)};
        };
        const std::array<Vertex, 2> first = pair(0);
        std::array<Vertex, 2> now = first;
        for (std::size_t i = 1; i <= count; ++i) {
            const std::array<Vertex, 2> next = i < count ? pair(i) : first;
            for (const Vertex& corner : {now[0], next[0], next[1], now[0], next[1], now[1]}) {
                *to_here++ = corner;
            }
            now = next;
        }
    }
}

void Canvas::frame(const Area& area, float radius, float thickness, float step,
                   const FrameColor& color) {
    const float scale = atlas_.scale();
    const std::vector<Point>& corners = rounded(area, radius);
    std::vector<Point> outline;
    std::vector<float> way; // from the start of the outline to each point
    std::vector<bool> between; // not at a corner
    float length = 0.0f;
    for (std::size_t i = 0; i < corners.size(); ++i) {
        const Point from = corners[i];
        const Point to = corners[(i + 1u) % corners.size()];
        const float side = std::hypot(to.x - from.x, to.y - from.y);
        const int parts = std::max(static_cast<int>(std::ceil(side / (step * scale))), 1);
        for (int part = 0; part < parts; ++part) {
            const float amount = static_cast<float>(part) / static_cast<float>(parts);
            outline.push_back({from.x + (to.x - from.x) * amount, from.y + (to.y - from.y) * amount});
            way.push_back(length + side * amount);
            between.push_back(part > 0);
        }
        length += side;
    }
    const float width = std::max(thickness * scale, 1.0f);
    const TextureArea solid = atlas_.solid();
    const Area pixels = to_screen(area);
    std::vector<Color> colors;
    for (std::size_t i = 0; i < outline.size(); ++i) {
        colors.push_back(faded(color(way[i] / std::max(length, 1.0f), (outline[i].x - pixels.x) / scale,
                                     (outline[i].y - pixels.y) / scale)));
    }
    // Points inside of a side that has only one color there are not needed.
    const auto same = [&](std::size_t one, std::size_t two) {
        const Color& a = colors[one];
        const Color& b = colors[two];
        return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
    };
    std::vector<Point> needed;
    std::vector<Color> needed_colors;
    for (std::size_t i = 0; i < outline.size(); ++i) {
        const std::size_t next = (i + 1u) % outline.size();
        if (!between[i] || !same(i, i - 1u) || !same(i, next)) {
            needed.push_back(outline[i]);
            needed_colors.push_back(colors[i]);
        }
    }
    outline = std::move(needed);
    colors = std::move(needed_colors);
    find_ways(outline, ways_);
    const float reach[] = {0.5f, -0.5f, 0.5f - width, -0.5f - width};
    const auto vertex = [&](int ring, std::size_t i) {
        const Point place = moved(outline[i], ways_[i], reach[ring]);
        Color tint = colors[i];
        tint.a = ring == 0 || ring == 3 ? std::uint8_t{0} : tint.a;
        return Vertex{place.x, place.y, tint, solid.u0, solid.v0};
    };
    for (int ring = 0; ring < 3; ++ring) {
        for (std::size_t i = 0; i < outline.size(); ++i) {
            const std::size_t next = (i + 1u) % outline.size();
            if (colors[i].a == 0u && colors[next].a == 0u) {
                continue;
            }
            const Vertex quad[] = {vertex(ring, i), vertex(ring, next), vertex(ring + 1, next),
                                   vertex(ring + 1, i)};
            for (const int corner : {0, 1, 2, 0, 2, 3}) {
                vertices_.push_back(quad[corner]);
            }
        }
    }
}

void Canvas::stripes(const Area& area, float distance, float thickness, Color color) {
    for (float start = distance / 2.0f; start < area.width + area.height; start += distance) {
        // From the top or right edge down to the left or bottom edge
        const Point from{area.x + std::min(start, area.width), area.y + std::max(start - area.width, 0.0f)};
        const Point to{area.x + std::max(start - area.height, 0.0f), area.y + std::min(start, area.height)};
        line(from, to, thickness, color);
    }
}

void Canvas::begin_clip(float left, float right) {
    clips_ = true;
    clip_left_ = (left + offset_x_) * atlas_.scale();
    clip_right_ = (right + offset_x_) * atlas_.scale();
}

void Canvas::end_clip() {
    clips_ = false;
}

void Canvas::stretch(std::size_t since, Point center, float across, float down) {
    const float x = (center.x + offset_x_) * atlas_.scale();
    const float y = (center.y + offset_y_) * atlas_.scale();
    for (std::size_t i = since; i < vertices_.size(); ++i) {
        vertices_[i].x = x + (vertices_[i].x - x) * across;
        vertices_[i].y = y + (vertices_[i].y - y) * down;
    }
}

void Canvas::shrink(std::size_t since, const Area& into) {
    const float scale = atlas_.scale();
    const float size = into.width / width();
    for (std::size_t i = since; i < vertices_.size(); ++i) {
        vertices_[i].x = into.x * scale + vertices_[i].x * size;
        vertices_[i].y = into.y * scale + vertices_[i].y * size;
    }
}

void Canvas::line(Point from, Point to, float thickness, Color color) {
    const float x = to.x - from.x;
    const float y = to.y - from.y;
    const float reach = thickness / 2.0f / std::max(std::sqrt(x * x + y * y), 0.001f);
    const float side_x = -y * reach;
    const float side_y = x * reach;
    polygon({{from.x + side_x, from.y + side_y}, {to.x + side_x, to.y + side_y},
             {to.x - side_x, to.y - side_y}, {from.x - side_x, from.y - side_y}}, color);
}

void Canvas::picture(float x, float y, float w, float h, const TextureArea& whole, Color color) {
    TextureArea area = whole;
    if (clips_) {
        const float left = std::max(x, clip_left_);
        const float right = std::min(x + w, clip_right_);
        if (left >= right) {
            return;
        }
        const float per_pixel = (whole.u1 - whole.u0) / w;
        area.u0 = whole.u0 + (left - x) * per_pixel;
        area.u1 = whole.u0 + (right - x) * per_pixel;
        x = left;
        w = right - left;
    }
    const Vertex corners[] = {{x, y, color, area.u0, area.v0},
                              {x + w, y, color, area.u1, area.v0},
                              {x + w, y + h, color, area.u1, area.v1},
                              {x, y + h, color, area.u0, area.v1}};
    for (const int corner : {0, 1, 2, 0, 2, 3}) {
        vertices_.push_back(corners[corner]);
    }
}

void Canvas::quad(const Area& area, Color color) {
    const Area pixels = to_screen(area);
    picture(pixels.x, pixels.y, pixels.width, pixels.height, atlas_.solid(), faded(color));
}

void Canvas::stroke(const Area& area, Color color) {
    const float scale = atlas_.scale();
    picture((area.x + offset_x_) * scale, (area.y + offset_y_) * scale, area.width * scale, area.height * scale, atlas_.solid(), faded(color));
}

float Canvas::text(float x, float middle_y, Font font, const std::string& value, Color color) {
    const float scale = atlas_.scale();
    const Color tint = faded(color);
    const float baseline =
        std::round((middle_y + offset_y_) * scale + atlas_.cap_height(font) / 2.0f);
    float pen = (x + offset_x_) * scale;
    for (std::size_t position = 0; position < value.size();) {
        const UiAtlas::Glyph& glyph = atlas_.glyph(font, next_character(value, position));
        if (glyph.width > 0.0f) {
            picture(std::round(pen) + glyph.x, baseline + glyph.y, glyph.width, glyph.height,
                    glyph.area, tint);
        }
        pen += glyph.advance;
    }
    return pen / scale - offset_x_;
}

float Canvas::text_width(Font font, const std::string& value) const {
    float width = 0.0f;
    for (std::size_t position = 0; position < value.size();) {
        width += atlas_.glyph(font, next_character(value, position)).advance;
    }
    return width / atlas_.scale();
}

void Canvas::text_right(float right, float middle_y, Font font, const std::string& value,
                        Color color) {
    (void)text(right - text_width(font, value), middle_y, font, value, color);
}

std::string Canvas::fit(Font font, const std::string& value, float max_width,
                        bool keep_end) const {
    if (text_width(font, value) <= max_width) {
        return value;
    }
    static const std::string kDots = "...";
    std::vector<std::size_t> starts; // of each character
    for (std::size_t position = 0; position < value.size();) {
        starts.push_back(position);
        (void)next_character(value, position);
    }
    // Widths only add up, so the longest part that fits can be found from the end that stays.
    const float room = (max_width - text_width(font, kDots)) * atlas_.scale();
    const std::size_t count = starts.size();
    float width = 0.0f;
    std::size_t kept = 0;
    while (kept + 1u < count) {
        std::size_t position = starts[keep_end ? count - 1u - kept : kept];
        width += atlas_.glyph(font, next_character(value, position)).advance;
        if (width > room) {
            break;
        }
        ++kept;
    }
    return kept == 0u ? std::string() : keep_end ? kDots + value.substr(starts[count - kept]) : value.substr(0, starts[kept]) + kDots;
}

float Canvas::logo_width(float height) const {
    return atlas_.logo_width() * height / UiAtlas::kLogoHeight;
}

void Canvas::logo(float x, float y, float height, Color shape, Color outline) {
    const Area pixels = to_screen({x, y, logo_width(height), height});
    picture(pixels.x, pixels.y, pixels.width, pixels.height, atlas_.logo_shape(), faded(shape));
    picture(pixels.x, pixels.y, pixels.width, pixels.height, atlas_.logo_outline(),
            faded(outline));
}

} // namespace recca::platform
