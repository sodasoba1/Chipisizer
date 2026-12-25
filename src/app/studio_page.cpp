#include "app/studio_page.hpp"

#include <algorithm>
#include <string>

namespace chipisizer {

using namespace synth;
using recca::platform::mix;
using recca::platform::with_opacity;

namespace {

enum Spot {
    kPlay = 10, kPlaySong, kTempo, kSwing, kPump, kEcho, kFeedback, kUndo,
    kPatternSpot = 30, // + pattern in its bank
    kCopy = 50, kPaste, kClear, kRandom,
    kTrackSpot = 60, // + track
    kMuteSpot = 70,  // + track
    kMachine = 80, kPreset, kRoot, kScale, kOctave, kBrush, kLength, kBank,
    kKnobSpot = 100,   // + knob
    kChoiceSpot = 200, // + machine
    kStepSpot = 1000,  // + 16 * row + step
};

constexpr const char* kBrushes[] = {"STEP", "ACCENT", "SLIDE"};
constexpr int kNoteRows = 12;
constexpr int kBankSize = 16; // patterns in a row
constexpr const char* kRoots[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
constexpr Color kBlack{0, 0, 0};
constexpr Color kWhite{255, 255, 255};

int home_note(Machine machine) {
    return low_note(machine) - (low_note(machine) == 36 ? 3 : 0);
}

} // namespace

StudioPage::StudioPage(Session& session) : Page(session) { lowest_.fill(-1); }

int StudioPage::first_focus() const { return kStepSpot; }

int StudioPage::rows() const {
    return is_drums(session_.current().machine) ? kDrums : kNoteRows;
}

int StudioPage::note_of(int row) const {
    return lowest_[static_cast<std::size_t>(session_.track)] + kNoteRows - 1 - row;
}

bool StudioPage::is_set(int row, int step) {
    const Step& each = session_.steps()[static_cast<std::size_t>(step)];
    return is_drums(session_.current().machine) ? (each.hits >> row & 1) != 0
                                                : each.note != 0 && each.note == note_of(row);
}

void StudioPage::set(int row, int step, bool on) {
    Step& each = session_.steps()[static_cast<std::size_t>(step)];
    if (is_drums(session_.current().machine)) {
        const auto bit = static_cast<std::uint16_t>(1u << row);
        each.hits = static_cast<std::uint16_t>(on ? each.hits | bit : each.hits & ~bit);
        each.accents = static_cast<std::uint16_t>(each.accents & each.hits);
        if (on && !session_.studio.playing()) {
            session_.studio.touch(session_.track, [&] { Step heard; heard.hits = bit; return heard; }(), false);
        }
        return;
    }
    if (!on) {
        each = {};
        return;
    }
    each.note = static_cast<std::uint8_t>(std::clamp(note_of(row), 1, 127));
    if (!session_.studio.playing()) {
        session_.studio.touch(session_.track, each, false);
    }
}

void StudioPage::next_track(int direction) {
    session_.track = (session_.track + direction + kTracks) % kTracks;
}

int StudioPage::edge(int id, int down) {
    if (id < kStepSpot || is_drums(session_.current().machine)) {
        return -1;
    }
    const int row = (id - kStepSpot) / kSteps;
    int& lowest = lowest_[static_cast<std::size_t>(session_.track)];
    if (down < 0 && row == 0 && lowest < 100) {
        ++lowest;
        return id;
    }
    if (down > 0 && row == kNoteRows - 1 && lowest > 12) {
        --lowest;
        return id;
    }
    return -1;
}

// --- What it does ------------------------------------------------------------

bool StudioPage::is_value(int id) const {
    return (id >= kTempo && id <= kFeedback) || (id >= kKnobSpot && id < kKnobSpot + kKnobs)
        || (id >= kPreset && id <= kBank);
}

float StudioPage::distance(int id) const {
    const bool number = (id >= kTempo && id <= kPump) || id == kFeedback
        || (id >= kKnobSpot && id < kKnobSpot + kKnobs
            && knob_info(session_.current().machine, id - kKnobSpot).choices == nullptr);
    return number ? 1.2f : 16.0f;
}

bool StudioPage::back() {
    const bool open = choosing_;
    choosing_ = false;
    return open;
}

void StudioPage::act(int id, Act act) {
    Session& now = session_;
    if (id >= kStepSpot) {
        const int row = (id - kStepSpot) / kSteps;
        const int step = (id - kStepSpot) % kSteps;
        Step& each = now.steps()[static_cast<std::size_t>(step)];
        const bool drums = is_drums(now.current().machine);
        if (act == Act::kUse) {
            now.remember();
            set(row, step, !is_set(row, step));
        } else if (act == Act::kThird && is_set(row, step)) { // accent
            now.remember();
            each.accent = !each.accent && !drums;
            each.accents = static_cast<std::uint16_t>(drums ? each.accents ^ (1u << row) : 0u);
        } else if (act == Act::kSecond && !drums && each.note != 0) {
            now.remember();
            each.slide = !each.slide;
        }
        return;
    }
    if (id >= kChoiceSpot && id < kChoiceSpot + static_cast<int>(Machine::kCount)) {
        now.remember();
        const bool drums = is_drums(now.current().machine);
        const auto machine = static_cast<Machine>(id - kChoiceSpot);
        now.current().set_machine(machine);
        if (drums != is_drums(machine)) { // its patterns mean nothing there
            now.current().patterns = {};
        }
        apply_preset(now.current(), 0);
        lowest_[static_cast<std::size_t>(now.track)] = -1;
        choosing_ = false;
        return;
    }
    if (id >= kKnobSpot && id < kKnobSpot + kKnobs) {
        if (act != Act::kUse) { // back to where it started
            now.current().knobs[static_cast<std::size_t>(id - kKnobSpot)] =
                knob_info(now.current().machine, id - kKnobSpot).start;
        }
        return;
    }
    if (id >= kMuteSpot && id < kMuteSpot + kTracks) {
        Track& track = now.song().tracks[static_cast<std::size_t>(id - kMuteSpot)];
        track.mute = !track.mute;
        return;
    }
    if (id >= kTrackSpot && id < kTrackSpot + kTracks) {
        next_track(id - kTrackSpot - now.track);
        return;
    }
    if (id >= kPatternSpot && id < kPatternSpot + kBankSize) {
        now.show_pattern(now.pattern / kBankSize * kBankSize + id - kPatternSpot);
        return;
    }
    switch (id) {
    case kPlay: now.toggle_play(false); break;
    case kPlaySong: now.toggle_play(true); break;
    case kUndo: now.undo(); break;
    case kCopy:
        copied_ = now.steps();
        has_copy_ = true;
        now.say("COPIED THE STEPS OF THIS TRACK");
        break;
    case kPaste:
        if (has_copy_) {
            now.remember();
            now.steps() = copied_;
        }
        break;
    case kClear:
        now.remember();
        now.steps() = {};
        break;
    case kRandom:
        now.remember();
        make_random(now.current(), now.pattern, now.root, now.scale, now.chance());
        lowest_[static_cast<std::size_t>(now.track)] = -1;
        break;
    case kMachine: choosing_ = !choosing_; break;
    default: break;
    }
}

void StudioPage::change(int id, int amount) {
    Session& now = session_;
    Song& song = now.song();
    const int one = amount > 0 ? 1 : -1;
    if (id >= kKnobSpot && id < kKnobSpot + kKnobs) {
        const int knob = id - kKnobSpot;
        const Machine machine = now.current().machine;
        const KnobInfo& info = knob_info(machine, knob);
        std::uint8_t& value = now.current().knobs[static_cast<std::size_t>(knob)];
        value = static_cast<std::uint8_t>(
            std::clamp(value + (info.choices != nullptr ? one : amount), 0, knob_most(machine, knob)));
        return;
    }
    switch (id) {
    case kTempo: song.tempo = std::clamp(song.tempo + amount, kSlowest, kFastest); break;
    case kSwing: song.swing = std::clamp(song.swing + amount, 0, 100); break;
    case kPump: song.pump = std::clamp(song.pump + amount, 0, 100); break;
    case kEcho: song.delay_steps = std::clamp(song.delay_steps + one, 1, 8); break;
    case kFeedback: song.delay_again = std::clamp(song.delay_again + amount, 0, 100); break;
    case kPreset: {
        const int count = preset_count(now.current().machine);
        if (count > 0) {
            const int preset = find_preset(now.current());
            apply_preset(now.current(), preset < 0 ? (one > 0 ? 0 : count - 1) : (preset + one + count) % count);
        }
        break;
    }
    case kRoot: now.root = (now.root + one + 12) % 12; break;
    case kScale: {
        constexpr int kCount = static_cast<int>(sizeof(kScales) / sizeof(kScales[0]));
        now.scale = (now.scale + one + kCount) % kCount;
        break;
    }
    case kBank: now.show_pattern(now.pattern + kBankSize * one); break;
    case kBrush: brush_ = (brush_ + one + 3) % 3; break;
    case kLength: now.current().length = std::clamp(now.current().length + one, 1, kSteps); break;
    case kOctave: {
        int& lowest = lowest_[static_cast<std::size_t>(now.track)];
        lowest = std::clamp(lowest + 12 * one, 12, 100);
        break;
    }
    default: break;
    }
}

// Steps are drawn with a finger: the first one decides whether it sets or wipes.
bool StudioPage::down(std::int64_t finger, int id, Point) {
    if (id < kStepSpot || painter_ >= 0) {
        return false;
    }
    if (brush_ != 0 && finger >= 0) {
        act(id, brush_ == 1 ? Act::kThird : Act::kSecond);
        return true;
    }
    session_.remember();
    painter_ = finger;
    painted_ = id;
    const int row = (id - kStepSpot) / kSteps;
    const int step = (id - kStepSpot) % kSteps;
    paints_ = !is_set(row, step);
    set(row, step, paints_);
    return true;
}

void StudioPage::drag(std::int64_t finger, int id, Point) {
    if (finger != painter_ || id < kStepSpot || id == painted_) {
        return;
    }
    painted_ = id;
    const int row = (id - kStepSpot) / kSteps;
    const int step = (id - kStepSpot) % kSteps;
    if (is_set(row, step) != paints_) {
        set(row, step, paints_);
    }
}

void StudioPage::up(std::int64_t finger) {
    painter_ = finger == painter_ ? -1 : painter_;
}

std::string StudioPage::help(int id) const {
    const Machine machine = session_.current().machine;
    if (choosing_ && id >= kChoiceSpot && id < kChoiceSpot + static_cast<int>(Machine::kCount)) {
        return machine_about(static_cast<Machine>(id - kChoiceSpot));
    }
    if (id >= kStepSpot) {
        return is_drums(machine) ? "A: HIT   X: ACCENT" : "A: NOTE   X: ACCENT   Y: SLIDE INTO THE NEXT";
    }
    if (id >= kKnobSpot && id < kKnobSpot + kKnobs) {
        return "A: TURN IT WITH THE STICK   X: AS IT WAS";
    }
    switch (id) {
    case kBrush: return "WHAT A FINGER CHANGES";
    case kBank: return "PATTERNS 1 TO 16, 17 TO 32 AND SO ON";
    case kLength: return "SHORTER THAN THE OTHERS, IT DRIFTS AGAINST THEM";
    case kPump: return "THE KICK PUSHES THE REST DOWN";
    case kEcho: return "STEPS UNTIL THE ECHO COMES";
    case kFeedback: return "HOW LONG THE ECHO GOES ON";
    case kRandom: return "NEW STEPS IN THIS SCALE";
    case kMachine: return machine_about(machine);
    default: return "";
    }
}

// --- Picture -------------------------------------------------------------------

void StudioPage::draw(Ui& ui, const Area& area) {
    if (lowest_[static_cast<std::size_t>(session_.track)] < 0) { // where its notes are
        int low = 0;
        for (const Step& step : session_.steps()) {
            low = step.note != 0 && (low == 0 || step.note < low) ? step.note : low;
        }
        lowest_[static_cast<std::size_t>(session_.track)] =
            std::max(12, low == 0 ? home_note(session_.current().machine) : low - 1);
    }
    constexpr float kTop = 44.0f;
    constexpr float kTracksWidth = 122.0f;
    draw_top(ui, {area.x, area.y, area.width, kTop - 4.0f});
    const Area rest{area.x, area.y + kTop, area.width, area.height - kTop};
    if (choosing_) {
        draw_choice(ui, rest);
        return;
    }
    draw_tracks(ui, {rest.x, rest.y, kTracksWidth, rest.height});
    const float left = rest.x + kTracksWidth + 7.0f;
    const Area right{left, rest.y, rest.x + rest.width - left, rest.height};
    draw_machine(ui, {right.x, right.y, right.width, 78.0f});
    draw_steps(ui, {right.x, right.y + 82.0f, right.width, right.height - 82.0f});
}

void StudioPage::draw_top(Ui& ui, const Area& area) {
    const Song& song = session_.song();
    const Studio& studio = session_.studio;
    const float height = (area.height - 4.0f) / 2.0f;
    const float unit = (area.width - 7.0f * 4.0f) / 17.0f;
    float x = area.x;
    const auto next = [&](float parts) {
        const Area place{x, area.y, unit * parts, height};
        x += unit * parts + 4.0f;
        return place;
    };
    const bool plays = studio.playing();
    ui.button(next(2.0f), kPlay, plays && !studio.in_song() ? "STOP" : "PLAY", plays && !studio.in_song());
    ui.button(next(2.0f), kPlaySong, plays && studio.in_song() ? "STOP" : "SONG", plays && studio.in_song());
    ui.value(next(2.3f), kTempo, "TEMPO", std::to_string(song.tempo));
    ui.value(next(2.3f), kSwing, "SWING", std::to_string(song.swing));
    ui.value(next(2.3f), kPump, "PUMP", std::to_string(song.pump));
    ui.value(next(2.1f), kEcho, "ECHO", std::to_string(song.delay_steps));
    ui.value(next(2.3f), kFeedback, "REPEATS", std::to_string(song.delay_again));
    ui.button(next(1.7f), kUndo, "UNDO", false);

    // The patterns; a dot for those with something in them
    const float top = area.y + height + 4.0f;
    const float tools = 4.0f * 54.0f;
    constexpr float kBankWidth = 24.0f;
    const int bank = session_.pattern / kBankSize;
    ui.button({area.x, top, kBankWidth - 3.0f, height}, kBank, std::string(1u, static_cast<char>('A' + bank)), false);
    const float width = (area.width - tools - 6.0f - kBankWidth) / kBankSize;
    for (int number = 0; number < kBankSize; ++number) {
        const int pattern = bank * kBankSize + number;
        const Area place{area.x + kBankWidth + static_cast<float>(number) * width, top, width - 2.0f, height};
        const bool sounds = plays && studio.pattern() == pattern;
        const bool waits = studio.waiting_pattern() == pattern;
        const bool shown = session_.pattern == pattern;
        ui.canvas.box(place, 4.0f, shown ? with_opacity(ui.theme.main, 0.85f)
                                         : with_opacity(ui.theme.dim, 0.16f));
        const bool used = std::any_of(song.tracks.begin(), song.tracks.end(), [&](const Track& track) {
            const Pattern& steps = track.patterns[static_cast<std::size_t>(pattern)];
            return std::any_of(steps.begin(), steps.end(), [](const Step& step) { return !step.empty(); });
        });
        ui.label(place, Font::kSmall, std::to_string(pattern + 1),
                 shown ? kWhite : used ? ui.theme.text : with_opacity(ui.theme.dim, 0.6f));
        if (sounds || waits) {
            ui.canvas.frame(place, 4.0f, 1.4f,
                            with_opacity(ui.theme.second, sounds || static_cast<int>(ui.time * 6.0f) % 2 == 0
                                                              ? 1.0f : 0.2f));
        }
        ui.place(place, kPatternSpot + number);
    }
    constexpr const char* kTools[] = {"COPY", "PASTE", "CLEAR", "RANDOM"};
    for (int tool = 0; tool < 4; ++tool) {
        ui.button({area.x + area.width - tools + static_cast<float>(tool) * 54.0f + 2.0f, top, 52.0f, height},
                  kCopy + tool, kTools[tool], tool == 3, ui.theme.main);
    }
}

void StudioPage::draw_tracks(Ui& ui, const Area& area) {
    const float row = area.height / kTracks;
    for (int number = 0; number < kTracks; ++number) {
        const Track& track = session_.song().tracks[static_cast<std::size_t>(number)];
        const Area place{area.x, area.y + static_cast<float>(number) * row, area.width - 26.0f, row - 3.0f};
        const Color color = track_color(number);
        const bool shown = number == session_.track;
        const float level = std::min(session_.studio.level(number) * 1.3f, 1.0f);
        ui.canvas.box(place, 4.0f, {with_opacity(color, shown ? 0.55f : 0.2f),
                                    with_opacity(color, shown ? 0.25f : 0.05f)});
        ui.canvas.box({place.x, place.y + place.height - 3.0f, place.width * level, 3.0f}, 1.0f, color);
        ui.canvas.box({place.x, place.y, 3.0f, place.height}, 1.0f, color);
        (void)ui.canvas.text(place.x + 8.0f, place.y + place.height * 0.46f, Font::kSmall,
                             ui.canvas.fit(Font::kSmall, machine_name(track.machine), place.width - 10.0f, false),
                             track.mute ? with_opacity(ui.theme.dim, 0.5f) : shown ? kWhite : ui.theme.text);
        ui.place(place, kTrackSpot + number);
        ui.button({area.x + area.width - 24.0f, place.y, 24.0f, place.height}, kMuteSpot + number,
                  track.mute ? "OFF" : "ON", !track.mute, mix(color, kBlack, 0.15f));
    }
}

void StudioPage::draw_machine(Ui& ui, const Area& area) {
    const Track& track = session_.current();
    const Color color = track_color(session_.track);
    const bool drums = is_drums(track.machine);
    constexpr float kHead = 18.0f;
    const float unit = (area.width - 6.0f * 4.0f) / 11.0f;
    ui.button({area.x, area.y, unit * 2.1f, kHead}, kMachine, machine_name(track.machine), true, color);
    float x = area.x + unit * 2.1f + 4.0f;
    const auto next = [&](float parts) {
        const Area place{x, area.y, unit * parts, kHead};
        x += unit * parts + 4.0f;
        return place;
    };
    ui.value(next(2.5f), kPreset, "SOUND", find_preset(track) < 0 ? "MY OWN" : preset_name(track.machine, find_preset(track)));
    if (!drums) {
        ui.value(next(1.0f), kRoot, "KEY", kRoots[session_.root]);
        ui.value(next(1.8f), kScale, "SCALE", kScales[session_.scale]);
        ui.value(next(0.9f), kOctave, "OCT", std::to_string(note_of(kNoteRows - 1) / 12 - 1));
    }
    ui.value(next(1.7f), kBrush, "DRAW", kBrushes[brush_]);
    ui.value(next(1.0f), kLength, "LEN", std::to_string(track.length));
    const float width = area.width / 8.0f;
    const float height = (area.height - kHead - 4.0f) / 2.0f;
    for (int knob = 0; knob < kKnobs; ++knob) {
        const KnobInfo& info = knob_info(track.machine, knob);
        if (info.name == nullptr) {
            continue;
        }
        const int value = track.knobs[static_cast<std::size_t>(knob)];
        ui.knob({area.x + static_cast<float>(knob % 8) * width,
                 area.y + kHead + 4.0f + static_cast<float>(knob / 8) * height, width - 2.0f, height - 2.0f},
                kKnobSpot + knob, info.name, knob_text(track.machine, knob, value),
                static_cast<float>(value) / static_cast<float>(std::max(knob_most(track.machine, knob), 1)),
                knob < kMachineKnobs ? color : ui.theme.second);
    }
}

void StudioPage::draw_steps(Ui& ui, const Area& area) {
    const Track& track = session_.current();
    const bool drums = is_drums(track.machine);
    const Color color = track_color(session_.track);
    const Pattern& steps = session_.steps();
    constexpr float kNames = 54.0f;
    const int count = rows();
    const float height = area.height / static_cast<float>(count);
    const float width = (area.width - kNames) / kSteps;
    const int playing = session_.studio.playing() && session_.studio.pattern() == session_.pattern
        ? session_.studio.step_of(session_.track) : -1;
    const auto in_scale = [&](int note) {
        for (int degree = 0; degree < 12; ++degree) {
            if (scale_note(session_.scale, degree) % 12 == (note - session_.root + 120) % 12) {
                return true;
            }
        }
        return false;
    };
    for (int row = 0; row < count; ++row) {
        const float top = area.y + static_cast<float>(row) * height;
        const int note = drums ? 0 : note_of(row);
        const bool home = !drums && note % 12 == session_.root;
        (void)ui.canvas.text(area.x, top + height / 2.0f, Font::kTiny,
                             drums ? drum_name(track.machine, row) : note_name(note),
                             home ? ui.theme.second : ui.theme.dim);
        for (int step = 0; step < kSteps; ++step) {
            const Step& each = steps[static_cast<std::size_t>(step)];
            const Area cell{area.x + kNames + static_cast<float>(step) * width, top, width, height};
            const Area inside{cell.x + 0.8f, cell.y + 0.8f, cell.width - 1.6f, cell.height - 1.6f};
            const bool on = is_set(row, step);
            const bool accent = drums ? (each.accents >> row & 1) != 0 : each.accent;
            const float empty = (step >= track.length ? 0.02f : step / 4 % 2 == 0 ? 0.17f : 0.09f) * (drums || in_scale(note) ? 1.0f : 0.45f);
            const bool now = step == playing;
            ui.canvas.box(inside, on ? 2.5f : 0.0f,
                          on ? (now ? kWhite : accent ? color : with_opacity(color, 0.6f))
                             : now ? with_opacity(ui.theme.second, 0.3f) : with_opacity(ui.theme.dim, empty));
            if (on && accent) {
                ui.canvas.box({inside.x + 2.0f, inside.y + 1.5f, inside.width - 4.0f, 2.0f}, 1.0f, kWhite);
            }
            if (on && !drums && each.slide) { // a bridge to the next one
                ui.canvas.box({inside.x + inside.width - 5.0f, inside.y + inside.height / 2.0f - 1.5f,
                               width * 0.5f, 3.0f}, 1.5f, kWhite);
            }
            ui.place(cell, kStepSpot + row * kSteps + step, 1.0f);
        }
    }
    if (drums) {
        return;
    }
    for (int step = 0; step < kSteps; ++step) { // notes above or below what is shown
        const int note = steps[static_cast<std::size_t>(step)].note;
        const float middle = area.x + kNames + (static_cast<float>(step) + 0.5f) * width;
        if (note != 0 && note > note_of(0)) {
            ui.canvas.polygon({{middle, area.y - 1.0f}, {middle + 5.0f, area.y + 5.0f},
                               {middle - 5.0f, area.y + 5.0f}}, color);
        } else if (note != 0 && note < note_of(kNoteRows - 1)) {
            const float bottom = area.y + area.height;
            ui.canvas.polygon({{middle - 5.0f, bottom - 5.0f}, {middle + 5.0f, bottom - 5.0f},
                               {middle, bottom + 1.0f}}, color);
        }
    }
}

void StudioPage::draw_choice(Ui& ui, const Area& area) {
    constexpr int kAcross = 5;
    const std::vector<Machine>& machines = offered_machines();
    const int count = static_cast<int>(machines.size());
    const float width = area.width / kAcross;
    const float height = area.height / static_cast<float>((count + kAcross - 1) / kAcross);
    for (int number = 0; number < count; ++number) {
        const Machine machine = machines[static_cast<std::size_t>(number)];
        const Area place{area.x + static_cast<float>(number % kAcross) * width,
                         area.y + static_cast<float>(number / kAcross) * height, width - 4.0f, height - 4.0f};
        const Color color = track_color(number);
        const bool now = session_.current().machine == machine;
        ui.canvas.box(place, 6.0f, {with_opacity(color, now ? 0.8f : 0.4f), with_opacity(color, 0.08f), true});
        ui.label(place, Font::kBody, machine_name(machine), kWhite);
        ui.place(place, kChoiceSpot + static_cast<int>(machine), 6.0f);
    }
}

} // namespace chipisizer
