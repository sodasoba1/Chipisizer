#include "app/fm_page.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <vector>

namespace chipisizer {

using namespace synth;
using recca::platform::mix;
using recca::platform::with_opacity;

namespace {

enum Spot {
    kSound = 10, kName, kSave, kRandom, kMutate, kPlain, kUndo, kPut, kAlgorithmValue, kFeedbackValue, kArp, kArpRate,
    kOctave, kEnvelope,
    kOperatorSpot = 30, // + 0..6
    kBoxSpot = 40,      // + operator in the picture
    kKeySpot = 100,     // + key
    kValueSpot = 200,   // + place in the patch
};
constexpr int kKeys = 25;
constexpr Color kWhite{255, 255, 255};
constexpr Color kBlack{0, 0, 0};

// What the knobs show for one operator: all but the envelope's eight numbers come second.
constexpr int kOperatorKnobs[] = {kOutput, kCoarse, kFine, kDetune, kFixed, kVelocity, kRateScale, kAmpMod,
                                  kBreakPoint, kLeftDepth, kRightDepth, kLeftCurve, kRightCurve};
struct Shared {
    int place;
    const char* name;
};
constexpr Shared kSharedKnobs[] = {
    {kLfoSpeed, "LFO SPEED"}, {kLfoDelay, "LFO DELAY"}, {kLfoPitch, "TO PITCH"}, {kLfoAmp, "TO LEVEL"},
    {kLfoWave, "LFO WAVE"}, {kPitchSense, "PITCH SENSE"}, {kLfoSync, "LFO SYNC"}, {kKeySync, "KEY SYNC"},
    {kPitchRate1, "PITCH RATE 1"}, {kPitchRate2, "RATE 2"}, {kPitchRate3, "RATE 3"}, {kPitchRate4, "RATE 4"},
    {kPitchLevel1, "PITCH LEV 1"}, {kPitchLevel2, "LEVEL 2"}, {kPitchLevel3, "LEVEL 3"}, {kPitchLevel4, "LEVEL 4"},
    {kTranspose, "TRANSPOSE"},
};

std::string value_text(const FmPatch& patch, int place) {
    const int value = patch.values[static_cast<std::size_t>(place)];
    constexpr const char* kWaves[] = {"TRIANGLE", "SAW DOWN", "SAW UP", "SQUARE", "SINE", "RANDOM"};
    constexpr const char* kCurves[] = {"-LINE", "-BEND", "+BEND", "+LINE"};
    if (place >= kPitchRate1) {
        return place == kLfoWave ? kWaves[std::min(value, 5)] : place == kLfoSync || place == kKeySync ? (value != 0 ? "ON" : "OFF")
            : place == kTranspose ? (value >= 24 ? "+" : "") + std::to_string(value - 24)
            : place >= kPitchLevel1 && place <= kPitchLevel4 ? (value >= 50 ? "+" : "") + std::to_string(value - 50)
            : std::to_string(value);
    }
    const int number = kFmOperators - place / kOperatorValues;
    switch (place % kOperatorValues) {
    case kFixed: return value != 0 ? "FIXED" : "RATIO";
    case kDetune: return (value > 7 ? "+" : "") + std::to_string(value - 7);
    case kBreakPoint: return note_name(value + 21);
    case kLeftCurve: case kRightCurve: return kCurves[std::min(value, 3)];
    case kCoarse: case kFine: {
        const int coarse = patch.get(number, kCoarse);
        const int fine = patch.get(number, kFine);
        if (patch.get(number, kFixed) != 0) {
            return std::to_string(static_cast<int>(std::lround(std::pow(10.0, coarse % 4 + fine / 100.0)))) + " HZ";
        }
        const int hundredths = static_cast<int>(std::lround((coarse == 0 ? 50.0 : 100.0 * coarse) * (1.0 + fine / 100.0)));
        return "X " + std::to_string(hundredths / 100) + "." + (hundredths % 100 < 10 ? "0" : "") + std::to_string(hundredths % 100);
    }
    default: return std::to_string(value);
    }
}

} // namespace

bool FmPage::ready() const {
    return session_.studio.song().tracks[static_cast<std::size_t>(session_.track)].machine == Machine::kFm1;
}

void FmPage::open() {
    if (session_.solo || ready()) {
        return;
    }
    const auto& tracks = session_.song().tracks;
    for (int number = 0; number < kTracks; ++number) {
        if (tracks[static_cast<std::size_t>(number)].machine == Machine::kFm1) {
            session_.track = number;
            return;
        }
    }
}

int FmPage::first_focus() const { return kSound; }

bool FmPage::is_value(int id) const {
    return id == kSound || id == kAlgorithmValue || id == kFeedbackValue || id == kArp || id == kArpRate || id == kOctave
        || id >= kValueSpot;
}

float FmPage::distance(int id) const {
    return id >= kValueSpot && fm_most(id - kValueSpot) > 31 ? 1.6f : id == kAlgorithmValue || id >= kValueSpot ? 6.0f : 16.0f;
}

void FmPage::press(std::int64_t finger, int key, bool accent) {
    const int note = 12 * (octave_ + 1) + key;
    const auto held = keys_.find(finger);
    const int before = held == keys_.end() ? -1 : held->second;
    keys_[finger] = note;
    session_.key(session_.track, note, accent);
    if (before >= 0) {
        session_.key_up(session_.track, before);
    }
}

// The envelope's points can be drawn: across is how long, up is how loud.
void FmPage::shape(Point at) {
    const int number = std::max(operator_, 1);
    const float x = std::clamp(at.x, 0.0f, 0.999f) * 4.0f;
    const int level = static_cast<int>(std::lround((1.0f - std::clamp(at.y, 0.0f, 1.0f)) * 99.0f));
    const float inside = std::clamp(x - static_cast<float>(point_), 0.0f, 1.0f);
    patch().set(number, kRate1 + point_, static_cast<int>(std::lround((1.0f - inside) * 99.0f)));
    patch().set(number, kLevel1 + point_, level);
}

bool FmPage::down(std::int64_t finger, int id, Point at) {
    if (!ready()) {
        return false;
    }
    if (id >= kKeySpot && id < kKeySpot + kKeys) {
        press(finger, id - kKeySpot, at.y > 0.75f);
        return true;
    }
    if (id == kEnvelope && finger >= 0 && operator_ > 0) {
        session_.remember();
        shaper_ = finger;
        point_ = std::clamp(static_cast<int>(at.x * 4.0f), 0, 3);
        shape(at);
        return true;
    }
    return false;
}

void FmPage::drag(std::int64_t finger, int id, Point at) {
    if (finger == shaper_) {
        shape(at);
    } else if (keys_.count(finger) != 0u && id >= kKeySpot && id < kKeySpot + kKeys
               && keys_[finger] != 12 * (octave_ + 1) + id - kKeySpot) {
        press(finger, id - kKeySpot, false);
    }
}

void FmPage::up(std::int64_t finger) {
    shaper_ = finger == shaper_ ? -1 : shaper_;
    if (const auto held = keys_.find(finger); held != keys_.end()) {
        const int note = held->second;
        keys_.erase(held);
        session_.key_up(session_.track, note);
    }
}

bool FmPage::play_key(SDL_Keycode key, bool pressed) {
    const std::string keys = "zsxdcvgbhnjmq2w3er5t6y7ui";
    const std::size_t place = key > 32 && key < 128 ? keys.find(static_cast<char>(key)) : std::string::npos;
    if (place == std::string::npos || !ready()) {
        return false;
    }
    if (!pressed) {
        up(1000 + key);
    } else if (keys_.count(1000 + key) == 0u) {
        press(1000 + key, static_cast<int>(place), false);
    }
    return true;
}

void FmPage::act(int id, Act act) {
    Session& now = session_;
    if (id == kPut) {
        now.remember();
        now.keys_off(now.track);
        const bool drums = is_drums(now.current().machine);
        now.current().set_machine(Machine::kFm1);
        now.current().patterns = drums ? decltype(now.current().patterns){} : now.current().patterns;
        return;
    }
    if (!ready()) {
        return;
    }
    if (id >= kOperatorSpot && id <= kOperatorSpot + kFmOperators) {
        operator_ = id - kOperatorSpot;
        return;
    }
    if (id > kBoxSpot && id <= kBoxSpot + kFmOperators) {
        operator_ = id - kBoxSpot;
        return;
    }
    if (id >= kValueSpot && act != Act::kUse) { // as in a plain patch
        patch().values[static_cast<std::size_t>(id - kValueSpot)] = FmPatch().values[static_cast<std::size_t>(id - kValueSpot)];
        return;
    }
    if (id >= kKeySpot && id < kKeySpot + kKeys) {
        now.tap(now.track, 12 * (octave_ + 1) + id - kKeySpot, act == Act::kThird, 3.0f);
        return;
    }
    const auto hear = [&] {
        if (!now.studio.playing()) {
            now.tap(now.track, 60, false, 4.0f);
        }
    };
    switch (id) {
    case kSave:
    case kName:
        if (now.ask) {
            now.ask(patch().name(), [&now](const std::string& text) { now.save_sound_as(text); });
        }
        break;
    case kRandom:
        now.remember();
        patch() = fm_random(now.chance());
        hear();
        break;
    case kMutate:
        now.remember();
        patch() = fm_mutate(patch(), now.chance());
        hear();
        break;
    case kPlain:
        now.remember();
        patch() = FmPatch();
        hear();
        break;
    case kUndo: now.undo(); break;
    default: break;
    }
}

void FmPage::change(int id, int amount) {
    Session& now = session_;
    const int one = amount > 0 ? 1 : -1;
    if (id == kArp) {
        constexpr int kCount = static_cast<int>(Arpeggiator::Mode::kCount);
        now.arp.mode = static_cast<Arpeggiator::Mode>((static_cast<int>(now.arp.mode) + one + kCount) % kCount);
        now.keys_off(now.track);
        return;
    }
    if (id == kArpRate) {
        now.arp.rate = std::clamp(now.arp.rate + one, 0, Arpeggiator::kRates - 1);
        return;
    }
    if (id == kOctave) {
        octave_ = std::clamp(octave_ + one, 0, 7);
        return;
    }
    if (!ready()) {
        return;
    }
    const auto turn = [&](int place, int by) {
        std::uint8_t& value = patch().values[static_cast<std::size_t>(place)];
        value = static_cast<std::uint8_t>(std::clamp(value + by, 0, fm_most(place)));
    };
    if (id == kSound) {
        if (!now.bank.empty()) { // a file that was opened comes first
            const auto found = std::find(now.bank.begin(), now.bank.end(), patch());
            const int count = static_cast<int>(now.bank.size());
            const int at = found == now.bank.end() ? (one > 0 ? -1 : 0) : static_cast<int>(found - now.bank.begin());
            patch() = now.bank[static_cast<std::size_t>((at + one + count) % count)];
        } else {
            const int at = find_preset(now.current());
            apply_preset(now.current(), ((at < 0 && one < 0 ? 0 : at) + one + kFmFactory) % kFmFactory);
        }
        if (!now.studio.playing()) {
            now.tap(now.track, 60, false, 4.0f);
        }
    } else if (id == kAlgorithmValue) {
        turn(kAlgorithm, one);
    } else if (id == kFeedbackValue) {
        turn(kFmFeedback, one);
    } else if (id >= kValueSpot && id < kValueSpot + kFmValues) {
        turn(id - kValueSpot, fm_most(id - kValueSpot) > 31 ? amount : one);
    }
}

std::string FmPage::help(int id) const {
    switch (id) {
    case kEnvelope: return "DRAW IT WITH A FINGER: FOUR POINTS, UP IS LOUDER";
    case kMutate: return "A LITTLE DIFFERENT EACH TIME";
    case kSound: return session_.bank.empty() ? "128 SOUNDS. OPEN A .SYX ON THE FILES PAGE FOR MORE" : session_.bank_name;
    case kPlain: return "ONE SINE, TO BUILD UP FROM";
    default: return id >= kBoxSpot && id < kKeySpot ? "THE LOWEST ROW IS HEARD, THE OTHERS CHANGE IT" : "";
    }
}

void FmPage::draw_algorithm(Ui& ui, const Area& area) {
    const FmAlgorithm& algorithm = fm_algorithm(patch().values[kAlgorithm]);
    ui.canvas.box(area, 5.0f, with_opacity(kBlack, 0.4f));
    // How far each is from the ones that are heard, and in which column
    std::array<int, kFmOperators> depth{};
    std::array<float, kFmOperators> column{};
    std::array<int, kFmOperators> user{};
    user.fill(-1);
    for (int each = 0; each < kFmOperators; ++each) {
        for (int from = each + 1; from < kFmOperators; ++from) {
            if ((algorithm.from[static_cast<std::size_t>(each)] >> from & 1) != 0) {
                depth[static_cast<std::size_t>(from)] = std::max(depth[static_cast<std::size_t>(from)], depth[static_cast<std::size_t>(each)] + 1);
                if (user[static_cast<std::size_t>(from)] < 0) {
                    user[static_cast<std::size_t>(from)] = each;
                }
            }
        }
    }
    // Columns from the top: those with nothing above get the next one, the rest stands under them.
    float free = 0.0f;
    std::array<bool, kFmOperators> placed{};
    const std::function<float(int)> place_one = [&](int each) -> float {
        const auto index = static_cast<std::size_t>(each);
        if (placed[index]) {
            return column[index];
        }
        placed[index] = true;
        float sum = 0.0f;
        int count = 0;
        for (int from = each + 1; from < kFmOperators; ++from) {
            if (user[static_cast<std::size_t>(from)] == each) {
                sum += place_one(from);
                ++count;
            }
        }
        column[index] = count > 0 ? sum / static_cast<float>(count) : free;
        free += count > 0 ? 0.0f : 1.0f;
        return column[index];
    };
    for (int each = 0; each < kFmOperators; ++each) {
        if ((algorithm.heard >> each & 1) != 0) {
            (void)place_one(each);
        }
    }
    constexpr float kBox = 21.0f;
    const float across = std::min((area.width - 16.0f) / std::max(free, 1.0f), 34.0f);
    const float left = area.x + (area.width - across * free) / 2.0f + across / 2.0f;
    const int deepest = *std::max_element(depth.begin(), depth.end());
    const float down = std::min((area.height - 18.0f) / static_cast<float>(deepest + 1), 32.0f);
    const float bottom = area.y + area.height - 10.0f - kBox / 2.0f;
    const auto middle = [&](int each) {
        const auto index = static_cast<std::size_t>(each);
        return Point{left + column[index] * across, bottom - static_cast<float>(depth[index]) * down};
    };
    for (int each = 0; each < kFmOperators; ++each) {
        const Point to = middle(each);
        for (int from = 0; from < kFmOperators; ++from) {
            if ((algorithm.from[static_cast<std::size_t>(each)] >> from & 1) != 0) {
                ui.canvas.line(middle(from), to, 1.6f, with_opacity(ui.theme.text, 0.6f));
            }
        }
        if ((algorithm.heard >> each & 1) != 0) {
            ui.canvas.line(to, {to.x, area.y + area.height - 5.0f}, 1.6f, ui.theme.second);
        }
    }
    ui.canvas.line({area.x + 8.0f, area.y + area.height - 5.0f}, {area.x + area.width - 8.0f, area.y + area.height - 5.0f}, 1.6f,
                   ui.theme.second);
    const Point loop = middle(algorithm.loop_to);
    const Point loop_end = middle(algorithm.loop_from);
    const float side = loop.x + kBox / 2.0f + 4.0f;
    const Color loop_color = with_opacity(ui.theme.main, 0.35f + 0.09f * static_cast<float>(patch().values[kFmFeedback]));
    ui.canvas.line({loop.x, loop.y - kBox / 2.0f - 3.0f}, {side, loop.y - kBox / 2.0f - 3.0f}, 1.6f, loop_color);
    ui.canvas.line({side, loop.y - kBox / 2.0f - 3.0f}, {side, loop_end.y + kBox / 2.0f + 2.0f}, 1.6f, loop_color);
    ui.canvas.line({side, loop_end.y + kBox / 2.0f + 2.0f}, {loop_end.x, loop_end.y + kBox / 2.0f + 2.0f}, 1.6f, loop_color);
    for (int each = 0; each < kFmOperators; ++each) {
        if ((algorithm.heard >> each & 1) == 0 && user[static_cast<std::size_t>(each)] < 0) {
            continue; // the chips have only four
        }
        const Point at = middle(each);
        const Area box{at.x - kBox / 2.0f, at.y - kBox / 2.0f, kBox, kBox};
        const Color color = track_color(each);
        const float loud = static_cast<float>(patch().get(each + 1, kOutput)) / 99.0f;
        ui.canvas.box(box, 4.0f, mix(kBlack, color, 0.2f + 0.7f * loud));
        if (operator_ == each + 1) {
            ui.canvas.frame(box, 4.0f, 1.6f, kWhite);
        }
        ui.label(box, Font::kSmall, std::to_string(each + 1), kWhite);
        ui.place(box, kBoxSpot + each + 1);
    }
}

void FmPage::draw_envelope(Ui& ui, const Area& area) {
    ui.canvas.box(area, 5.0f, with_opacity(kBlack, 0.4f));
    const int number = operator_;
    const Color color = track_color(number - 1);
    const float quarter = area.width / 4.0f;
    const auto height = [&](int level) { return area.y + 4.0f + (area.height - 8.0f) * (1.0f - static_cast<float>(level) / 99.0f); };
    Point last{area.x, height(patch().get(number, kLevel4))};
    for (int i = 0; i < 4; ++i) {
        const float left = area.x + quarter * static_cast<float>(i);
        const float x = left + quarter * (1.0f - static_cast<float>(patch().get(number, kRate1 + i)) / 99.0f);
        const Point at{std::max(x, last.x + 0.5f), height(patch().get(number, kLevel1 + i))};
        ui.canvas.box({left, area.y, 0.6f, area.height}, 0.0f, with_opacity(ui.theme.dim, 0.25f));
        ui.canvas.line(last, at, 2.0f, color);
        const Point rest{left + quarter, at.y};
        ui.canvas.line(at, rest, 1.0f, with_opacity(color, 0.5f));
        ui.canvas.box({at.x - 3.0f, at.y - 3.0f, 6.0f, 6.0f}, 3.0f, kWhite);
        (void)ui.canvas.text(left + 4.0f, area.y + 7.0f, Font::kTiny, i == 3 ? "KEY UP" : std::to_string(i + 1), ui.theme.dim);
        last = rest;
    }
    ui.place(area, kEnvelope, 5.0f);
}

void FmPage::draw(Ui& ui, const Area& area) {
    constexpr float kBar = 19.0f;
    if (!ready()) {
        ui.label({area.x, area.y + 70.0f, area.width, 24.0f}, Font::kLarge,
                 session_.solo ? std::string("THE SYNTH IS THE ") + machine_name(session_.current().machine) + " NOW" : "THIS TRACK HAS NO FM-1", ui.theme.text);
        ui.label({area.x, area.y + 96.0f, area.width, 18.0f}, Font::kSmall,
                 "SIX SINES, 32 ALGORITHMS, 128 SOUNDS, AND ANY SYSEX BANK FROM 1983 ON", ui.theme.dim);
        ui.button({area.x + area.width * 0.3f, area.y + 128.0f, area.width * 0.4f, 30.0f}, kPut,
                  session_.solo ? "PLAY THE FM-1" : "PUT ONE ON TRACK " + std::to_string(session_.track + 1), true);
        return;
    }
    const FmPatch& now = patch();
    const auto row = [&](float top, float left, float width, const std::vector<float>& parts) {
        std::vector<Area> places;
        float sum = 0.0f;
        for (const float part : parts) {
            sum += part;
        }
        const float unit = (width - 4.0f * static_cast<float>(parts.size() - 1u)) / sum;
        float x = left;
        for (const float part : parts) {
            places.push_back({x, top, unit * part, kBar});
            x += unit * part + 4.0f;
        }
        return places;
    };
    const int preset = find_preset(session_.current());
    const std::vector<Area> top = row(area.y, area.x, area.width, {3.6f, 2.0f, 1.8f, 1.3f, 1.7f, 1.7f, 1.3f, 1.3f});
    ui.value(top[0], kSound, preset < 0 ? "SOUND" : "SOUND " + std::to_string(preset + 1), now.name());
    ui.value(top[1], kAlgorithmValue, "ALGORITHM", std::to_string(now.values[kAlgorithm] + 1));
    ui.value(top[2], kFeedbackValue, "FEEDBACK", std::to_string(now.values[kFmFeedback]));
    ui.button(top[3], kPlain, "PLAIN", false);
    ui.button(top[4], kRandom, "RANDOM", true, ui.theme.main);
    ui.button(top[5], kMutate, "MUTATE", true, ui.theme.main);
    ui.button(top[6], kUndo, "UNDO", false);
    ui.button(top[7], kSave, "SAVE", false);

    constexpr float kKeysHeight = 52.0f;
    const float under = area.y + kBar + 5.0f;
    const float bottom = area.y + area.height - kKeysHeight - kBar - 9.0f;
    constexpr float kPicture = 176.0f;
    draw_algorithm(ui, {area.x, under, kPicture, bottom - under});

    const float left = area.x + kPicture + 7.0f;
    const float width = area.x + area.width - left;
    const std::vector<Area> tabs = row(under, left, width, {1, 1, 1, 1, 1, 1, 1.7f});
    for (int number = 1; number <= kFmOperators; ++number) {
        const Area& place = tabs[static_cast<std::size_t>(number - 1)];
        ui.button(place, kOperatorSpot + number, std::to_string(number), operator_ == number, track_color(number - 1));
        ui.canvas.box({place.x + 2.0f, place.y + place.height - 3.0f,
                       (place.width - 4.0f) * static_cast<float>(now.get(number, kOutput)) / 99.0f, 2.0f}, 1.0f, track_color(number - 1));
    }
    ui.button(tabs[6], kOperatorSpot, "LFO + PITCH", operator_ == 0);
    const float knobs_top = under + kBar + 4.0f;
    const auto knob = [&](const Area& place, int at, const std::string& name) {
        const int value = now.values[static_cast<std::size_t>(at)];
        ui.knob(place, kValueSpot + at, name, value_text(now, at),
                static_cast<float>(value) / static_cast<float>(fm_most(at)), operator_ == 0 ? ui.theme.second : track_color(operator_ - 1));
    };
    if (operator_ == 0) {
        constexpr int kAcross = 5;
        constexpr int kCount = static_cast<int>(sizeof(kSharedKnobs) / sizeof(kSharedKnobs[0]));
        const float each = width / kAcross;
        const float height = (bottom - knobs_top) / static_cast<float>((kCount + kAcross - 1) / kAcross);
        for (int i = 0; i < kCount; ++i) {
            knob({left + static_cast<float>(i % kAcross) * each, knobs_top + static_cast<float>(i / kAcross) * height, each - 3.0f,
                  height - 3.0f}, kSharedKnobs[i].place, kSharedKnobs[i].name);
        }
    } else {
        const float shape_height = (bottom - knobs_top) * 0.36f;
        draw_envelope(ui, {left, knobs_top, width, shape_height});
        constexpr int kAcross = 7;
        constexpr int kCount = static_cast<int>(sizeof(kOperatorKnobs) / sizeof(kOperatorKnobs[0]));
        const float each = width / kAcross;
        const float from = knobs_top + shape_height + 4.0f;
        const float height = (bottom - from) / 3.0f;
        for (int i = 0; i < 8; ++i) { // the envelope in numbers
            const float eighth = width / 8.0f;
            knob({left + static_cast<float>(i) * eighth, from, eighth - 2.0f, height - 3.0f}, FmPatch::place(operator_, kRate1 + i),
                 fm_operator_value_name(kRate1 + i));
        }
        for (int i = 0; i < kCount; ++i) {
            knob({left + static_cast<float>(i % kAcross) * each, from + static_cast<float>(1 + i / kAcross) * height, each - 3.0f,
                  height - 3.0f}, FmPatch::place(operator_, kOperatorKnobs[i]), fm_operator_value_name(kOperatorKnobs[i]));
        }
    }

    const std::vector<Area> bar = row(bottom + 5.0f, area.x, area.width, {3, 2, 1.6f});
    ui.value(bar[0], kArp, "ARPEGGIATOR", Arpeggiator::mode_name(session_.arp.mode));
    ui.value(bar[1], kArpRate, "RATE", Arpeggiator::rate_name(session_.arp.rate));
    ui.value(bar[2], kOctave, "OCTAVE", std::to_string(octave_));
    const Area keys{area.x, area.y + area.height - kKeysHeight, area.width, kKeysHeight};
    ui.piano(keys, kKeySpot, [&](int key) {
        return std::any_of(keys_.begin(), keys_.end(), [&](const auto& one) { return one.second == 12 * (octave_ + 1) + key; });
    }, ui.theme.second);
}

} // namespace chipisizer
