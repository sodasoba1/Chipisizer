#ifndef RECCA_AUDIO_CONSOLE_MUSIC_HPP
#define RECCA_AUDIO_CONSOLE_MUSIC_HPP

#include "audio/music_stream.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace recca {

// Music of many consoles and home computers, played by Game_Music_Emu: VGM, VGZ, SAP, SPC, GBS,
// AY, HES, KSS, GYM and NSFE.  songs: how many the file has.  pick: gets that number and says
// which one plays, from 1.  nullptr if it cannot be played.
std::unique_ptr<MusicStream> open_console_music(std::vector<std::uint8_t> file, int& songs, int (*pick)(int songs, int first, int wanted),
                                                int wanted);

} // namespace recca

#endif // RECCA_AUDIO_CONSOLE_MUSIC_HPP
