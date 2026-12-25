#include "app/tracker_page.hpp"

#include <algorithm>
#include <string>

namespace chipisizer {

using namespace synth;
using recca::platform::mix;
using recca::platform::with_opacity;

namespace {

enum Spot {
    kPlay = 10, kPlaySong, kPatternValue, kTempo, kJump, kOctave, kLength, kCopy, kPaste, kClear, kUndo,
    kWipe = 30,
    kHeadSpot = 40,    // + track
    kKeySpot = 100,    // + key
    kEffectSpot = 200, // + effect
    kValueSpot = 230, kValueHigh,
    kCellSpot = 1000,  // + 2 * (track + 8 * step), and 1 more for the effect
};
constexpr int kKeys = 25;
constexpr Color kWhite{255, 255, 255};
constexpr Color kBlack{0, 0, 0};
constexpr char kDrumLetters[] = "KSLMHRCcoXY"; // one for each drum

bool is_black(int key) {
    const int note = key % 12;
    return note == 1 || note == 3 || note == 6 || note == 8 || note == 10;
}

int track_of(int id) { return (id - kCellSpot) / 2 % kTracks; }
int step_of(int id) { return (id - kCellSpot) / 2 / kTracks; }
bool on_effect(int id) { return (id - kCellSpot) % 2 != 0; }

std::string hex(int value) {
    constexpr char kDigits[] = "0123456789ABCDEF";
    return {kDigits[value >> 4 & 15], kDigits[value & 15]};
}

} // namespace

Step& TrackerPage::cell(int track, int step) {
    return session_.song().tracks[static_cast<std::size_t>(track)]
        .patterns[static_cast<std::size_t>(session_.pattern)][static_cast<std::size_t>(step)];
}

int TrackerPage::first_focus() const { return kCellSpot; }

bool TrackerPage::is_value(int id) const {
    return id >= kCellSpot || (id >= kPatternValue && id <= kLength) || id == kValueSpot || id == kValueHigh;
}
bool TrackerPage::taps_change(int id) const { return id < kCellSpot; }
bool TrackerPage::grabs(int id) const {
    if (id < kCellSpot) {
        return is_value(id);
    }
    const Step& what = session_.studio.song().tracks[static_cast<std::size_t>(track_of(id))]
                           .patterns[static_cast<std::size_t>(session_.pattern)][static_cast<std::size_t>(step_of(id))];
    return on_effect(id) ? what.effect != StepEffect::kNone : what.note != 0 || what.hits != 0;
}
float TrackerPage::distance(int id) const { return id == kTempo ? 1.2f : id >= kCellSpot ? 9.0f : 16.0f; }

void TrackerPage::go(int id) {
    track_ = track_of(id);
    step_ = step_of(id);
    effect_ = on_effect(id);
    session_.track = track_;
}

void TrackerPage::next() {
    step_ = (step_ + jump_) % kSteps;
}

void TrackerPage::enter(int note) {
    session_.remember();
    Step& each = cell(track_, step_);
    each.note = static_cast<std::uint8_t>(std::clamp(note, 1, 127));
    last_note_ = each.note;
    next();
}

void TrackerPage::enter_drum(int drum) {
    session_.remember();
    Step& each = cell(track_, step_);
    each.hits = static_cast<std::uint16_t>(each.hits ^ (1u << drum));
    each.accents = static_cast<std::uint16_t>(each.accents & each.hits);
}

void TrackerPage::act(int id, Act act) {
    Session& now = session_;
    if (id >= kCellSpot) {
        const bool again = track_ == track_of(id) && step_ == step_of(id) && effect_ == on_effect(id);
        const bool finger = act == Act::kUse && !again;
        go(id);
        Step& each = cell(track_, step_);
        const bool drums = is_drums(now.current().machine);
        if (effect_) {
            now.remember();
            if (act == Act::kSecond) {
                each.effect = StepEffect::kNone;
                each.value = 0;
            } else if (act == Act::kThird || each.effect == StepEffect::kNone) {
                if (finger && act == Act::kUse) {
                    return; // the first tap only goes there
                }
                each.effect = static_cast<StepEffect>((static_cast<int>(each.effect) + 1) % static_cast<int>(StepEffect::kCount));
                constexpr std::uint8_t kStarts[] = {0, 0x37, 0x20, 0x20, 0x46, 0x40, 3, 2, 3, 0x80, 0};
                each.value = kStarts[static_cast<std::size_t>(each.effect)];
            }
            return;
        }
        if (act == Act::kSecond) {
            now.remember();
            each.note = 0;
            each.hits = each.accents = 0;
            each.accent = each.slide = false;
        } else if (act == Act::kThird) { // plain, accent, slide, both
            now.remember();
            if (drums) {
                each.accents = each.accents != 0 ? std::uint16_t{0} : each.hits;
            } else {
                each.slide = each.accent ? !each.slide : each.slide;
                each.accent = !each.accent;
            }
        } else if (each.note == 0 && each.hits == 0 && !finger) {
            now.remember();
            if (drums) {
                each.hits = 1;
            } else {
                each.note = static_cast<std::uint8_t>(last_note_);
            }
            if (!now.studio.playing()) {
                now.studio.touch(track_, each, false);
            }
        }
        return;
    }
    if (id >= kEffectSpot && id < kEffectSpot + static_cast<int>(StepEffect::kCount)) {
        now.remember();
        Step& each = cell(track_, step_);
        const auto wanted = static_cast<StepEffect>(id - kEffectSpot);
        if (wanted != each.effect) {
            constexpr std::uint8_t kStarts[] = {0, 0x37, 0x20, 0x20, 0x46, 0x40, 3, 2, 3, 0x80, 0};
            each.effect = wanted;
            each.value = kStarts[static_cast<std::size_t>(wanted)];
        }
        return;
    }
    if (id >= kHeadSpot && id < kHeadSpot + kTracks) {
        Track& track = now.song().tracks[static_cast<std::size_t>(id - kHeadSpot)];
        track.mute = !track.mute;
        return;
    }
    switch (id) {
    case kPlay: now.toggle_play(false); break;
    case kPlaySong: now.toggle_play(true); break;
    case kUndo: now.undo(); break;
    case kWipe:
        now.remember();
        if (effect_) {
            cell(track_, step_).effect = StepEffect::kNone;
            cell(track_, step_).value = 0;
        } else {
            const Step old = cell(track_, step_);
            cell(track_, step_) = {};
            cell(track_, step_).effect = old.effect;
            cell(track_, step_).value = old.value;
        }
        next();
        break;
    case kCopy:
        for (std::size_t i = 0; i < copied_.size(); ++i) {
            copied_[i] = now.song().tracks[i].patterns[static_cast<std::size_t>(now.pattern)];
        }
        has_copy_ = true;
        now.say("COPIED THE WHOLE PATTERN");
        break;
    case kPaste:
        if (has_copy_) {
            now.remember();
            for (std::size_t i = 0; i < copied_.size(); ++i) {
                now.song().tracks[i].patterns[static_cast<std::size_t>(now.pattern)] = copied_[i];
            }
        }
        break;
    case kClear:
        now.remember();
        for (Track& track : now.song().tracks) {
            track.patterns[static_cast<std::size_t>(now.pattern)] = {};
        }
        break;
    default: break;
    }
}

void TrackerPage::change(int id, int amount) {
    Session& now = session_;
    const int one = amount > 0 ? 1 : -1;
    if (id >= kCellSpot || id == kValueSpot || id == kValueHigh) {
        if (id >= kCellSpot) {
            go(id);
        }
        Step& each = cell(track_, step_);
        if (id < kCellSpot || effect_) {
            if (each.effect != StepEffect::kNone) {
                const int step = id == kValueHigh ? 16 * one : id == kValueSpot ? one : std::abs(amount) >= 8 ? 16 * one : amount;
                each.value = static_cast<std::uint8_t>(std::clamp(each.value + step, 0, 255));
            }
        } else if (is_drums(now.current().machine)) { // to the next drum
            const unsigned hits = each.hits;
            if (hits != 0u) {
                each.hits = static_cast<std::uint16_t>(one > 0 ? (hits << 1u | hits >> (kDrums - 1u)) & ((1u << kDrums) - 1u)
                                                               : hits >> 1u | (hits & 1u) << (kDrums - 1u));
                each.accents = each.accents != 0 ? each.hits : std::uint16_t{0};
            }
        } else if (each.note != 0) {
            each.note = static_cast<std::uint8_t>(std::clamp(each.note + (std::abs(amount) >= 8 ? 12 * one : amount), 1, 127));
            last_note_ = each.note;
        }
        if (!effect_ && id >= kCellSpot && !now.studio.playing() && (each.note != 0 || each.hits != 0)) {
            now.studio.touch(track_, each, false);
        }
        return;
    }
    switch (id) {
    case kPatternValue: now.show_pattern(now.pattern + one); break;
    case kTempo: now.song().tempo = std::clamp(now.song().tempo + amount, kSlowest, kFastest); break;
    case kJump: jump_ = std::clamp(jump_ + one, 0, 8); break;
    case kOctave: octave_ = std::clamp(octave_ + one, 0, 8); break;
    case kLength: now.current().length = std::clamp(now.current().length + one, 1, kSteps); break;
    default: break;
    }
}

bool TrackerPage::down(std::int64_t finger, int id, Point) {
    if (id >= kCellSpot && finger < 0) { // a controller is on the cell already, a finger has to get there first
        go(id);
    }
    if (id < kKeySpot || id >= kKeySpot + kKeys) {
        return false;
    }
    const int key = id - kKeySpot;
    session_.track = track_;
    if (is_drums(session_.current().machine)) {
        if (key < kDrums) {
            enter_drum(key);
            session_.hit(track_, key, false);
        }
        return true;
    }
    up(finger_);
    finger_ = finger;
    sounding_ = 12 * (octave_ + 1) + key;
    session_.studio.key_down(track_, sounding_, false);
    enter(sounding_);
    return true;
}

void TrackerPage::up(std::int64_t finger) {
    if (finger == finger_ && sounding_ >= 0) {
        session_.studio.key_up(track_, sounding_);
        sounding_ = -1;
        finger_ = -1;
    }
}

bool TrackerPage::play_key(SDL_Keycode key, bool pressed) {
    if (key <= 32 || key >= 128) {
        return false;
    }
    const std::string keys = "zsxdcvgbhnjmq2w3er5t6y7ui"; // two octaves
    const std::size_t place = keys.find(static_cast<char>(key));
    if (key == '.' && pressed) {
        act(kWipe, Act::kUse);
        return true;
    }
    if (place == std::string::npos) {
        return false;
    }
    if (pressed) {
        (void)down(2000 + key, kKeySpot + static_cast<int>(place), {0.5f, 0.5f});
    } else {
        up(2000 + key);
    }
    return true;
}

std::string TrackerPage::help(int id) const {
    if (id < kCellSpot) {
        return id == kJump ? "HOW FAR THE CURSOR GOES AFTER A NOTE" : id == kLength ? "STEPS OF THIS TRACK" : "";
    }
    const Step& what = session_.studio.song().tracks[static_cast<std::size_t>(track_of(id))]
                           .patterns[static_cast<std::size_t>(session_.pattern)][static_cast<std::size_t>(step_of(id))];
    if (on_effect(id)) {
        return std::string(effect_name(what.effect)) + "   X: ANOTHER EFFECT   A: ITS VALUE   Y: WIPE";
    }
    return "A: NOTE, THEN THE DIRECTIONS   X: ACCENT, SLIDE   Y: WIPE";
}

void TrackerPage::draw(Ui& ui, const Area& area) {
    const Song& song = session_.song();
    const Studio& studio = session_.studio;
    constexpr float kBar = 18.0f;
    const float unit = (area.width - 10.0f * 3.0f) / 16.4f;
    float x = area.x;
    const auto next_place = [&](float parts) {
        const Area place{x, area.y, unit * parts, kBar};
        x += unit * parts + 3.0f;
        return place;
    };
    const bool plays = studio.playing();
    ui.button(next_place(1.3f), kPlay, plays && !studio.in_song() ? "STOP" : "PLAY", plays && !studio.in_song());
    ui.button(next_place(1.3f), kPlaySong, plays && studio.in_song() ? "STOP" : "SONG", plays && studio.in_song());
    ui.value(next_place(1.9f), kPatternValue, "PATTERN", std::to_string(session_.pattern + 1));
    ui.value(next_place(1.9f), kTempo, "TEMPO", std::to_string(song.tempo));
    ui.value(next_place(1.4f), kJump, "JUMP", std::to_string(jump_));
    ui.value(next_place(1.4f), kOctave, "OCT", std::to_string(octave_));
    ui.value(next_place(1.6f), kLength, "STEPS", std::to_string(session_.current().length));
    ui.button(next_place(1.3f), kCopy, "COPY", false);
    ui.button(next_place(1.4f), kPaste, "PASTE", false);
    ui.button(next_place(1.4f), kClear, "CLEAR", false);
    ui.button(next_place(1.4f), kUndo, "UNDO", false);

    constexpr float kHead = 14.0f;
    constexpr float kNumbers = 20.0f;
    constexpr float kFoot = 45.0f;
    const float top = area.y + kBar + 4.0f + kHead;
    const float row = (area.y + area.height - kFoot - top) / kSteps;
    const float width = (area.width - kNumbers) / kTracks;
    for (int step = 0; step < kSteps; ++step) {
        const float y = top + static_cast<float>(step) * row;
        if (step % 4 == 0) {
            ui.canvas.box({area.x, y, area.width, row}, 0.0f, with_opacity(ui.theme.dim, 0.10f));
        }
        (void)ui.canvas.text(area.x + 3.0f, y + row / 2.0f, Font::kTiny, (step < 9 ? "0" : "") + std::to_string(step + 1),
                             step % 4 == 0 ? ui.theme.second : ui.theme.dim);
    }
    for (int number = 0; number < kTracks; ++number) {
        const Track& track = song.tracks[static_cast<std::size_t>(number)];
        const Pattern& steps = track.patterns[static_cast<std::size_t>(session_.pattern)];
        const bool drums = is_drums(track.machine);
        const Color color = track_color(number);
        const float left = area.x + kNumbers + static_cast<float>(number) * width;
        const Area head{left + 1.0f, area.y + kBar + 3.0f, width - 3.0f, kHead - 1.0f};
        ui.canvas.box(head, 2.0f, with_opacity(color, track.mute ? 0.1f : 0.35f));
        ui.canvas.box({head.x, head.y + head.height - 2.0f, head.width * std::min(studio.level(number) * 1.3f, 1.0f), 2.0f},
                      0.0f, color);
        ui.label(head, Font::kTiny, machine_name(track.machine), track.mute ? ui.theme.dim : kWhite);
        ui.place(head, kHeadSpot + number, 2.0f);
        const int playing = plays && studio.pattern() == session_.pattern ? studio.step_of(number) : -1;
        const float half = (width - 3.0f) * 0.56f;
        for (int step = 0; step < kSteps; ++step) {
            const Step& each = steps[static_cast<std::size_t>(step)];
            const Area note{left + 1.0f, top + static_cast<float>(step) * row, half, row};
            const Area effect{note.x + half, note.y, width - 3.0f - half, row};
            if (step == playing) {
                ui.canvas.box({left, note.y, width - 1.0f, row}, 0.0f, with_opacity(color, 0.4f));
            }
            if (number == track_ && step == step_) {
                ui.canvas.box(effect_ ? effect : note, 1.5f, with_opacity(kWhite, 0.25f));
            }
            std::string text;
            if (drums) {
                for (int drum = 0; drum < kDrums; ++drum) {
                    text += (each.hits >> drum & 1) != 0 ? std::string(1u, kDrumLetters[drum]) : "";
                }
            } else if (each.note != 0) {
                text = note_name(each.note);
            }
            const bool accent = each.accent || each.accents != 0;
            const Color ink = step >= track.length ? with_opacity(ui.theme.dim, 0.25f)
                : text.empty() ? with_opacity(ui.theme.dim, 0.4f) : accent ? kWhite : mix(color, kWhite, 0.35f);
            const float middle = note.y + row / 2.0f;
            (void)ui.canvas.text(note.x + 3.0f, middle, Font::kTiny, text.empty() ? "- -" : ui.canvas.fit(Font::kTiny, text, half - 6.0f, false), ink);
            if (accent) {
                ui.canvas.box({note.x, note.y + 2.0f, 1.6f, row - 4.0f}, 0.0f, ui.theme.second);
            }
            if (each.slide) {
                ui.canvas.line({note.x + half - 7.0f, middle - 3.0f}, {note.x + half - 3.0f, middle + 3.0f}, 1.2f, ui.theme.second);
            }
            const bool changed = each.effect != StepEffect::kNone;
            (void)ui.canvas.text(effect.x + 2.0f, middle, Font::kTiny,
                                 changed ? std::string(1u, effect_letter(each.effect)) + hex(each.value) : "...",
                                 changed ? ui.theme.second : with_opacity(ui.theme.dim, 0.25f));
            const int id = kCellSpot + 2 * (number + kTracks * step);
            ui.place(note, id, 1.0f);
            ui.place(effect, id + 1, 1.0f);
        }
    }

    // Below: what a finger puts into the cell
    const Area foot{area.x, area.y + area.height - kFoot + 4.0f, area.width, kFoot - 4.0f};
    const Step& now = cell(track_, step_);
    ui.button({foot.x, foot.y, 44.0f, foot.height}, kWipe, "WIPE", false);
    const Area rest{foot.x + 48.0f, foot.y, foot.width - 48.0f, foot.height};
    if (effect_) {
        constexpr int kEffects = static_cast<int>(StepEffect::kCount);
        const float each = rest.width / kEffects;
        for (int number = 0; number < kEffects; ++number) {
            ui.button({rest.x + static_cast<float>(number) * each, rest.y, each - 3.0f, 18.0f}, kEffectSpot + number,
                      effect_name(static_cast<StepEffect>(number)), now.effect == static_cast<StepEffect>(number));
        }
        ui.value({rest.x, rest.y + 22.0f, rest.width * 0.5f - 3.0f, 18.0f}, kValueHigh, "FIRST DIGIT", hex(now.value).substr(0, 1));
        ui.value({rest.x + rest.width * 0.5f, rest.y + 22.0f, rest.width * 0.5f - 3.0f, 18.0f}, kValueSpot, "SECOND DIGIT",
                 hex(now.value).substr(1));
        return;
    }
    const Track& track = song.tracks[static_cast<std::size_t>(track_)];
    if (is_drums(track.machine)) {
        const float each = rest.width / kDrums;
        for (int drum = 0; drum < kDrums; ++drum) {
            const bool on = (now.hits >> drum & 1) != 0;
            const Area place{rest.x + static_cast<float>(drum) * each, rest.y, each - 3.0f, rest.height};
            ui.canvas.box(place, 4.0f, on ? track_color(track_) : with_opacity(ui.theme.dim, 0.2f));
            ui.label({place.x, place.y + 4.0f, place.width, 16.0f}, Font::kBody, std::string(1u, kDrumLetters[drum]), on ? kBlack : kWhite);
            ui.label({place.x, place.y + place.height - 16.0f, place.width, 12.0f}, Font::kTiny, drum_name(track.machine, drum), on ? kBlack : ui.theme.dim);
            ui.place(place, kKeySpot + drum);
        }
        return;
    }
    constexpr int kWhites = 15;
    const float each = rest.width / kWhites;
    for (const bool black : {false, true}) {
        int white = 0;
        for (int key = 0; key < kKeys; ++key) {
            const bool on = now.note == 12 * (octave_ + 1) + key || sounding_ == 12 * (octave_ + 1) + key;
            if (!is_black(key)) {
                if (!black) {
                    const Area place{rest.x + static_cast<float>(white) * each, rest.y, each - 1.5f, rest.height};
                    ui.canvas.box(place, 2.0f, on ? track_color(track_) : Color{232, 232, 240});
                    ui.place(place, kKeySpot + key, 2.0f);
                }
                ++white;
            } else if (black) {
                const Area place{rest.x + (static_cast<float>(white) - 0.32f) * each, rest.y, each * 0.62f, rest.height * 0.58f};
                ui.canvas.box(place, 2.0f, on ? track_color(track_) : mix(kBlack, kWhite, 0.1f));
                ui.place(place, kKeySpot + key, 2.0f);
            }
        }
    }
}

} // namespace chipisizer
