// Chipisizer on a PC.
#include "platform/paths.hpp"
#include "app/app.hpp"

#include <SDL.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace {

// The app knows only / between folders.
std::string with_slashes(std::string path) {
#ifdef _WIN32
    std::replace(path.begin(), path.end(), '\\', '/');
#endif
    return path;
}

#ifdef _WIN32
// Drives with something in them, such as C:/
std::vector<std::string> drives() {
    std::vector<std::string> found;
    SetErrorMode(SEM_FAILCRITICALERRORS); // no question about an empty card reader
    const DWORD all = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        const std::string root = std::string(1, static_cast<char>('A' + i)) + ":/";
        if ((all >> i & 1u) == 0u) {
            continue;
        }
        // A network drive that is away takes long to answer, so it is not asked.
        if (GetDriveTypeA(root.c_str()) == DRIVE_REMOTE
            || GetFileAttributesA(root.c_str()) != INVALID_FILE_ATTRIBUTES) {
            found.push_back(root);
        }
    }
    return found;
}
#endif

} // namespace

int main(int argc, char** argv) {
    chipisizer::PlayerSetup setup;
    std::string own = "./";
    if (char* const folder = SDL_GetBasePath()) {
        own = with_slashes(folder);
        SDL_free(folder);
    }
    setup.settings_path = own + "chipisizer.cfg";
    setup.favorites_path = own + "favorites.txt";
    setup.beats_path = own + "bytebeats.txt";
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--fullscreen") {
            setup.fullscreen = true;
        } else if (arg == "--log" && i + 1 < argc) {
            setup.log_path = argv[++i];
        } else if (!arg.empty() && arg[0] != '-') {
            setup.music_directories.push_back(with_slashes(arg));
        } else {
            std::fprintf(stderr, "usage: chipisizer [music folder] [--fullscreen] [--log FILE]\n");
            return 1;
        }
    }
    setup.music_directories.push_back(recca::platform::join_path(own, "music"));
#ifdef _WIN32
    setup.roots = drives();
#endif
    return chipisizer::run_player(setup);
}
