#ifndef RECCA_VIDEO_PICTURE_FILE_HPP
#define RECCA_VIDEO_PICTURE_FILE_HPP

#include "video/image.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace recca {

// Load any .png or .jpg file of at most 4096x4096 pixels, for the background.
bool load_picture(const std::string& path, Image& out, std::string* error = nullptr);
// The same for a file in memory.
bool load_picture(const std::uint8_t* data, std::size_t size, Image& out,
                  std::string* error = nullptr);

// Unpacks data that has only been deflated.  most: bytes that it may have while it is packed
bool inflate(const std::vector<std::uint8_t>& packed, std::string& out, std::size_t most = 256u * 1024u);

} // namespace recca

#endif // RECCA_VIDEO_PICTURE_FILE_HPP
