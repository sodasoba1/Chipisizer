#ifndef RECCA_AUDIO_LZMA_HPP
#define RECCA_AUDIO_LZMA_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace recca {

// Unpacks LZMA data with its 13 bytes of header, as links to html5bytebeat have it.  False
// if it is broken or gets larger than most.
bool unpack_lzma(const std::vector<std::uint8_t>& packed, std::string& out, std::size_t most);

} // namespace recca

#endif // RECCA_AUDIO_LZMA_HPP
