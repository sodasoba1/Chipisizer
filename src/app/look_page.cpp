#include "app/look_page.hpp"

#include "platform/theme.hpp"
#include "platform/ui_atlas.hpp"

#include <algorithm>

namespace chipisizer {

using namespace recca::platform;

namespace {

enum Spot { kMain = 10, kSecond, kBack, kFade, kThemeSpot = 100, kFaceSpot = 200 };
constexpr Color kWhite{255, 255, 255};

} // namespace

int LookPage::first_focus() const { return kThemeSpot + settings_.colors; }

bool LookPage::is_value(int id) const { return id >= kMain && id <= kFade; }

void LookPage::act(int id, Act) {
    if (id >= kFaceSpot && id < kFaceSpot + kFaceCount) {
        settings_.face = id - kFaceSpot;
    } else if (id >= kThemeSpot && id <= kThemeSpot + kThemeCount) { // the last one is one's own
        settings_.colors = id - kThemeSpot;
    }
}

void LookPage::change(int id, int amount) {
    const int one = amount > 0 ? 1 : -1;
    const auto turn = [one](int& value, int count) { value = (value + one + count) % count; };
    switch (id) {
    case kMain: turn(settings_.own_main, kUiColorCount); break;
    case kSecond: turn(settings_.own_second, kUiColorCount); break;
    case kBack: turn(settings_.own_back, kBackColorCount); break;
    case kFade: turn(settings_.own_fade, kBackColorCount); break;
    default: return;
    }
    settings_.colors = kThemeCount;
}

std::string LookPage::help(int id) const {
    if (id >= kFaceSpot) {
        return "THE LETTERS OF ALL PAGES";
    }
    if (id >= kThemeSpot) {
        return id == kThemeSpot + kThemeCount ? "YOUR OWN COLORS, FROM THE ROW BELOW" : "A THEME";
    }
    switch (id) {
    case kMain: return "TITLES AND EDGES";
    case kSecond: return "VALUES AND WHAT IS CHOSEN";
    case kBack: return "THE TOP OF THE BACKGROUND";
    case kFade: return "THE BOTTOM OF THE BACKGROUND";
    default: return "";
    }
}

void LookPage::draw(Ui& ui, const Area& area) {
    constexpr float kHead = 15.0f;
    constexpr float kGap = 4.0f;
    const auto head = [&](float y, const char* text) { (void)ui.canvas.text(area.x + 3.0f, y + kHead / 2.0f, Font::kSmall, text, ui.theme.second); };
    float y = area.y;
    head(y, "THEMES");
    y += kHead;
    constexpr int kAcross = 5;
    constexpr float kRow = 23.0f;
    const float width = (area.width + kGap) / kAcross;
    for (int number = 0; number <= kThemeCount; ++number) {
        const Theme look = make_theme(number, settings_.own_main, settings_.own_second, settings_.own_back, settings_.own_fade);
        const Area place{area.x + static_cast<float>(number % kAcross) * width, y + static_cast<float>(number / kAcross) * kRow, width - kGap, kRow - 3.0f};
        ui.canvas.box(place, 5.0f, {look.back, look.panel});
        ui.canvas.box({place.x + 5.0f, place.y + 5.0f, 9.0f, place.height - 10.0f}, 2.5f, look.main);
        ui.canvas.box({place.x + 16.0f, place.y + 5.0f, 9.0f, place.height - 10.0f}, 2.5f, look.second);
        (void)ui.canvas.text(place.x + 31.0f, place.y + place.height / 2.0f, Font::kSmall,
                             ui.canvas.fit(Font::kSmall, number == kThemeCount ? "YOUR OWN" : kThemes[number].name, place.width - 36.0f, false), kWhite);
        ui.canvas.frame(place, 5.0f, settings_.colors == number ? 2.0f : 0.8f, settings_.colors == number ? look.second : with_opacity(look.main, 0.6f));
        ui.place(place, kThemeSpot + number, 5.0f);
    }
    y += static_cast<float>(kThemeCount / kAcross + 1) * kRow + 1.0f;
    const float quarter = (area.width + kGap) / 4.0f;
    const auto pick = [&](int column, int id, const char* label, const char* name, Color color) {
        const Area place{area.x + static_cast<float>(column) * quarter, y, quarter - kGap, 20.0f};
        ui.value(place, id, label, name);
        ui.canvas.box({place.x, place.y + place.height - 2.5f, place.width, 2.5f}, 1.0f, color);
    };
    pick(0, kMain, "MAIN", kUiColors[settings_.own_main].name, kUiColors[settings_.own_main].color);
    pick(1, kSecond, "SECOND", kUiColors[settings_.own_second].name, kUiColors[settings_.own_second].color);
    pick(2, kBack, "TOP", kBackColors[settings_.own_back].name, kBackColors[settings_.own_back].color);
    pick(3, kFade, "BOTTOM", kBackColors[settings_.own_fade].name, kBackColors[settings_.own_fade].color);
    y += 24.0f;
    head(y, "LETTERS");
    y += kHead;
    constexpr int kFacesAcross = 7;
    const float face = (area.width + kGap) / kFacesAcross;
    for (int number = 0; number < kFaceCount; ++number) {
        ui.button({area.x + static_cast<float>(number % kFacesAcross) * face, y + static_cast<float>(number / kFacesAcross) * 23.0f, face - kGap, 20.0f},
                  kFaceSpot + number, kFaceNames[number], settings_.face == number);
    }
}

} // namespace chipisizer
