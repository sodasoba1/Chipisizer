#include "app/options_page.hpp"

#include <algorithm>

namespace chipisizer {

using recca::platform::with_opacity;

bool OptionsPage::is_value(int id) const {
    return id >= kFirst && id < kFirst + static_cast<int>(SettingRow::kQuit);
}

void OptionsPage::act(int id, Act) {
    if (id == kFirst + static_cast<int>(SettingRow::kQuit) && on_quit) {
        on_quit();
    }
}

void OptionsPage::change(int id, int amount) {
    const auto row = static_cast<SettingRow>(id - kFirst);
    const int one = amount > 0 ? 1 : -1;
    if (row == SettingRow::kFolder) {
        const int count = static_cast<int>(folders_.size()) + 1;
        if (settings_.music_path.empty()) {
            settings_.folder = (settings_.folder + one + count) % count;
        }
        settings_.music_path.clear();
        if (on_folder) {
            on_folder();
        }
        return;
    }
    change_setting(settings_, row, one);
}

std::string OptionsPage::help(int id) const {
    return setting_help(static_cast<SettingRow>(id - kFirst));
}

void OptionsPage::draw(Ui& ui, const Area& area) {
    constexpr int kAcross = 2;
    constexpr float kFoot = 18.0f; // who made it
    constexpr int kRows = kOptionRows;
    const float width = area.width / kAcross;
    const float height = std::min((area.height - kFoot) / static_cast<float>((kRows + kAcross - 1) / kAcross), 52.0f);
    for (int number = 0; number < kRows; ++number) {
        const auto row = static_cast<SettingRow>(number);
        const Area place{area.x + static_cast<float>(number % kAcross) * width,
                         area.y + static_cast<float>(number / kAcross) * height, width - 6.0f, height - 6.0f};
        const Color color = track_color(number);
        std::string value = setting_value(settings_, row);
        if (row == SettingRow::kFolder) {
            value = !settings_.music_path.empty() ? settings_.music_path : settings_.folder == 0 || settings_.folder > static_cast<int>(folders_.size())
                ? "AUTOMATIC" : folders_[static_cast<std::size_t>(settings_.folder - 1)];
        }
        const float middle = place.y + place.height / 2.0f;
        ui.canvas.box(place, 6.0f, {with_opacity(color, 0.32f), with_opacity(color, 0.07f)});
        const float start = ui.canvas.text(place.x + 12.0f, middle, Font::kBody, setting_label(row),
                                           {255, 255, 255});
        ui.canvas.text_right(place.x + place.width - 12.0f, middle, Font::kBody,
                             ui.canvas.fit(Font::kBody, value, place.x + place.width - 24.0f - start, true),
                             ui.theme.second);
        ui.place(place, kFirst + number, 6.0f);
    }
    const float foot = area.y + area.height - kFoot / 2.0f;
    (void)ui.canvas.text(area.x + 12.0f, foot, Font::kBody, "by sodasoba1", ui.theme.second);
    ui.canvas.text_right(area.x + area.width - 18.0f, foot, Font::kBody, "github.com/sodasoba1", ui.theme.second);
}

} // namespace chipisizer
