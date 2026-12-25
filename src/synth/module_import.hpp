#ifndef CHIPISIZER_SYNTH_MODULE_IMPORT_HPP
#define CHIPISIZER_SYNTH_MODULE_IMPORT_HPP

#include "audio/music_stream.hpp"
#include "synth/song.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace chipisizer::synth {

// A tracker song, written down again for the studio's machines.  Its samples are only listened to:
// they tell the pitch, and which ones are drums.
struct ImportedSong {
    Song song;
    int notes = 0;     // in the file, as far as it was read
    int left_out = 0;  // of those: there were more voices than tracks
    int missed = 0;    // there were two in one step
    bool cut = false;  // the song goes on, but the patterns are full
};
// MOD, XM, S3M and IT.  By the end of the name.
bool can_import(const std::string& file);
// False if it is none of them or broken; error says why.
bool import_module(const std::vector<std::uint8_t>& file, ImportedSong& result, std::string& error);

// Music of a sound chip has no notes in its file, only a program that plays them.  This one plays
// it, faster than it is heard, and writes down what the channels do.  NSF and SID.
bool can_import_chip(const std::string& file);
bool import_chip_music(recca::MusicStream& music, double seconds, const std::string& name, ImportedSong& result, std::string& error,
                       const std::function<bool(float done)>& on_progress = {}); // false: stop

} // namespace chipisizer::synth

#endif // CHIPISIZER_SYNTH_MODULE_IMPORT_HPP
