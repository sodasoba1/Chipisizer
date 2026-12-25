// Chipisizer on a PC.
#include "platform/paths.hpp"
#include "app/app.hpp"

#include <SDL.h>

#include <cstdio>
#include <string>

int main(int argc, char** argv) {
    chipisizer::PlayerSetup setup;
    std::string own = "./";
    if (char* const folder = SDL_GetBasePath()) {
        own = folder;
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
            setup.music_directories.push_back(arg);
        } else {
            std::fprintf(stderr, "usage: chipisizer [music folder] [--fullscreen] [--log FILE]\n");
            return 1;
        }
    }
    setup.music_directories.push_back(recca::platform::join_path(own, "music"));
    return chipisizer::run_player(setup);
}
