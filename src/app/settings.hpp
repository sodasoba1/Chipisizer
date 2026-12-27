#ifndef CHIPISIZER_APP_SETTINGS_HPP
#define CHIPISIZER_APP_SETTINGS_HPP

#include "audio/apu.hpp"
#include "audio/sound_rack.hpp"
#include "audio/sound_stage.hpp"
#include "platform/jukebox.hpp"

#include <string>

namespace chipisizer {

namespace platform = recca::platform;

struct PlayerSettings {
    int volume = 10; // 0..10
    int colors = 0;  // in platform::kThemes; the number behind the last one: these
    int own_main = 10; // in kUiColors
    int own_second = 12;
    int own_back = 2; // in kBackColors
    int own_fade = 0;
    int face = 0; // in kFaceNames
    platform::JukeboxOptions jukebox;
    recca::ChannelOptions channels;
    recca::StageOptions stage;
    recca::RackOptions rack;
    int folder = 0; // which music folder; 0 = the first one that is there
    std::string music_path; // any other one; empty for one of those
    int motion = 0; // what tilting does, see kMotions
    int rumble = 0; // see kRumbles
    int player_size = 1; // see JukeboxPage::Look
    bool time_left = false;
    bool player_pad = true; // the chaos pad next to the list
    bool patching = false; // the sections play together, and the chaos pad bends all of them
};

enum MotionUse { kMotionOff, kMotionPitch, kMotionTone, kMotionChaos, kMotionShaker, kMotionCount };
enum RumbleUse { kRumbleOff, kRumbleKick, kRumbleBeat, kRumbleCount };

enum class SettingRow {
    kVolume, kTracksEnd, kFolder, kMotion, kRumble, kPatching, kQuit, // on the page OPTIONS
    kStereo, kBass, kRoom, kSmoothTriangle, kSoftNoise, kNoPops, kDendy, kBeatSound, // on the page AMP
    kCount
};
constexpr int kOptionRows = static_cast<int>(SettingRow::kQuit) + 1;
const char* setting_label(SettingRow row);
const char* setting_help(SettingRow row);
std::string setting_value(const PlayerSettings& settings, SettingRow row); // empty for none
void change_setting(PlayerSettings& settings, SettingRow row, int direction);

// One name=number in each line.  What is missing or wrong stays as it is.
std::string settings_to_text(PlayerSettings settings);
PlayerSettings settings_from_text(const std::string& text);

} // namespace chipisizer

#endif // CHIPISIZER_APP_SETTINGS_HPP
