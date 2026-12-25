#include "app/loop_page.hpp"

#include <algorithm>
#include <array>
#include <iterator>
#include <string>
#include <utility>

namespace chipisizer {

using namespace synth;
using recca::platform::with_opacity;

namespace {

enum Spot {
    kPlay = 10, kRecord, kBars, kTempo, kBeat, kSwing, kUndo, kClear, kSend,
    kOctave = 30, kLayout, kRoot, kScale, kWipe, kDouble,
    kLayerSpot = 100,  // + layer
    kVolumeSpot = 120,
    kMuteSpot = 140,
    kSynthSpot = 160,
    kKeySpot = 1000,   // + key, or drum
};
constexpr int kMostBars = 8;
constexpr Color kWhite{255, 255, 255};
constexpr Color kBlack{0, 0, 0};
constexpr const char* kRoots[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
constexpr int kDrumLayer = kTracks - 1;

// One bar of the drums.  Bit 0 is the first step.
struct Beat {
    const char* name;
    int tempo;
    std::uint16_t kick, snare, clap, closed, open, rim;
};
constexpr Beat kBeats[] = {
    {"OFF", 0, 0, 0, 0, 0, 0, 0},
    {"HOUSE", 124, 0x1111, 0x0000, 0x1010, 0x1111, 0x4444, 0x0480},
    {"TECHNO", 134, 0x1111, 0x0000, 0x1000, 0xFFFF, 0x4444, 0x0000},
    {"HIP HOP", 90, 0x0C81, 0x1010, 0x0000, 0x5555, 0x0000, 0x0000},
    {"BREAKBEAT", 132, 0x0C05, 0x9290, 0x0000, 0x5555, 0x0400, 0x0000},
    {"DRUM AND BASS", 174, 0x0401, 0x1010, 0x0000, 0x5555, 0x0000, 0x8280},
    {"ELECTRO", 126, 0x0441, 0x1010, 0x0000, 0xDDDD, 0x0000, 0x2400},
    {"TRAP", 140, 0x0481, 0x0100, 0x0100, 0xF5D5, 0x0000, 0x0000},
    {"REGGAE", 146, 0x0100, 0x0000, 0x0000, 0x4444, 0x0000, 0x0100},
    {"GABBER", 190, 0x1111, 0x0000, 0x0000, 0x4444, 0x4444, 0x0000},
    {"SHUFFLE", 112, 0x0101, 0x1010, 0x0000, 0x9191, 0x0000, 0x0000},
};

} // namespace

int LoopPage::first_focus() const { return kPlay; }

void LoopPage::prepare(Session& session) {
    constexpr Machine kSynths[kTracks] = {Machine::kJuno, Machine::kBassline, Machine::kFm1, Machine::kNes,
                                          Machine::kSuperSaw, Machine::kPluck, Machine::kWrecker, Machine::kDrums909};
    for (int layer = 0; layer < kTracks; ++layer) {
        Track& track = session.song().tracks[static_cast<std::size_t>(layer)];
        track.set_machine(kSynths[layer]);
        apply_preset(track, 0);
    }
    session.song().name = "LOOP";
    session.song().tempo = 124;
    session.song().order = {0, 1};
    session.track = 0;
}

void LoopPage::set_bars(int bars) {
    std::vector<std::uint8_t>& order = session_.song().order;
    const int before = static_cast<int>(order.size());
    order.clear();
    for (int bar = 0; bar < std::clamp(bars, 1, kMostBars); ++bar) {
        order.push_back(static_cast<std::uint8_t>(bar));
    }
    if (bars > before && beat_ > 0) {
        choose_beat(beat_); // in the new ones, too
    }
}

bool LoopPage::has_notes() const {
    const Song& song = session_.studio.song();
    return std::any_of(song.tracks.begin(), song.tracks.end(), [&](const Track& track) {
        return std::any_of(song.order.begin(), song.order.end(), [&](std::uint8_t bar) {
            const Pattern& steps = track.patterns[bar];
            return std::any_of(steps.begin(), steps.end(), [](const Step& step) { return !step.empty(); });
        });
    });
}

void LoopPage::toggle() {
    if (session_.studio.playing()) {
        session_.record = false;
    }
    session_.toggle_play(true);
}

void LoopPage::choose_beat(int beat) {
    beat_ = beat;
    Track& drums = session_.song().tracks[static_cast<std::size_t>(kDrumLayer)];
    if (!is_drums(drums.machine)) {
        session_.say("LAYER 8 IS NO DRUM MACHINE NOW");
        return;
    }
    const Beat& what = kBeats[static_cast<std::size_t>(beat)];
    const std::uint16_t parts[kDrums] = {what.kick, what.snare, 0, 0, 0, what.rim, what.clap, what.closed, what.open, 0, 0};
    for (const std::uint8_t bar : session_.song().order) {
        Pattern& steps = drums.patterns[bar];
        steps = {};
        for (std::size_t step = 0; step < steps.size(); ++step) {
            for (std::size_t drum = 0; drum < std::size(parts); ++drum) {
                if ((parts[drum] >> step & 1u) != 0u && !(drum == 7u && (what.open >> step & 1u) != 0u)) {
                    steps[step].hits = static_cast<std::uint16_t>(steps[step].hits | 1u << drum);
                }
            }
            steps[step].accents = step % 4u == 0u ? steps[step].hits : std::uint16_t{0};
        }
    }
}

int LoopPage::note_of(int key) const {
    const int low = low_note(session_.studio.song().tracks[static_cast<std::size_t>(session_.track)].machine) + 12 * octave_;
    return std::clamp(in_scale_ ? low + session_.root + scale_note(session_.scale, key) : low + key, 1, 127);
}

void LoopPage::press(std::int64_t finger, int key, bool accent) {
    if (is_drums(session_.current().machine)) {
        if (key < kDrums) {
            session_.hit(session_.track, key, accent);
            lit_ = {key, time_};
        }
        return;
    }
    const auto held = keys_.find(finger);
    const int before = held == keys_.end() ? -1 : held->second;
    keys_[finger] = note_of(key);
    session_.key(session_.track, note_of(key), accent);
    if (before >= 0 && before != note_of(key)) {
        session_.key_up(session_.track, before);
    }
}

bool LoopPage::down(std::int64_t finger, int id, Point at) {
    if (id < kKeySpot) {
        return false;
    }
    press(finger, id - kKeySpot, at.y < 0.25f);
    return true;
}

void LoopPage::drag(std::int64_t finger, int id, Point) {
    if (const auto held = keys_.find(finger); held != keys_.end() && id >= kKeySpot && held->second != note_of(id - kKeySpot)) {
        press(finger, id - kKeySpot, false);
    }
}

void LoopPage::up(std::int64_t finger) {
    if (const auto held = keys_.find(finger); held != keys_.end()) {
        const int note = held->second;
        keys_.erase(held);
        session_.key_up(session_.track, note);
    }
}

bool LoopPage::play_key(SDL_Keycode key, bool pressed) {
    const bool drums = is_drums(session_.current().machine);
    const std::string keys = drums ? "1234567890-" : in_scale_ ? "zxcvbnm,asdfghjk" : "zsxdcvgbhnjmq2w3er5t6y7ui";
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

bool LoopPage::is_value(int id) const {
    return id == kBars || id == kTempo || id == kBeat || id == kSwing || id == kOctave || id == kRoot || id == kScale
        || (id >= kVolumeSpot && id < kVolumeSpot + kTracks) || (id >= kSynthSpot && id < kSynthSpot + kTracks);
}

float LoopPage::distance(int id) const { return id == kTempo || id == kSwing || (id >= kVolumeSpot && id < kVolumeSpot + kTracks) ? 1.2f : 16.0f; }

void LoopPage::act(int id, Act act) {
    Session& now = session_;
    if (id >= kKeySpot) {
        press(-1, id - kKeySpot, act == Act::kThird); // a controller cannot hold it
        up(-1);
        return;
    }
    if (id >= kLayerSpot && id < kLayerSpot + kTracks) {
        for (const auto& [finger, note] : std::map<std::int64_t, int>(keys_)) {
            (void)note;
            up(finger);
        }
        now.keys_off(now.track);
        now.track = id - kLayerSpot;
        return;
    }
    if (id >= kMuteSpot && id < kMuteSpot + kTracks) {
        bool& mute = now.song().tracks[static_cast<std::size_t>(id - kMuteSpot)].mute;
        mute = !mute;
        return;
    }
    switch (id) {
    case kPlay: toggle(); break;
    case kRecord:
        now.record = !now.record;
        if (now.record) {
            now.remember();
            if (!now.studio.playing()) {
                now.toggle_play(true);
            }
        }
        break;
    case kUndo: now.undo(); break;
    case kClear:
        now.remember();
        for (Track& track : now.song().tracks) {
            track.patterns = {};
        }
        beat_ = 0;
        now.say("ALL LAYERS ARE EMPTY. UNDO BRINGS THEM BACK");
        break;
    case kWipe:
        now.remember();
        now.current().patterns = {};
        beat_ = now.track == kDrumLayer ? 0 : beat_;
        break;
    case kDouble: { // the loop twice, to change its second half
        const int before = bars();
        if (before * 2 > kMostBars) {
            now.say("EIGHT BARS ARE THE MOST");
            break;
        }
        now.remember();
        for (Track& track : now.song().tracks) {
            for (int bar = 0; bar < before; ++bar) {
                track.patterns[static_cast<std::size_t>(before + bar)] = track.patterns[static_cast<std::size_t>(bar)];
            }
        }
        const int beat = std::exchange(beat_, 0);
        set_bars(before * 2);
        beat_ = beat;
        break;
    }
    case kLayout: in_scale_ = !in_scale_; break;
    case kSend:
        if (on_send) {
            on_send();
        }
        break;
    default: break;
    }
}

void LoopPage::change(int id, int amount) {
    Session& now = session_;
    const int one = amount > 0 ? 1 : -1;
    if (id >= kVolumeSpot && id < kVolumeSpot + kTracks) {
        std::uint8_t& volume = now.song().tracks[static_cast<std::size_t>(id - kVolumeSpot)].knobs[static_cast<std::size_t>(kMachineKnobs + kVolume)];
        volume = static_cast<std::uint8_t>(std::clamp(volume + amount, 0, kKnobMax));
        return;
    }
    if (id >= kSynthSpot && id < kSynthSpot + kTracks) {
        const int layer = id - kSynthSpot;
        now.track = layer;
        const bool drums = is_drums(now.current().machine);
        now.next_machine(layer, one);
        if (is_drums(now.current().machine) != drums) { // its steps mean nothing there
            now.current().patterns = {};
        }
        return;
    }
    switch (id) {
    case kBars: {
        constexpr int kChoices[] = {1, 2, 4, 8};
        const auto found = std::find(std::begin(kChoices), std::end(kChoices), bars());
        const int number = found == std::end(kChoices) ? 1 : static_cast<int>(found - std::begin(kChoices));
        set_bars(kChoices[std::clamp(number + one, 0, 3)]);
        break;
    }
    case kTempo: now.song().tempo = std::clamp(now.song().tempo + amount, kSlowest, kFastest); break;
    case kSwing: now.song().swing = std::clamp(now.song().swing + amount, 0, 100); break;
    case kBeat: {
        constexpr int kCount = static_cast<int>(std::size(kBeats));
        now.remember();
        choose_beat((beat_ + one + kCount) % kCount);
        if (const int tempo = kBeats[static_cast<std::size_t>(beat_)].tempo; tempo > 0) {
            now.song().tempo = tempo;
        }
        break;
    }
    case kOctave: octave_ = std::clamp(octave_ + one, -3, 3); break;
    case kRoot: now.root = (now.root + one + 12) % 12; break;
    case kScale: {
        constexpr int kCount = static_cast<int>(std::size(kScales));
        now.scale = (now.scale + one + kCount) % kCount;
        break;
    }
    default: break;
    }
}

std::string LoopPage::help(int id) const {
    if (id >= kKeySpot) {
        return "PLAY. WITH RECORD ON IT STAYS IN THE LOOP";
    }
    if (id >= kLayerSpot && id < kLayerSpot + kTracks) {
        return "PLAY AND RECORD THIS LAYER. SYNTH AND KEYS SHOW ITS KNOBS";
    }
    if (id >= kSynthSpot && id < kSynthSpot + kTracks) {
        return "ANOTHER SYNTH FOR THIS LAYER. ITS NOTES STAY";
    }
    switch (id) {
    case kRecord: return "WHAT YOU PLAY GOES INTO THE LOOP, ON THE NEAREST STEP, OVER AND OVER";
    case kBars: return "HOW LONG THE LOOP IS";
    case kBeat: return "DRUMS TO PLAY TO, ON LAYER 8";
    case kDouble: return "THE LOOP TWICE, SO THE SECOND HALF CAN CHANGE";
    case kWipe: return "EMPTIES THIS LAYER";
    case kClear: return "EMPTIES ALL LAYERS";
    case kSend: return "ALL LAYERS AND SYNTHS GO TO REBIRTH, TO MAKE A SONG OF THEM AND SAVE IT";
    case kLayout: return "ONLY NOTES THAT FIT, OR A PIANO";
    default: return "";
    }
}

void LoopPage::draw(Ui& ui, const Area& area) {
    time_ = ui.time;
    const Song& song = session_.studio.song();
    const Studio& studio = session_.studio;
    const Track& track = session_.current();
    const bool drums = is_drums(track.machine);
    constexpr float kBar = 20.0f;
    const auto row = [&](float top, std::initializer_list<float> parts) {
        std::vector<Area> places;
        float sum = 0.0f;
        for (const float part : parts) {
            sum += part;
        }
        const float unit = (area.width - 4.0f * static_cast<float>(parts.size() - 1u)) / sum;
        float x = area.x;
        for (const float part : parts) {
            places.push_back({x, top, unit * part, kBar});
            x += unit * part + 4.0f;
        }
        return places;
    };
    const std::vector<Area> top = row(area.y, {1.3f, 1.5f, 1.4f, 1.7f, 3.1f, 1.7f, 1.2f, 1.6f, 2.0f});
    const bool blink = !studio.playing() || studio.step() % 4 < 2;
    ui.button(top[0], kPlay, studio.playing() ? "STOP" : "PLAY", studio.playing());
    ui.button(top[1], kRecord, "RECORD", session_.record && blink, {255, 60, 60});
    ui.value(top[2], kBars, "BARS", std::to_string(bars()));
    ui.value(top[3], kTempo, "TEMPO", std::to_string(song.tempo));
    ui.value(top[4], kBeat, "BEAT", kBeats[static_cast<std::size_t>(beat_)].name);
    ui.value(top[5], kSwing, "SWING", std::to_string(song.swing));
    ui.button(top[6], kUndo, "UNDO", false);
    ui.button(top[7], kClear, "CLEAR ALL", false);
    ui.button(top[8], kSend, "TO REBIRTH", true);

    // The layers: number and synth, what is in the loop, loudness
    constexpr float kLayer = 17.5f;
    constexpr float kNames = 136.0f;
    constexpr float kVolumes = 84.0f;
    constexpr float kMutes = 40.0f;
    const float layers = area.y + kBar + 6.0f;
    const float left = area.x + kNames + 4.0f;
    const float width = area.width - kNames - kVolumes - kMutes - 12.0f;
    const int steps = bars() * kSteps;
    const float cell = width / static_cast<float>(steps);
    for (int layer = 0; layer < kTracks; ++layer) {
        const Track& each = song.tracks[static_cast<std::size_t>(layer)];
        const Color color = track_color(layer);
        const float y = layers + static_cast<float>(layer) * kLayer;
        const bool chosen = layer == session_.track;
        ui.value({area.x, y, kNames, kLayer - 2.0f}, kSynthSpot + layer, std::to_string(layer + 1), machine_name(each.machine));
        const Area strip{left, y, width, kLayer - 2.0f};
        ui.canvas.box(strip, 3.0f, with_opacity(chosen ? color : kBlack, chosen ? 0.3f : 0.35f));
        int lowest = 127;
        int highest = 1;
        for (const std::uint8_t bar : song.order) {
            for (const Step& step : each.patterns[bar]) {
                lowest = step.note != 0 ? std::min<int>(lowest, step.note) : lowest;
                highest = std::max<int>(highest, step.note);
            }
        }
        const float range = static_cast<float>(std::max(highest - lowest, 6));
        for (int step = 0; step < steps; ++step) {
            const Step& what = each.patterns[song.order[static_cast<std::size_t>(step / kSteps)]][static_cast<std::size_t>(step % kSteps)];
            const float x = strip.x + static_cast<float>(step) * cell;
            if (step % 4 == 0) {
                ui.canvas.quad({x, strip.y, step % kSteps == 0 ? 1.4f : 0.6f, strip.height}, with_opacity(ui.theme.dim, step % kSteps == 0 ? 0.6f : 0.3f));
            }
            const Color ink = each.mute ? with_opacity(color, 0.3f) : color;
            if (what.hits != 0) {
                for (int drum = 0; drum < kDrums; ++drum) {
                    if ((what.hits >> drum & 1u) != 0u) {
                        const float at = 1.0f - static_cast<float>(drum) / (kDrums - 1.0f);
                        ui.canvas.quad({x + 0.8f, strip.y + 1.5f + at * (strip.height - 5.0f), std::max(cell - 1.6f, 1.0f), 2.2f}, ink);
                    }
                }
            } else if (what.note != 0) {
                const float at = 1.0f - static_cast<float>(what.note - lowest) / range;
                ui.canvas.quad({x + 0.6f, strip.y + 2.0f + at * (strip.height - 7.0f), what.slide ? cell + 0.6f : std::max(cell - 1.4f, 1.0f), 3.2f}, ink);
            }
        }
        if (studio.playing() && studio.step() >= 0) {
            const int at = studio.place() * kSteps + studio.step();
            ui.canvas.quad({strip.x + static_cast<float>(at) * cell, strip.y, std::max(cell, 1.5f), strip.height}, with_opacity(kWhite, 0.35f));
        }
        if (chosen) {
            ui.canvas.frame(strip, 3.0f, 1.3f, session_.record && blink ? Color{255, 60, 60} : color);
        }
        ui.place(strip, kLayerSpot + layer, 3.0f);
        ui.value({left + width + 4.0f, y, kVolumes, kLayer - 2.0f}, kVolumeSpot + layer, "VOL", std::to_string(each.mix(kVolume)));
        ui.button({left + width + kVolumes + 8.0f, y, kMutes, kLayer - 2.0f}, kMuteSpot + layer, each.mute ? "OFF" : "ON", !each.mute, color);
    }

    const float tools = layers + kTracks * kLayer + 3.0f;
    const std::vector<Area> bar = row(tools, {1.6f, 1.8f, 1.4f, 2.4f, 1.8f, 1.8f});
    ui.value(bar[0], kOctave, "OCTAVE", (octave_ > 0 ? "+" : "") + std::to_string(octave_));
    ui.button(bar[1], kLayout, in_scale_ ? "SCALE PADS" : "PIANO", in_scale_);
    ui.value(bar[2], kRoot, "KEY", kRoots[session_.root]);
    ui.value(bar[3], kScale, "SCALE", kScales[session_.scale]);
    ui.button(bar[4], kWipe, "WIPE LAYER " + std::to_string(session_.track + 1), false);
    ui.button(bar[5], kDouble, "DOUBLE IT", false);

    const float keys_top = tools + kBar + 5.0f;
    const Area keys{area.x, keys_top, area.width, area.y + area.height - keys_top};
    const Color color = track_color(session_.track);
    const auto held = [&](int key) {
        return std::any_of(keys_.begin(), keys_.end(), [&](const auto& each) { return each.second == note_of(key); });
    };
    if (!drums && !in_scale_) {
        ui.piano(keys, kKeySpot, held, color);
        return;
    }
    const int count = drums ? static_cast<int>(kDrums) : kPads;
    const float each = keys.width / static_cast<float>(count);
    for (int key = 0; key < count; ++key) {
        const Area pad{keys.x + static_cast<float>(key) * each, keys.y, each - 3.0f, keys.height};
        const Color own = drums ? track_color(key) : color;
        const bool on = drums ? lit_.first == key && ui.time - lit_.second < 0.15f : held(key);
        const bool home = drums || (note_of(key) - session_.root) % 12 == 0;
        ui.canvas.box(pad, 5.0f, {on ? kWhite : with_opacity(own, home ? 0.8f : 0.4f), with_opacity(own, on ? 1.0f : 0.15f), true});
        ui.label(pad, Font::kSmall, drums ? drum_name(track.machine, key) : note_name(note_of(key)), on ? kBlack : kWhite);
        ui.place(pad, kKeySpot + key, 5.0f);
    }
}

} // namespace chipisizer
