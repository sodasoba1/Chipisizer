#include "app/pads_page.hpp"

#include <algorithm>

namespace chipisizer {

using namespace synth;
using recca::platform::mix;
using recca::platform::with_opacity;

namespace {

enum Spot {
    kSynth = 5, kSound,
    kMoveSpot = 40, // + 4 * move + knob, shape, speed, depth
    kPlay = 10, kRecord, kPatternValue, kTempo, kDrumTrack, kClear, kUndo,
    kMelodyTrack = 20, kOctave, kLayout, kRoot, kScale, kTone, kArp, kArpRate, kArpOctaves, kLatch,
    kDrumSpot = 100, // + drum
    kKeySpot = 200,  // + key
};

constexpr Color kBlack{0, 0, 0};
constexpr Color kWhite{255, 255, 255};
constexpr const char* kRoots[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
constexpr int kPiano = 25; // two octaves and the next C
constexpr int kPads = 32;

bool is_black(int key) {
    const int note = key % 12;
    return note == 1 || note == 3 || note == 6 || note == 8 || note == 10;
}

} // namespace

int PadsPage::first_focus() const { return session_.solo ? static_cast<int>(kSynth) : kDrumSpot; }

int PadsPage::next_track(int track, int direction, bool drums) const {
    for (int away = 1; away <= kTracks; ++away) {
        const int next = ((track + direction * away) % kTracks + kTracks) % kTracks;
        if (is_drums(session_.studio.song().tracks[static_cast<std::size_t>(next)].machine) == drums) {
            return next;
        }
    }
    return -1;
}

void PadsPage::check_tracks() {
    const auto& tracks = session_.song().tracks;
    if (session_.solo) {
        const bool drums = is_drums(session_.current().machine);
        drums_ = drums ? session_.track : -1;
        melody_ = drums ? -1 : session_.track;
        return;
    }
    if (drums_ < 0 || !is_drums(tracks[static_cast<std::size_t>(drums_)].machine)) {
        drums_ = session_.first_drums();
    }
    if (melody_ < 0 || is_drums(tracks[static_cast<std::size_t>(melody_)].machine)) {
        melody_ = is_drums(session_.current().machine) ? session_.first_melody() : session_.track;
    }
}

int PadsPage::note_of(int key) const {
    return in_scale_ ? 12 * octave_ + session_.root + scale_note(session_.scale, key)
                     : 12 * (octave_ + 1) + key;
}

bool PadsPage::is_value(int id) const {
    return (id >= kMoveSpot && id < kMoveSpot + 4 * static_cast<int>(kMoves)) || id == kSynth || id == kSound || id == kPatternValue || id == kTempo || id == kDrumTrack || id == kMelodyTrack || id == kOctave
        || id == kRoot || id == kScale || id == kTone || id == kArp || id == kArpRate || id == kArpOctaves;
}

float PadsPage::distance(int id) const { return id == kMoveSpot + 3 || id == kMoveSpot + 7 ? 2.0f : id == kTempo || id == kTone ? 1.2f : 16.0f; }

void PadsPage::hit(int drum, bool accent) {
    check_tracks();
    if (drums_ >= 0) {
        session_.hit(drums_, drum, accent);
        lit_[static_cast<std::size_t>(drum)] = time_;
    }
}

void PadsPage::press(std::int64_t finger, int key, bool accent) {
    check_tracks();
    if (melody_ < 0) {
        return;
    }
    // The new key first, so that machines with one voice glide.
    const auto old = fingers_.find(finger);
    const int before = old == fingers_.end() ? -1 : old->second.note;
    fingers_[finger] = {key, note_of(key)};
    session_.key(melody_, note_of(key), accent);
    if (before >= 0) {
        session_.key_up(melody_, before);
    }
}

bool PadsPage::down(std::int64_t finger, int id, Point at) {
    if (id >= kKeySpot && id < kKeySpot + kKeys) {
        press(finger, id - kKeySpot, at.y > 0.75f);
        return true;
    }
    if (id >= kDrumSpot && id < kDrumSpot + kDrums) {
        hit(id - kDrumSpot, at.y < 0.35f);
        return true;
    }
    return false;
}

void PadsPage::drag(std::int64_t finger, int id, Point) {
    const auto held = fingers_.find(finger);
    if (held != fingers_.end() && id >= kKeySpot && id < kKeySpot + kKeys && held->second.key != id - kKeySpot) {
        press(finger, id - kKeySpot, false);
    }
}

void PadsPage::up(std::int64_t finger) {
    const auto held = fingers_.find(finger);
    if (held == fingers_.end()) {
        return;
    }
    const int note = held->second.note;
    fingers_.erase(held);
    if (melody_ >= 0) {
        session_.key_up(melody_, note);
    }
}

void PadsPage::act(int id, Act act) {
    Session& now = session_;
    if (id >= kKeySpot && id < kKeySpot + kKeys) { // a controller cannot hold it, so it is short
        check_tracks();
        if (melody_ >= 0) {
            press(kController, id - kKeySpot, act == Act::kThird);
        }
        return;
    }
    if (id >= kDrumSpot && id < kDrumSpot + kDrums) {
        hit(id - kDrumSpot, act == Act::kThird);
        return;
    }
    switch (id) {
    case kPlay: now.toggle_play(false); break;
    case kRecord:
        now.record = !now.record;
        if (now.record) {
            now.remember();
            if (!now.studio.playing()) {
                now.toggle_play(false);
            }
        }
        break;
    case kUndo: now.undo(); break;
    case kClear:
        now.remember();
        check_tracks();
        for (const int track : {drums_, melody_}) {
            if (track >= 0) {
                now.song().tracks[static_cast<std::size_t>(track)]
                    .patterns[static_cast<std::size_t>(now.pattern)] = {};
            }
        }
        break;
    case kLayout: in_scale_ = !in_scale_; break;
    case kLatch:
        now.arp.latch = !now.arp.latch;
        if (!now.arp.latch && fingers_.empty()) {
            now.keys_off(std::max(melody_, 0));
        }
        break;
    default: break;
    }
}

void PadsPage::change(int id, int amount) {
    Session& now = session_;
    const int one = amount > 0 ? 1 : -1;
    check_tracks();
    if (id >= kMoveSpot && id < kMoveSpot + 4 * static_cast<int>(kMoves)) {
        Track& track = now.current();
        Move& move = track.moves[static_cast<std::size_t>((id - kMoveSpot) / 4)];
        switch ((id - kMoveSpot) % 4) {
        case 0:
            do { // -1 is none of them
                move.knob = (move.knob + 1 + one + kKnobs + 1) % (kKnobs + 1) - 1;
            } while (move.knob >= 0 && knob_info(track.machine, move.knob).name == nullptr);
            break;
        case 1: {
            constexpr int kShapes = static_cast<int>(Move::Shape::kCount);
            move.shape = static_cast<Move::Shape>((static_cast<int>(move.shape) + one + kShapes) % kShapes);
            break;
        }
        case 2: move.speed = std::clamp(move.speed + one, 0, Move::kSpeeds - 1); break;
        default: move.depth = std::clamp(move.depth + amount, 0, Move::kMostDepth); break;
        }
        return;
    }
    switch (id) {
    case kSynth:
        fingers_.clear();
        now.next_machine(now.track, one);
        break;
    case kSound: now.next_preset(one); break;
    case kPatternValue: now.show_pattern(now.pattern + one); break;
    case kTempo: now.song().tempo = std::clamp(now.song().tempo + amount, kSlowest, kFastest); break;
    case kDrumTrack: drums_ = next_track(std::max(drums_, 0), one, true); break;
    case kMelodyTrack:
        if (melody_ >= 0) {
            now.keys_off(melody_);
        }
        fingers_.clear();
        melody_ = next_track(std::max(melody_, 0), one, false);
        break;
    case kArp: {
        constexpr int kCount = static_cast<int>(Arpeggiator::Mode::kCount);
        now.arp.mode = static_cast<Arpeggiator::Mode>((static_cast<int>(now.arp.mode) + one + kCount) % kCount);
        now.keys_off(std::max(melody_, 0));
        break;
    }
    case kArpRate: now.arp.rate = std::clamp(now.arp.rate + one, 0, Arpeggiator::kRates - 1); break;
    case kArpOctaves: now.arp.octaves = std::clamp(now.arp.octaves + one, 1, 4); break;
    case kOctave: octave_ = std::clamp(octave_ + one, 0, 7); break;
    case kRoot: now.root = (now.root + one + 12) % 12; break;
    case kScale: {
        constexpr int kCount = static_cast<int>(sizeof(kScales) / sizeof(kScales[0]));
        now.scale = (now.scale + one + kCount) % kCount;
        break;
    }
    case kTone:
        if (melody_ >= 0) {
            Track& track = now.song().tracks[static_cast<std::size_t>(melody_)];
            const int knob = tone_knob(track.machine);
            if (knob >= 0) {
                std::uint8_t& value = track.knobs[static_cast<std::size_t>(knob)];
                value = static_cast<std::uint8_t>(std::clamp(value + amount, 0, kKnobMax));
            }
        }
        break;
    default: break;
    }
}

std::string PadsPage::help(int id) const {
    if (id >= kMoveSpot && id < kMoveSpot + 4 * static_cast<int>(kMoves)) {
        constexpr const char* kHelp[] = {"A KNOB THAT TURNS BY ITSELF", "HOW IT GOES", "HOW LONG FOR ONCE AROUND, IN TIME WITH THE LOOP", "HOW FAR TO BOTH SIDES"};
        return kHelp[(id - kMoveSpot) % 4];
    }
    if (id >= kDrumSpot && id < kKeySpot) {
        return "TOUCH HIGH FOR AN ACCENT   PC: 1 TO 0";
    }
    if (id >= kKeySpot) {
        return "SLIDE FROM KEY TO KEY   PC: Z TO M, Q TO P";
    }
    if (id == kLatch) {
        return "THE ARPEGGIATOR GOES ON WHEN YOU LET GO";
    }
    return id == kRecord ? "WHAT YOU PLAY GOES INTO THE PATTERN" : "";
}

// A piano on the letters, the drums on the numbers
bool PadsPage::play_key(SDL_Keycode key, bool pressed) {
    // Two octaves of a piano would need the numbers, too, so the upper row has white keys only.
    constexpr char kLower[] = "zsxdcvgbhnjm";
    constexpr char kUpper[] = "qwertyuiop";
    constexpr int kUpperKeys[] = {12, 14, 16, 17, 19, 21, 23, 24, 24, 24};
    constexpr char kNumbers[] = "1234567890-";
    const std::string numbers = kNumbers;
    if (const std::size_t drum = key < 128 && key > 32 ? numbers.find(static_cast<char>(key)) : std::string::npos;
        drum != std::string::npos) {
        if (pressed) {
            hit(static_cast<int>(drum), false);
        }
        return true;
    }
    int note = -1;
    if (key > 32 && key < 128) {
        const std::size_t low = std::string(kLower).find(static_cast<char>(key));
        const std::size_t high = std::string(kUpper).find(static_cast<char>(key));
        note = low != std::string::npos ? static_cast<int>(low)
            : high != std::string::npos ? kUpperKeys[high] : -1;
    }
    if (note < 0) {
        return false;
    }
    const std::int64_t finger = 1000 + key;
    if (!pressed) {
        up(finger);
    } else if (fingers_.count(finger) == 0u) {
        press(finger, note, false);
    }
    return true;
}

void PadsPage::draw(Ui& ui, const Area& area) {
    check_tracks();
    time_ = ui.time;
    const Song& song = session_.song();
    const Studio& studio = session_.studio;
    constexpr float kBar = 20.0f;
    const auto row = [&](float top, const std::vector<float>& parts) {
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
    if (session_.solo) {
        const Track& track = session_.current();
        const int preset = find_preset(track);
        const std::vector<Area> top = row(area.y, {1.0f, 1.0f});
        ui.value(top[0], kSynth, "SYNTH", machine_name(track.machine));
        ui.value(top[1], kSound, "SOUND", track.machine == Machine::kFm1 ? track.fm.name() : preset < 0 ? "YOUR OWN" : preset_name(track.machine, preset));
        for (std::size_t number = 0; number < kMoves; ++number) {
            const Move& move = track.moves[number];
            const int spot = kMoveSpot + 4 * static_cast<int>(number);
            const std::vector<Area> places = row(area.y + static_cast<float>(number + 1u) * (kBar + 4.0f), {3.0f, 2.0f, 2.0f, 2.0f});
            const bool on = move.knob >= 0;
            const char* const name = on ? knob_info(track.machine, move.knob).name : nullptr;
            ui.value(places[0], spot, number == 0u ? "MOVE 1" : "MOVE 2", name == nullptr ? "NO KNOB" : name);
            ui.value(places[1], spot + 1, "SHAPE", on ? Move::shape_name(move.shape) : "-");
            ui.value(places[2], spot + 2, "SPEED", on ? Move::speed_name(move.speed) : "-");
            ui.value(places[3], spot + 3, "DEPTH", on ? std::to_string(move.depth) : "-");
        }
    } else {
        const std::vector<Area> top = row(area.y, {1.6f, 1.6f, 1.8f, 1.8f, 3.4f, 1.5f, 1.5f});
        const bool blink = !studio.playing() || studio.step() % 4 < 2;
        ui.button(top[0], kPlay, studio.playing() ? "STOP" : "PLAY", studio.playing());
        ui.button(top[1], kRecord, "RECORD", session_.record && blink, {255, 60, 60});
        ui.value(top[2], kPatternValue, "PATTERN", std::to_string(session_.pattern + 1));
        ui.value(top[3], kTempo, "TEMPO", std::to_string(song.tempo));
        ui.value(top[4], kDrumTrack, "DRUMS", drums_ < 0 ? "NONE" : std::to_string(drums_ + 1) + " "
                     + machine_name(song.tracks[static_cast<std::size_t>(drums_)].machine));
        ui.button(top[5], kClear, "CLEAR", false);
        ui.button(top[6], kUndo, "UNDO", false);
    }

    // The drums, as they lie under two hands
    const float moves = session_.solo ? static_cast<float>(kMoves) * (kBar + 4.0f) : 0.0f;
    const float pads_top = area.y + kBar + 6.0f + moves;
    // A synth alone has the whole page for the drums or for the keys.
    const bool shows_drums = !session_.solo || drums_ >= 0;
    const float pads_height = session_.solo ? (shows_drums ? area.height - kBar - 6.0f - moves : 0.0f) : (area.height - 3.0f * kBar - 22.0f) * 0.48f;
    constexpr int kAcross = 6;
    constexpr int kPlaces[kDrums] = {6, 7, 2, 3, 4, 5, 8, 9, 10, 0, 1}; // kick and snare below
    const float width = area.width / kAcross;
    const Machine machine = drums_ < 0 ? Machine::kDrums909 : song.tracks[static_cast<std::size_t>(drums_)].machine;
    for (int drum = 0; drum < (shows_drums ? static_cast<int>(kDrums) : 0); ++drum) {
        const int place = kPlaces[drum];
        // Six above, and below five that are a little wider
        const bool below = place >= kAcross;
        const float each = below ? area.width / 5.0f : width;
        const Area pad{area.x + static_cast<float>(below ? place - kAcross : place) * each,
                       pads_top + (below ? pads_height / 2.0f : 0.0f), each - 5.0f, pads_height / 2.0f - 5.0f};
        const Color color = track_color(drum);
        const float light = std::max(1.0f - (ui.time - lit_[static_cast<std::size_t>(drum)]) * 5.0f, 0.0f);
        ui.canvas.box(pad, 7.0f, {with_opacity(mix(color, kWhite, 0.6f * light), 0.45f + 0.55f * light),
                                  with_opacity(color, 0.16f + 0.6f * light), true});
        ui.canvas.frame(pad, 7.0f, 1.4f, with_opacity(color, 0.9f));
        ui.label(pad, Font::kBody, drum_name(machine, drum), light > 0.5f ? kBlack : kWhite);
        ui.place(pad, kDrumSpot + drum, 7.0f);
    }

    if (session_.solo && shows_drums) {
        return;
    }
    const float middle = pads_top + pads_height + (session_.solo ? 0.0f : 1.0f);
    const std::vector<Area> bar = row(middle, {session_.solo ? 0.01f : 3.4f, 1.5f, 1.8f, 1.3f, 2.2f, 1.7f});
    const Machine lead = melody_ < 0 ? Machine::kBassline : song.tracks[static_cast<std::size_t>(melody_)].machine;
    const int tone = tone_knob(lead);
    if (!session_.solo) {
        ui.value(bar[0], kMelodyTrack, "KEYS", melody_ < 0 ? "NONE" : std::to_string(melody_ + 1) + " " + machine_name(lead));
    }
    ui.value(bar[1], kOctave, "OCTAVE", std::to_string(octave_));
    ui.button(bar[2], kLayout, in_scale_ ? "SCALE PADS" : "PIANO", in_scale_);
    ui.value(bar[3], kRoot, "KEY", kRoots[session_.root]);
    ui.value(bar[4], kScale, "SCALE", kScales[session_.scale]);
    ui.value(bar[5], kTone, "TONE", tone < 0 || melody_ < 0 ? "-" : knob_text(lead, tone,
                 song.tracks[static_cast<std::size_t>(melody_)].knobs[static_cast<std::size_t>(tone)]));

    const std::vector<Area> arp = row(middle + kBar + 4.0f, {3.0f, 2.0f, 2.0f, 1.6f});
    ui.value(arp[0], kArp, "ARPEGGIATOR", Arpeggiator::mode_name(session_.arp.mode));
    ui.value(arp[1], kArpRate, "RATE", Arpeggiator::rate_name(session_.arp.rate));
    ui.value(arp[2], kArpOctaves, "OCTAVES", std::to_string(session_.arp.octaves));
    ui.button(arp[3], kLatch, "LATCH", session_.arp.latch);
    const float keys_top = middle + 2.0f * kBar + 10.0f;
    const Area keys{area.x, keys_top, area.width, area.y + area.height - keys_top};
    const auto held = [&](int key) {
        return std::any_of(fingers_.begin(), fingers_.end(), [key](const auto& each) { return each.second.key == key; });
    };
    const Color color = track_color(std::max(melody_, 0));
    if (in_scale_) {
        constexpr int kRowPads = kPads / 2;
        const float each = keys.width / kRowPads;
        const float height = keys.height / 2.0f;
        const int octave = [&] { // notes in one
            int count = 1;
            while (scale_note(session_.scale, count) < 12) {
                ++count;
            }
            return count;
        }();
        for (int key = 0; key < kPads; ++key) {
            const Area pad{keys.x + static_cast<float>(key % kRowPads) * each,
                           keys.y + (key < kRowPads ? height : 0.0f), each - 3.0f, height - 3.0f};
            const bool on = held(key);
            const bool home = key % octave == 0;
            ui.canvas.box(pad, 5.0f, {on ? kWhite : with_opacity(color, home ? 0.75f : 0.32f),
                                      with_opacity(color, on ? 1.0f : 0.12f), true});
            ui.label({pad.x, pad.y + pad.height - 15.0f, pad.width, 12.0f}, Font::kTiny, note_name(note_of(key)),
                     on ? kBlack : ui.theme.text);
            ui.place(pad, kKeySpot + key, 5.0f);
        }
        return;
    }
    constexpr int kWhites = 15;
    const float each = keys.width / kWhites;
    int white = 0;
    for (int key = 0; key < kPiano; ++key) {
        if (is_black(key)) {
            continue;
        }
        const Area place{keys.x + static_cast<float>(white++) * each, keys.y, each - 1.5f, keys.height};
        ui.canvas.box(place, 3.0f, held(key) ? color : Color{232, 232, 240});
        if (key % 12 == 0) {
            ui.label({place.x, place.y + place.height - 14.0f, place.width, 12.0f}, Font::kTiny,
                     note_name(note_of(key)), {90, 90, 100});
        }
        ui.place(place, kKeySpot + key, 3.0f);
    }
    white = 0;
    for (int key = 0; key < kPiano; ++key) { // on top of the others
        if (!is_black(key)) {
            ++white;
            continue;
        }
        const Area place{keys.x + (static_cast<float>(white) - 0.32f) * each, keys.y, each * 0.62f,
                         keys.height * 0.58f};
        ui.canvas.box(place, 3.0f, held(key) ? color : Color{22, 20, 30});
        ui.canvas.frame(place, 3.0f, 1.0f, with_opacity(kWhite, 0.25f));
        ui.place(place, kKeySpot + key, 3.0f);
    }
}

} // namespace chipisizer
