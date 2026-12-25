#include "app/settings.hpp"

#include "audio/bytebeat.hpp"
#include "platform/sound_names.hpp"
#include "platform/theme.hpp"
#include "platform/ui_atlas.hpp"

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <sstream>

namespace chipisizer {
namespace {

using recca::kStageMax;

constexpr int kFullVolume = 10;
constexpr int kMostFolders = 8;

// Calls visit(name, value, first, last) for every setting that is saved, and takes the
// number that it returns.
template <typename Visit>
void for_each_number(PlayerSettings& settings, Visit visit) {
    const auto number = [&](const char* name, int& value, int first, int last) {
        value = std::clamp(visit(name, value), first, last);
    };
    const auto choice = [&](const char* name, auto& value) {
        using Value = std::remove_reference_t<decltype(value)>;
        const int now = visit(name, static_cast<int>(value));
        if (now >= 0 && now < static_cast<int>(Value::kCount)) {
            value = static_cast<Value>(now);
        }
    };
    const auto flag = [&](const char* name, bool& value) { value = visit(name, value ? 1 : 0) != 0; };
    number("volume", settings.volume, 0, kFullVolume);
    number("colors", settings.colors, 0, platform::kThemeCount);
    number("own_main", settings.own_main, 0, platform::kUiColorCount - 1);
    number("own_second", settings.own_second, 0, platform::kUiColorCount - 1);
    number("own_back", settings.own_back, 0, platform::kBackColorCount - 1);
    number("own_fade", settings.own_fade, 0, platform::kBackColorCount - 1);
    number("letters", settings.face, 0, platform::kFaceCount - 1);
    choice("show", settings.jukebox.show);
    choice("order", settings.jukebox.order);
    choice("view", settings.jukebox.view);
    choice("stereo", settings.channels.stereo);
    choice("output", settings.stage.output);
    number("bass", settings.stage.bass, 0, kStageMax);
    number("room", settings.stage.room, 0, kStageMax);
    flag("smooth_triangle", settings.channels.smooth_triangle);
    flag("soft_noise", settings.channels.soft_noise);
    flag("no_pops", settings.channels.no_pops);
    flag("dendy_pulses", settings.channels.swapped_duty);
    number("folder", settings.folder, 0, kMostFolders);
    number("motion", settings.motion, 0, kMotionCount - 1);
    number("rumble", settings.rumble, 0, kRumbleCount - 1);
    flag("patching", settings.patching);
    number("player_size", settings.player_size, 0, 2);
    flag("time_left", settings.time_left);
    flag("player_pad", settings.player_pad);
    number("chip_seconds", settings.jukebox.chip_seconds, 0, 1000);
    flag("rack", settings.rack.on);
    flag("rack_all", settings.rack.everything);
    constexpr const char* kKnobNames[recca::kRackKnobs] = {"rack_speed", "rack_low", "rack_middle", "rack_high", "rack_tube", "rack_crush",
                                                           "rack_tape", "rack_chorus", "rack_width", "rack_echo", "rack_hall", "rack_punch"};
    for (std::size_t knob = 0; knob < recca::kRackKnobs; ++knob) {
        number(kKnobNames[knob], settings.rack.knobs[knob], 0, recca::kRackMost);
    }
    number("sid_model", settings.channels.sid_model, 0, 2);
    number("beat_sound", settings.channels.beat_sound, 0, static_cast<int>(recca::BeatSound::kCount) - 1);
}

template <typename Value>
Value step(Value value, int direction) {
    const int count = static_cast<int>(Value::kCount);
    return static_cast<Value>((static_cast<int>(value) + direction + count) % count);
}

const char* on_off(bool on) {
    return on ? "ON" : "OFF";
}

} // namespace

const char* setting_label(SettingRow row) {
    switch (row) {
    case SettingRow::kVolume: return "VOLUME";
    case SettingRow::kColors: return "COLORS";
    case SettingRow::kStereo: return "STEREO";
    case SettingRow::kOutput: return "SOUND OUTPUT";
    case SettingRow::kBass: return "BASS BOOST";
    case SettingRow::kRoom: return "ROOM";
    case SettingRow::kSmoothTriangle: return "SMOOTH TRIANGLE";
    case SettingRow::kSoftNoise: return "SOFT NOISE";
    case SettingRow::kNoPops: return "REMOVE POPS";
    case SettingRow::kDendy: return "DENDY PULSES";
    case SettingRow::kBeatSound: return "BYTEBEAT SOUND";
    case SettingRow::kChipTime: return "CHIP TUNES PLAY";
    case SettingRow::kFolder: return "MUSIC FOLDER";
    case SettingRow::kMotion: return "TILT AND SHAKE";
    case SettingRow::kRumble: return "RUMBLE";
    case SettingRow::kPatching: return "PATCHING";
    case SettingRow::kQuit: return "QUIT";
    case SettingRow::kCount: break;
    }
    return "";
}

const char* setting_help(SettingRow row) {
    switch (row) {
    case SettingRow::kColors: return "THE PAGE LOOK HAS ALL THEMES, YOUR OWN COLORS AND THE LETTERS";
    case SettingRow::kStereo: return "NSF: THE ORIGINAL IS MONO";
    case SettingRow::kOutput: return "THE FILTERS OF THE CONSOLE";
    case SettingRow::kBass: return "MORE BELOW 120 HZ";
    case SettingRow::kRoom: return "AN ECHO";
    case SettingRow::kSmoothTriangle: return "NSF: NO STEPS IN THE BASS";
    case SettingRow::kSoftNoise: return "NSF: LESS HISS";
    case SettingRow::kNoPops: return "NSF: NO CLICKS BETWEEN NOTES";
    case SettingRow::kDendy: return "NSF: 25% AND 50% PULSES SWAPPED, AS IN THE DENDY AND MANY CLONES";
    case SettingRow::kBeatSound: return "CLEAN: NO FALSE TONES. RAW: AS IN A BROWSER. SOFT: AS FROM A SMALL SPEAKER";
    case SettingRow::kChipTime: return "HOW LONG MUSIC WITHOUT AN END GOES ON BEFORE THE NEXT TRACK";
    case SettingRow::kFolder: return "FOR ANY OTHER FOLDER GO TO THE FILES PAGE";
    case SettingRow::kMotion: return "WHAT MOVING THE JOY-CON DOES. BALLS ALWAYS ROLL";
    case SettingRow::kPatching: return "ON: ALL SECTIONS PLAY TOGETHER IN TIME, AND THE CHAOS PAD BENDS THEM ALL";
    default: return "";
    }
}

std::string setting_value(const PlayerSettings& settings, SettingRow row) {
    switch (row) {
    case SettingRow::kVolume: return std::to_string(settings.volume * 10) + "%";
    case SettingRow::kColors: return settings.colors < platform::kThemeCount ? platform::kThemes[settings.colors].name : "YOUR OWN";
    case SettingRow::kStereo: return platform::stereo_name(settings.channels.stereo);
    case SettingRow::kOutput: return platform::output_name(settings.stage.output);
    case SettingRow::kBass: return platform::strength(settings.stage.bass);
    case SettingRow::kRoom: return platform::strength(settings.stage.room);
    case SettingRow::kSmoothTriangle: return on_off(settings.channels.smooth_triangle);
    case SettingRow::kSoftNoise: return on_off(settings.channels.soft_noise);
    case SettingRow::kNoPops: return on_off(settings.channels.no_pops);
    case SettingRow::kDendy: return on_off(settings.channels.swapped_duty);
    case SettingRow::kPatching: return on_off(settings.patching);
    case SettingRow::kBeatSound: return recca::beat_sound_name(static_cast<recca::BeatSound>(settings.channels.beat_sound));
    case SettingRow::kChipTime: {
        const int seconds = settings.jukebox.chip_seconds;
        return seconds == 0 ? "WITHOUT END" : std::to_string(seconds / 60) + ":" + (seconds % 60 < 10 ? "0" : "") + std::to_string(seconds % 60);
    }
    case SettingRow::kMotion: {
        constexpr const char* kNames[kMotionCount] = {"OFF", "BENDS THE PITCH", "TURNS THE TONE", "CHAOS PAD", "SHAKER"};
        return kNames[settings.motion];
    }
    case SettingRow::kRumble: {
        constexpr const char* kNames[kRumbleCount] = {"OFF", "KICK DRUM", "EVERY BEAT"};
        return kNames[settings.rumble];
    }
    default: return "";
    }
}

void change_setting(PlayerSettings& settings, SettingRow row, int direction) {
    switch (row) {
    case SettingRow::kVolume:
        settings.volume = std::clamp(settings.volume + direction, 0, kFullVolume);
        break;
    case SettingRow::kColors:
        settings.colors =
            (settings.colors + direction + platform::kThemeCount + 1) % (platform::kThemeCount + 1);
        break;
    case SettingRow::kStereo:
        settings.channels.stereo = step(settings.channels.stereo, direction);
        break;
    case SettingRow::kOutput:
        settings.stage.output = step(settings.stage.output, direction);
        break;
    case SettingRow::kBass:
        settings.stage.bass = std::clamp(settings.stage.bass + direction, 0, kStageMax);
        break;
    case SettingRow::kRoom:
        settings.stage.room = std::clamp(settings.stage.room + direction, 0, kStageMax);
        break;
    case SettingRow::kSmoothTriangle:
        settings.channels.smooth_triangle = !settings.channels.smooth_triangle;
        break;
    case SettingRow::kSoftNoise:
        settings.channels.soft_noise = !settings.channels.soft_noise;
        break;
    case SettingRow::kNoPops:
        settings.channels.no_pops = !settings.channels.no_pops;
        break;
    case SettingRow::kDendy:
        settings.channels.swapped_duty = !settings.channels.swapped_duty;
        break;
    case SettingRow::kMotion: settings.motion = (settings.motion + direction + kMotionCount) % kMotionCount; break;
    case SettingRow::kRumble: settings.rumble = (settings.rumble + direction + kRumbleCount) % kRumbleCount; break;
    case SettingRow::kPatching: settings.patching = !settings.patching; break;
    case SettingRow::kBeatSound: {
        constexpr int kSounds = static_cast<int>(recca::BeatSound::kCount);
        settings.channels.beat_sound = (settings.channels.beat_sound + direction + kSounds) % kSounds;
        break;
    }
    case SettingRow::kChipTime: {
        constexpr int kTimes[] = {60, 90, 120, 150, 180, 240, 300, 420, 600, 0};
        constexpr int kCount = static_cast<int>(std::size(kTimes));
        const auto now = std::find(std::begin(kTimes), std::end(kTimes), settings.jukebox.chip_seconds);
        const int number = now == std::end(kTimes) ? 3 : static_cast<int>(now - std::begin(kTimes));
        settings.jukebox.chip_seconds = kTimes[(number + direction + kCount) % kCount];
        break;
    }
    default: break;
    }
}

std::string settings_to_text(PlayerSettings settings) {
    std::string text;
    for_each_number(settings, [&](const char* name, int value) {
        text += std::string(name) + "=" + std::to_string(value) + "\n";
        return value;
    });
    if (!settings.music_path.empty()) {
        text += "music_path=" + settings.music_path + "\n";
    }
    return text;
}

PlayerSettings settings_from_text(const std::string& text) {
    PlayerSettings settings;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const std::size_t equals = line.find('=');
        if (equals == std::string::npos) {
            continue;
        }
        const std::string name = line.substr(0, equals);
        if (name == "music_path") {
            settings.music_path = line.substr(equals + 1u);
            while (!settings.music_path.empty() && settings.music_path.back() == '\r') {
                settings.music_path.pop_back();
            }
            continue;
        }
        const char* const digits = line.c_str() + equals + 1u;
        char* end = nullptr;
        const long number = std::strtol(digits, &end, 10);
        if (end == digits || number < 0 || number > 1000) {
            continue;
        }
        for_each_number(settings, [&](const char* known, int value) {
            return name == known ? static_cast<int>(number) : value;
        });
    }
    return settings;
}

} // namespace chipisizer
