#include "app/toys_page.hpp"

#include "platform/banner.hpp"
#include "platform/paths.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <system_error>

namespace chipisizer {

using namespace synth;
using recca::platform::mix;
using recca::platform::with_opacity;

namespace {

enum Spot {
    kRun = 10, kTempo, kPlayer, kDrums, kRoot, kScale, kOctave,
    kLife = 20, kScatter, kWipe, kStep, kGravity, kThrow, kNoBalls,
    kText = 30, kStyle, kSaveText, kStrings_,
    kToySpot = 40,     // + toy
    kChordSpot = 60,   // + chord + 7 * kind
    kPlanetSpot = 100, // + 3 * planet: on, steps, degree
    kRingSpot = 130,   // + 4 * ring: drum, hits, steps, turned
    kCellSpot = 1000,  // + 16 * row + column
    kField = 2000,
    kPad = 3000, kEffect, kHold,
};
constexpr const char* kRoots[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
constexpr const char* kKinds[] = {"TRIAD", "7TH", "OPEN"};
constexpr int kKindCount = 3;
constexpr Color kWhite{255, 255, 255};
constexpr Color kBlack{0, 0, 0};
constexpr float kRound = 6.2831853f;

} // namespace

int ToysPage::first_focus() const { return kToySpot; }

bool ToysPage::is_value(int id) const {
    return (id >= kTempo && id <= kOctave) || id == kLife || id == kGravity || id == kStyle || id == kEffect
        || (id >= kPlanetSpot && id < kPlanetSpot + 3 * Toys::kPlanets && (id - kPlanetSpot) % 3 != 0)
        || (id >= kRingSpot && id < kRingSpot + 4 * Toys::kRings);
}

float ToysPage::distance(int id) const { return id == kTempo ? 1.2f : 12.0f; }

std::vector<int> ToysPage::degrees() const {
    return kind_ == 0 ? std::vector<int>{chord_, chord_ + 2, chord_ + 4}
        : kind_ == 1 ? std::vector<int>{chord_, chord_ + 2, chord_ + 4, chord_ + 6}
                     : std::vector<int>{chord_, chord_ + 4, chord_ + 8};
}

void ToysPage::pluck(int string, bool accent) {
    if (string < 0 || string >= kStrings) {
        return;
    }
    const int on = session_.melody_for_toys();
    if (on < 0) {
        return;
    }
    // Notes of the chord over all octaves
    const std::vector<int> chord = degrees();
    const int count = static_cast<int>(chord.size());
    const int low = low_note(session_.song().tracks[static_cast<std::size_t>(on)].machine);
    const int note = std::min(low, 48) + session_.root + 12 * (session_.toy_octave + string / count)
        + scale_note(session_.scale, chord[static_cast<std::size_t>(string % count)]);
    session_.tap(on, note, accent, 4.0f);
    lit_[static_cast<std::size_t>(string)] = time_;
}

bool ToysPage::down(std::int64_t finger, int id, Point at) {
    if (id == kPad) {
        return pad_.down(finger, ChaosPage::kPad, at);
    }
    if (id == kStrings_) {
        const int string = std::clamp(static_cast<int>(at.x * kStrings), 0, kStrings - 1);
        strokes_[finger] = string;
        pluck(string, at.y > 0.75f);
        return true;
    }
    if (id >= kCellSpot && id < kCellSpot + Toys::kColumns * Toys::kRows) {
        const auto column = static_cast<std::size_t>((id - kCellSpot) % Toys::kColumns);
        const auto row = static_cast<std::size_t>((id - kCellSpot) / Toys::kColumns);
        bool& cell = session_.toys.cells[column][row];
        painter_ = finger;
        paints_ = !cell;
        cell = paints_;
        return true;
    }
    if (id == kField && toy_ == static_cast<int>(Toy::kBounce)) {
        session_.toys.throw_ball(std::clamp(at.x, 0.02f, 0.98f), std::clamp(at.y, 0.02f, 0.98f), session_.chance());
        session_.toys.runs[static_cast<std::size_t>(Toy::kBounce)] = true;
        return true;
    }
    return false;
}

void ToysPage::drag(std::int64_t finger, int id, Point at) {
    pad_.drag(finger, ChaosPage::kPad, at);
    if (const auto stroke = strokes_.find(finger); stroke != strokes_.end()) {
        const int string = std::clamp(static_cast<int>(at.x * kStrings), 0, kStrings - 1);
        while (stroke->second != string) { // none is left out
            stroke->second += stroke->second < string ? 1 : -1;
            pluck(stroke->second, at.y > 0.75f);
        }
    } else if (finger == painter_ && id >= kCellSpot && id < kCellSpot + Toys::kColumns * Toys::kRows) {
        session_.toys.cells[static_cast<std::size_t>((id - kCellSpot) % Toys::kColumns)]
                           [static_cast<std::size_t>((id - kCellSpot) / Toys::kColumns)] = paints_;
    }
}

void ToysPage::up(std::int64_t finger) {
    pad_.up(finger);
    strokes_.erase(finger);
    painter_ = finger == painter_ ? -1 : painter_;
}

void ToysPage::act(int id, Act act) {
    Session& now = session_;
    Toys& toys = now.toys;
    if (id >= kToySpot && id <= kToySpot + kBanner) {
        toy_ = id - kToySpot;
        return;
    }
    if (id >= kChordSpot && id < kChordSpot + 7 * kKindCount) {
        chord_ = (id - kChordSpot) % 7;
        kind_ = (id - kChordSpot) / 7;
        if (act != Act::kUse) {
            for (int string = 0; string < 6; ++string) {
                pluck(string, false);
            }
        }
        return;
    }
    if (id >= kPlanetSpot && id < kPlanetSpot + 3 * Toys::kPlanets) {
        Toys::Planet& planet = toys.planets[static_cast<std::size_t>((id - kPlanetSpot) / 3)];
        planet.on = !planet.on;
        return;
    }
    switch (id) {
    case kRun: now.run_toy(toy_); break;
    case kHold: pad_.toggle_hold(); break;
    case kScatter: toys.scatter(now.chance()); break;
    case kWipe: toys.cells = {}; break;
    case kStep: toys.next_generation(); break;
    case kThrow:
        toys.throw_ball(0.5f, 0.5f, now.chance());
        toys.runs[static_cast<std::size_t>(Toy::kBounce)] = true;
        break;
    case kNoBalls: toys.balls.clear(); break;
    case kText:
        if (now.ask) {
            now.ask(text_, [this](std::string text) { text_ = text.empty() ? text_ : std::move(text); });
        }
        break;
    case kSaveText: {
        if (now.folder.empty()) {
            break;
        }
        std::error_code code;
        std::filesystem::create_directories(now.folder, code);
        bool good = false;
        if (std::FILE* const file = std::fopen(recca::platform::join_path(now.folder, "banner.txt").c_str(), "ab")) {
            good = true;
            for (const std::string& row : recca::platform::make_banner(text_, style_)) {
                good = std::fprintf(file, "%s\n", row.c_str()) > 0 && good;
            }
            good = std::fputc('\n', file) != EOF && good;
            good = std::fclose(file) == 0 && good;
        }
        now.say(good ? "ADDED TO CHIPISIZER SONGS/BANNER.TXT" : "CANNOT WRITE BANNER.TXT");
        break;
    }
    default: break;
    }
}

void ToysPage::change(int id, int amount) {
    Session& now = session_;
    Toys& toys = now.toys;
    const int one = amount > 0 ? 1 : -1;
    if (id >= kPlanetSpot && id < kPlanetSpot + 3 * Toys::kPlanets) {
        Toys::Planet& planet = toys.planets[static_cast<std::size_t>((id - kPlanetSpot) / 3)];
        if ((id - kPlanetSpot) % 3 == 1) {
            planet.steps = std::clamp(planet.steps + one, 1, 64);
        } else {
            planet.degree = std::clamp(planet.degree + one, 0, 28);
        }
        return;
    }
    if (id >= kRingSpot && id < kRingSpot + 4 * Toys::kRings) {
        Toys::Ring& ring = toys.rings[static_cast<std::size_t>((id - kRingSpot) / 4)];
        switch ((id - kRingSpot) % 4) {
        case 0: ring.drum = (ring.drum + one + synth::kDrums) % synth::kDrums; break;
        case 1: ring.hits = std::clamp(ring.hits + one, 0, ring.steps); break;
        case 2:
            ring.steps = std::clamp(ring.steps + one, 2, 32);
            ring.hits = std::min(ring.hits, ring.steps);
            break;
        default: ring.turned = (ring.turned + one + ring.steps) % ring.steps; break;
        }
        return;
    }
    switch (id) {
    case kTempo: now.song().tempo = std::clamp(now.song().tempo + amount, kSlowest, kFastest); break;
    case kPlayer: now.next_machine(now.melody_for_toys(), one); break;
    case Spot::kDrums: now.next_machine(now.drums_for_toys(), one); break;
    case kEffect: pad_.next_effect(one); break;
    case kRoot: now.root = (now.root + one + 12) % 12; break;
    case kScale: {
        constexpr int kCount = static_cast<int>(sizeof(kScales) / sizeof(kScales[0]));
        now.scale = (now.scale + one + kCount) % kCount;
        break;
    }
    case kOctave: now.toy_octave = std::clamp(now.toy_octave + one, -2, 2); break;
    case kLife: toys.life = std::clamp(toys.life + one, 0, 8); break;
    case kGravity: toys.gravity = std::clamp(toys.gravity + one, -10, 10); break;
    case kStyle: style_ = (style_ + one + recca::platform::kBannerStyles) % recca::platform::kBannerStyles; break;
    default: break;
    }
}

std::string ToysPage::help(int id) const {
    switch (id) {
    case kLife: return "BARS UNTIL THE NEXT GENERATION, AS IN CONWAY'S GAME";
    case kRun: return "THE TOYS CAN RUN TOGETHER";
    case kPlayer: return "THE SYNTH THAT PLAYS THE NOTES OF THE TOYS";
    case Spot::kDrums: return "THE DRUM MACHINE FOR EUCLID AND THE BALLS";
    case kPad: case kEffect: case kHold: return pad_.help(id == kHold ? 11 : 10);
    default: return toy_ < kBanner ? toy_about(static_cast<Toy>(toy_)) : "LARGE LETTERS FOR A TEXT FILE";
    }
}

void ToysPage::tilt(float x, float y) {
    session_.toys.tilt_x = x;
    session_.toys.tilt_y = y;
}

bool ToysPage::wants_tilt() const { return session_.toys.runs[static_cast<std::size_t>(Toy::kBounce)]; }

void ToysPage::next_toy(int direction) { toy_ = (toy_ + direction + kBanner + 1) % (kBanner + 1); }

void ToysPage::toggle() {
    if (session_.toys.any()) {
        session_.toys.runs = {};
    } else if (toy_ == static_cast<int>(Toy::kHarp) || toy_ == kBanner) {
        session_.say(toy_ == kBanner ? "THIS ONE MAKES NO SOUND" : "STRUM THE HARP WITH A FINGER, OR X ON A CHORD");
    } else {
        session_.run_toy(toy_);
    }
}

void ToysPage::draw(Ui& ui, const Area& area) {
    time_ = ui.time;
    constexpr float kBar = 20.0f;
    const float tab = area.width / static_cast<float>(kBanner + 1);
    for (int number = 0; number <= kBanner; ++number) {
        const Area place{area.x + static_cast<float>(number) * tab, area.y, tab - 4.0f, kBar};
        ui.button(place, kToySpot + number, number == kBanner ? "BANNER" : toy_name(static_cast<Toy>(number)), number == toy_,
                  track_color(number));
        if (number < kBanner && session_.toys.runs[static_cast<std::size_t>(number)]) {
            ui.canvas.box({place.x + 4.0f, place.y + 3.0f, 4.0f, 4.0f}, 2.0f, kWhite);
        }
    }
    constexpr float kPadWidth = 150.0f;
    const Area rest{area.x, area.y + 2.0f * kBar + 9.0f, area.width - kPadWidth - 10.0f, area.height - 2.0f * kBar - 9.0f};
    if (toy_ == kBanner) {
        draw_letters(ui, {area.x, area.y + kBar + 4.0f, area.width, area.height - kBar - 4.0f});
        return;
    }
    const auto& tracks = session_.song().tracks;
    const int player = session_.melody_for_toys();
    const int drums = session_.drums_for_toys();
    const float unit = (area.width - 6.0f * 4.0f) / 15.0f;
    float x = area.x;
    const auto next = [&](float parts) {
        const Area place{x, area.y + kBar + 5.0f, unit * parts, kBar - 1.0f};
        x += unit * parts + 4.0f;
        return place;
    };
    const auto name = [&](int number) {
        return std::string(number < 0 ? "NONE" : machine_name(tracks[static_cast<std::size_t>(number)].machine));
    };
    const bool runs = session_.toys.runs[static_cast<std::size_t>(toy_)];
    if (toy_ == static_cast<int>(Toy::kHarp)) {
        x += unit * 1.6f + 4.0f;
        ui.label({area.x, area.y + kBar + 5.0f, unit * 1.6f, kBar}, Font::kTiny, "BY HAND", ui.theme.dim);
    } else {
        ui.button(next(1.6f), kRun, runs ? "STOP" : "RUN", runs);
    }
    ui.value(next(1.9f), kTempo, "TEMPO", std::to_string(session_.song().tempo));
    ui.value(next(3.2f), kPlayer, "NOTES", name(player));
    ui.value(next(3.2f), Spot::kDrums, "DRUMS", name(drums));
    ui.value(next(1.2f), kRoot, "KEY", kRoots[session_.root]);
    ui.value(next(2.4f), kScale, "SCALE", kScales[session_.scale]);
    ui.value(next(1.5f), kOctave, "OCT", (session_.toy_octave > 0 ? "+" : "") + std::to_string(session_.toy_octave));
    switch (static_cast<Toy>(toy_)) {
    case Toy::kHarp: draw_harp(ui, rest); break;
    case Toy::kGrid: draw_grid(ui, rest); break;
    case Toy::kBounce: draw_bounce(ui, rest); break;
    case Toy::kOrbits: draw_orbits(ui, rest); break;
    default: draw_euclid(ui, rest); break;
    }
    // The chaos pad is always at hand
    const float left = area.x + area.width - kPadWidth;
    ui.value({left, rest.y, kPadWidth, kBar}, kEffect, "CHAOS", pad_.effect());
    ui.button({left, area.y + area.height - kBar, kPadWidth, kBar}, kHold, "HOLD", session_.hold);
    pad_.draw_pad(ui, {left, rest.y + kBar + 4.0f, kPadWidth, rest.height - 2.0f * kBar - 8.0f}, kPad);
}

void ToysPage::draw_harp(Ui& ui, const Area& area) {
    constexpr float kChords = 210.0f;
    const float each = kChords / 7.0f;
    const float down = (area.height - 16.0f) / kKindCount;
    for (int kind = 0; kind < kKindCount; ++kind) {
        for (int chord = 0; chord < 7; ++chord) {
            const Area place{area.x + static_cast<float>(chord) * each, area.y + static_cast<float>(kind) * down, each - 3.0f, down - 4.0f};
            const bool now = chord == chord_ && kind == kind_;
            const Color color = track_color(chord);
            ui.canvas.box(place, 6.0f, {with_opacity(now ? mix(color, kWhite, 0.4f) : color, now ? 1.0f : 0.45f), with_opacity(color, now ? 0.6f : 0.12f), true});
            const int note = session_.root + scale_note(session_.scale, chord);
            ui.label({place.x, place.y + place.height * 0.25f, place.width, 16.0f}, Font::kBody, kRoots[note % 12], now ? kBlack : kWhite);
            ui.label({place.x, place.y + place.height * 0.6f, place.width, 12.0f}, Font::kTiny, kKinds[kind], now ? kBlack : ui.theme.dim);
            ui.place(place, kChordSpot + chord + 7 * kind, 6.0f);
        }
    }
    ui.label({area.x, area.y + area.height - 13.0f, kChords, 12.0f}, Font::kTiny, "X: STRUM THE CHORD", ui.theme.dim);
    const Area plate{area.x + kChords + 8.0f, area.y, area.width - kChords - 8.0f, area.height};
    ui.canvas.box(plate, 9.0f, {mix(kBlack, track_color(chord_), 0.3f), mix(kBlack, ui.theme.second, 0.12f), true});
    const float gap = plate.width / kStrings;
    const int count = static_cast<int>(degrees().size());
    for (int string = 0; string < kStrings; ++string) {
        const float old = ui.time - lit_[static_cast<std::size_t>(string)];
        const float light = std::max(1.0f - old * 1.6f, 0.0f);
        const float x = plate.x + (static_cast<float>(string) + 0.5f) * gap;
        const Color color = string % count == 0 ? ui.theme.second : kWhite;
        Point last{x, plate.y + 6.0f};
        constexpr int kParts = 12;
        for (int part = 1; part <= kParts; ++part) { // it swings
            const float at = static_cast<float>(part) / kParts;
            const Point to{x + light * gap * 0.32f * std::sin(at * kRound / 2.0f) * std::sin(old * 90.0f), plate.y + 6.0f + at * (plate.height - 12.0f)};
            ui.canvas.line(last, to, 1.0f + 1.6f * light, with_opacity(mix(color, track_color(chord_), light), 0.4f + 0.6f * light));
            last = to;
        }
    }
    ui.place(plate, kStrings_, 9.0f);
}

void ToysPage::draw_grid(Ui& ui, const Area& area) {
    constexpr float kSide = 100.0f;
    const Toys& toys = session_.toys;
    const float width = (area.width - kSide - 8.0f) / Toys::kColumns;
    const float height = area.height / Toys::kRows;
    const bool runs = toys.runs[static_cast<std::size_t>(Toy::kGrid)];
    for (int row = 0; row < Toys::kRows; ++row) {
        for (int column = 0; column < Toys::kColumns; ++column) {
            const Area cell{area.x + static_cast<float>(column) * width, area.y + static_cast<float>(Toys::kRows - 1 - row) * height, width - 2.0f, height - 2.0f};
            const bool on = toys.cells[static_cast<std::size_t>(column)][static_cast<std::size_t>(row)];
            const bool now = runs && toys.column() == column;
            const Color color = mix(ui.theme.main, ui.theme.second, static_cast<float>(row) / (Toys::kRows - 1));
            ui.canvas.box(cell, 4.0f, on ? (now ? kWhite : color) : with_opacity(now ? ui.theme.second : ui.theme.dim, now ? 0.28f : column % 4 == 0 ? 0.16f : 0.09f));
            ui.place(cell, kCellSpot + row * Toys::kColumns + column, 3.0f);
        }
    }
    const float left = area.x + area.width - kSide;
    ui.value({left, area.y, kSide, 24.0f}, kLife, "LIFE", toys.life == 0 ? "OFF" : std::to_string(toys.life) + (toys.life == 1 ? " BAR" : " BARS"));
    ui.button({left, area.y + 29.0f, kSide, 24.0f}, kStep, "NEXT", false);
    ui.button({left, area.y + 58.0f, kSide, 24.0f}, kScatter, "SCATTER", true, ui.theme.main);
    ui.button({left, area.y + 87.0f, kSide, 24.0f}, kWipe, "WIPE", false);
}

void ToysPage::draw_bounce(Ui& ui, const Area& area) {
    constexpr float kSide = 100.0f;
    const Toys& toys = session_.toys;
    const Area field{area.x, area.y, area.width - kSide - 8.0f, area.height};
    ui.canvas.box(field, 9.0f, {mix(kBlack, ui.theme.main, 0.18f), mix(kBlack, ui.theme.second, 0.1f), true});
    ui.canvas.frame(field, 9.0f, 2.0f, with_opacity(ui.theme.text, 0.35f));
    for (std::size_t number = 0; number < toys.balls.size(); ++number) {
        const Toys::Ball& ball = toys.balls[number];
        const float radius = 7.0f + 6.0f * ball.light;
        const Point at{field.x + radius + ball.x * (field.width - 2.0f * radius), field.y + radius + ball.y * (field.height - 2.0f * radius)};
        const Color color = track_color(static_cast<int>(number));
        ui.canvas.line(at, {at.x - ball.vx * 160.0f, at.y - ball.vy * 160.0f}, 3.0f, with_opacity(color, 0.3f));
        ui.canvas.box({at.x - radius, at.y - radius, 2.0f * radius, 2.0f * radius}, radius, mix(color, kWhite, ball.light));
    }
    if (toys.balls.empty()) {
        ui.label(field, Font::kBody, "TAP TO THROW A BALL", ui.theme.dim);
    }
    ui.place(field, kField, 9.0f);
    const float left = area.x + area.width - kSide;
    ui.value({left, area.y, kSide, 24.0f}, kGravity, "GRAVITY", std::to_string(toys.gravity));
    ui.button({left, area.y + 29.0f, kSide, 24.0f}, kThrow, "ONE MORE", true, ui.theme.main);
    ui.button({left, area.y + 58.0f, kSide, 24.0f}, kNoBalls, "NONE", false);
}

void ToysPage::draw_orbits(Ui& ui, const Area& area) {
    const Toys& toys = session_.toys;
    const Point sun{area.x + area.height * 0.53f, area.y + area.height / 2.0f};
    const float most = area.height / 2.0f - 6.0f;
    ui.canvas.box({area.x, area.y, area.height * 1.06f, area.height}, 9.0f, {mix(kBlack, ui.theme.main, 0.14f), kBlack, true});
    ui.canvas.line(sun, {sun.x, sun.y - most}, 1.2f, with_opacity(ui.theme.second, 0.7f));
    for (int number = 0; number < Toys::kPlanets; ++number) {
        const Toys::Planet& planet = toys.planets[static_cast<std::size_t>(number)];
        const float radius = most * (0.28f + 0.72f * static_cast<float>(number) / (Toys::kPlanets - 1));
        const Color color = track_color(number);
        ui.canvas.frame({sun.x - radius, sun.y - radius, 2.0f * radius, 2.0f * radius}, radius, 1.0f, with_opacity(color, planet.on ? 0.55f : 0.15f));
        if (planet.on) {
            const float angle = kRound * (planet.at - 0.25f);
            const float size = 4.5f + 5.0f * planet.light;
            const Point at{sun.x + radius * std::cos(angle), sun.y + radius * std::sin(angle)};
            ui.canvas.box({at.x - size, at.y - size, 2.0f * size, 2.0f * size}, size, mix(color, kWhite, planet.light));
        }
    }
    ui.canvas.box({sun.x - 8.0f, sun.y - 8.0f, 16.0f, 16.0f}, 8.0f, {ui.theme.second, ui.theme.main, true});
    const float left = area.x + area.height * 1.06f + 10.0f;
    const float width = area.x + area.width - left;
    const float row = area.height / Toys::kPlanets;
    for (int number = 0; number < Toys::kPlanets; ++number) {
        const Toys::Planet& planet = toys.planets[static_cast<std::size_t>(number)];
        const float y = area.y + static_cast<float>(number) * row;
        const int id = kPlanetSpot + 3 * number;
        ui.button({left, y, width * 0.2f, row - 5.0f}, id, planet.on ? "ON" : "OFF", planet.on, track_color(number));
        ui.value({left + width * 0.2f + 4.0f, y, width * 0.38f, row - 5.0f}, id + 1, "STEPS", std::to_string(planet.steps));
        ui.value({left + width * 0.58f + 8.0f, y, width * 0.42f - 8.0f, row - 5.0f}, id + 2, "NOTE",
                 note_name(60 + session_.root + scale_note(session_.scale, planet.degree)));
    }
}

void ToysPage::draw_euclid(Ui& ui, const Area& area) {
    const Toys& toys = session_.toys;
    const Point middle{area.x + area.height * 0.53f, area.y + area.height / 2.0f};
    const float most = area.height / 2.0f - 7.0f;
    const bool runs = toys.runs[static_cast<std::size_t>(Toy::kEuclid)];
    const int on = session_.drums_for_toys();
    const Machine machine = on < 0 ? Machine::kDrums909 : session_.song().tracks[static_cast<std::size_t>(on)].machine;
    for (int number = 0; number < Toys::kRings; ++number) {
        const Toys::Ring& ring = toys.rings[static_cast<std::size_t>(number)];
        const float radius = most * (1.0f - 0.21f * static_cast<float>(number));
        const Color color = track_color(number);
        ui.canvas.frame({middle.x - radius, middle.y - radius, 2.0f * radius, 2.0f * radius}, radius, 1.0f, with_opacity(color, 0.35f));
        for (int step = 0; step < ring.steps; ++step) {
            const float angle = kRound * (static_cast<float>(step) / static_cast<float>(ring.steps) - 0.25f);
            const bool hit = Toys::euclid(ring, step);
            const bool now = runs && toys.steps() >= 0 && toys.steps() % ring.steps == step;
            const float size = (hit ? 4.5f : 2.0f) + (now ? 2.0f : 0.0f);
            const Point at{middle.x + radius * std::cos(angle), middle.y + radius * std::sin(angle)};
            ui.canvas.box({at.x - size, at.y - size, 2.0f * size, 2.0f * size}, size, now ? kWhite : with_opacity(color, hit ? 1.0f : 0.45f));
        }
    }
    const float left = area.x + area.height * 1.06f + 10.0f;
    const float width = area.x + area.width - left;
    const float row = area.height / Toys::kRings;
    for (int number = 0; number < Toys::kRings; ++number) {
        const Toys::Ring& ring = toys.rings[static_cast<std::size_t>(number)];
        const float y = area.y + static_cast<float>(number) * row;
        const int id = kRingSpot + 4 * number;
        const float half = (width - 6.0f) / 2.0f;
        const float high = (row - 9.0f) / 2.0f;
        ui.canvas.box({left - 5.0f, y, 2.5f, row - 5.0f}, 1.0f, track_color(number));
        ui.value({left, y, half, high}, id, "DRUM", drum_name(machine, ring.drum));
        ui.value({left + half + 4.0f, y, half, high}, id + 1, "HITS", std::to_string(ring.hits));
        ui.value({left, y + high + 3.0f, half, high}, id + 2, "STEPS", std::to_string(ring.steps));
        ui.value({left + half + 4.0f, y + high + 3.0f, half, high}, id + 3, "TURNED", std::to_string(ring.turned));
    }
}

void ToysPage::draw_letters(Ui& ui, const Area& area) {
    const float unit = area.width / 10.0f;
    ui.button({area.x, area.y, unit * 4.5f - 4.0f, 21.0f}, kText, text_, false);
    ui.value({area.x + unit * 4.5f, area.y, unit * 3.3f - 4.0f, 21.0f}, kStyle, "STYLE", recca::platform::banner_style_name(style_));
    ui.button({area.x + unit * 7.8f, area.y, unit * 2.2f, 21.0f}, kSaveText, "SAVE AS TEXT", true);
    const Area field{area.x, area.y + 27.0f, area.width, area.height - 27.0f};
    ui.canvas.box(field, 7.0f, with_opacity(kBlack, 0.45f));
    recca::platform::draw_banner(ui.canvas, ui.theme, recca::platform::make_banner(text_, style_),
                                 {field.x + 12.0f, field.y + 12.0f, field.width - 24.0f, field.height - 24.0f}, ui.time);
}

} // namespace chipisizer
