#include "app/home_page.hpp"

#include "platform/banner.hpp"

namespace chipisizer {

using recca::platform::mix;
using recca::platform::with_opacity;

namespace {

enum Spot { kCardSpot = 10, kOptions = kCardSpot + HomePage::kCards, kPatching, kExit };
constexpr Color kWhite{255, 255, 255};
constexpr const char* kNames[HomePage::kCards] = {"PLAYER", "SYNTHS", "REBIRTH", "TOYS"};
constexpr const char* kAbout[HomePage::kCards] = {
    "CHIPTUNES, MODULES, PLAYLISTS AND BYTEBEAT", "TURN THE KNOBS AND BUILD LOOPS OUT OF LAYERS",
    "303, 808, 909 AND MORE IN STEPS", "MUSIC THAT MAKES ITSELF, WITH A CHAOS PAD"};
constexpr int kColors[HomePage::kCards] = {4, 6, 1, 3};

} // namespace

HomePage::HomePage(Session& session) : Page(session) {
    for (std::size_t card = 0; card < titles_.size(); ++card) {
        titles_[card] = recca::platform::make_banner(kNames[card], recca::platform::kFigletStyle);
    }
}

int HomePage::first_focus() const { return kCardSpot; }

void HomePage::act(int id, Act) {
    if (id == kPatching && on_patching) {
        on_patching();
    } else if (id == kExit && on_exit) {
        on_exit();
    } else if (id >= kCardSpot && id <= kOptions && on_open) {
        on_open(id - kCardSpot);
    }
}

std::string HomePage::help(int id) const {
    if (id == kPatching) {
        return patching ? "ALL SECTIONS PLAY TOGETHER, AND THE CHAOS PAD BENDS THEM ALL" : "EACH SECTION PLAYS ALONE";
    }
    if (id == kExit) {
        return "ENDS CHIPISIZER. SAVE YOUR SONG IN REBIRTH FIRST";
    }
    if (id >= kCardSpot && id < kCardSpot + kCards) {
        return kAbout[id - kCardSpot];
    }
    return id == kOptions ? "VOLUME, MUSIC FOLDER, TILT AND RUMBLE, THE AMP AND THE THEMES" : "";
}

void HomePage::draw(Ui& ui, const Area& area) {
    constexpr float kFoot = 38.0f;
    const float width = area.width / 2.0f;
    const float height = (area.height - kFoot) / 2.0f;
    for (int card = 0; card < kCards; ++card) {
        const auto number = static_cast<std::size_t>(card);
        const Area place{area.x + static_cast<float>(card % 2) * width + 3.0f, area.y + static_cast<float>(card / 2) * height, width - 6.0f, height - 7.0f};
        const Color color = track_color(kColors[number]);
        ui.canvas.box(place, 10.0f, {with_opacity(color, 0.55f), with_opacity(color, 0.12f), true});
        ui.canvas.frame(place, 10.0f, 1.5f, with_opacity(color, 0.8f));
        (void)recca::platform::draw_banner(ui.canvas, kWhite, mix(color, kWhite, 0.35f), titles_[number],
                                           {place.x + 16.0f, place.y + 14.0f, place.width - 32.0f, place.height - 50.0f}, ui.time, false);
        if (!sounds[number].empty()) {
            const float y = place.y + place.height - 18.0f;
            ui.canvas.box({place.x + 16.0f, y - 4.0f, 8.0f, 8.0f}, 4.0f, kWhite);
            (void)ui.canvas.text(place.x + 30.0f, y, Font::kSmall,
                                 ui.canvas.fit(Font::kSmall, sounds[number], place.width - 42.0f, false), mix(color, kWhite, 0.6f));
        }
        ui.place(place, kCardSpot + card, 10.0f);
    }
    const float top = area.y + area.height - kFoot + 5.0f;
    ui.button({area.x + 3.0f, top, width - 6.0f, kFoot - 7.0f}, kPatching, patching ? "PATCHING IS ON: ALL PLAY TOGETHER" : "PATCHING IS OFF: EACH PLAYS ALONE", patching);
    const float half = (width - 12.0f) / 2.0f;
    ui.button({area.x + width + 3.0f, top, half, kFoot - 7.0f}, kOptions, "OPTIONS", false);
    ui.button({area.x + width + 9.0f + half, top, half, kFoot - 7.0f}, kExit, "EXIT", false);
}

} // namespace chipisizer
