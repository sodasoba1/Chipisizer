#include "platform/sound_names.hpp"

namespace recca::platform {

const char* stereo_name(StereoMix value) {
    switch (value) {
    case StereoMix::kOff: return "OFF";
    case StereoMix::kSoft: return "SOFT";
    case StereoMix::kWide: return "WIDE";
    case StereoMix::kPins: return "CHIP PINS";
    case StereoMix::kCount: break;
    }
    return "?";
}

const char* output_name(OutputStage value) {
    switch (value) {
    case OutputStage::kClean: return "PRO SOUND";
    case OutputStage::kFamicom: return "FAMICOM";
    case OutputStage::kNes: return "NES";
    case OutputStage::kMegaDrive: return "MEGA DRIVE";
    case OutputStage::kSuperNes: return "SUPER NES";
    case OutputStage::kPcEngine: return "PC ENGINE";
    case OutputStage::kC64: return "C64";
    case OutputStage::kAmiga: return "AMIGA 500";
    case OutputStage::kAmigaFilter: return "AMIGA, FILTER ON";
    case OutputStage::kGameBoy: return "GAME BOY";
    case OutputStage::kGameBoyPhones: return "GB HEADPHONES";
    case OutputStage::kSpectrum: return "ZX SPECTRUM";
    case OutputStage::kArcade: return "ARCADE CABINET";
    case OutputStage::kTelevision: return "OLD TV";
    case OutputStage::kRadio: return "POCKET RADIO";
    case OutputStage::kCassette: return "CASSETTE";
    case OutputStage::kTelephone: return "TELEPHONE";
    case OutputStage::kMegaDrive2: return "MEGA DRIVE 2";
    case OutputStage::kCount: break;
    }
    return "?";
}

std::string strength(int value) {
    return value == 0 ? "OFF" : std::to_string(value);
}

} // namespace recca::platform
