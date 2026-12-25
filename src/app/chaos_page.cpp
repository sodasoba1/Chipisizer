#include "app/chaos_page.hpp"

#include <algorithm>
#include <cmath>

namespace chipisizer {

using namespace synth;
using recca::platform::mix;
using recca::platform::with_opacity;

namespace {

enum Spot {
    kPad = ChaosPage::kPad, kHold, kPlayer, kRoot, kScale, kNotes,
    kEffectSpot = 100, // + effect
    kRunSpot = 200,    // + toy
    kPlay = 300, kPattern,
    kMuteSpot = 310,   // + track
};

constexpr int kEffects = static_cast<int>(ChaosEffect::kCount);
constexpr int kDegrees = 15; // from left to right
constexpr const char* kRoots[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
constexpr Color kBlack{0, 0, 0};
constexpr Color kWhite{255, 255, 255};

} // namespace

int ChaosPage::first_focus() const { return kEffectSpot; }

bool ChaosPage::is_value(int id) const { return id == kPlayer || id == kRoot || id == kScale || id == kPattern; }

void ChaosPage::check_player() { player_ = session_.melody_for_toys(); }

void ChaosPage::touch(Point at) {
    at = {std::clamp(at.x, 0.0f, 1.0f), std::clamp(at.y, 0.0f, 1.0f)};
    if (trail_.size() > 60u) {
        trail_.erase(trail_.begin());
    }
    trail_.push_back({at, time_});
    if (!notes_) {
        session_.chaos.touch(at.x, 1.0f - at.y);
        return;
    }
    check_player();
    if (player_ < 0) {
        return;
    }
    Track& track = session_.song().tracks[static_cast<std::size_t>(player_)];
    if (const int knob = tone_knob(track.machine); knob >= 0) {
        track.knobs[static_cast<std::size_t>(knob)] =
            static_cast<std::uint8_t>(std::lround((1.0f - at.y) * kKnobMax));
    }
    const int degree = std::min(static_cast<int>(at.x * kDegrees), kDegrees - 1);
    if (degree != degree_) {
        const int low = std::min(low_note(track.machine), 48);
        const int before = note_;
        note_ = low + session_.root + scale_note(session_.scale, degree);
        session_.key(player_, note_, false);
        if (degree_ >= 0) {
            session_.key_up(player_, before);
        }
        degree_ = degree;
    }
}

void ChaosPage::leave() {
    if (session_.hold) {
        return;
    }
    session_.chaos.let_go();
    if (degree_ >= 0 && player_ >= 0) {
        session_.key_up(player_, note_);
    }
    degree_ = -1;
}

bool ChaosPage::down(std::int64_t finger, int id, Point at) {
    if (id != kPad) {
        return false;
    }
    finger_ = finger;
    trail_.clear();
    touch(at);
    return true;
}

void ChaosPage::drag(std::int64_t finger, int, Point at) {
    if (finger == finger_) {
        touch(at);
    }
}

void ChaosPage::up(std::int64_t finger) {
    if (finger == finger_) {
        finger_ = -1;
        leave();
    }
}

void ChaosPage::stick(float x, float y) {
    if (x * x + y * y > 0.05f) {
        by_stick_ = true;
        touch({0.5f + 0.5f * x, 0.5f + 0.5f * y});
    } else if (by_stick_) {
        by_stick_ = false;
        leave();
    }
}

void ChaosPage::act(int id, Act) {
    Session& now = session_;
    const auto let_go = [&] {
        const bool hold = now.hold;
        now.hold = false;
        leave();
        now.hold = hold;
    };
    if (id >= kRunSpot && id < kRunSpot + static_cast<int>(Toy::kCount)) {
        now.run_toy(id - kRunSpot);
        return;
    }
    if (id >= kEffectSpot && id < kEffectSpot + kEffects) {
        let_go();
        notes_ = false;
        now.chaos.set_effect(static_cast<ChaosEffect>(id - kEffectSpot));
        return;
    }
    if (id >= kMuteSpot && id < kMuteSpot + kTracks) {
        Track& track = now.song().tracks[static_cast<std::size_t>(id - kMuteSpot)];
        track.mute = !track.mute;
        return;
    }
    switch (id) {
    case kPlay: now.toggle_play(false); break;
    case kNotes:
        let_go();
        notes_ = true;
        break;
    case kHold:
        now.hold = !now.hold;
        if (!now.hold && finger_ < 0) {
            leave();
        }
        break;
    default: break;
    }
}

void ChaosPage::change(int id, int amount) {
    Session& now = session_;
    const int one = amount > 0 ? 1 : -1;
    if (id == kPattern) {
        now.show_pattern(now.pattern + one);
    } else if (id == kRoot) {
        now.root = (now.root + one + 12) % 12;
    } else if (id == kScale) {
        constexpr int kCount = static_cast<int>(sizeof(kScales) / sizeof(kScales[0]));
        now.scale = (now.scale + one + kCount) % kCount;
    } else if (id == kPlayer) {
        degree_ = -1;
        now.next_machine(now.melody_for_toys(), one);
    }
}

std::string ChaosPage::help(int id) const {
    return id == kHold ? "THE EFFECT STAYS WHEN YOU LET GO"
        : id >= kMuteSpot && id < kMuteSpot + kTracks ? "THIS TRACK, ON OR OFF"
        : studio_ ? "FINGER OR RIGHT STICK. BENDS ALL OF REBIRTH"
        : linked ? "FINGER OR RIGHT STICK. PATCHING IS ON: BENDS ALL THAT SOUNDS" : "FINGER OR RIGHT STICK. BENDS THE TOYS";
}

void ChaosPage::next_effect(int direction) {
    const int now = notes_ ? kEffects : static_cast<int>(session_.chaos.effect());
    const int next = (now + direction + kEffects + 1) % (kEffects + 1);
    act(next == kEffects ? static_cast<int>(kNotes) : kEffectSpot + next, Act::kUse);
}

std::string ChaosPage::effect() const { return notes_ ? "PLAY NOTES" : chaos_name(session_.chaos.effect()); }

void ChaosPage::draw(Ui& ui, const Area& area) {
    const Song& song = session_.song();
    check_player();
    constexpr float kLeft = 96.0f;
    constexpr float kRight = 118.0f;

    // What it does
    const float row = area.height / static_cast<float>(kEffects + 1);
    for (int number = 0; number <= kEffects; ++number) {
        const Area place{area.x, area.y + static_cast<float>(number) * row, kLeft, row - 3.0f};
        const bool now = number == kEffects ? notes_
            : !notes_ && session_.chaos.effect() == static_cast<ChaosEffect>(number);
        ui.button(place, number == kEffects ? static_cast<int>(kNotes) : kEffectSpot + number,
                  number == kEffects ? "PLAY NOTES" : chaos_name(static_cast<ChaosEffect>(number)), now,
                  track_color(number));
    }

    draw_pad(ui, {area.x + kLeft + 10.0f, area.y, area.width - kLeft - kRight - 20.0f, area.height - 1.0f}, kPad);

    // What sounds
    const float left = area.x + area.width - kRight;
    constexpr float kHeight = 25.0f;
    const auto at_row = [&](int number) {
        return Area{left, area.y + static_cast<float>(number) * (kHeight + 4.0f), kRight, kHeight};
    };
    ui.button(at_row(0), kHold, "HOLD", session_.hold);
    ui.value(at_row(1), kPlayer, "NOTES", player_ < 0 ? "-" : machine_name(song.tracks[static_cast<std::size_t>(player_)].machine));
    ui.value(at_row(2), kRoot, "KEY", kRoots[session_.root]);
    ui.value(at_row(3), kScale, "SCALE", kScales[session_.scale]);
    if (studio_) {
        const bool plays = session_.studio.playing();
        ui.button(at_row(4), kPlay, plays ? "STOP" : "PLAY", plays);
        ui.value(at_row(5), kPattern, "PATTERN", std::to_string(session_.pattern + 1));
        for (int number = 0; number < kTracks; ++number) {
            const Track& track = song.tracks[static_cast<std::size_t>(number)];
            const Area whole = at_row(6 + number / 2);
            ui.button({whole.x + static_cast<float>(number % 2) * (kRight / 2.0f + 1.5f), whole.y, kRight / 2.0f - 1.5f, kHeight - 1.0f},
                      kMuteSpot + number, machine_name(track.machine), !track.mute, track_color(number));
        }
        return;
    }
    ui.label(at_row(4), Font::kSmall, "TOYS THAT RUN", ui.theme.dim);
    for (int toy = static_cast<int>(Toy::kGrid); toy < static_cast<int>(Toy::kCount); ++toy) {
        ui.button(at_row(4 + toy), kRunSpot + toy, toy_name(static_cast<Toy>(toy)), session_.toys.runs[static_cast<std::size_t>(toy)],
                  track_color(toy));
    }
}

void ChaosPage::draw_pad(Ui& ui, const Area& pad, int spot) {
    check_player();
    time_ = ui.time;
    const Color first = notes_ ? track_color(std::max(player_, 0)) : track_color(static_cast<int>(session_.chaos.effect()));
    const Color second = ui.theme.second;
    const bool on = notes_ ? degree_ >= 0 : session_.chaos.on();
    const Point now = trail_.empty() ? Point{0.5f, 0.5f} : trail_.back().at;
    ui.canvas.box(pad, 9.0f, {mix(kBlack, first, 0.2f), mix(kBlack, second, 0.12f), true});
    // Dots that light up around the finger, and beat with the music
    const int dots = std::max(static_cast<int>(pad.width / 18.0f), 1);
    const float step = pad.width / static_cast<float>(dots);
    const int down = std::max(static_cast<int>(pad.height / step), 1);
    const float level = [&] {
        float loudest = 0.0f;
        for (int track = 0; track < kTracks; ++track) {
            loudest = std::max(loudest, session_.studio.level(track));
        }
        return loudest;
    }();
    for (int y = 0; y < down; ++y) {
        for (int x = 0; x < dots; ++x) {
            const float px = (static_cast<float>(x) + 0.5f) / static_cast<float>(dots);
            const float py = (static_cast<float>(y) + 0.5f) / static_cast<float>(down);
            const float far = std::hypot(px - now.x, (py - now.y) * pad.height / pad.width);
            const float ring = 0.5f + 0.5f * std::sin(far * 34.0f - ui.time * 9.0f);
            const float light = on ? std::exp(-5.0f * far) + 0.45f * ring * std::exp(-2.5f * far)
                                   : 0.10f + 0.35f * level * ring;
            const float size = 1.4f + 3.2f * std::min(light, 1.0f);
            ui.canvas.quad({pad.x + px * pad.width - size / 2.0f, pad.y + py * pad.height - size / 2.0f, size, size},
                           with_opacity(mix(second, first, std::min(light, 1.0f)), 0.2f + 0.8f * std::min(light, 1.0f)));
        }
    }
    if (notes_) {
        for (int degree = 1; degree < kDegrees; ++degree) {
            const float x = pad.x + pad.width * static_cast<float>(degree) / kDegrees;
            ui.canvas.box({x, pad.y + 4.0f, 0.8f, pad.height - 8.0f}, 0.0f, with_opacity(kWhite, 0.12f));
        }
    }
    const auto place_of = [&](Point at) { return Point{pad.x + at.x * pad.width, pad.y + at.y * pad.height}; };
    for (std::size_t i = 1; i < trail_.size(); ++i) {
        const float old = ui.time - trail_[i].time;
        if (old < 0.7f) {
            ui.canvas.line(place_of(trail_[i - 1u].at), place_of(trail_[i].at), 5.0f * (1.0f - old / 0.7f) + 0.5f,
                           with_opacity(mix(first, second, old / 0.7f), 0.9f * (1.0f - old / 0.7f)));
        }
    }
    if (on) {
        const Point here = place_of(now);
        for (int ring = 0; ring < 3; ++ring) {
            const float radius = 7.0f + static_cast<float>(ring) * 9.0f + 3.0f * std::sin(ui.time * 14.0f + static_cast<float>(ring));
            ui.canvas.frame({here.x - radius, here.y - radius, 2.0f * radius, 2.0f * radius}, radius, 2.0f,
                            with_opacity(ring == 0 ? kWhite : first, 0.9f - 0.28f * static_cast<float>(ring)));
        }
    }
    const std::string across = notes_ ? "NOTES" : chaos_across(session_.chaos.effect());
    const std::string up = notes_ ? "UP: BRIGHTER" : std::string("UP: ") + chaos_up(session_.chaos.effect());
    ui.label({pad.x, pad.y + pad.height - 15.0f, pad.width, 12.0f}, Font::kSmall, across, ui.theme.text);
    (void)ui.canvas.text(pad.x + 9.0f, pad.y + 11.0f, Font::kSmall, up, ui.theme.text);
    ui.place(pad, spot, 9.0f);
}

} // namespace chipisizer
