#include "app/sound_page.hpp"

#include "platform/sound_names.hpp"

#include <algorithm>

namespace chipisizer {

using namespace recca;
using recca::platform::with_opacity;

namespace {

enum Spot {
    kRackOn = 10, kPreset, kWhere, kReset,
    kSid = 20, kStereo, kDendy, kTriangle, kNoiseSoft, kPops, kBeat, kAllOn,
    kBass = 40, kRoom,
    kOutputSpot = 100, // + output
    kKnobSpot = 200,   // + knob
    kMuteSpot = 300,   // + channel
};
constexpr int kChannelsShown = 8;
constexpr Color kBlack{0, 0, 0};

SettingRow row_of(int id) {
    switch (id) {
    case kStereo: return SettingRow::kStereo;
    case kDendy: return SettingRow::kDendy;
    case kTriangle: return SettingRow::kSmoothTriangle;
    case kNoiseSoft: return SettingRow::kSoftNoise;
    case kPops: return SettingRow::kNoPops;
    case kBass: return SettingRow::kBass;
    case kRoom: return SettingRow::kRoom;
    default: return SettingRow::kBeatSound;
    }
}

} // namespace

int SoundPage::first_focus() const { return kOutputSpot; }

int SoundPage::preset() const {
    const auto& all = rack_presets();
    const auto found = std::find_if(all.begin(), all.end(), [&](const RackPreset& each) { return each.knobs == settings_.rack.knobs; });
    return found == all.end() ? -1 : static_cast<int>(found - all.begin());
}

bool SoundPage::is_value(int id) const {
    return id == kPreset || (id >= kSid && id <= kBeat) || id == kBass || id == kRoom || (id >= kKnobSpot && id < kKnobSpot + static_cast<int>(kRackKnobs));
}

float SoundPage::distance(int id) const { return id >= kKnobSpot ? 6.0f : 16.0f; }

void SoundPage::act(int id, Act act) {
    if (id >= kMuteSpot && id < kMuteSpot + kChannelsShown) {
        const unsigned bit = 1u << static_cast<unsigned>(id - kMuteSpot);
        const unsigned others = (1u << static_cast<unsigned>(kChannelsShown)) - 1u - bit;
        unsigned& muted = settings_.channels.muted;
        muted = act == Act::kUse ? muted ^ bit : muted == others ? 0u : others; // X: this one alone
        return;
    }
    if (id >= kKnobSpot && id < kKnobSpot + static_cast<int>(kRackKnobs)) { // back to where it does nothing
        settings_.rack.knobs[static_cast<std::size_t>(id - kKnobSpot)] = RackOptions{}.knobs[static_cast<std::size_t>(id - kKnobSpot)];
        return;
    }
    if (id >= kOutputSpot && id < kOutputSpot + static_cast<int>(OutputStage::kCount)) {
        settings_.stage.output = static_cast<OutputStage>(id - kOutputSpot);
        return;
    }
    switch (id) {
    case kRackOn: settings_.rack.on = !settings_.rack.on; break;
    case kWhere: settings_.rack.everything = !settings_.rack.everything; break;
    case kReset: settings_.rack.knobs = RackOptions{}.knobs; break;
    case kAllOn: settings_.channels.muted = 0u; break;
    default: break;
    }
}

void SoundPage::change(int id, int amount) {
    const int one = amount > 0 ? 1 : -1;
    if (id >= kKnobSpot && id < kKnobSpot + static_cast<int>(kRackKnobs)) {
        int& knob = settings_.rack.knobs[static_cast<std::size_t>(id - kKnobSpot)];
        knob = std::clamp(knob + (amount > 9 || amount < -9 ? 3 * one : amount), 0, kRackMost);
        settings_.rack.on = true;
    } else if (id == kPreset) {
        const auto& all = rack_presets();
        const int count = static_cast<int>(all.size());
        const int now = preset();
        settings_.rack.knobs = all[static_cast<std::size_t>(now < 0 ? 0 : (now + one + count) % count)].knobs;
        settings_.rack.on = true;
    } else if (id == kSid) {
        settings_.channels.sid_model = (settings_.channels.sid_model + one + 3) % 3;
    } else if ((id > kSid && id <= kBeat) || id == kBass || id == kRoom) {
        change_setting(settings_, row_of(id), one);
    }
}

std::string SoundPage::help(int id) const {
    if (id >= kMuteSpot && id < kMuteSpot + kChannelsShown) {
        return "A: THIS CHANNEL ON OR OFF   X: THIS ONE ALONE. FOR NSF, SID, GBS, SPC, AY AND SO ON";
    }
    if (id >= kKnobSpot && id < kKnobSpot + static_cast<int>(kRackKnobs)) {
        return rack_knob_about(static_cast<RackKnob>(id - kKnobSpot));
    }
    if (id >= kOutputSpot && id < kOutputSpot + static_cast<int>(OutputStage::kCount)) {
        return output_about(static_cast<OutputStage>(id - kOutputSpot));
    }
    switch (id) {
    case kRackOn: return "ALL EFFECTS OF THE RACK ON OR OFF";
    case kPreset: return "A START. TURN THE KNOBS FROM THERE";
    case kWhere: return "THE PLAYER ALONE, OR THE SYNTHS, REBIRTH AND THE TOYS, TOO";
    case kReset: return "ALL KNOBS TO WHERE THEY DO NOTHING";
    case kSid: return "THE C64'S OLD CHIP IS WARM AND DIRTY, THE NEW ONE CLEAN";
    case kStereo: case kDendy: case kTriangle: case kNoiseSoft: case kPops: case kBeat: case kBass: case kRoom: return setting_help(row_of(id));
    default: return "";
    }
}

void SoundPage::draw(Ui& ui, const Area& area) {
    constexpr float kBar = 20.0f;
    constexpr float kHead = 15.0f;
    const auto head = [&](float x, float y, const std::string& text) { (void)ui.canvas.text(x + 3.0f, y + kHead / 2.0f, Font::kSmall, text, ui.theme.second); };

    // The machines
    float y = area.y;
    constexpr float kFirstHead = 24.0f;
    constexpr float kSmall = 122.0f;
    head(area.x, y + 2.0f, "AS IF IT CAME FROM");
    const float right = area.x + area.width;
    ui.value({right - 2.0f * kSmall - 4.0f, y, kSmall, kBar}, kBass, setting_label(SettingRow::kBass), setting_value(settings_, SettingRow::kBass));
    ui.value({right - kSmall, y, kSmall, kBar}, kRoom, setting_label(SettingRow::kRoom), setting_value(settings_, SettingRow::kRoom));
    y += kFirstHead;
    constexpr int kAcross = 6;
    constexpr int kCount = static_cast<int>(OutputStage::kCount);
    const float width = (area.width + 4.0f) / kAcross;
    for (int number = 0; number < kCount; ++number) {
        ui.button({area.x + static_cast<float>(number % kAcross) * width, y + static_cast<float>(number / kAcross) * (kBar + 3.0f), width - 4.0f, kBar},
                  kOutputSpot + number, platform::output_name(static_cast<OutputStage>(number)), static_cast<int>(settings_.stage.output) == number, track_color(number));
    }
    y += static_cast<float>((kCount + kAcross - 1) / kAcross) * (kBar + 3.0f) + 3.0f;

    // The rack
    const float knobs = 88.0f;
    ui.canvas.box({area.x, y, area.width, kBar + knobs + 12.0f}, 7.0f, {with_opacity(ui.theme.main, settings_.rack.on ? 0.3f : 0.1f), with_opacity(kBlack, 0.3f)});
    const float inside = area.x + 5.0f;
    const float wide = area.width - 10.0f;
    const int now = preset();
    ui.button({inside, y + 4.0f, 90.0f, kBar}, kRackOn, settings_.rack.on ? "RACK IS ON" : "RACK IS OFF", settings_.rack.on);
    ui.value({inside + 94.0f, y + 4.0f, 200.0f, kBar}, kPreset, "SOUND", now < 0 ? "YOUR OWN" : rack_presets()[static_cast<std::size_t>(now)].name);
    ui.button({inside + 298.0f, y + 4.0f, 150.0f, kBar}, kWhere, settings_.rack.everything ? "FOR EVERYTHING" : "FOR THE PLAYER", settings_.rack.everything);
    ui.button({inside + 452.0f, y + 4.0f, wide - 452.0f, kBar}, kReset, "RESET", false);
    const float each = wide / static_cast<float>(kRackKnobs / 2u);
    for (std::size_t number = 0; number < kRackKnobs; ++number) {
        const auto knob = static_cast<RackKnob>(number);
        const int value = settings_.rack.knobs[number];
        std::string text = std::to_string(5 * value);
        if (knob == RackKnob::kSpeed) {
            text = std::to_string(static_cast<int>(100.0 * rack_speed({settings_.rack.knobs, true, false}) + 0.5)) + "%";
        } else if (rack_knob_centered(knob)) {
            text = (value > 10 ? "+" : "") + std::to_string(value - 10);
        }
        ui.knob({inside + static_cast<float>(number % 6u) * each, y + kBar + 9.0f + static_cast<float>(number / 6u) * (knobs / 2.0f), each - 3.0f, knobs / 2.0f - 3.0f},
                kKnobSpot + static_cast<int>(number), rack_knob_name(knob), text, static_cast<float>(value) / kRackMost, track_color(static_cast<int>(number)));
    }
    y += kBar + knobs + 15.0f;

    // The chips
    head(area.x, y, "THE CHIPS THEMSELVES");
    y += kHead;
    constexpr const char* kModels[] = {"AS IN THE FILE", "6581, OLD", "8580, NEW"};
    const auto short_value = [&](int id) { return setting_value(settings_, row_of(id)); };
    const float four = (area.width + 4.0f) / 4.0f;
    const auto place = [&](int number) { return Area{area.x + static_cast<float>(number % 4) * four, y + static_cast<float>(number / 4) * (kBar + 3.0f), four - 4.0f, kBar}; };
    ui.value(place(0), kSid, "SID", kModels[settings_.channels.sid_model]);
    ui.value(place(1), kStereo, "STEREO", short_value(kStereo));
    ui.value(place(2), kDendy, "DENDY PULSES", short_value(kDendy));
    ui.value(place(3), kBeat, "BYTEBEAT", short_value(kBeat));
    ui.value(place(4), kTriangle, "SMOOTH TRIANGLE", short_value(kTriangle));
    ui.value(place(5), kNoiseSoft, "SOFT NOISE", short_value(kNoiseSoft));
    ui.value(place(6), kPops, "NO POPS", short_value(kPops));
    const Area channels = place(7);
    const float small = channels.width / static_cast<float>(kChannelsShown);
    for (int number = 0; number < kChannelsShown; ++number) {
        ui.button({channels.x + static_cast<float>(number) * small, channels.y, small - 2.0f, kBar}, kMuteSpot + number, std::to_string(number + 1),
                  (settings_.channels.muted >> number & 1u) == 0u, track_color(number));
    }
}

} // namespace chipisizer
