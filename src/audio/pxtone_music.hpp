#ifndef RECCA_AUDIO_PXTONE_MUSIC_HPP
#define RECCA_AUDIO_PXTONE_MUSIC_HPP

#include "audio/music_stream.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace recca {

// Songs of Piston Collage: PTCOP and PTTUNE, with the author's own library.  nullptr if it
// cannot be played.
std::unique_ptr<MusicStream> open_pxtone(std::vector<std::uint8_t> file, bool loop);

} // namespace recca

#endif // RECCA_AUDIO_PXTONE_MUSIC_HPP
