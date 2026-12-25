#ifndef RECCA_AUDIO_RETRO_MUSIC_HPP
#define RECCA_AUDIO_RETRO_MUSIC_HPP

#include "audio/music_stream.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace recca {

// AHX and HVL, trackers for the Amiga that calculate their sounds.  They repeat for ever.
// song from 1; songs: how many the file has.  nullptr if it cannot be played.
std::unique_ptr<MusicStream> open_hively(const std::vector<std::uint8_t>& file, int song);
int hively_songs(const std::vector<std::uint8_t>& file);

// YM, music of the Atari ST and others with that sound chip, packed or not
std::unique_ptr<MusicStream> open_ym(const std::vector<std::uint8_t>& file, bool loop);

} // namespace recca

#endif // RECCA_AUDIO_RETRO_MUSIC_HPP
