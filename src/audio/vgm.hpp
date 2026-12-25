#ifndef RECCA_AUDIO_VGM_HPP
#define RECCA_AUDIO_VGM_HPP

#include "audio/music_stream.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace recca {

bool is_vgm(const std::vector<std::uint8_t>& file);

// Such a file, unpacked.  It repeats for ever if it can.  nullptr if none of its chips works.
std::unique_ptr<MusicStream> open_vgm(std::vector<std::uint8_t> file);

} // namespace recca

#endif // RECCA_AUDIO_VGM_HPP
