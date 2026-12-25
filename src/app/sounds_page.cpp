#include "app/sounds_page.hpp"

#include <algorithm>

namespace chipisizer {

using namespace synth;
using recca::platform::with_opacity;

namespace {

enum Spot {
    kSynth = 10, kOctave, kToRebirth, kToToys, kSave, kRandom, kMutate, kUndo, kHear, kFactoryTab, kMineTab, kBankTab,
    kKnobSpot = 100,     // + knob
    kMachineSpot = 1000, // + machine
    kSoundSpot = 2000,   // + sound
    kKeySpot = 10000,    // + key, or drum
};
constexpr float kRow = 17.0f;
constexpr Color kWhite{255, 255, 255};
constexpr Color kBlack{0, 0, 0};

int machine_count() { return static_cast<int>(offered_machines().size()); }
Machine machine_at(int row) { return offered_machines()[static_cast<std::size_t>(row)]; }

} // namespace

int SoundsPage::first_focus() const { return kSynth; }

void SoundsPage::open() {
    session_.list_sounds();
    first_machine_ = std::max(static_cast<int>(session_.current().machine) - 4, 0);
    first_sound_ = 0;
}

int SoundsPage::sound_count() const {
    return from_ == From::kMine ? static_cast<int>(session_.sounds.size())
        : from_ == From::kBank ? static_cast<int>(session_.bank.size())
        : preset_count(session_.studio.song().tracks[static_cast<std::size_t>(session_.track)].machine);
}

bool SoundsPage::is_value(int id) const { return id == kSynth || id == kOctave || (id >= kKnobSpot && id < kKnobSpot + kKnobs); }

float SoundsPage::distance(int id) const {
    const Machine machine = session_.studio.song().tracks[static_cast<std::size_t>(session_.track)].machine;
    return id >= kKnobSpot && knob_info(machine, id - kKnobSpot).choices == nullptr ? 1.2f : 16.0f;
}

float SoundsPage::row_height(int id) const { return id >= kMachineSpot && id < kKeySpot ? kRow : 0.0f; }

void SoundsPage::scroll(int id, int rows) {
    int& first = id >= kSoundSpot ? first_sound_ : first_machine_;
    const int count = id >= kSoundSpot ? sound_count() : machine_count();
    first = std::clamp(first + rows, 0, std::max(count - shown_, 0));
}

int SoundsPage::edge(int id, int down) {
    if (id < kMachineSpot || id >= kKeySpot) {
        return -1;
    }
    const bool sounds = id >= kSoundSpot;
    const int number = id - (sounds ? kSoundSpot : kMachineSpot);
    const int row = number - (sounds ? first_sound_ : first_machine_);
    const int next = number + down;
    if (next < 0 || next >= (sounds ? sound_count() : machine_count()) || (down < 0 ? row > 0 : row < shown_ - 1)) {
        return -1;
    }
    scroll(id, down);
    return id + down;
}

void SoundsPage::show_machine() {
    from_ = From::kFactory;
    first_sound_ = 0;
    const std::vector<Machine>& all = offered_machines();
    const auto found = std::find(all.begin(), all.end(), session_.current().machine);
    const int machine = found == all.end() ? first_machine_ : static_cast<int>(found - all.begin()); // an old song has others
    if (machine < first_machine_ || machine >= first_machine_ + shown_) {
        first_machine_ = std::clamp(machine - shown_ / 2, 0, std::max(machine_count() - shown_, 0));
    }
}

int SoundsPage::note_of(int key) const {
    return std::clamp(low_note(session_.studio.song().tracks[static_cast<std::size_t>(session_.track)].machine) + 12 * octave_ + key, 1, 127);
}

void SoundsPage::press(std::int64_t finger, int key, bool accent) {
    if (is_drums(session_.current().machine)) {
        session_.hit(session_.track, std::min(key, kDrums - 1), accent);
        lit_ = {key, time_};
        return;
    }
    const auto held = keys_.find(finger);
    const int before = held == keys_.end() ? -1 : held->second;
    keys_[finger] = note_of(key);
    session_.key(session_.track, note_of(key), accent);
    if (before >= 0) {
        session_.key_up(session_.track, before);
    }
}

bool SoundsPage::down(std::int64_t finger, int id, Point at) {
    if (id < kKeySpot) {
        return false;
    }
    press(finger, id - kKeySpot, at.y > 0.75f);
    return true;
}

void SoundsPage::drag(std::int64_t finger, int id, Point) {
    if (const auto held = keys_.find(finger); held != keys_.end() && id >= kKeySpot && held->second != note_of(id - kKeySpot)) {
        press(finger, id - kKeySpot, false);
    }
}

void SoundsPage::up(std::int64_t finger) {
    if (const auto held = keys_.find(finger); held != keys_.end()) {
        const int note = held->second;
        keys_.erase(held);
        session_.key_up(session_.track, note);
    }
}

bool SoundsPage::play_key(SDL_Keycode key, bool pressed) {
    const bool drums = is_drums(session_.current().machine);
    const std::string keys = drums ? "1234567890-" : "zsxdcvgbhnjmq2w3er5t6y7ui";
    const std::size_t place = key > 32 && key < 128 ? keys.find(static_cast<char>(key)) : std::string::npos;
    if (place == std::string::npos) {
        return false;
    }
    if (!pressed) {
        up(1000 + key);
    } else if (keys_.count(1000 + key) == 0u) {
        press(1000 + key, static_cast<int>(place), false);
    }
    return true;
}

void SoundsPage::hear() {
    Session& now = session_;
    const Machine machine = now.current().machine;
    if (is_drums(machine)) {
        now.hit(now.track, 0, true);
        now.hit(now.track, 7, false);
        now.hit(now.track, 1, false);
    } else {
        now.tap(now.track, low_note(machine), false, 5.0f);
    }
}

void SoundsPage::choose(int number) {
    Session& now = session_;
    if (number < 0 || number >= sound_count()) {
        return;
    }
    if (from_ == From::kMine) {
        now.use_sound(now.sounds[static_cast<std::size_t>(number)].track);
    } else if (from_ == From::kBank) {
        Track sound = now.current();
        sound.set_machine(Machine::kFm1);
        sound.fm = now.bank[static_cast<std::size_t>(number)];
        now.use_sound(sound);
    } else {
        now.remember();
        apply_preset(now.current(), number);
    }
    hear();
}

void SoundsPage::act(int id, Act act) {
    Session& now = session_;
    if (id >= kKeySpot) {
        return; // see down()
    }
    if (id >= kSoundSpot) {
        choose(id - kSoundSpot);
        return;
    }
    if (id >= kMachineSpot && id < kMachineSpot + machine_count()) {
        Track sound = now.current();
        sound.set_machine(machine_at(id - kMachineSpot));
        apply_preset(sound, 0);
        now.keys_off(now.track);
        keys_.clear();
        now.use_sound(sound);
        show_machine();
        hear();
        return;
    }
    if (id >= kKnobSpot && id < kKnobSpot + kKnobs) {
        if (act != Act::kUse) {
            now.current().knobs[static_cast<std::size_t>(id - kKnobSpot)] = knob_info(now.current().machine, id - kKnobSpot).start;
        }
        return;
    }
    switch (id) {
    case kSave:
        if (now.ask) {
            const int preset = find_preset(now.current());
            const std::string name = now.current().machine == Machine::kFm1 ? now.current().fm.name()
                : preset >= 0 ? std::string(preset_name(now.current().machine, preset)) + " 2"
                              : std::string(machine_name(now.current().machine)) + " 1";
            now.ask(name, [&now](const std::string& text) { now.save_sound_as(text); });
        }
        break;
    case kRandom:
        now.remember();
        random_sound(now.current(), now.chance());
        hear();
        break;
    case kMutate:
        now.remember();
        mutate_sound(now.current(), now.chance());
        hear();
        break;
    case kUndo: now.undo(); break;
    case kHear: hear(); break;
    case kToRebirth: case kToToys:
        if (on_send) {
            on_send(id == kToToys);
        }
        break;
    case kFactoryTab: case kMineTab: case kBankTab:
        from_ = static_cast<From>(id - kFactoryTab);
        first_sound_ = 0;
        break;
    default: break;
    }
}

void SoundsPage::change(int id, int amount) {
    Session& now = session_;
    const int one = amount > 0 ? 1 : -1;
    if (id == kSynth) {
        keys_.clear();
        now.next_machine(now.track, one);
        show_machine();
    } else if (id == kOctave) {
        octave_ = std::clamp(octave_ + one, -3, 3);
    } else if (id >= kKnobSpot && id < kKnobSpot + kKnobs) {
        const int knob = id - kKnobSpot;
        const Machine machine = now.current().machine;
        std::uint8_t& value = now.current().knobs[static_cast<std::size_t>(knob)];
        value = static_cast<std::uint8_t>(std::clamp(value + (knob_info(machine, knob).choices != nullptr ? one : amount), 0,
                                                     knob_most(machine, knob)));
    }
}

std::string SoundsPage::help(int id) const {
    if (id >= kMachineSpot && id < kMachineSpot + machine_count()) {
        return machine_about(machine_at(id - kMachineSpot));
    }
    if (id >= kKeySpot) {
        return "SLIDE FROM KEY TO KEY   PC: Z TO M, Q TO I, AND 1 TO 0 FOR DRUMS";
    }
    switch (id) {
    case kToRebirth: return "THIS SOUND GOES ON THE TRACK THAT REBIRTH SHOWS";
    case kToToys: return "THE TOYS PLAY THIS SOUND";
    case kRandom: return "ALL KNOBS BY CHANCE";
    case kMutate: return "A LITTLE DIFFERENT EACH TIME";
    case kMineTab: return "THE .PATCH FILES IN CHIPISIZER SONGS/SOUNDS";
    case kBankTab: return "A .SYX FILE THAT YOU OPENED ON THE FILES PAGE";
    default: return "";
    }
}

void SoundsPage::draw(Ui& ui, const Area& area) {
    const Track& track = session_.current();
    const Color color = track_color(static_cast<int>(track.machine));
    time_ = ui.time;
    constexpr float kBar = 20.0f;
    const float unit = (area.width - (linked ? 8.0f : 7.0f) * 4.0f) / (linked ? 16.0f : 14.5f);
    float x = area.x;
    const auto next = [&](float parts) {
        const Area place{x, area.y, unit * parts, kBar};
        x += unit * parts + 4.0f;
        return place;
    };
    ui.value(next(3.4f), kSynth, "SYNTH", machine_name(track.machine));
    ui.value(next(1.7f), kOctave, "OCTAVE", (octave_ > 0 ? "+" : "") + std::to_string(octave_));
    ui.button(next(1.4f), kHear, "LISTEN", false);
    ui.button(next(1.6f), kRandom, "RANDOM", true, ui.theme.main);
    ui.button(next(1.6f), kMutate, "MUTATE", true, ui.theme.main);
    ui.button(next(1.4f), kUndo, "UNDO", false);
    ui.button(next(1.5f), kSave, "SAVE", false);
    ui.button(next(1.9f), kToRebirth, "TO REBIRTH", true);
    if (linked) {
        ui.button(next(1.5f), kToToys, "TO TOYS", true);
    }

    const float top = area.y + kBar + 6.0f;
    constexpr float kKeysHeight = 58.0f;
    const float bottom = area.y + area.height - kKeysHeight - 5.0f;
    const float height = bottom - top;
    const float third = area.width * 0.27f;
    const auto list = [&](float left, float width, float from, int count, int& first, int spot, const auto& name, const auto& chosen,
                          const auto& tint) {
        const Area box{left, from, width, bottom - from};
        ui.canvas.box(box, 5.0f, with_opacity(kBlack, 0.3f));
        shown_ = std::max(static_cast<int>((box.height - 4.0f) / kRow), 1);
        first = std::clamp(first, 0, std::max(count - shown_, 0));
        for (int row = 0; row < shown_ && first + row < count; ++row) {
            const int number = first + row;
            const Area place{box.x + 3.0f, box.y + 3.0f + static_cast<float>(row) * kRow, box.width - 11.0f, kRow - 2.0f};
            const bool now = chosen(number);
            ui.canvas.box(place, 3.0f, now ? with_opacity(tint(number), 0.75f) : with_opacity(ui.theme.dim, 0.08f));
            (void)ui.canvas.text(place.x + 6.0f, place.y + place.height / 2.0f, Font::kSmall,
                                 ui.canvas.fit(Font::kSmall, name(number), place.width - 10.0f, false), now ? kWhite : ui.theme.text);
            ui.place(place, spot + number, 3.0f);
        }
        if (count > shown_) {
            const float part = static_cast<float>(shown_) / static_cast<float>(count);
            const float at = static_cast<float>(first) / static_cast<float>(count - shown_);
            const float long_ = std::max((box.height - 6.0f) * part, 10.0f);
            ui.canvas.box({box.x + box.width - 6.0f, box.y + 3.0f + at * (box.height - 6.0f - long_), 3.0f, long_}, 1.5f, ui.theme.second);
        }
    };
    list(area.x, third, top, machine_count(), first_machine_, kMachineSpot, [](int number) { return std::string(machine_name(machine_at(number))); },
         [&](int number) { return track.machine == machine_at(number); }, [](int number) { return track_color(number); });

    const float middle = area.x + third + 6.0f;
    const float tab = (third - 6.0f) / 3.0f;
    constexpr const char* kTabNames[] = {"FACTORY", "MINE", "SYSEX"};
    for (int number = 0; number < 3; ++number) {
        ui.button({middle + static_cast<float>(number) * (tab + 3.0f), top, tab, 17.0f}, kFactoryTab + number, kTabNames[number],
                  static_cast<int>(from_) == number, color);
    }
    const int preset = find_preset(track);
    list(middle, third, top + 21.0f, sound_count(), first_sound_, kSoundSpot, [&](int number) {
        const auto place = static_cast<std::size_t>(number);
        return from_ == From::kMine ? session_.sounds[place].name + "  (" + machine_name(session_.sounds[place].track.machine) + ")"
            : from_ == From::kBank ? std::to_string(number + 1) + "  " + session_.bank[place].name()
                                   : std::string(preset_name(track.machine, number));
    }, [&](int number) {
        return from_ == From::kFactory ? preset == number : from_ == From::kBank && track.machine == Machine::kFm1
                && session_.bank[static_cast<std::size_t>(number)] == track.fm;
    }, [&](int) { return color; });
    if (sound_count() == 0) {
        (void)ui.canvas.text(middle + 8.0f, top + 38.0f, Font::kSmall, from_ == From::kMine ? "NOTHING SAVED YET" : "OPEN A .SYX FILE", ui.theme.dim);
    }

    // The knobs, as large as they can be
    const float left = middle + third + 6.0f;
    const float width = area.x + area.width - left;
    constexpr int kAcross = 3;
    const float each = width / kAcross;
    const float down = height / 6.0f;
    for (int knob = 0; knob < kKnobs; ++knob) {
        const KnobInfo& info = knob_info(track.machine, knob);
        if (info.name == nullptr) {
            continue;
        }
        const bool moves = std::any_of(track.moves.begin(), track.moves.end(), [knob](const Move& move) { return move.knob == knob; });
        const int value = moves ? session_.studio.knob_now(session_.track, knob) : track.knobs[static_cast<std::size_t>(knob)];
        ui.knob({left + static_cast<float>(knob % kAcross) * each, top + static_cast<float>(knob / kAcross) * down, each - 3.0f, down - 3.0f},
                kKnobSpot + knob, info.name, knob_text(track.machine, knob, value),
                static_cast<float>(value) / static_cast<float>(std::max(knob_most(track.machine, knob), 1)),
                knob < kMachineKnobs ? color : ui.theme.second);
    }

    const Area keys{area.x, bottom + 5.0f, area.width, kKeysHeight};
    if (is_drums(track.machine)) {
        const float pad = keys.width / kDrums;
        for (int drum = 0; drum < kDrums; ++drum) {
            const Area place{keys.x + static_cast<float>(drum) * pad, keys.y, pad - 3.0f, keys.height};
            const bool now = lit_.first == drum && ui.time - lit_.second < 0.15f;
            ui.canvas.box(place, 5.0f, {with_opacity(now ? kWhite : track_color(drum), now ? 1.0f : 0.7f), with_opacity(track_color(drum), 0.25f), true});
            ui.label(place, Font::kSmall, drum_name(track.machine, drum), now ? kBlack : kWhite);
            ui.place(place, kKeySpot + drum, 5.0f);
        }
        return;
    }
    ui.piano(keys, kKeySpot, [&](int key) {
        return std::any_of(keys_.begin(), keys_.end(), [&](const auto& each) { return each.second == note_of(key); });
    }, color);
}

} // namespace chipisizer
