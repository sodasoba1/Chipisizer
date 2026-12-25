#include "app/menu_page.hpp"

#include "platform/ui_parts.hpp"

#include <algorithm>

namespace chipisizer {

using recca::platform::with_opacity;

namespace {

constexpr int kRowSpot = 10;
constexpr float kRow = 22.0f;
constexpr Color kWhite{255, 255, 255};

} // namespace

void MenuPage::show(std::function<Sheet()> sheet, std::function<void()> on_back) {
    sheet_ = std::move(sheet);
    on_back_ = std::move(on_back);
    now_ = sheet_ ? sheet_() : Sheet{};
    first_ = 0;
    focus_ = kRowSpot;
}

const MenuPage::Item* MenuPage::item(int id) const {
    const int number = id - kRowSpot;
    return number >= 0 && number < static_cast<int>(now_.items.size()) ? &now_.items[static_cast<std::size_t>(number)] : nullptr;
}

int MenuPage::first_focus() const { return kRowSpot; }

bool MenuPage::is_value(int id) const {
    const Item* const what = item(id);
    return what != nullptr && what->change;
}

float MenuPage::row_height(int id) const { return item(id) != nullptr && !is_value(id) && static_cast<int>(now_.items.size()) > shown_ ? kRow : 0.0f; }

void MenuPage::scroll(int, int rows) { first_ = std::clamp(first_ + rows, 0, std::max(static_cast<int>(now_.items.size()) - shown_, 0)); }

int MenuPage::edge(int id, int down) {
    const int number = id - kRowSpot;
    const int next = number + down;
    if (number < 0 || next < 0 || next >= static_cast<int>(now_.items.size()) || (down < 0 ? number > first_ : number < first_ + shown_ - 1)) {
        return -1;
    }
    scroll(id, down);
    return id + down;
}

void MenuPage::act(int id, Act) {
    if (id == kOutside) {
        close();
        return;
    }
    if (const Item* const what = item(id)) {
        const Item copy = *what; // it can close or change the sheet
        if (copy.use) {
            copy.use();
        } else if (copy.change) {
            copy.change(1);
        }
    }
}

void MenuPage::change(int id, int amount) {
    if (const Item* const what = item(id); what != nullptr && what->change) {
        const Item copy = *what;
        copy.change(amount > 0 ? 1 : -1);
    }
}

bool MenuPage::back() {
    if (on_back_) {
        const std::function<void()> before = std::move(on_back_);
        on_back_ = nullptr;
        before();
    } else {
        close();
    }
    return true;
}

std::string MenuPage::help(int id) const {
    const Item* const what = item(id);
    return what == nullptr ? "" : what->help;
}

void MenuPage::draw(Ui& ui, const Area& area) {
    now_ = sheet_ ? sheet_() : Sheet{};
    const int count = static_cast<int>(now_.items.size());
    constexpr float kWidth = 400.0f;
    constexpr float kHead = 30.0f;
    shown_ = std::max(std::min(count, static_cast<int>((area.height - kHead - 8.0f) / kRow)), 1);
    first_ = std::clamp(first_, 0, std::max(count - shown_, 0));
    const float height = kHead + static_cast<float>(shown_) * kRow + 8.0f;
    const Area sheet{area.x + (area.width - kWidth) / 2.0f, area.y + (area.height - height) / 2.0f, kWidth, height};
    ui.canvas.box({0.0f, 0.0f, ui.canvas.width(), area.y + area.height + 2.0f}, 0.0f, with_opacity(Color{0, 0, 0}, 0.62f));
    ui.canvas.spot({0.0f, 0.0f, ui.canvas.width(), area.y + area.height + 2.0f}, kOutside);
    ui.canvas.box(sheet, 10.0f, {ui.theme.panel, recca::platform::mix(ui.theme.panel, ui.theme.main, 0.2f), true});
    ui.canvas.frame(sheet, 10.0f, 1.5f, with_opacity(ui.theme.main, 0.9f));
    ui.canvas.spot(sheet, kOutside + 1); // nothing
    (void)ui.canvas.text(sheet.x + 14.0f, sheet.y + kHead / 2.0f + 1.0f, Font::kBody,
                         ui.canvas.fit(Font::kBody, now_.title, sheet.width - 28.0f, false), ui.theme.second);
    for (int row = 0; row < shown_ && first_ + row < count; ++row) {
        const Item& what = now_.items[static_cast<std::size_t>(first_ + row)];
        const Area place{sheet.x + 8.0f, sheet.y + kHead + static_cast<float>(row) * kRow, sheet.width - 20.0f, kRow - 2.0f};
        const float middle = place.y + place.height / 2.0f;
        ui.canvas.box(place, 4.0f, with_opacity(ui.theme.dim, 0.12f));
        const float end = ui.canvas.text(place.x + 9.0f, middle, Font::kBody, ui.canvas.fit(Font::kBody, what.name, place.width - 20.0f, false), kWhite);
        if (!what.value.empty()) {
            const float right = place.x + place.width - (what.change ? 18.0f : 9.0f);
            const std::string value = ui.canvas.fit(Font::kBody, what.value, right - end - 22.0f, false);
            ui.canvas.text_right(right, middle, Font::kBody, value, ui.theme.second);
            if (what.change) {
                recca::platform::draw_chevron(ui.canvas, right + 8.0f, middle, 1.0f, kWhite);
                recca::platform::draw_chevron(ui.canvas, right - ui.canvas.text_width(Font::kBody, value) - 8.0f, middle, -1.0f, kWhite);
            }
        }
        ui.place(place, kRowSpot + first_ + row, 4.0f);
    }
    if (count > shown_) {
        const float whole = static_cast<float>(shown_) * kRow;
        const float part = std::max(whole * static_cast<float>(shown_) / static_cast<float>(count), 12.0f);
        const float at = static_cast<float>(first_) / static_cast<float>(count - shown_);
        ui.canvas.box({sheet.x + sheet.width - 9.0f, sheet.y + kHead + at * (whole - part), 4.0f, part}, 2.0f, ui.theme.second);
    }
}

} // namespace chipisizer
