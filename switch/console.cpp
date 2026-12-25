#include "console.hpp"

#include <switch.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace recca::switch_port {

std::string nro_directory(const char* argv0) {
    const std::string root = "sdmc:/";
    if (argv0 == nullptr || *argv0 == '\0') {
        return root;
    }
    std::string path = argv0;
    if (path[0] == '/') {
        path = "sdmc:" + path;
    } else if (path.rfind("sdmc:/", 0) != 0) {
        return root;
    }
    const std::size_t slash = path.find_last_of('/');
    if (slash + 1u <= root.size()) {
        return root;
    }
    return path.substr(0, slash);
}

void move_to_core(int core) {
    u64 allowed = 0;
    if (R_SUCCEEDED(svcGetInfo(&allowed, InfoType_CoreMask, CUR_PROCESS_HANDLE, 0))
        && (allowed & (1ull << core)) != 0u) {
        svcSetThreadCoreMask(CUR_THREAD_HANDLE, core, 1u << core);
        svcSleepThread(0); // yield, so that the move happens now
    }
}

void screen_size(int& width, int& height) {
    const bool handheld = appletGetOperationMode() == AppletOperationMode_Handheld;
    width = handheld ? 1280 : 1920;
    height = handheld ? 720 : 1080;
}

bool ask_text(std::string& text, const char* guide, int most_letters) {
    SwkbdConfig keyboard;
    if (R_FAILED(swkbdCreate(&keyboard, 0))) {
        return false;
    }
    swkbdConfigMakePresetDefault(&keyboard);
    swkbdConfigSetGuideText(&keyboard, guide);
    swkbdConfigSetInitialText(&keyboard, text.c_str());
    swkbdConfigSetStringLenMax(&keyboard, static_cast<u32>(most_letters));
    std::vector<char> typed(static_cast<std::size_t>(most_letters) * 4u + 1u, '\0'); // UTF-8
    const bool done = R_SUCCEEDED(swkbdShow(&keyboard, typed.data(), typed.size()));
    swkbdClose(&keyboard);
    if (done) {
        text = typed.data();
    }
    return done;
}

namespace {

// The ways to hold a controller, the first one that is there counts.
struct Way {
    HidNpadIdType id;
    HidNpadStyleTag style;
    s32 sensors; // of its parts
};
constexpr Way kWays[] = {
    {HidNpadIdType_Handheld, HidNpadStyleTag_NpadHandheld, 1},
    {HidNpadIdType_No1, HidNpadStyleTag_NpadFullKey, 1},
    {HidNpadIdType_No1, HidNpadStyleTag_NpadJoyDual, 2},
};

const Way* way_now() {
    for (const Way& way : kWays) {
        if ((hidGetNpadStyleSet(way.id) & way.style) != 0u) {
            return &way;
        }
    }
    return nullptr;
}

const Way* sensing = nullptr;
HidSixAxisSensorHandle sensors_on[2];
bool rests = false; // rest is known
HidVector rest{};
HidVector slow{};

} // namespace

void stop_moves() {
    for (s32 i = 0; sensing != nullptr && i < sensing->sensors; ++i) {
        hidStopSixAxisSensor(sensors_on[i]);
    }
    sensing = nullptr;
    rests = false;
}

Moves read_moves(bool sensors) {
    Moves moves;
    const Way* const way = way_now();
    HidNpadJoyDualState both{};
    if (way != nullptr && way->style == HidNpadStyleTag_NpadJoyDual && hidGetNpadStatesJoyDual(way->id, &both, 1) > 0u) {
        moves.left_sl = (both.buttons & HidNpadButton_LeftSL) != 0u;
        moves.left_sr = (both.buttons & HidNpadButton_LeftSR) != 0u;
        moves.right_sl = (both.buttons & HidNpadButton_RightSL) != 0u;
        moves.right_sr = (both.buttons & HidNpadButton_RightSR) != 0u;
    }
    if (sensing != (sensors ? way : nullptr)) {
        stop_moves();
        if (sensors && way != nullptr && R_SUCCEEDED(hidGetSixAxisSensorHandles(sensors_on, way->sensors, way->id, way->style))) {
            for (s32 i = 0; i < way->sensors; ++i) {
                hidStartSixAxisSensor(sensors_on[i]);
            }
            sensing = way;
        }
    }
    HidSixAxisSensorState state{};
    // The right one of two
    if (sensing == nullptr || hidGetSixAxisSensorStates(sensors_on[sensing->sensors - 1], &state, 1) == 0u
        || (state.attributes & HidSixAxisSensorAttribute_IsConnected) == 0u) {
        return moves;
    }
    const HidVector now = state.acceleration;
    if (!rests) {
        rest = slow = now;
        rests = true;
    }
    slow.x += 0.2f * (now.x - slow.x);
    slow.y += 0.2f * (now.y - slow.y);
    slow.z += 0.2f * (now.z - slow.z);
    moves.there = true;
    moves.tilt_x = std::clamp(1.4f * (slow.x - rest.x), -1.0f, 1.0f);
    moves.tilt_y = std::clamp(1.4f * (slow.y - rest.y), -1.0f, 1.0f);
    moves.shake = std::sqrt((now.x - slow.x) * (now.x - slow.x) + (now.y - slow.y) * (now.y - slow.y)
                            + (now.z - slow.z) * (now.z - slow.z));
    return moves;
}

void rumble(float strength) {
    static const Way* ready = nullptr;
    static HidVibrationDeviceHandle handles[2];
    const Way* const way = way_now();
    if (way == nullptr) {
        ready = nullptr;
        return;
    }
    if (way != ready && R_FAILED(hidInitializeVibrationDevices(handles, 2, way->id, way->style))) {
        return;
    }
    ready = way;
    const HidVibrationValue value{0.7f * strength, 90.0f, 0.25f * strength, 220.0f};
    const HidVibrationValue values[2] = {value, value};
    hidSendVibrationValues(handles, values, 2);
}

} // namespace recca::switch_port
